# OpenMK4 OpenGL 3.3 Core renderer library (3D/2D/Classic/Enhanced/TexPacks/PNG)

add_library(omk4_render STATIC
    omk4_png.c
    omk4_gl.c
    omk4_renderer.c
)

target_include_directories(omk4_render
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/src
)

if(TARGET omk4_platform)
    target_link_libraries(omk4_render PUBLIC omk4_platform)
endif()

if(TARGET omk4_core)
    target_link_libraries(omk4_render PUBLIC omk4_core)
endif()

if(NOT WIN32)
    target_link_libraries(omk4_render PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(omk4_render PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(COMMAND omk4_apply_warnings)
    omk4_apply_warnings(omk4_render)
elseif(MSVC)
    target_compile_options(omk4_render PRIVATE /W4 /WX)
else()
    target_compile_options(omk4_render PRIVATE -Wall -Wextra -Werror)
endif()
