cmake_minimum_required(VERSION 3.22)
project(SenseCAPWatcherSimulator LANGUAGES C)

set(LVGL_ROOT_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../SenseCAP_WatcherAI应用开发/source/managed_components/lvgl__lvgl"
    CACHE PATH "Path to the LVGL source tree")

if(NOT EXISTS "${LVGL_ROOT_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "LVGL source not found. Pass -DLVGL_ROOT_DIR=/absolute/path/to/lvgl")
endif()

find_path(SDL2_INCLUDE_DIR
    NAMES SDL2/SDL.h
    HINTS /opt/homebrew/opt/sdl2-compat/include /usr/local/include)
find_library(SDL2_LIBRARY
    NAMES SDL2
    HINTS /opt/homebrew/opt/sdl2-compat/lib /usr/local/lib)

if(NOT SDL2_INCLUDE_DIR OR NOT SDL2_LIBRARY)
    message(FATAL_ERROR "SDL2 development files not found")
endif()

add_library(SDL2::SDL2 UNKNOWN IMPORTED)
set_target_properties(SDL2::SDL2 PROPERTIES
    IMPORTED_LOCATION "${SDL2_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIR}")

set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
set(LV_BUILD_CONF_PATH
    "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h"
    CACHE PATH "LVGL simulator configuration" FORCE)
add_subdirectory("${LVGL_ROOT_DIR}" "${CMAKE_BINARY_DIR}/lvgl")
target_include_directories(lvgl PRIVATE "${SDL2_INCLUDE_DIR}")

add_executable(sensecap_watcher_ui_simulator MACOSX_BUNDLE main.c)
target_include_directories(sensecap_watcher_ui_simulator PRIVATE
    "${LVGL_ROOT_DIR}/src")
target_link_libraries(sensecap_watcher_ui_simulator PRIVATE lvgl::lvgl SDL2::SDL2)
target_compile_features(sensecap_watcher_ui_simulator PRIVATE c_std_11)
set_target_properties(sensecap_watcher_ui_simulator PROPERTIES
    OUTPUT_NAME "SenseCAPWatcherSimulator"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_LIST_DIR}/Info.plist"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.skaiy.sensecap.watcher.simulator"
    MACOSX_BUNDLE_BUNDLE_NAME "SenseCAP Watcher Simulator"
    MACOSX_BUNDLE_BUNDLE_VERSION "0.1.0"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0")
