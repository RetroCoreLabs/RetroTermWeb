# rtnet: the connections of a terminal program. It uses the operating system; the terminal
# library retroterm does not, and neither library needs the other.
add_library(rtnet STATIC
    src/telnet.c)
target_include_directories(rtnet PUBLIC include)
target_link_libraries(rtnet PRIVATE $<BUILD_INTERFACE:rt_warnings>)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    # The tests use the checks of the terminal library's tests (test_support).
    add_executable(test_telnet tests/test_telnet.c)
    target_link_libraries(test_telnet PRIVATE rtnet test_support)
    add_test(NAME telnet COMMAND test_telnet)
endif()
