import 'package:flutter/material.dart';
import 'package:get/get.dart';
import 'package:url_launcher/url_launcher.dart';

import '../core/update_service.dart';
import 'app_theme.dart';

/// Tells the user a newer release is on GitHub, and installs it from here.
Future<void> showUpdateDialog(AppRelease r) => Get.dialog(_UpdateDialog(r));

/// Checks GitHub now (Settings) and says what it found.
Future<void> checkForUpdates() async {
  final updates = Get.find<UpdateService>();
  if (updates.checking.value) return;
  switch (await updates.check()) {
    case UpdateCheck.newer:
      await showUpdateDialog(updates.available.value!);
    case UpdateCheck.upToDate:
      _snack(
        'update_check'.tr,
        'update_up_to_date'.trParams({'version': updates.current.value ?? ''}),
        Icons.check_circle_rounded,
      );
    case UpdateCheck.failed:
      _snack(
        'update_check'.tr,
        'update_check_failed'.tr,
        Icons.wifi_off_rounded,
      );
  }
}

/// A message in the app's purple, like its chips and selected items.
void _snack(String title, String message, IconData icon) => Get.snackbar(
  title,
  message,
  icon: Icon(icon, color: Snes.lavender, size: 28),
  backgroundColor: Snes.light
      ? const Color(0xFFE2DEFA)
      : const Color(0xFF3B3378),
  colorText: Snes.light ? const Color(0xFF2E2570) : Snes.lavender,
  borderRadius: 16,
  margin: const EdgeInsets.all(16),
  maxWidth: 560,
);

class _UpdateDialog extends StatelessWidget {
  const _UpdateDialog(this.r);
  final AppRelease r;

  Future<void> _install() async {
    final updates = Get.find<UpdateService>();
    switch (await updates.install(r)) {
      case UpdateInstall.started:
        Get.back();
      case UpdateInstall.needsPermission:
        _snack(
          'update_title'.tr,
          'update_permission'.tr,
          Icons.security_rounded,
        );
      case UpdateInstall.failed:
        Get.back();
        _snack('update_title'.tr, 'update_failed'.tr, Icons.error_rounded);
        _openPage();
    }
  }

  void _openPage() => launchUrl(
    Uri.parse(r.apkUrl ?? r.url),
    mode: LaunchMode.externalApplication,
  );

  @override
  Widget build(BuildContext context) {
    final updates = Get.find<UpdateService>();
    return Obx(() {
      final p = updates.progress.value;
      return AlertDialog(
        icon: Icon(Icons.system_update_rounded, size: 36, color: Snes.lavender),
        title: Text('update_title'.tr),
        content: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 520),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text('update_body'.trParams({'version': r.version})),
              if (p != null) ...[
                const SizedBox(height: 16),
                LinearProgressIndicator(value: p > 0 ? p : null),
                const SizedBox(height: 6),
                Text(
                  'update_downloading'.trParams({
                    'percent': '${(p * 100).round()}',
                  }),
                  style: TextStyle(color: Snes.muted),
                ),
              ],
            ],
          ),
        ),
        actions: [
          TextButton(
            onPressed: p == null ? Get.back : null,
            child: Text('update_later'.tr),
          ),
          FilledButton.icon(
            autofocus: true,
            onPressed: p != null
                ? null
                : r.apkUrl == null
                ? () {
                    Get.back();
                    _openPage();
                  }
                : _install,
            icon: const Icon(Icons.download_rounded),
            label: Text(
              r.apkUrl == null ? 'update_download'.tr : 'update_install'.tr,
            ),
          ),
        ],
      );
    });
  }
}
