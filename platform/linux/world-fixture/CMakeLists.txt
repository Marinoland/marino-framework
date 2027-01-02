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
  "${LINUX_DIR}/graphics_schema.c"
  "${LINUX_DIR}/embedded_resources.c"
  "${LINUX_DIR}/sound_mixer.c"
  embedded_stub.c
)
set(MARINO_CAP_GRAPHICS_PHYSICS2D 1 CACHE STRING "Compile the 2D physics unit")
set(MARINO_CAP_GRAPHICS_PHYSICS3D 1 CACHE STRING "Compile the 3D physics unit")
set(MARINO_CAP_GRAPHICS_TILEMAP 1 CACHE STRING "Compile tilemaps and navigation")
set(MARINO_CAP_GRAPHICS_FX 1 CACHE STRING "Compile particles, trails, and ribbons")
set(MARINO_CAP_GRAPHICS_MOTION 1 CACHE STRING "Compile animation, timelines, parallax, and follow")
set(MARINO_CAP_GRAPHICS_ASSETS 1 CACHE STRING "Compile cooked meshes and materials")
set(MARINO_CAP_GRAPHICS_SNAPSHOT 1 CACHE STRING "Compile pools, capture, and stats")
target_include_directories(world-fixture PRIVATE "${LINUX_DIR}")
target_compile_definitions(world-fixture PRIVATE
  MARINO_CAP_GRAPHICS_PHYSICS2D=${MARINO_CAP_GRAPHICS_PHYSICS2D}
  MARINO_CAP_GRAPHICS_PHYSICS3D=${MARINO_CAP_GRAPHICS_PHYSICS3D}
  MARINO_CAP_GRAPHICS_TILEMAP=${MARINO_CAP_GRAPHICS_TILEMAP}
  MARINO_CAP_GRAPHICS_FX=${MARINO_CAP_GRAPHICS_FX}
  MARINO_CAP_GRAPHICS_MOTION=${MARINO_CAP_GRAPHICS_MOTION}
  MARINO_CAP_GRAPHICS_ASSETS=${MARINO_CAP_GRAPHICS_ASSETS}
  MARINO_CAP_GRAPHICS_SNAPSHOT=${MARINO_CAP_GRAPHICS_SNAPSHOT}
)
target_link_libraries(world-fixture PRIVATE
  PkgConfig::GLIB
  PkgConfig::GIO
  PkgConfig::JSON_GLIB
  m
)
