cmake_minimum_required(VERSION 3.16)
project(marino_world_fixture C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
pkg_check_modules(JSON_GLIB REQUIRED IMPORTED_TARGET json-glib-1.0)

set(LINUX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
add_executable(world-fixture
  "${LINUX_DIR}/world_fixture.c"
  "${LINUX_DIR}/graphics_world.c"
  "${LINUX_DIR}/graphics_scene.c"
  "${LINUX_DIR}/embedded_resources.c"
  embedded_stub.c
)
target_include_directories(world-fixture PRIVATE "${LINUX_DIR}")
target_link_libraries(world-fixture PRIVATE
  PkgConfig::GLIB
  PkgConfig::GIO
  PkgConfig::JSON_GLIB
  m
)
