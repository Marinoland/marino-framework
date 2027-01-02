cmake_minimum_required(VERSION 3.16)

set(MARINO_PROJECT "" CACHE STRING "Marino Framework project to build")
set(MARINO_PROJECT_DIR "" CACHE PATH "Directory containing the Marino Framework project")
# Older builds stored an allowlist on this cache entry.
get_property(_marino_project_strings CACHE MARINO_PROJECT PROPERTY STRINGS)
if(_marino_project_strings)
  set_property(CACHE MARINO_PROJECT PROPERTY STRINGS)
endif()
unset(_marino_project_strings)
if(MARINO_PROJECT STREQUAL "")
  message(FATAL_ERROR "Pass -DMARINO_PROJECT=<name> and -DMARINO_PROJECT_DIR=<project-path>.")
endif()
if(NOT MARINO_PROJECT MATCHES "^[A-Za-z0-9][A-Za-z0-9._-]*$")
  message(FATAL_ERROR "MARINO_PROJECT must be a project directory name.")
endif()

if(MARINO_PROJECT_DIR STREQUAL "")
  message(FATAL_ERROR "Pass -DMARINO_PROJECT_DIR=<project-path>.")
endif()
get_filename_component(MARINO_PROJECT_DIRECTORY "${MARINO_PROJECT_DIR}" ABSOLUTE)
if(NOT EXISTS "${MARINO_PROJECT_DIRECTORY}/${MARINO_PROJECT}.mfproj")
  message(FATAL_ERROR "Missing ${MARINO_PROJECT}.mfproj in ${MARINO_PROJECT_DIRECTORY}.")
endif()

project(marino_linux C)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(MARINO_CAPABILITIES_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/capabilities.py")
set(MARINO_CAPABILITIES_HEADER "${CMAKE_CURRENT_BINARY_DIR}/marino_capabilities.h")
set(MARINO_CAPABILITIES_CMAKE "${CMAKE_CURRENT_BINARY_DIR}/capabilities.cmake")
execute_process(
  COMMAND "${Python3_EXECUTABLE}"
          "${MARINO_CAPABILITIES_SCRIPT}"
          --project-dir "${MARINO_PROJECT_DIRECTORY}"
          --header "${MARINO_CAPABILITIES_HEADER}"
          --cmake "${MARINO_CAPABILITIES_CMAKE}"
  RESULT_VARIABLE MARINO_CAPABILITIES_STATUS
)
if(NOT MARINO_CAPABILITIES_STATUS EQUAL 0)
  message(FATAL_ERROR "Could not read components from ${MARINO_PROJECT}.mfproj.")
endif()
include("${MARINO_CAPABILITIES_CMAKE}")

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(JSON_GLIB REQUIRED IMPORTED_TARGET json-glib-1.0)
pkg_check_modules(JSC REQUIRED IMPORTED_TARGET javascriptcoregtk-4.1)
if(MARINO_CAP_HTTP)
  pkg_check_modules(SOUP3 REQUIRED IMPORTED_TARGET libsoup-3.0)
endif()
if(MARINO_CAP_CRYPTO)
  pkg_check_modules(CRYPTO REQUIRED IMPORTED_TARGET libcrypto)
endif()
if(MARINO_CAP_GRAPHICS)
  pkg_check_modules(EPOXY REQUIRED IMPORTED_TARGET epoxy)
endif()

set(MARINO_EMBEDDED_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/embedded_resources_data.c")
set(MARINO_ICON_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/marino_icon_data.c")
set(MARINO_PROJECT_FILE_PATTERNS
  "*.mfproj" "*.ui" "*.json" "*.js" "*.scene" "*.component"
  "*.jpg" "*.jpeg" "*.png" "*.gif")
file(GLOB MARINO_PROJECT_FILES CONFIGURE_DEPENDS
  "${MARINO_PROJECT_DIRECTORY}/*.mfproj"
  "${MARINO_PROJECT_DIRECTORY}/*.ui"
  "${MARINO_PROJECT_DIRECTORY}/*.json"
  "${MARINO_PROJECT_DIRECTORY}/*.js"
  "${MARINO_PROJECT_DIRECTORY}/*.scene"
  "${MARINO_PROJECT_DIRECTORY}/*.component"
  "${MARINO_PROJECT_DIRECTORY}/*.jpg"
  "${MARINO_PROJECT_DIRECTORY}/*.jpeg"
  "${MARINO_PROJECT_DIRECTORY}/*.png"
  "${MARINO_PROJECT_DIRECTORY}/*.gif")
file(GLOB MARINO_PROJECT_SUBDIRECTORIES CONFIGURE_DEPENDS
  LIST_DIRECTORIES true "${MARINO_PROJECT_DIRECTORY}/*")
foreach(MARINO_PROJECT_SUBDIRECTORY IN LISTS MARINO_PROJECT_SUBDIRECTORIES)
  if(NOT IS_DIRECTORY "${MARINO_PROJECT_SUBDIRECTORY}" OR
     MARINO_PROJECT_SUBDIRECTORY STREQUAL "${MARINO_PROJECT_DIRECTORY}/build")
    continue()
  endif()
  set(MARINO_PROJECT_SUBDIRECTORY_FILES)
  foreach(MARINO_PROJECT_FILE_PATTERN IN LISTS MARINO_PROJECT_FILE_PATTERNS)
    file(GLOB_RECURSE MARINO_PROJECT_MATCHES CONFIGURE_DEPENDS
      "${MARINO_PROJECT_SUBDIRECTORY}/${MARINO_PROJECT_FILE_PATTERN}")
    list(APPEND MARINO_PROJECT_SUBDIRECTORY_FILES ${MARINO_PROJECT_MATCHES})
  endforeach()
  list(APPEND MARINO_PROJECT_FILES ${MARINO_PROJECT_SUBDIRECTORY_FILES})
endforeach()
file(GLOB_RECURSE MARINO_ICON_FILES CONFIGURE_DEPENDS
  "${MARINO_PROJECT_DIRECTORY}/resources/images/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${MARINO_CAPABILITIES_SCRIPT}"
  ${MARINO_PROJECT_FILES})
add_custom_command(
  OUTPUT "${MARINO_EMBEDDED_SOURCE}"
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/embed_resources.py"
          --platform c
          --project-dir "${MARINO_PROJECT_DIRECTORY}"
          --output "${MARINO_EMBEDDED_SOURCE}"
  DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/embed_resources.py"
    ${MARINO_PROJECT_FILES}
  VERBATIM
)
file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/scripts")

add_custom_command(
  OUTPUT "${MARINO_ICON_SOURCE}"
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/make_icon.py"
          --platform linux
          --project-dir "${MARINO_PROJECT_DIRECTORY}"
          --output "${MARINO_ICON_SOURCE}"
          --executable "${CMAKE_CURRENT_BINARY_DIR}/${MARINO_PROJECT}"
  DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/make_icon.py"
    "${MARINO_PROJECT_DIRECTORY}/${MARINO_PROJECT}.mfproj"
    ${MARINO_ICON_FILES}
  VERBATIM
)

set(MARINO_CAPABILITY_SOURCES)
if(MARINO_CAP_HTTP)
  list(APPEND MARINO_CAPABILITY_SOURCES http_client.c)
endif()
if(MARINO_CAP_OAUTH)
  list(APPEND MARINO_CAPABILITY_SOURCES oauth_client.c)
endif()
if(MARINO_CAP_FILE)
  list(APPEND MARINO_CAPABILITY_SOURCES file_client.c)
endif()
if(MARINO_CAP_CRYPTO)
  list(APPEND MARINO_CAPABILITY_SOURCES crypto_client.c)
endif()
if(MARINO_CAP_AUDIO_CORE)
  list(APPEND MARINO_CAPABILITY_SOURCES sound_mixer.c)
endif()
if(MARINO_CAP_SOUND)
  list(APPEND MARINO_CAPABILITY_SOURCES sound_player.c)
endif()
if(MARINO_CAP_NET)
  list(APPEND MARINO_CAPABILITY_SOURCES net_client.c)
endif()
if(MARINO_CAP_GRAPHICS)
  list(APPEND MARINO_CAPABILITY_SOURCES graphics_view.c graphics_world.c graphics_scene.c graphics_schema.c graphics_api.c)
endif()
if(MARINO_CAP_GRAPHICS_UI)
  list(APPEND MARINO_CAPABILITY_SOURCES graphics_ui_host.c)
endif()
if(MARINO_CAP_WORKSPACE)
  list(APPEND MARINO_CAPABILITY_SOURCES workspace_client.c)
endif()

add_executable(marino-linux
  main.c
  control_renderer.c
  javascript_highlight.c
  menu_renderer.c
  ui_config.c
  action_runtime.c
  input_snapshot.c
  embedded_resources.c
  window_icon.c
  application_desktop.c
  window_geometry.c
  ${MARINO_CAPABILITY_SOURCES}
  "${MARINO_EMBEDDED_SOURCE}"
  "${MARINO_ICON_SOURCE}"
)
set_target_properties(marino-linux PROPERTIES OUTPUT_NAME "${MARINO_PROJECT}")
target_compile_features(marino-linux PRIVATE c_std_11)
target_include_directories(marino-linux PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(marino-linux PRIVATE PkgConfig::GTK4 PkgConfig::JSON_GLIB PkgConfig::JSC m)
if(MARINO_CAP_HTTP)
  target_link_libraries(marino-linux PRIVATE PkgConfig::SOUP3)
endif()
if(MARINO_CAP_CRYPTO)
  target_link_libraries(marino-linux PRIVATE PkgConfig::CRYPTO)
endif()
if(MARINO_CAP_GRAPHICS)
  target_link_libraries(marino-linux PRIVATE PkgConfig::EPOXY)
endif()
target_compile_definitions(marino-linux PRIVATE MARINO_PROJECT_NAME="${MARINO_PROJECT}")

pkg_check_modules(X11 IMPORTED_TARGET x11)
find_path(MARINO_GDK_X11_HEADER gdk/x11/gdkx.h PATHS ${GTK4_INCLUDE_DIRS})
if(X11_FOUND AND MARINO_GDK_X11_HEADER)
  target_compile_definitions(marino-linux PRIVATE MARINO_HAVE_X11)
  target_link_libraries(marino-linux PRIVATE PkgConfig::X11)
endif()

find_program(WAYLAND_SCANNER wayland-scanner)
pkg_check_modules(WAYLAND_CLIENT IMPORTED_TARGET wayland-client)
set(MARINO_XDG_SESSION_XML "")
if(WAYLAND_CLIENT_FOUND)
  pkg_check_modules(WAYLAND_PROTOCOLS wayland-protocols)
  if(WAYLAND_PROTOCOLS_FOUND)
    pkg_get_variable(MARINO_WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
    if(MARINO_WAYLAND_PROTOCOLS_DIR)
      set(MARINO_XDG_SESSION_XML
        "${MARINO_WAYLAND_PROTOCOLS_DIR}/staging/xdg-session-management/xdg-session-management-v1.xml")
    endif()
  endif()
endif()
if(NOT EXISTS "${MARINO_XDG_SESSION_XML}")
  set(MARINO_XDG_SESSION_XML
    "/usr/share/wayland-protocols/staging/xdg-session-management/xdg-session-management-v1.xml")
endif()
find_path(MARINO_GDK_WAYLAND_HEADER gdk/wayland/gdkwayland.h PATHS ${GTK4_INCLUDE_DIRS})
if(WAYLAND_SCANNER AND WAYLAND_CLIENT_FOUND AND EXISTS "${MARINO_XDG_SESSION_XML}" AND
   MARINO_GDK_WAYLAND_HEADER)
  set(MARINO_XDG_SESSION_HEADER
    "${CMAKE_CURRENT_BINARY_DIR}/xdg-session-management-v1-client-protocol.h")
  set(MARINO_XDG_SESSION_CODE
    "${CMAKE_CURRENT_BINARY_DIR}/xdg-session-management-v1-protocol.c")
  add_custom_command(
    OUTPUT "${MARINO_XDG_SESSION_HEADER}" "${MARINO_XDG_SESSION_CODE}"
    COMMAND "${WAYLAND_SCANNER}" client-header
            "${MARINO_XDG_SESSION_XML}" "${MARINO_XDG_SESSION_HEADER}"
    COMMAND "${WAYLAND_SCANNER}" private-code
            "${MARINO_XDG_SESSION_XML}" "${MARINO_XDG_SESSION_CODE}"
    DEPENDS "${MARINO_XDG_SESSION_XML}"
    VERBATIM
  )
  target_sources(marino-linux PRIVATE "${MARINO_XDG_SESSION_CODE}")
  target_compile_definitions(marino-linux PRIVATE MARINO_HAVE_WAYLAND_SESSION)
  target_link_libraries(marino-linux PRIVATE PkgConfig::WAYLAND_CLIENT)
endif()
