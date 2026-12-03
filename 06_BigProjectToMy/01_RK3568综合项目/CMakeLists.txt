cmake_minimum_required(VERSION 3.16)
project(rk3568_smart_im C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 构建目标平台: PC (X11 模拟器 + FreeType + libcurl) 或 RK3568 (fbdev + evdev + mmap TinyTTF + 全静态)
set(BUILD_TARGET "PC" CACHE STRING "Build target: PC or RK3568")
# UI 后端切换: NATIVE (极简黑白纸感 7 页面) 或 SQUARELINE (接入 SquareLine Studio 导出工程)
set(UI_BACKEND "NATIVE" CACHE STRING "UI backend: NATIVE or SQUARELINE")
option(ENABLE_ASAN "Enable AddressSanitizer & UndefinedBehaviorSanitizer" OFF)
option(RK3568_STATIC "Statically link RK3568 binary to eliminate Buildroot glibc mismatch" ON)

message(STATUS "=== RK3568 Smart IM | TARGET: ${BUILD_TARGET} | UI: ${UI_BACKEND} | ASAN: ${ENABLE_ASAN} ===")

if(ENABLE_ASAN AND BUILD_TARGET STREQUAL "PC")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)

if(BUILD_TARGET STREQUAL "PC")
    find_package(CURL REQUIRED)
    find_package(Freetype REQUIRED)
endif()

# =========================================================
# 1. 公共基础库 (common)
# =========================================================
add_library(im_common STATIC
    common/log.c
    common/ring_buffer.c
)
target_include_directories(im_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/common
)
target_compile_options(im_common PRIVATE -Wall -Wextra -g)
target_link_libraries(im_common PUBLIC Threads::Threads)

# =========================================================
# 2. 第三方库: cJSON
# =========================================================
add_library(cjson STATIC
    third_party/cJSON/cJSON.c
)
target_include_directories(cjson PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON
)
target_link_libraries(cjson PUBLIC m)

# =========================================================
# 3. 第三方库: LVGL 9.6
# =========================================================
set(LVGL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl")
file(GLOB_RECURSE LVGL_SOURCES CONFIGURE_DEPENDS "${LVGL_DIR}/src/*.c")
add_library(lvgl STATIC ${LVGL_SOURCES})
target_compile_options(lvgl PRIVATE -O2)
target_include_directories(lvgl SYSTEM PUBLIC
    ${LVGL_DIR}
    ${LVGL_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_compile_definitions(lvgl PUBLIC
    LV_CONF_INCLUDE_SIMPLE
    LV_KCONFIG_IGNORE
    IM_TARGET_${BUILD_TARGET}=1
)
target_link_libraries(lvgl PUBLIC m Threads::Threads)

if(BUILD_TARGET STREQUAL "PC")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
    target_link_libraries(lvgl PUBLIC PkgConfig::X11 Freetype::Freetype)
endif()

# =========================================================
# 4. 并发服务端 (im_server)
# =========================================================
if(BUILD_TARGET STREQUAL "PC")
    add_executable(im_server
        server/main.c
        server/db_file.c
        server/client_mgr.c
        server/handler.c
        client/net/http_service.c
    )
    target_include_directories(im_server PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server
        ${CMAKE_CURRENT_SOURCE_DIR}/client
    )
    target_compile_definitions(im_server PRIVATE IM_USE_LIBCURL=1)
    target_compile_options(im_server PRIVATE -Wall -Wextra -g)
    target_link_libraries(im_server PRIVATE
        im_common
        cjson
        CURL::libcurl
    )
endif()

# =========================================================
# 5. 客户端可执行程序 (im_client - 支持双平台 & 双 UI 后端一键切换!)
# =========================================================
set(CLIENT_CORE_SOURCES
    client/main.c
    client/hal/hal_display.c
    client/hal/hal_hw.c
    client/media/lrc_parser.c
    client/media/media_player.c
    client/net/http_service.c
    client/net/tcp_client.c
    client/net/udp_peer.c
    client/storage/chat_store.c
    client/storage/font_loader.c
    client/ui/avatar_assets.c
    client/ui/boot_splash.c
    client/ui/ui_anim.c
    client/ui/ui_manager.c
    client/ui/ui_theme.c
)

if(UI_BACKEND STREQUAL "SQUARELINE")
    set(SL_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/client/ui_squareline/generated")
    set(CLIENT_UI_SOURCES client/ui_squareline/app_ui_squareline.c)
    if(EXISTS "${SL_GEN_DIR}/ui.c" AND EXISTS "${SL_GEN_DIR}/ui.h")
        file(GLOB_RECURSE SL_GEN_SOURCES CONFIGURE_DEPENDS "${SL_GEN_DIR}/*.c")
        file(GLOB_RECURSE SL_GEN_HEADERS CONFIGURE_DEPENDS "${SL_GEN_DIR}/*.h")
        list(APPEND CLIENT_UI_SOURCES ${SL_GEN_SOURCES})
        set(SL_INCLUDE_DIRS "${SL_GEN_DIR}")
        foreach(HDR IN LISTS SL_GEN_HEADERS)
            get_filename_component(HDR_DIR "${HDR}" DIRECTORY)
            list(APPEND SL_INCLUDE_DIRS "${HDR_DIR}")
        endforeach()
        list(REMOVE_DUPLICATES SL_INCLUDE_DIRS)
        set(SL_HAS_GENERATED TRUE)
        message(STATUS "SquareLine generated UI detected: ${SL_GEN_DIR}")
    else()
        set(SL_HAS_GENERATED FALSE)
        message(STATUS "SquareLine mode active (placeholder until you export to client/ui_squareline/generated/)")
    endif()
else()
    set(CLIENT_UI_SOURCES
        client/ui/ui_pinyin_kb.c
        client/ui/view_login.c
        client/ui/view_main.c
        client/ui/view_chat.c
        client/ui/view_games.c
        client/ui/view_lyrics.c
        client/ui/view_media.c
    )
endif()

add_executable(im_client
    ${CLIENT_CORE_SOURCES}
    ${CLIENT_UI_SOURCES}
)
target_include_directories(im_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client
)
if(UI_BACKEND STREQUAL "SQUARELINE" AND SL_HAS_GENERATED)
    target_include_directories(im_client PRIVATE ${SL_INCLUDE_DIRS})
    target_compile_definitions(im_client PRIVATE HAVE_SQUARELINE_GENERATED=1)
endif()

target_compile_options(im_client PRIVATE -Wall -Wextra -g)
target_link_libraries(im_client PRIVATE
    im_common
    cjson
    lvgl
    m
)

if(BUILD_TARGET STREQUAL "PC")
    target_compile_definitions(im_client PRIVATE IM_USE_LIBCURL=1)
    target_link_libraries(im_client PRIVATE CURL::libcurl)
elseif(BUILD_TARGET STREQUAL "RK3568" AND RK3568_STATIC)
    target_link_options(im_client PRIVATE -static)
endif()

# =========================================================
# 6. 单元测试与 CLI 工具 (仅 PC 端构建)
# =========================================================
if(BUILD_TARGET STREQUAL "PC")
    add_executable(test_ring_buffer
        tests/test_ring_buffer.c
    )
    target_compile_options(test_ring_buffer PRIVATE -Wall -Wextra -g)
    target_link_libraries(test_ring_buffer PRIVATE im_common)

    add_executable(test_db_file
        tests/test_db_file.c
        server/db_file.c
    )
    target_include_directories(test_db_file PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server
    )
    target_compile_options(test_db_file PRIVATE -Wall -Wextra -g)
    target_link_libraries(test_db_file PRIVATE im_common)

    add_executable(cli_client
        tests/cli_client.c
    )
    target_compile_options(cli_client PRIVATE -Wall -Wextra -g)
    target_link_libraries(cli_client PRIVATE im_common cjson)

    add_executable(test_http_service
        tests/test_http_service.c
        client/net/http_service.c
    )
    target_include_directories(test_http_service PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client
    )
    target_compile_definitions(test_http_service PRIVATE IM_USE_LIBCURL=1)
    target_compile_options(test_http_service PRIVATE -Wall -Wextra -g)
    target_link_libraries(test_http_service PRIVATE im_common cjson CURL::libcurl)

    add_executable(test_lrc_parser
        tests/test_lrc_parser.c
        client/media/lrc_parser.c
    )
    target_include_directories(test_lrc_parser PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client
    )
    target_compile_options(test_lrc_parser PRIVATE -Wall -Wextra -g)

    add_executable(test_udp_and_store
        tests/test_udp_and_store.c
        client/net/udp_peer.c
        client/storage/chat_store.c
        client/hal/hal_hw.c
        client/ui/ui_anim.c
        client/ui/ui_manager.c
        client/ui/ui_theme.c
        client/storage/font_loader.c
    )
    target_include_directories(test_udp_and_store PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client
    )
    target_compile_options(test_udp_and_store PRIVATE -Wall -Wextra -g)
    target_link_libraries(test_udp_and_store PRIVATE im_common cjson lvgl)
endif()
