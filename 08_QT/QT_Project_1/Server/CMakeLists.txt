qt_add_executable(AttendanceServer
    main.cpp
    ui/server_title_bar.h
    ui/server_title_bar.cpp
    ui/server_window.h
    ui/server_window.cpp
    ui/server_window.ui
    network/tcp_server.h
    network/tcp_server.cpp
    face/face_engine.h
    face/face_engine.cpp
    db/database_manager.h
    db/database_manager.cpp
    resources/server.qrc
)

target_include_directories(AttendanceServer
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(AttendanceServer
    PRIVATE
        AttendanceCommon
        Qt6::Core
        Qt6::Widgets
        Qt6::Network
        Qt6::Sql
        ${OpenCV_LIBS}
)

set_target_properties(AttendanceServer PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

install(TARGETS AttendanceServer
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
