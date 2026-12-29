qt_add_executable(AttendanceClient
    main.cpp
    ui/title_bar.h
    ui/title_bar.cpp
    ui/self_service_dialog.h
    ui/self_service_dialog.cpp
    ui/client_window.h
    ui/client_window.cpp
    ui/client_window.ui
    camera/camera_worker.h
    camera/camera_worker.cpp
    network/tcp_client.h
    network/tcp_client.cpp
    resources/client.qrc
)

target_include_directories(AttendanceClient
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(AttendanceClient
    PRIVATE
        AttendanceCommon
        Qt6::Core
        Qt6::Widgets
        Qt6::Network
        Qt6::Multimedia
        Qt6::MultimediaWidgets
        ${OpenCV_LIBS}
)

set_target_properties(AttendanceClient PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

install(TARGETS AttendanceClient
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
