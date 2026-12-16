add_executable(test_omk4_core
    test_core.c
)

target_link_libraries(test_omk4_core PRIVATE omk4_core)
omk4_apply_warnings(test_omk4_core)

add_test(NAME omk4_core_unit COMMAND test_omk4_core)
