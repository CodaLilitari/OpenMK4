# Pure deterministic 64-bit MK4 simulation library (zero SDL3/OpenGL dependency)
add_library(omk4_sim STATIC
    omk4_moves.c
    omk4_sim.c
    omk4_trace.c
)

target_include_directories(omk4_sim PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(omk4_sim PUBLIC
    omk4_core
)

omk4_apply_warnings(omk4_sim)

# Full standalone game presentation + runtime library (requires SDL3 platform + renderer)
if(TARGET omk4_platform AND TARGET omk4_render AND TARGET omk4_net)
    add_library(omk4_game STATIC
        omk4_game.c
        omk4_port_game.c
    )

    target_include_directories(omk4_game PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

    target_link_libraries(omk4_game PUBLIC
        omk4_sim
        omk4_net
        omk4_render
        omk4_platform
        omk4_core
    )

    omk4_apply_warnings(omk4_game)

    add_executable(openmk4
        ${CMAKE_SOURCE_DIR}/src/main.c
    )

    target_link_libraries(openmk4 PRIVATE
        omk4_game
        omk4_port
        omk4_sim
        omk4_net
        omk4_render
        omk4_platform
        omk4_core
    )

    omk4_apply_warnings(openmk4)

    # The port is C++ but uses nothing of its library. No DLL shall be wanted for that.
    if(MINGW)
        target_link_options(openmk4 PRIVATE -static-libgcc -static-libstdc++)
    endif()
endif()
