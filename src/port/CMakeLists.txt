# The 1998 game's own code, ported (docs/port.md), with a memory of its own. `tools/port check` builds it too, to run it inside of
# MK4.EXE, and compares it there.
#
# Its routines announce themselves when the program starts. A linker would leave out of a static library what nobody names, so these
# are loose objects: every program with the game in it names omk4_port among its own libraries.
file(GLOB OMK4_PORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(omk4_port OBJECT ${OMK4_PORT_SOURCES})
target_include_directories(omk4_port PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_compile_features(omk4_port PRIVATE cxx_std_20)
set_target_properties(omk4_port PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(omk4_port PRIVATE OMK4_APART=1)

if(MSVC)
    target_compile_options(omk4_port PRIVATE /fp:precise /GR- /wd4200 /wd4201)
else()
    # Numbers go round when they do not fit, a word of memory is now this and now that, and no multiplication is joined with the
    # addition behind it: all of it as in the original.
    target_compile_options(omk4_port PRIVATE
        -fwrapv -fno-strict-aliasing -ffp-contract=off
        -fno-exceptions -fno-rtti -fno-threadsafe-statics
        -Wall -Wextra -Wshadow -Wno-missing-braces
        $<$<NOT:$<CONFIG:Debug>>:-O2>
        $<$<CXX_COMPILER_ID:GNU>:-fno-dse>   # GCC forgets writes to such memory (docs/port.md)
    )
    if(OMK4_WARNINGS_AS_ERRORS)
        target_compile_options(omk4_port PRIVATE -Werror)
    endif()
endif()
