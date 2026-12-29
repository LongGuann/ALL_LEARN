qt_add_library(AttendanceCommon STATIC
    include/common/app_config.h
    include/common/types.h
    include/common/protocol.h
    src/protocol.cpp
)

target_include_directories(AttendanceCommon
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(AttendanceCommon
    PUBLIC
        Qt6::Core
)
