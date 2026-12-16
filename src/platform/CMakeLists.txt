# OpenMK4 SDL3 platform library (window/GL context, input, multi-voice audio)

add_library(omk4_platform STATIC
    omk4_platform.c
    omk4_input.c
    omk4_audio.c
)

target_include_directories(omk4_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/src
)

if(TARGET SDL3::SDL3)
    target_link_libraries(omk4_platform PUBLIC SDL3::SDL3)
else()
    find_package(SDL3 QUIET CONFIG)
    if(TARGET SDL3::SDL3)
        target_link_libraries(omk4_platform PUBLIC SDL3::SDL3)
    elseif(TARGET SDL3::SDL3-static)
        target_link_libraries(omk4_platform PUBLIC SDL3::SDL3-static)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(OMK4_SDL3 REQUIRED IMPORTED_TARGET sdl3)
        target_link_libraries(omk4_platform PUBLIC PkgConfig::OMK4_SDL3)
    endif()
endif()

if(TARGET omk4_core)
    target_link_libraries(omk4_platform PUBLIC omk4_core)
endif()

if(NOT WIN32)
    target_link_libraries(omk4_platform PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(omk4_platform PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(COMMAND omk4_apply_warnings)
    omk4_apply_warnings(omk4_platform)
elseif(MSVC)
    target_compile_options(omk4_platform PRIVATE /W4 /WX)
else()
    target_compile_options(omk4_platform PRIVATE -Wall -Wextra -Werror)
endif()
