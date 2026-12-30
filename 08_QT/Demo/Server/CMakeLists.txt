cmake_minimum_required(VERSION 3.19)
project(Server LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network Sql)
find_package(OpenCV REQUIRED)

qt_standard_project_setup()

qt_add_executable(Server
    WIN32 MACOSX_BUNDLE
    main.cpp
    server.cpp
    server.h
    server.ui
    network/tcp_server.h network/tcp_server.cpp
    db/database_manager.h db/database_manager.cpp
    face/face_engine.h face/face_engine.cpp
)

target_include_directories(Server
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(Server
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::Network
        Qt6::Sql
        ${OpenCV_LIBS}
)

# 编译完成后自动将 models/ 目录复制到可执行文件同级目录
add_custom_command(TARGET Server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/models"
        "$<TARGET_FILE_DIR:Server>/models"
)

install(TARGETS Server
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET Server
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
