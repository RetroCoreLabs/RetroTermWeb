# ndtermx for the Olimex RP2350pc: the board build

Design and board facts: `c/docs/rp2350pc/README.md`. Loading the .uf2 onto the board: `c/docs/rp2350pc/flashing.md`. Plan: `c/PLAN.md`, phase 9.

## What the build needs

- The pico-sdk at the version in `pico-sdk-version.txt` (one line, a release tag of
  https://github.com/raspberrypi/pico-sdk). The local build finds it through the environment
  variable `PICO_SDK_PATH` and refuses another version; the GitHub release job clones the same
  tag. To get it:

      git clone --branch $(cat c/ports/rp2350pc/pico-sdk-version.txt) \
          https://github.com/raspberrypi/pico-sdk.git <folder>
      git -C <folder> submodule update --init
      export PICO_SDK_PATH=<folder>

- The Arm compiler: `sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi` on Debian and
  Ubuntu.

Build: `make c-rp2350pc` in the main folder gives `c/build-rp2350pc/ndtermx_rp2350pc.uf2`. The program is a first step: the terminal library in fixed memory and the LED blinking (slow: running, fast: no room for the terminal); HDMI, keyboard and serial lines come next.
