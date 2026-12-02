add_library(test_support STATIC test_support.c)
target_link_libraries(test_support PUBLIC retroterm)

add_executable(test_tdv test_tdv.c)
target_link_libraries(test_tdv PRIVATE test_support)
add_test(NAME tdv COMMAND test_tdv)

add_executable(test_vt100 test_vt100.c)
target_link_libraries(test_vt100 PRIVATE test_support)
add_test(NAME vt100 COMMAND test_vt100)
