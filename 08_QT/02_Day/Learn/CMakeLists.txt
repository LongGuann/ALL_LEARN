cmake_minimum_required(VERSION 3.19)
project(Learn LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

qt_add_executable(Learn
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
)

set_target_properties(Learn PROPERTIES AUTORCC ON)
set(CMAKE_AUTORCC ON)

target_sources(Learn
    PRIVATE
        pic.qrc
)

target_link_libraries(Learn
    PRIVATE
        Qt::Core
        Qt::Widgets
)

install(TARGETS Learn
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET Learn
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
