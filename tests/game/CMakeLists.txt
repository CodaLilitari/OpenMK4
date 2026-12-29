# Deterministic simulation & M6 trace replay test (zero SDL3 dependency)
add_executable(test_sim_determinism
    test_sim_determinism.c
)
target_link_libraries(test_sim_determinism PRIVATE
    omk4_sim
    omk4_core
)
omk4_apply_warnings(test_sim_determinism)
add_test(NAME game_sim_determinism COMMAND test_sim_determinism)

# Deterministic UDP rollback netcode test (in-process + live loopback UDP + relay)
add_executable(test_net_rollback
    test_net_rollback.c
)
target_link_libraries(test_net_rollback PRIVATE
    omk4_net
    omk4_sim
    omk4_core
)
omk4_apply_warnings(test_net_rollback)
add_test(NAME game_net_rollback COMMAND test_net_rollback)

# Full standalone headless gameplay smoke test (requires SDL3 + OpenGL via xvfb-run)
if(TARGET omk4_game)
    add_executable(test_game_smoke
        test_game_smoke.c
    )
    target_link_libraries(test_game_smoke PRIVATE
        omk4_game
        omk4_port
        omk4_net
        omk4_sim
        omk4_render
        omk4_platform
        omk4_core
    )
    omk4_apply_warnings(test_game_smoke)

    find_program(OMK4_XVFB_RUN xvfb-run)
    if(OMK4_XVFB_RUN AND NOT WIN32)
        # The test opens one window after another. Without -noreset the server starts afresh when the last one closes, and may miss the next.
        add_test(NAME game_headless_smoke
                 COMMAND ${OMK4_XVFB_RUN} -a -s "-screen 0 1280x1024x24 -noreset" $<TARGET_FILE:test_game_smoke>)
    else()
        add_test(NAME game_headless_smoke COMMAND test_game_smoke)
    endif()
endif()
