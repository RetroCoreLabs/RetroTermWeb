add_library(test_support STATIC test_support.c)
target_link_libraries(test_support PUBLIC retroterm)

add_executable(test_tdv test_tdv.c)
target_link_libraries(test_tdv PRIVATE test_support)
add_test(NAME tdv COMMAND test_tdv)
