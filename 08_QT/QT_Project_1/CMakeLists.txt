cmake_minimum_required(VERSION 3.19)

project(FaceAttendanceSystem
    VERSION 0.1.0
    DESCRIPTION "Qt6 + OpenCV (YuNet/SFace) + SQLite Client-Server Face Attendance System"
    LANGUAGES CXX
)

# 全局 C++ 与构建规范
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 统一可执行文件与库的输出路径，便于 Client / Server 共用 ../assets 资源
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

include(GNUInstallDirs)

# 查找核心依赖：Qt 6 与 OpenCV 4
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network Sql Multimedia MultimediaWidgets)
find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc imgcodecs videoio objdetect)

# Qt 6 现代项目初始化（自动启用 AUTOMOC / AUTOUIC）并开启 AUTORCC 以编译 .qrc 样式资源
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

# 每次构建自动将 assets/（模型与 SQL 建表脚本）同步至构建目录，确保运行路径稳定
add_custom_target(SyncAssets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "${CMAKE_BINARY_DIR}/assets"
    COMMENT "Syncing assets/ (models and SQL schema) to build directory..."
)

# 挂载子模块
add_subdirectory(Common)
add_subdirectory(Client)
add_subdirectory(Server)

add_dependencies(AttendanceClient SyncAssets)
add_dependencies(AttendanceServer SyncAssets)
