# The programs on the terminal library and rtnet: ndterm, and ndtermx where SDL 2 is found.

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

if(WIN32)
    add_executable(ndterm ndterm/main.c ndterm/tty_win.c)
else()
    add_executable(ndterm ndterm/main.c ndterm/tty_posix.c)
endif()
target_link_libraries(ndterm PRIVATE app_common shell_parts rt_warnings)

# "make install" in the repository root: the programs go to PREFIX/bin, nothing else.
install(TARGETS ndterm RUNTIME DESTINATION bin COMPONENT programs)

# ndtermx: only where SDL 2 is found; nothing is downloaded. The key table of SDL is that of the
# examples, c/examples/common/sdl_keys.h.
find_package(SDL2 QUIET CONFIG)
if(SDL2_FOUND)
    add_executable(ndtermx ndtermx/main.c)
    target_include_directories(ndtermx PRIVATE ${PROJECT_SOURCE_DIR}/examples/common)
    # On Windows SDL renames main and gives the real one in SDL2main (SDL_main.h). It comes
    # before SDL2 itself: MinGW needs the order -lmingw32 -lSDL2main -lSDL2 (sdl2-config.cmake).
    if(TARGET SDL2::SDL2main)
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2main)
    endif()
    # SDL built into the program, so a release is one file with no SDL2.dll or libSDL2 beside it
    # (Ronny, 4 December 2026). SDL2::SDL2-static is the libSDL2.a of the SDL package; where the
    # package has none, the shared SDL is used. On Windows the MinGW runtime goes in as well.
    option(NDTERMX_STATIC_SDL "Build SDL 2 into ndtermx" ON)
    if(NDTERMX_STATIC_SDL AND TARGET SDL2::SDL2-static)
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2-static)
        if(MINGW)
            target_link_options(ndtermx PRIVATE -static)
        endif()
        message(STATUS "ndtermx: SDL 2 built in")
    else()
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2)
        message(STATUS "ndtermx: SDL 2 as a shared library")
    endif()
    target_link_libraries(ndtermx PRIVATE app_common rt_warnings)
    install(TARGETS ndtermx RUNTIME DESTINATION bin COMPONENT programs)
else()
    message(STATUS "ndtermx is not built: SDL 2 is not found")
endif()

# Tests only when this folder is the project itself, as in c/CMakeLists.txt.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_executable(test_apps tests/test_apps.c)
    target_link_libraries(test_apps PRIVATE app_common shell_parts test_support rt_warnings)
    add_test(NAME apps COMMAND test_apps)
endif()
