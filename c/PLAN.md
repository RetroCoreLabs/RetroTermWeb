# Plan: two terminal programs on the C library

All paths are relative to the repository root.

Goal: two C programs that test the library in `c/` and are useful on their own.

- `ndterm` runs inside a normal shell window and draws with ANSI codes and Unicode.
- `ndtermx` opens an SDL 2 window of 80 x 25 drawn with the TDV ROM font, with a status bar and
  a connect box.

Both connect by telnet, serial port and SSH, take the same command line, and send the special
TDV keys (HJELP, SLUTT and the others) with ALT. Linux under WSL first, then Windows and Mac.

Command line of both:

```
ndterm|ndtermx [-m tdv2200|vt100] [-l no|sv|de|us...] [URL | host[:port]] [--telnet|--ssh|--serial]
```

Rules for all new C code: the house C standard (ASCII only, braces on their own line, 100
columns, `static` for everything that is not part of a module's interface, brackets in mixed
expressions, parameter checks in public functions, Doxygen blocks in headers).

Order of work, decided 4 December 2026: bugs first, then cleanup that makes the code correct,
then features. So the differences with the C# emulator are read and the bugs fixed (phase 1),
then the older library code is brought up to the house C standard (phase 2), and only then
comes the first feature (phase 3). The shell program is built before the window program.

## Phase 0 - library gaps and first check (done)

- [x] TDV character sets 2 and 3 come out as Unicode (`c/src/tdv_sets.c`)
- [x] `rt_screen_text` gives the screen or a selection as UTF-8 text
- [x] Scroll left and right (SL, SR) as the ND-1200 manual 5.69 and 5.70
- [x] Second screen (modes 47, 1047, 1049) and erase 3 as the C# emulator
- [x] Screens compared by machine with the C# emulator: `c/tests/cases-csharp.txt`,
      472 cases, 431 equal, 41 listed in `c/tests/known-differences-csharp.txt`
- [x] Top `Makefile`: `c`, `c-test`, `c-release`, `c-sanitize`, `c-clean`
- [x] `c-library` job in `.github/workflows/ci.yml` (written, never run on GitHub)
- [x] House C standard applied to the lines changed in this phase

## Phase 1 - the differences with the C# emulator read, bugs fixed

Before anything else. Where the manual decides against the C library it is a bug and is fixed
here, with a test.

- [x] Every entry of `c/tests/known-differences-csharp.txt` (41) read against the 2215 manual
      (8.4 to 8.7, 7.9.3) and the ND-1200 manual (5.40, 5.44, 5.49). Result: in all 41 the C
      library does what the manual says; no bug found, no code changed. Each line of the file
      now names the manual section and what the C# emulator does.
- [x] Keyboard tables compared with C# by machine: `c/tests/keys-csharp.txt` (10205 answers,
      written by `CParityCases --keys`) and the new test `c/tests/test_keys_csharp.c`. All
      equal; `c/tests/known-differences-keys-csharp.txt` is empty.
- [x] List for the people who work on the C# emulator and TypeScript: the reasons in
      `c/tests/known-differences-csharp.txt` and `c/tests/known-differences.txt`
- [ ] When the work on the C# emulator is finished: write `c/tests/cases-csharp.txt` and
      `c/tests/keys-csharp.txt` again with the `CParityCases` tool of the C# repository and
      read only the entries that moved

Left open in this phase:

- Two of the 41 rest on a reading and not on the words of the manual: `CSI 1;1;24;80 v`
  (the manual gives NDRREC one value; the C library reads the first) and `CSI 5;20 s` at
  column 20 (5 characters into 1 column is taken as "meaningless" and ignored).
- What the C# TDV keyboard sends for a PC key is not compared by machine: that answer depends
  on the key bindings in the settings of the user. `c/tests/test_keys.c` holds it by hand.

## Phase 2 - older library code up to the house C standard

Renames, brackets and layout only; no change of behaviour. `make c-test` after every todo. Each
todo is a commit of its own, so that a rename can be told apart from a change of logic.

Counted on 4 December 2026, over `c/src`, `c/include`, `c/tests`, `c/examples` and `c/tools`
without the generated files (`font_tdv2200.c`, `font_vt100.c`, `keys_labels.c`,
`keys_expected.h`, `keys_places.h`):

| Rule | Found |
|---|---|
| Warning set of the standard (1.3) | already on in `c/CMakeLists.txt`; the build has 0 warnings |
| Non-ASCII bytes, tabs, trailing blanks (1.5) | 0 |
| Banned functions (8.4); `printf` or `exit` in the library (7.4, 9.4) | 0 |
| Layout by `clang-format` (2.x) | 179 lines in 18 files; most in `src/render.c` (49) and `tests/test_keys.c` (36) |
| Lines over 100 columns (2.3) | 3: `include/retroterm/rt_keys.h` 296, `tests/test_keys.c` 480, `tests/test_tdv.c` 676 |
| Global data without `g_` (3.3) | 8, all declared in `src/keys_internal.h` and `src/font_internal.h`, none in a public header: `rt_key_defs`, `rt_key_def_count`, `rt_key_aliases`, `rt_key_alias_count`, `rt_label_rows`, `rt_label_row_count`, `rt_font_tdv2200`, `rt_font_vt100` |
| Brackets around each side of `&&` and `\|\|` (6.2) | about 200 lines in 17 files of `c/src` (rough count by pattern); none found in arithmetic |
| Function size and parameters (7.1) | 1: `rt_render_paint` has 8 parameters, the limit is 6 |
| Functions that could be `static` (4.6) | 0 found by `clang-tidy` |
| Parameter checks in the 58 public functions (7.5) | not counted yet |

- [x] Add `c/.clang-format` that matches the standard
- [x] Count the breaks per rule before changing anything (table above)
- [x] The 8 global tables have the `g_` prefix; `tools/gen-keys.mjs` and `tools/gen-fonts.mjs`
      write them so
- [x] Brackets: 879 places by a script that reads the syntax tree of clang, 7 by hand, and
      `examples/sdl3/main.c` by hand (SDL 3 is not installed here, so that file is not
      compiled here). Of the 34 files compiled before and after, 33 gave the same code byte for
      byte; the other differs in the text of one test message.
- [x] Layout: `clang-format` over all hand-written files, the long lines wrapped; the library
      compiles to the same code
- [x] `rt_render_paint` takes selection, time and drawn parts in one `RtPaint` struct: 5
      parameters
- [x] Parameter checks: 26 of the 58 public functions took a pointer without a check; none
      crashes on NULL now. The headers say what each gives, and `tests/test_arguments.c` calls
      all of them with NULL (also run once under the address sanitizer)
- [x] All 58 public functions have their Doxygen block
- [x] The warning flags are in one place (`rt_warnings` in `c/CMakeLists.txt`), only for gcc
      and clang, and now also on all tests, tools and examples; 0 warnings
- [x] `CHANGELOG.md` names the public changes (`rt_render_paint`, NULL pointers)

Not touched: the generated files and the ROM font data, apart from the name of a table.

## Phase 3 - connections library `rtnet` (Linux)

- [x] `c/net/include/rtnet/rt_conn.h`: open by address, read without waiting, write, break,
      resize, close, the descriptor to wait on, state with bytes sent and received
- [x] `c/net/src/conn.c`: reads `telnet://host:port`, `host:port`, `[::1]:2323`,
      `serial:/dev/ttyS3,9600,8N1` and `ssh://user@host:port` (opening SSH fails until phase 6)
- [x] `c/net/src/tcp_posix.c`, `line_posix.c`: sockets that do not wait, connect with a time
      limit, every address of a name tried, no SIGPIPE
- [x] `c/net/src/telnet.c` and `rt_telnet.h`: the four options of `TelnetConnection.cs`
      (terminal types "TDV2200" and "VT100", as `ConnectionFactory.WireTerminalType` passes
      them). Different on purpose and said in the header: commands cut by the network are put
      together; the type is sent on SEND (RFC 1091); no answer to an option that already is
      (RFC 1143)
- [x] `c/net/src/serial_posix.c`: termios, raw, speeds 50 to 230400, 5 to 8 data bits,
      parity, 1 or 2 stop bits, break
- [x] Tests: `c/net/tests/test_telnet.c` (10 tests, every cut of a stream), `test_conn.c`
      (addresses, telnet over a local socket, serial over a pseudo terminal pair)
- [x] `c/CMakeLists.txt` adds `net` on UNIX systems
- [x] README: what was seen of the serial ports of WSL 2 (`/dev/ttyS0` to `S7` are
      `PORT_UNKNOWN`, root only); usbipd is installed, not tried

## Phase 4 - `ndterm`

- [x] `c/apps/common/`: `session.c` (terminal + connection + keys, written new on `rt_conn.h`;
      `c/examples/common/host.c` still has its own key code for a local command),
      `options.c` (command line), `version.h.in` (version of `package.json`, commit, date)
- [x] `c/apps/ndterm/ansi_out.c`: changed rows only, cursor address, attributes, colours,
      line sizes, characters as UTF-8; U+FFFD where a TDV picture has no Unicode character,
      control characters of the screen as their pictures U+2400 to U+2421
- [x] `tty_posix.c`: raw mode, second screen on start, all restored on exit, SIGTERM and SIGHUP
- [x] `keys_in.c`: ESC + letter is ALT + letter (Alt+H HJELP, Alt+S SLUTT, ...); a lone ESC is
      sent after 50 ms
- [x] `menu.c`: F12 opens a box (Ronny, 4 December 2026; it replaced the Ctrl+] typing line):
      connect / disconnect, TDV 2200 or VT100, keyboard language, send a TDV key, send break,
      show and change the ALT keys, quit. English text. Choices kept in
      `~/.config/ndterm/ndterm.ini` (`c/apps/common/settings.c`); the command line wins.
      Ctrl+] now goes to the host
- [x] Status line on row 26: program and version, address, bytes sent and received, lamps,
      key hint
- [x] With no address: the menu opens on its connect page
- [x] Test `c/apps/tests/test_apps.c`: the ANSI output fed into a VT100 terminal of the library
      gives the same text; command line, key decoder and key menu
- [ ] By hand (Ronny): against the RetroTerm TestServer on port 2323, its TDV 2200 menu and its
      key detection menu; against SINTRAN on nd100x. Not run: the program has only been built
      and its parts tested

## Phase 5 - `ndtermx`

- [x] `c/apps/ndtermx/main.c` grown from `c/examples/sdl2/main.c`: 80 x 25, ROM font,
      resizable, the picture follows the window and keeps its shape
- [x] Status bar (in `main.c`, drawn by a small VT100 of the library): the status line of
      `common/app.c` and the buttons Menu, Keyboard, Disconnect and Quit
- [x] Connect box: the F12 menu of `common/menu.c`, the same as `ndterm` (connect page, Hosts)
- [x] Drawn TDV keyboard shown and hidden with F11 or the Keyboard button (F12 is the menu)
- [x] ALT keys the same as in `ndterm` (`common/app.c`); copy of a selection with
      `rt_screen_text` to the clipboard
- [ ] `--shot` writes the picture; compared with `rt_dump` of the same bytes (not done yet)
- [ ] By hand: the same two hosts as phase 4

## Phase 5b - AI access to ndterm (after ndtermx; Ronny, 4 December 2026)

- [ ] MCP tools with the names and arguments of the C# RetroTerm MCP server, only those ndterm
      can carry out: terminal_connect, terminal_send, terminal_sendkey, terminal_readscreen,
      terminal_waitfor, terminal_disconnect
- [ ] terminal_readscreen gives more than text: per row the line size and runs of attributes
      (protected, field, reverse, low, blink, underline), the cursor, the lamps; a TDV picture
      without Unicode as its character set and code
- [ ] Open: MCP over stdio (ndterm --mcp, no drawing) or over HTTP on 127.0.0.1 while the window
      is drawn. Ronny asked what it gives over a telnet client: an AI with expect sees escape
      codes, not the screen; worth it only for AI testing of TDV screen programs on Linux
      without a window

## Phase 6 - SSH

- [ ] git submodule `external/libssh2`, built by CMake with its tests and examples off
- [ ] `c/net/src/ssh.c`: password and key file; the host key is kept in a file and asked about
      on first contact
- [ ] CMake option `RT_SSH=OFF` builds without it
- [ ] The question about the host key in the status line of `ndterm` and in a box in `ndtermx`

## Phase 7 - Windows and Mac

- [ ] `c/net/src/tcp_win.c`, `serial_win.c`; `c/apps/ndterm/tty_win.c` (console mode, UTF-8)
- [ ] `make c-win`: build with mingw from WSL
- [ ] `ndtermx` on Windows (needs the SDL 2 package for mingw)
- [ ] Mac: code kept to POSIX; not tested until it is built on a Mac

## Phase 8 - TrueType in `ndtermx` (option)

- [ ] `--font FILE.ttf` through SDL2_ttf, drawn at the size of the window; cells without a
      Unicode character still come from the ROM font
- [ ] Built only where SDL2_ttf is found

## Known and not planned

- The C# emulator moves 1 column by default for SL and SR; the ND-1200 manual says 40.
- The C# emulator keeps a saved cursor for each of the two screens; the C library keeps one.
- The C library has no TDV 2215 model.
- TDV pictures without a Unicode character: set 2 codes 38 and 45 to 4C, set 3 codes 2B, 2C,
  3C to 3F and 7C, all of set 4.
