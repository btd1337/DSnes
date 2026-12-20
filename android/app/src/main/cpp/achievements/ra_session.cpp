#include "ra_session.h"

#include <android/log.h>

#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>

#include "ra_bridge.h"
#include "ra_memory_map.h"
#include "ra_wipe.h"
#include "rc_api_request.h"
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_error.h"

extern "C" const unsigned char* dsnes_wram();
extern "C" unsigned dsnes_wram_size();
extern "C" const unsigned char* dsnes_iram();
extern "C" unsigned dsnes_iram_size();
extern "C" const unsigned char* dsnes_cart_ram();
extern "C" unsigned dsnes_cart_ram_size();

#define LOG_TAG "DSnesRa"

namespace dsnes_ra {
namespace {

struct PendingRequest {
  rc_client_server_callback_t callback;
  void* callbackData;
};

/* Guards only the short sections below. It is never held across a call into rc_client, which
   may call back into serverCall. */
std::mutex g_mutex;
/* Created once and never freed; atomic because the JNI and emulation threads both read it. */
std::atomic<rc_client_t*> g_client{nullptr};
std::map<int64_t, PendingRequest> g_pending;
int64_t g_nextRequestId = 1;
std::string g_gamePath;
bool g_gameRequested = false;
/* Guarded by g_mutex with g_gameRequested: both move together, so a login finishing on another
   thread can never start the identification twice. */
bool g_loadStarted = false;

std::atomic<bool> g_enabled{true};
std::atomic<bool> g_loggedIn{false};
std::atomic<bool> g_loginPending{false};
/* True between loadGame and unloadGame: the only time the game memory may be read. */
std::atomic<bool> g_memoryValid{false};

uint32_t readMemory(uint32_t address, uint8_t* buffer, uint32_t numBytes, rc_client_t*) {
  if (!g_memoryValid.load(std::memory_order_acquire)) return 0;
  RaMemoryRegions regions;
  regions.wram = dsnes_wram();
  regions.wramSize = dsnes_wram_size();
  regions.cartRam = dsnes_cart_ram();
  regions.cartRamSize = dsnes_cart_ram_size();
  regions.iram = dsnes_iram();
  regions.iramSize = dsnes_iram_size();
  return RaMemoryMap::read(regions, address, buffer, numBytes);
}

void serverCall(const rc_api_request_t* request, rc_client_server_callback_t callback,
                void* callbackData, rc_client_t*) {
  int64_t id;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    id = g_nextRequestId++;
    g_pending[id] = PendingRequest{callback, callbackData};
  }
  const std::string url = request->url ? request->url : "";
  std::string post = request->post_data ? request->post_data : "";
  const std::string type = request->content_type ? request->content_type : "";
  const bool sent = RaBridge::sendHttp(id, url, request->post_data ? &post : nullptr,
                                       request->content_type ? &type : nullptr);
  RaWipe::clear(post);  // a login request carries the password
  if (!sent) RaSession::httpResponse(id, 0, nullptr, 0);
}

const char* loginErrorKey(int result) {
  switch (result) {
    case RC_INVALID_CREDENTIALS:
    case RC_EXPIRED_TOKEN:
    case RC_ACCESS_DENIED:
      return "ra_login_bad_credentials";
    case RC_NO_RESPONSE:
      return "ra_error_network";
    default:
      return "ra_error_server";
  }
}

void tryStartLoad();

void finishLogin(int result, bool withToken) {
  g_loginPending = false;
  if (result != RC_OK) {
    g_loggedIn = false;
    if (withToken && (result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN)) {
      RaBridge::notifyEvent(4, "", "", 0, "");
    }
    RaBridge::notifyLogin(false, "", "", loginErrorKey(result));
    return;
  }
  const rc_client_user_t* user = rc_client_get_user_info(g_client.load(std::memory_order_acquire));
  if (!user || !user->username || !user->token) {
    g_loggedIn = false;
    RaBridge::notifyLogin(false, "", "", "ra_error_server");
    return;
  }
  g_loggedIn = true;
  RaBridge::notifyLogin(true, user->username, user->token, "");
  tryStartLoad();
}

void onPasswordLogin(int result, const char*, rc_client_t*, void*) { finishLogin(result, false); }
void onTokenLogin(int result, const char*, rc_client_t*, void*) { finishLogin(result, true); }

void onGameLoaded(int result, const char* errorMessage, rc_client_t* client, void*) {
  if (result != RC_OK) {
    RaBridge::notifyEvent(3, "", "ra_warn_server", 0, "");
    return;
  }
  const rc_client_game_t* game = rc_client_get_game_info(client);
  if (!game || !game->title) return;
  RaBridge::notifyEvent(2, game->title, "", 0, game->badge_url ? game->badge_url : "");
}

void onEvent(const rc_client_event_t* event, rc_client_t*) {
  switch (event->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED: {
      const rc_client_achievement_t* a = event->achievement;
      if (!a) return;
      RaBridge::notifyEvent(1, a->title ? a->title : "", a->description ? a->description : "",
                            (int)a->points, a->badge_url ? a->badge_url : "");
      break;
    }
    case RC_CLIENT_EVENT_SERVER_ERROR:
      RaBridge::notifyEvent(3, "", "ra_warn_server", 0, "");
      break;
    case RC_CLIENT_EVENT_DISCONNECTED:
      RaBridge::notifyEvent(3, "", "ra_warn_offline", 0, "");
      break;
    default:
      break;
  }
}

void onLog(const char* message, const rc_client_t*) {
  __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "%s", message);
}

rc_client_t* ensureClient() {
  std::lock_guard<std::mutex> lock(g_mutex);
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!client) {
    client = rc_client_create(readMemory, serverCall);
    rc_client_set_event_handler(client, onEvent);
    /* Softcore only: hardcore would force resets and forbid save states. */
    rc_client_set_hardcore_enabled(client, 0);
    rc_client_enable_logging(client, RC_CLIENT_LOG_LEVEL_ERROR, onLog);
    g_client.store(client, std::memory_order_release);
  }
  return client;
}

bool readRom(const std::string& path, std::vector<uint8_t>* out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  uint8_t chunk[64 * 1024];
  size_t n;
  while ((n = std::fread(chunk, 1, sizeof chunk, f)) > 0) out->insert(out->end(), chunk, chunk + n);
  std::fclose(f);
  return !out->empty();
}

/* Starts the identification once both the game and a login (finished or underway) exist; the
   login callback calls it too, so the order of the two does not matter. */
void tryStartLoad() {
  std::string path;
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_gameRequested || !client || g_loadStarted) return;
    g_loadStarted = true;
    path = g_gamePath;
  }
  std::vector<uint8_t> rom;
  if (!readRom(path, &rom)) {
    RaBridge::notifyEvent(3, "", "ra_warn_rom", 0, "");
    return;
  }
  rc_client_begin_identify_and_load_game(client, RC_CONSOLE_SUPER_NINTENDO, path.c_str(),
                                         rom.data(), rom.size(), onGameLoaded, nullptr);
}

}  // namespace

void RaSession::login(const std::string& user, const std::string& password) {
  rc_client_t* client = ensureClient();
  g_loginPending = true;
  rc_client_begin_login_with_password(client, user.c_str(), password.c_str(), onPasswordLogin,
                                      nullptr);
}

void RaSession::loginWithToken(const std::string& user, const std::string& token) {
  rc_client_t* client = ensureClient();
  g_loginPending = true;
  rc_client_begin_login_with_token(client, user.c_str(), token.c_str(), onTokenLogin, nullptr);
}

void RaSession::logout() {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!client) return;
  rc_client_logout(client);
  g_loggedIn = false;
  g_loginPending = false;
}

void RaSession::httpResponse(int64_t requestId, int status, const uint8_t* body, size_t length) {
  PendingRequest pending;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_pending.find(requestId);
    if (it == g_pending.end()) return;
    pending = it->second;
    g_pending.erase(it);
  }
  /* The body is copied: rc_client expects a string it can read until the callback returns. */
  const std::string text = body && length > 0 && status != 0
                               ? std::string(reinterpret_cast<const char*>(body), length)
                               : std::string();
  rc_api_server_response_t response{};
  response.body = text.c_str();
  response.body_length = text.size();
  response.http_status_code = status == 0 ? RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR : status;
  pending.callback(&response, pending.callbackData);
}

void RaSession::setEnabled(bool enabled) { g_enabled = enabled; }

std::string RaSession::userAgentClause() {
  char clause[64];
  rc_client_get_user_agent_clause(g_client.load(std::memory_order_acquire), clause, sizeof clause);
  return clause;
}

void RaSession::loadGame(const std::string& romPath) {
  if (!g_enabled) return;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_gamePath = romPath;
    g_loadStarted = false;
    g_gameRequested = true;
  }
  g_memoryValid.store(true, std::memory_order_release);
  /* Without a login nothing runs; a login that starts later still triggers the load. */
  if (g_loggedIn || g_loginPending) tryStartLoad();
}

/* Called after every retro_run, the extra fast-forward frame included: the extra frame is a
   real emulated frame, and rc_client counts frames (delta and "prior" values, timers), so
   skipping it would let a value change inside it go unseen. */
void RaSession::afterFrame() {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!g_enabled || !client || !g_memoryValid.load(std::memory_order_acquire)) return;
  rc_client_do_frame(client);
}

void RaSession::idle() {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!g_enabled || !client || !g_memoryValid.load(std::memory_order_acquire)) return;
  rc_client_idle(client);
}

void RaSession::reset() {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!client || !g_memoryValid.load(std::memory_order_acquire)) return;
  rc_client_reset(client);
}

void RaSession::unloadGame() {
  g_memoryValid.store(false, std::memory_order_release);
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_gameRequested = false;
    g_loadStarted = false;
  }
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (client) rc_client_unload_game(client);
}

std::vector<uint8_t> RaSession::serializeProgress() {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!g_enabled || !client || !g_memoryValid.load(std::memory_order_acquire)) return {};
  const size_t size = rc_client_progress_size(client);
  if (size == 0) return {};
  std::vector<uint8_t> buffer(size);
  if (rc_client_serialize_progress_sized(client, buffer.data(), size) != RC_OK) return {};
  return buffer;
}

bool RaSession::deserializeProgress(const uint8_t* data, size_t length) {
  rc_client_t* client = g_client.load(std::memory_order_acquire);
  if (!g_enabled || !client || !g_memoryValid.load(std::memory_order_acquire)) return false;
  return rc_client_deserialize_progress_sized(client, data, length) == RC_OK;
}

}  // namespace dsnes_ra
