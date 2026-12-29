cmake_minimum_required(VERSION 3.19)
project(Server LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

qt_add_executable(Server
    WIN32 MACOSX_BUNDLE
    main.cpp
    server.cpp
    server.h
    server.ui
)

target_link_libraries(Server
    PRIVATE
        Qt::Core
        Qt::Widgets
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
