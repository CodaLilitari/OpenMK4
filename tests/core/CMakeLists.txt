add_executable(test_omk4_core
    test_core.c
)

target_link_libraries(test_omk4_core PRIVATE omk4_core)
omk4_apply_warnings(test_omk4_core)

add_test(NAME omk4_core_unit COMMAND test_omk4_core)

# The reader of Mortal Kombat Gold's disc and models
add_executable(test_omk4_gold test_gold.c)
target_link_libraries(test_omk4_gold PRIVATE omk4_core)
omk4_apply_warnings(test_omk4_gold)
add_test(NAME omk4_core_gold COMMAND test_omk4_gold)

# That of the prototype for the Dreamcast, and hell
add_executable(test_omk4_proto test_proto.c)
target_link_libraries(test_omk4_proto PRIVATE omk4_core)
omk4_apply_warnings(test_omk4_proto)
add_test(NAME omk4_core_proto COMMAND test_omk4_proto)
