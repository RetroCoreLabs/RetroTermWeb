cmake_minimum_required(VERSION 3.16)
project(retroterm_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

option(RT_SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

add_library(retroterm STATIC
    src/parser.c
    src/tdv2200.c
    src/tdv_edit.c
    src/tdv_message.c
    src/tdv_rect.c
    src/tdv_modes.c
    src/term.c
    src/vt100.c
    src/vt_modes.c)
target_include_directories(retroterm PUBLIC include)
target_compile_options(retroterm PRIVATE
    -Wall -Wextra -Wformat=2 -Wimplicit-fallthrough
    -Wstrict-prototypes -Wmissing-prototypes -Wold-style-definition
    -Wshadow -Wpointer-arith -Wundef -Wvla -Wwrite-strings
    -Werror=implicit-function-declaration
    -Werror=incompatible-pointer-types
    -Werror=int-conversion
    -Werror=format-security)
if(RT_SANITIZE)
    target_compile_options(retroterm PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(retroterm PUBLIC -fsanitize=address,undefined)
endif()

# The tests are built only when this folder is the project itself.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_subdirectory(tests)
endif()
