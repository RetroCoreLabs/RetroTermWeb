# ndtermx for the Olimex RP2350pc (c/docs/rp2350pc/README.md, PLAN.md phase 9). A project of its
# own, not a folder of c/CMakeLists.txt, which always builds the PC programs. The library sources
# come from the same list as the PC build: c/cmake/sources.cmake.
#
# Needs PICO_SDK_PATH at the version in pico-sdk-version.txt, and arm-none-eabi-gcc.
cmake_minimum_required(VERSION 3.13)

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/pico-sdk-version.txt" RT_PICO_SDK_VERSION LIMIT_COUNT 1)
if(NOT DEFINED ENV{PICO_SDK_PATH})
    message(FATAL_ERROR "PICO_SDK_PATH is not set: see c/ports/rp2350pc/README.md")
endif()
set(PICO_BOARD olimex_rp2350pc)
set(PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_LIST_DIR}/boards")
include("$ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake")

project(ndtermx_rp2350pc C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT PICO_SDK_VERSION_STRING STREQUAL RT_PICO_SDK_VERSION)
    message(FATAL_ERROR "pico-sdk ${PICO_SDK_VERSION_STRING} at $ENV{PICO_SDK_PATH}, but this "
        "build is made with ${RT_PICO_SDK_VERSION} (pico-sdk-version.txt)")
endif()
pico_sdk_init()

# 80 columns only (Ronny, 5 December 2026): a terminal of about 122 KB instead of 200 KB.
set(RT_MAX_COLS 80)
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/sources.cmake")

add_library(retroterm STATIC ${RT_LIBRARY_SOURCES})
target_include_directories(retroterm PUBLIC ${RT_LIBRARY_INCLUDE_DIR})
target_compile_definitions(retroterm PUBLIC RT_MAX_COLS=${RT_MAX_COLS})
target_compile_options(retroterm PRIVATE -Wall -Wextra -Wformat=2 -Wstrict-prototypes
    -Wmissing-prototypes -Wshadow -Wvla)

add_executable(ndtermx_rp2350pc main.c hdmi.c)
target_link_libraries(ndtermx_rp2350pc PRIVATE retroterm pico_stdlib hardware_dma)
target_compile_options(ndtermx_rp2350pc PRIVATE -Wall -Wextra)
# Text output (printf) on both UART0 (UEXT1 pins 3/4) and USB serial (CDC) on USB-PGM1. The USB
# one also lets picotool reboot the board into BOOTSEL without the BOOT1 button. USB serial works
# only with a cable in USB-PGM1, which holds the hub in reset (hardware.md, "USB").
pico_enable_stdio_uart(ndtermx_rp2350pc 1)
pico_enable_stdio_usb(ndtermx_rp2350pc 1)
pico_add_extra_outputs(ndtermx_rp2350pc)
