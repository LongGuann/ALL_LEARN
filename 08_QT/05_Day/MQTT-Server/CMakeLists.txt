cmake_minimum_required(VERSION 3.19)
project(MQTT-Server LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Mqtt Network)

qt_standard_project_setup()

qt_add_executable(MQTT-Server
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
)

target_link_libraries(MQTT-Server
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::Network
        Qt6::Mqtt
)

install(TARGETS MQTT-Server
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET MQTT-Server
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
