# OpenMK4 platform, audio, input, PNG, and headless OpenGL 3.3 render CTest suite

add_executable(test_platform_audio_input
    test_platform_audio_input.c
)
target_link_libraries(test_platform_audio_input PRIVATE
    omk4_render
    omk4_platform
    omk4_core
)
if(COMMAND omk4_apply_warnings)
    omk4_apply_warnings(test_platform_audio_input)
endif()
add_test(NAME omk4_platform_audio_input COMMAND test_platform_audio_input)

add_executable(test_render_gl
    test_render_gl.c
)
target_link_libraries(test_render_gl PRIVATE
    omk4_render
    omk4_platform
    omk4_core
)
if(COMMAND omk4_apply_warnings)
    omk4_apply_warnings(test_render_gl)
endif()

if(MSVC)
    target_compile_definitions(test_platform_audio_input PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(test_render_gl PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(WIN32 AND OMK4_RESOLVED_SDL3_DLL AND EXISTS "${OMK4_RESOLVED_SDL3_DLL}")
    add_custom_command(TARGET test_platform_audio_input POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${OMK4_RESOLVED_SDL3_DLL}"
            "$<TARGET_FILE_DIR:test_platform_audio_input>/SDL3.dll"
    )
endif()

find_program(OMK4_XVFB_RUN xvfb-run)
if(OMK4_XVFB_RUN AND NOT WIN32)
    add_test(NAME omk4_render_gl
             COMMAND ${OMK4_XVFB_RUN} -a $<TARGET_FILE:test_render_gl>)
else()
    add_test(NAME omk4_render_gl COMMAND test_render_gl)
endif()
