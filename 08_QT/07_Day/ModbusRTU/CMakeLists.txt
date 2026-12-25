cmake_minimum_required(VERSION 3.19)
project(ModbusRTU LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets SerialBus SerialPort)

qt_standard_project_setup()

qt_add_executable(ModbusRTU
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
)

target_link_libraries(ModbusRTU
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::SerialBus
        Qt6::SerialPort
)

install(TARGETS ModbusRTU
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET ModbusRTU
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
