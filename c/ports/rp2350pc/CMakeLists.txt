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
# TinyUSB at the commit in tinyusb-version.txt, not the older one inside pico-sdk 2.3.1 (0.18.0):
# - from 0.19.0 it has host drivers for PL2303 beside CDC-ACM, FTDI, CP210x and CH34x
#   (Ronny, 6 December 2026: support all);
# - a master commit, not release 0.21.0 (30 June 2026): 0.21.0 panicked on the board with
#   "buf_ctrl @ 0x50100080 already available" when one FTDI adapter (0403:6001) was plugged in,
#   TinyUSB issue #3874, fixed by commit e20482387575 (PR #4166, 8 October 2026), after 0.21.0.
# Fetched once into the build folder; nothing outside it is changed. PICO_TINYUSB_PATH is read
# by the pico-sdk (src/rp2_common/tinyusb/CMakeLists.txt).
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/tinyusb-version.txt" RT_TINYUSB_VERSION LIMIT_COUNT 1)
set(RT_TINYUSB_DIR "${CMAKE_BINARY_DIR}/tinyusb-${RT_TINYUSB_VERSION}")
if(NOT EXISTS "${RT_TINYUSB_DIR}/src/tusb.h")
    find_package(Git REQUIRED)
    # One commit by its hash: init, fetch that commit only, check it out.
    foreach(RT_STEP IN ITEMS
            "init --quiet"
            "remote add origin https://github.com/hathach/tinyusb.git"
            "fetch --quiet --depth 1 origin ${RT_TINYUSB_VERSION}"
            "checkout --quiet FETCH_HEAD")
        separate_arguments(RT_ARGS UNIX_COMMAND "${RT_STEP}")
        file(MAKE_DIRECTORY "${RT_TINYUSB_DIR}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" ${RT_ARGS} WORKING_DIRECTORY "${RT_TINYUSB_DIR}"
                        RESULT_VARIABLE RT_TINYUSB_STEP)
        if(NOT RT_TINYUSB_STEP EQUAL 0)
            message(FATAL_ERROR "could not get TinyUSB ${RT_TINYUSB_VERSION}: git ${RT_STEP}")
        endif()
    endforeach()
endif()
set(PICO_TINYUSB_PATH "${RT_TINYUSB_DIR}")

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

# The RP2350 has ONE USB controller: it is either host (a keyboard through the hub) or device
# (USB serial to a PC through USB-PGM1), and a cable in USB-PGM1 holds the hub in reset
# (hardware.md, "USB"). Until the program follows the cable (PLAN.md phase 9) the build picks:
# ON = keyboard (load builds with BOOT1 and RST1), OFF = USB serial (load with the 1200 baud
# reset, c/docs/rp2350pc/flashing.md). The status line is on UART0 in both.
option(RP2350PC_USB_KEYBOARD "USB host for a keyboard instead of USB serial" ON)

add_executable(ndtermx_rp2350pc main.c hdmi.c fault.c)
target_link_libraries(ndtermx_rp2350pc PRIVATE retroterm pico_stdlib hardware_dma hardware_watchdog pico_multicore)
target_compile_options(ndtermx_rp2350pc PRIVATE -Wall -Wextra)
pico_enable_stdio_uart(ndtermx_rp2350pc 1)
# panic() (pico-sdk, and TinyUSB's host driver) goes to __wrap_panic in fault.c, which keeps the
# message across the restart.
target_link_options(ndtermx_rp2350pc PRIVATE -Wl,--wrap=panic)
if(RP2350PC_USB_KEYBOARD)
    target_sources(ndtermx_rp2350pc PRIVATE usb_keyboard.c usb_serial.c)
    # keys_in.h: the shared KeyEvent of c/apps/common; tusb_config.h is in this folder.
    target_include_directories(ndtermx_rp2350pc PRIVATE
        ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/../../apps/common)
    target_link_libraries(ndtermx_rp2350pc PRIVATE tinyusb_host tinyusb_board)
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_USB_KEYBOARD=1)
    pico_enable_stdio_usb(ndtermx_rp2350pc 0)
else()
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_USB_KEYBOARD=0)
    pico_enable_stdio_usb(ndtermx_rp2350pc 1)
endif()
pico_add_extra_outputs(ndtermx_rp2350pc)
