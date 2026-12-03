# RK3568 (aarch64-linux-gnu) 交叉编译工具链配置
#
# 使用步骤：
#   1. 将 RK3568 开发板根文件系统 (或 SDK sysroot，含 libcurl / libssl / libfreetype)
#      放到宿主机，例如 /opt/rk3568-sysroot，或通过 -DRK3568_SYSROOT=/path/to/sysroot 传入：
#        cmake -B build_rk3568 \
#              -DCMAKE_TOOLCHAIN_FILE=cmake/rk3568_toolchain.cmake \
#              -DBUILD_TARGET=RK3568 \
#              -DRK3568_SYSROOT=/opt/rk3568-sysroot
#        cmake --build build_rk3568 --target im_client -j$(nproc)
#
#   2. 若开发板为 Debian/Ubuntu arm64，也可直接在 Ubuntu 宿主机开启 arm64 multiarch 安装依赖，
#      或直接将工程拷贝到 RK3568 板上执行原生 cmake -B build -DBUILD_TARGET=RK3568 一步编译！

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER   aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

if(DEFINED RK3568_SYSROOT AND NOT "${RK3568_SYSROOT}" STREQUAL "")
    set(CMAKE_SYSROOT "${RK3568_SYSROOT}")
    set(CMAKE_FIND_ROOT_PATH "${RK3568_SYSROOT}")
    set(ENV{PKG_CONFIG_SYSROOT_DIR} "${RK3568_SYSROOT}")
    set(ENV{PKG_CONFIG_PATH} "${RK3568_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${RK3568_SYSROOT}/usr/lib/pkgconfig")
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
