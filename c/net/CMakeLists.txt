# rtnet: the connections of a terminal program. It uses the operating system; the terminal
# library retroterm does not, and neither library needs the other.
add_library(rtnet STATIC
    src/conn.c
    src/telnet.c)
# The byte lines of the operating system: POSIX only so far, which is why c/CMakeLists.txt adds
# this folder on a UNIX system only. Windows gets its own files in a later step.
target_sources(rtnet PRIVATE
    src/line_posix.c
    src/serial_posix.c
    src/tcp_posix.c)
target_include_directories(rtnet PUBLIC include)
target_link_libraries(rtnet PRIVATE $<BUILD_INTERFACE:rt_warnings>)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    # The tests use the checks of the terminal library's tests (test_support).
    add_executable(test_telnet tests/test_telnet.c)
    target_link_libraries(test_telnet PRIVATE rtnet test_support)
    add_test(NAME telnet COMMAND test_telnet)

    # Opens a TCP listener on 127.0.0.1 and a pseudo terminal pair, in the test itself.
    add_executable(test_conn tests/test_conn.c)
    target_link_libraries(test_conn PRIVATE rtnet test_support)
    add_test(NAME conn COMMAND test_conn)
endif()
