# Host tests (no Android): cmake -S . -B build && cmake --build build && ./build/ra_memory_map_test && ./build/ra_utf_test
cmake_minimum_required(VERSION 3.22)
project(ra_host_tests CXX)
set(CMAKE_CXX_STANDARD 17)
add_executable(ra_memory_map_test ra_memory_map_test.cpp ../ra_memory_map.cpp)
add_executable(ra_utf_test ra_utf_test.cpp ../ra_utf.cpp)
target_compile_options(ra_memory_map_test PRIVATE -Wall -Wextra)
target_compile_options(ra_utf_test PRIVATE -Wall -Wextra)
