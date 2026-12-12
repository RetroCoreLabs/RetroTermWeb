# rtnet: the connections of a terminal program. It uses the operating system; the terminal
# library retroterm does not, and neither library needs the other.
# The common sources are shared with the RP2350pc build: c/cmake/sources.cmake.
add_library(rtnet STATIC ${RTNET_COMMON_SOURCES})
# The byte lines of the operating system: Winsock and COM ports on Windows (*_win.c), sockets
# and termios on Linux, macOS and the BSDs (*_posix.c).
if(WIN32)
    target_sources(rtnet PRIVATE
        src/exec_none.c
        src/line_win.c
        src/listen_win.c
        src/serial_win.c
        src/tcp_win.c)
    target_link_libraries(rtnet PUBLIC ws2_32)
else()
    target_sources(rtnet PRIVATE
        src/exec_posix.c
        src/line_posix.c
        src/listen_posix.c
        src/serial_posix.c
        src/tcp_posix.c)
    # forkpty (exec_posix.c) is in libutil on Linux and the BSDs, in libc on macOS
    if(NOT APPLE)
        target_link_libraries(rtnet PUBLIC util)
    endif()
endif()
target_include_directories(rtnet PUBLIC ${RTNET_INCLUDE_DIR})

# SSH with libssh2 from the submodule external/libssh2 (release 1.11.1), built here as a static
# library without its examples and tests. Its crypto: Windows' own (WinCNG) on Windows, OpenSSL
# everywhere else. Without OpenSSL, or with -DRT_SSH=OFF, rtnet is built without SSH and says so
# when an SSH connection is asked for.
option(RT_SSH "Build SSH connections with libssh2" ON)
set(RT_LIBSSH2_DIR "${PROJECT_SOURCE_DIR}/../external/libssh2")
if(RT_SSH AND NOT EXISTS "${RT_LIBSSH2_DIR}/CMakeLists.txt")
    message(STATUS "SSH is not built: external/libssh2 is empty (git submodule update --init)")
    set(RT_SSH OFF)
endif()
if(RT_SSH AND NOT WIN32)
    find_package(OpenSSL QUIET)
    if(NOT OPENSSL_FOUND)
        message(STATUS "SSH is not built: OpenSSL is not found")
        set(RT_SSH OFF)
    endif()
endif()
if(RT_SSH)
    # The options of libssh2 are set as plain variables; policy CMP0077 NEW lets option() in its
    # CMakeLists.txt (which asks only for CMake 3.7) take them instead of its defaults.
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_STATIC_LIBS ON)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_TESTING OFF)
    set(ENABLE_ZLIB_COMPRESSION OFF)
    # A cache entry, FORCE: libssh2 makes CRYPTO_BACKEND a cache entry itself
    # (external/libssh2/CMakeLists.txt:292), and under the old CMP0126 that removed a plain
    # variable of the name, so Windows fell back to OpenSSL and ndterm.exe needed
    # libcrypto-4-x64.dll (run 48979341625).
    if(WIN32)
        set(CRYPTO_BACKEND "WinCNG" CACHE STRING "libssh2 crypto: Windows' own" FORCE)
    else()
        set(CRYPTO_BACKEND "OpenSSL" CACHE STRING "libssh2 crypto" FORCE)
    endif()
    add_subdirectory("${RT_LIBSSH2_DIR}" libssh2 EXCLUDE_FROM_ALL)
    target_sources(rtnet PRIVATE src/ssh.c)
    target_link_libraries(rtnet PRIVATE libssh2::libssh2_static)
    message(STATUS "SSH is built with libssh2 and ${CRYPTO_BACKEND}")
else()
    target_sources(rtnet PRIVATE src/ssh_none.c)
endif()
target_link_libraries(rtnet PRIVATE $<BUILD_INTERFACE:rt_warnings>)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    # The tests use the checks of the terminal library's tests (test_support).
    add_executable(test_telnet tests/test_telnet.c)
    target_link_libraries(test_telnet PRIVATE rtnet test_support)
    add_test(NAME telnet COMMAND test_telnet)

    # Opens a TCP listener on 127.0.0.1 and a pseudo terminal pair, in the test itself: POSIX.
    if(NOT WIN32)
        add_executable(test_conn tests/test_conn.c)
        target_link_libraries(test_conn PRIVATE rtnet test_support)
        if(RT_SSH)
            target_compile_definitions(test_conn PRIVATE RT_HAVE_SSH)
        endif()
        add_test(NAME conn COMMAND test_conn)
    endif()
endif()
