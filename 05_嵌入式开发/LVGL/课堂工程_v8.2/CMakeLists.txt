cmake_minimum_required(VERSION 3.16)
project(lvgl_classroom_v82 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(APP_BACKEND "pc" CACHE STRING "Display backend: pc or fbdev")
set_property(CACHE APP_BACKEND PROPERTY STRINGS pc fbdev)
set(APP_COLOR_DEPTH "32" CACHE STRING "LVGL color depth: 16 or 32")
set(APP_FBDEV_PATH "/dev/fb0" CACHE STRING "Framebuffer path on the board")
set(APP_INPUT_DEVICE "" CACHE STRING "Verified touchscreen event path; empty disables input")

if(NOT APP_BACKEND MATCHES "^(pc|fbdev)$")
    message(FATAL_ERROR "APP_BACKEND must be pc or fbdev")
endif()
if(NOT APP_COLOR_DEPTH MATCHES "^(16|32)$")
    message(FATAL_ERROR "This classroom project supports APP_COLOR_DEPTH=16 or 32")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl/lvgl.h")
    message(FATAL_ERROR "Missing third_party/lvgl: extract the downloaded LVGL v8.2 archive first")
endif()

# Compile the downloaded 8.2 C sources directly; vendor files remain unchanged.
file(GLOB_RECURSE LVGL_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl/src/*.c")
add_library(lvgl82 STATIC ${LVGL_SOURCES})
target_include_directories(lvgl82 PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${CMAKE_CURRENT_SOURCE_DIR}/config/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/config/${APP_BACKEND}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(lvgl82 PUBLIC
    LV_CONF_INCLUDE_SIMPLE=1
    APP_COLOR_DEPTH=${APP_COLOR_DEPTH}
    _POSIX_C_SOURCE=200809L)
target_link_libraries(lvgl82 PUBLIC m)

if(APP_BACKEND STREQUAL "pc")
    # Optional local Ubuntu SDL2 development files, prepared for this computer.
    if(NOT CMAKE_CROSSCOMPILING AND EXISTS
       "${CMAKE_CURRENT_SOURCE_DIR}/.deps/sdl2/usr/include/SDL2/SDL.h")
        list(PREPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.deps/sdl2/usr")
    endif()
    find_path(SDL2_INCLUDE_DIR SDL.h PATH_SUFFIXES SDL2)
    find_library(SDL2_LIBRARY NAMES SDL2)
    find_path(SDL2_CONFIG_INCLUDE_DIR SDL2/_real_SDL_config.h
        PATHS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/sdl2/usr/include/${CMAKE_LIBRARY_ARCHITECTURE}")
    if(NOT SDL2_INCLUDE_DIR OR NOT SDL2_LIBRARY)
        message(FATAL_ERROR
            "SDL2 development files missing. Ubuntu: sudo apt install libsdl2-dev")
    endif()
    add_executable(lvgl_pc
        src/main_pc.c src/ui.c src/app_tick.c
        third_party/lv_drivers/sdl/sdl.c)
    target_include_directories(lvgl_pc PRIVATE "${SDL2_INCLUDE_DIR}")
    if(SDL2_CONFIG_INCLUDE_DIR)
        target_include_directories(lvgl_pc PRIVATE "${SDL2_CONFIG_INCLUDE_DIR}")
    endif()
    target_link_libraries(lvgl_pc PRIVATE lvgl82 "${SDL2_LIBRARY}")
else()
    if(APP_INPUT_DEVICE STREQUAL "")
        set(APP_ENABLE_EVDEV 0)
        message(STATUS "Touch input disabled; set APP_INPUT_DEVICE after identifying the device")
    else()
        set(APP_ENABLE_EVDEV 1)
    endif()
    target_compile_definitions(lvgl82 PUBLIC
        APP_FBDEV_PATH="${APP_FBDEV_PATH}"
        APP_INPUT_DEVICE="${APP_INPUT_DEVICE}"
        APP_ENABLE_EVDEV=${APP_ENABLE_EVDEV})
    add_executable(lvgl_fbdev
        src/main_fbdev.c src/ui.c src/app_tick.c
        third_party/lv_drivers/display/fbdev.c
        third_party/lv_drivers/indev/evdev.c)
    target_link_libraries(lvgl_fbdev PRIVATE lvgl82)
endif()
