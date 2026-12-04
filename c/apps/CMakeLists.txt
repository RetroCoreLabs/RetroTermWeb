# The programs on the terminal library and rtnet: ndterm now, ndtermx in a later step.

# Version of package.json in the repository root; commit and date of this CMake run.
file(READ "${PROJECT_SOURCE_DIR}/../package.json" RT_PACKAGE_JSON)
string(REGEX MATCH "\"version\": *\"([^\"]+)\"" RT_VERSION_MATCH "${RT_PACKAGE_JSON}")
set(RT_APP_VERSION "${CMAKE_MATCH_1}")
execute_process(COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE RT_APP_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT RT_APP_COMMIT)
    set(RT_APP_COMMIT "unknown")
endif()
string(TIMESTAMP RT_APP_DATE "%Y-%m-%d")
configure_file(common/version.h.in "${CMAKE_CURRENT_BINARY_DIR}/version.h" @ONLY)

# Shared by both programs.
add_library(app_common STATIC
    common/app.c
    common/keys_in.c
    common/menu.c
    common/options.c
    common/session.c
    common/settings.c
    common/writer.c)
target_include_directories(app_common PUBLIC common "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(app_common PUBLIC retroterm rtnet PRIVATE rt_warnings)

# The part of ndterm without an operating system, so that the tests use it too.
add_library(shell_parts STATIC ndterm/ansi_out.c)
target_include_directories(shell_parts PUBLIC ndterm)
target_link_libraries(shell_parts PUBLIC retroterm app_common PRIVATE rt_warnings)

add_executable(ndterm ndterm/main.c ndterm/tty_posix.c)
target_link_libraries(ndterm PRIVATE app_common shell_parts rt_warnings)

# "make install" in the repository root: the programs go to PREFIX/bin, nothing else. ndtermx
# gets the same line when it is built.
install(TARGETS ndterm RUNTIME DESTINATION bin COMPONENT programs)

# Tests only when this folder is the project itself, as in c/CMakeLists.txt.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_executable(test_apps tests/test_apps.c)
    target_link_libraries(test_apps PRIVATE app_common shell_parts test_support rt_warnings)
    add_test(NAME apps COMMAND test_apps)
endif()
