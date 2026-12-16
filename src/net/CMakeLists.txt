add_library(omk4_net STATIC
    omk4_net.c
)

target_include_directories(omk4_net PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(WIN32)
    target_link_libraries(omk4_net PUBLIC ws2_32)
endif()

omk4_apply_warnings(omk4_net)
