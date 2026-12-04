cmake_minimum_required(VERSION 3.16)
project(retroterm_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

option(RT_SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

set(RT_MAX_COLS 132 CACHE STRING "Columns a row has memory for; 80 saves a third")

# The warning set of the house C standard, in one place for the library, the tests, the tools
# and the examples. Only gcc and clang know these flags; another compiler builds without them.
add_library(rt_warnings INTERFACE)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rt_warnings INTERFACE
        -Wall -Wextra -Wformat=2 -Wimplicit-fallthrough
        -Wstrict-prototypes -Wmissing-prototypes -Wold-style-definition
        -Wshadow -Wpointer-arith -Wundef -Wvla -Wwrite-strings
        -Werror=implicit-function-declaration
        -Werror=incompatible-pointer-types
        -Werror=int-conversion
        -Werror=format-security)
endif()

add_library(retroterm STATIC
    src/draw.c
    src/font.c
    src/font_tdv2200.c
    src/font_vt100.c
    src/parser.c
    src/render.c
    src/screen.c
    src/tdv2200.c
    src/tdv_edit.c
    src/tdv_message.c
    src/tdv_rect.c
    src/tdv_sets.c
    src/tdv_modes.c
    src/term.c
    src/vt100.c
    src/vt_modes.c)
target_include_directories(retroterm PUBLIC include)
target_compile_definitions(retroterm PUBLIC RT_MAX_COLS=${RT_MAX_COLS})
target_link_libraries(retroterm PRIVATE $<BUILD_INTERFACE:rt_warnings>)
if(RT_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(retroterm PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(retroterm PUBLIC -fsanitize=address,undefined)
endif()

# The tests are built only when this folder is the project itself.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_subdirectory(tests)
endif()

# The keyboards: rt_keys.h and rt_vkeyboard.h.
target_sources(retroterm PRIVATE
    src/keymap.c
    src/keys.c
    src/keys_labels.c
    src/keys_table.c
    src/keys_tdv.c
    src/keys_vt.c
    src/vk_render.c
    src/vkeyboard.c)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(test_keys tests/test_keys.c)
    target_link_libraries(test_keys PRIVATE retroterm rt_warnings)
    add_test(NAME keys COMMAND test_keys)
    if(NODE_PROGRAM AND EXISTS ${CMAKE_SOURCE_DIR}/../node_modules/esbuild)
        add_test(NAME keys_current
            COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/gen-keys.mjs --check)
    else()
        message(STATUS "keys_current NOT RUN: node or node_modules is missing")
    endif()
endif()

# The connections: telnet and serial ports, later SSH.
# The programs ndterm and (later) ndtermx need rtnet, so they go with it.
if(UNIX)
    add_subdirectory(net)
    add_subdirectory(apps)
else()
    message(STATUS "rtnet and the programs are not built: no TCP and serial code for this system yet")
endif()

# Writes pictures; check-picture.mjs compares them with the TypeScript renderer.
option(RT_DUMP "Build rt_dump" ON)
if(RT_DUMP AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(rt_dump tools/rt_dump.c)
    target_link_libraries(rt_dump PRIVATE retroterm rt_warnings)
    if(NODE_PROGRAM AND EXISTS ${CMAKE_SOURCE_DIR}/../node_modules/esbuild)
        add_test(NAME picture COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/check-picture.mjs
            $<TARGET_FILE:rt_dump> ${CMAKE_CURRENT_BINARY_DIR})
    else()
        message(STATUS "picture NOT RUN: node or node_modules is missing")
    endif()
endif()

# Windows with a terminal, where SDL is installed. They need a pseudo terminal.
if(UNIX AND RT_DUMP AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_subdirectory(examples)
endif()
