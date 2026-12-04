/*
 * test_apps.c - the parts of the programs without an operating system: the command line, the
 * ANSI screen writer, the key decoder and the key menu.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen writer is checked by feeding its output to a VT100 terminal of the library: the
 * text that comes out must be the text that went in.
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#include "ansi_out.h"
#include "keymenu.h"
#include "keys_in.h"
#include "options.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_screen.h"

static RtScreen s_screen;
static RtScreen s_seen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];

static int parse(const char *line, AppOptions *options, char *error, size_t cap)
{
    char copy[256];
    char *argv[16];
    int argc = 0;

    (void)snprintf(copy, sizeof copy, "prog %s", line);
    for (char *word = strtok(copy, " "); (word != NULL) && (argc < 16); word = strtok(NULL, " "))
    {
        argv[argc] = word;
        argc++;
    }
    return options_parse(argc, argv, options, error, cap);
}

static void test_options(void)
{
    AppOptions o;
    char error[160] = "";

    CHECK_INT(parse("", &o, error, sizeof error), 0);
    CHECK(!o.has_address && (o.model == RT_MODEL_TDV2200) && (o.language == RT_LANG_NORWEGIAN));
    CHECK_INT(parse("-m vt100", &o, error, sizeof error), 0);
    CHECK_INT(o.language, RT_LANG_USASCII);
    CHECK_INT(parse("-l us", &o, error, sizeof error), 0);
    CHECK_INT(o.language, RT_LANG_USASCII);
    CHECK_INT(parse("-m vt100 -l no nd100:5001", &o, error, sizeof error), 0);
    CHECK((o.model == RT_MODEL_VT100) && (o.language == RT_LANG_NORWEGIAN) && o.has_address);
    CHECK((o.address.kind == RT_CONN_TELNET) && (o.address.port == 5001));
    CHECK_INT(parse("/dev/ttyS3,19200 --serial", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SERIAL) && (o.address.baud == 19200));
    CHECK_INT(parse("--version", &o, error, sizeof error), 0);
    CHECK(o.version);
    CHECK_INT(parse("-m vt52", &o, error, sizeof error), -1);
    CHECK_STR(error, "-m takes tdv2200 or vt100, not: vt52");
    CHECK_INT(parse("-l xx", &o, error, sizeof error), -1);
    CHECK_INT(parse("-m", &o, error, sizeof error), -1);
    CHECK_STR(error, "a value is missing after: -m");
    CHECK_INT(parse("--fast", &o, error, sizeof error), -1);
    CHECK_STR(error, "unknown option: --fast");
    CHECK_INT(parse("localhost 2323", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_TELNET) && (o.address.port == 2323));
    CHECK_INT(parse("--ssh ronny@nd100 -p 2222", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SSH) && (o.address.port == 2222));
    CHECK_STR(o.address.user, "ronny");
    CHECK_INT(parse("-p 2323 host23", &o, error, sizeof error), 0);
    CHECK_INT(o.address.port, 2323);
    CHECK_INT(parse("--serial /dev/ttyUSB0 19200", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SERIAL) && (o.address.baud == 19200));
    CHECK_INT(parse("host:23 2323", &o, error, sizeof error), -1);
    CHECK_STR(error, "the address has a port already: host:23");
    CHECK_INT(parse("host 2323 -p 23", &o, error, sizeof error), -1);
    CHECK_STR(error, "a port after the address and with -p: 2323");
    CHECK_INT(parse("host port", &o, error, sizeof error), -1);
    CHECK_STR(error, "not a port: port");
    CHECK_INT(parse("-p 23", &o, error, sizeof error), -1);
    CHECK_STR(error, "a port without an address: 23");
    CHECK_INT(parse("a 1 b", &o, error, sizeof error), -1);
    CHECK_STR(error, "too many words: b");
    CHECK_INT(parse("host:0", &o, error, sizeof error), -1);
    CHECK_INT(options_parse(1, NULL, &o, NULL, 0u), -1);
    CHECK_STR(options_terminal_type(RT_MODEL_TDV2200), "TDV2200");
    CHECK_STR(options_terminal_type(RT_MODEL_VT100), "VT100");
}

/* Feed bytes to a terminal of the model, draw it as ANSI, feed that to a VT100, compare text. */
static void round_trip(RtModel model, const char *bytes, const char *want)
{
    char got[4096];
    RtTerm *term = rt_term_create(model, NULL, NULL);
    RtTerm *window = rt_term_create(RT_MODEL_VT100, NULL, NULL);

    memset(&s_screen, 0, sizeof s_screen);
    memset(&s_seen, 0, sizeof s_seen);
    memset(&s_out, 0, sizeof s_out);
    rt_term_feed(term, (const uint8_t *)bytes, strlen(bytes));
    (void)rt_term_copy(term, &s_screen);
    const size_t length = ansi_out_frame(&s_out, &s_screen, NULL, 24, 80, s_frame, sizeof s_frame);

    CHECK(length > 0u);
    rt_term_feed(window, (const uint8_t *)s_frame, length);
    (void)rt_term_copy(window, &s_seen);
    (void)rt_screen_text(&s_seen, NULL, got, sizeof got);
    got[strcspn(got, "\n")] = '\0'; /* the first row */
    CHECK_STR(got, want);
    rt_term_destroy(term);
    rt_term_destroy(window);
}

static void test_ansi_text(void)
{
    round_trip(RT_MODEL_VT100, "Hello \x1b[1mbold\x1b[0m world", "Hello bold world");
    round_trip(RT_MODEL_VT100, "\x1b(0lqk\x1b(B", "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90");
    round_trip(RT_MODEL_TDV2200, "ABC", "ABC");
}

static void test_ansi_changes(void)
{
    RtTerm *term = rt_term_create(RT_MODEL_VT100, NULL, NULL);

    memset(&s_screen, 0, sizeof s_screen);
    memset(&s_out, 0, sizeof s_out);
    (void)rt_term_copy(term, &s_screen);
    const size_t first =
        ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame);

    CHECK(first > 0u);
    CHECK(strstr(s_frame, "\x1b[2J") != NULL);
    CHECK_INT(ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame), 0);
    rt_term_feed(term, (const uint8_t *)"x", 1u);
    (void)rt_term_copy(term, &s_screen);
    const size_t one = ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame);

    CHECK((one > 0u) && (one < 400u)); /* one row and the cursor, not the whole screen */
    CHECK(strstr(s_frame, "\x1b[2J") == NULL);
    CHECK(ansi_out_frame(&s_out, &s_screen, "status 2", 25, 80, s_frame, sizeof s_frame) > 0u);
    CHECK(ansi_out_frame(&s_out, &s_screen, "status 2", 30, 100, s_frame, sizeof s_frame) > first);
    CHECK_INT(ansi_out_frame(&s_out, &s_screen, NULL, 25, 80, s_frame, 10u) > 10u, 0);
    CHECK_INT(ansi_out_frame(NULL, &s_screen, NULL, 25, 80, s_frame, sizeof s_frame), 0);
    rt_term_destroy(term);
}

static void test_ansi_char(void)
{
    RtCell cell = {.codepoint = 0x01u};

    CHECK_INT(ansi_out_char(&cell), 0x2401);
    cell.codepoint = 0x7Fu;
    CHECK_INT(ansi_out_char(&cell), 0x2421);
    cell.codepoint = 0x85u;
    CHECK_INT(ansi_out_char(&cell), 0xFFFD);
    cell.codepoint = 0u;
    CHECK_INT(ansi_out_char(&cell), 0x20);
    CHECK_INT(ansi_out_char(NULL), 0x20);
}

/* Decode bytes and give the events as text: K:host:mods, T:codepoint:mods, M. */
static const char *decoded(const char *bytes, bool flush)
{
    static char text[256];
    KeysIn in = {0};
    KeyEvent events[16];
    int count = keys_in_feed(&in, (const uint8_t *)bytes, strlen(bytes), events, 16);

    if (flush)
    {
        count += keys_in_flush(&in, &events[count], 16 - count);
    }
    text[0] = '\0';
    for (int i = 0; i < count; i++)
    {
        const size_t used = strlen(text);
        const KeyEvent *e = &events[i];

        if (e->kind == KEY_EVENT_KEY)
        {
            (void)snprintf(&text[used], sizeof text - used, "K%d:%u ", e->host, e->mods);
        }
        else if (e->kind == KEY_EVENT_TEXT)
        {
            (void)snprintf(&text[used], sizeof text - used, "T%x:%u ", e->codepoint, e->mods);
        }
        else
        {
            (void)snprintf(&text[used], sizeof text - used, "M ");
        }
    }
    return text;
}

static void test_keys_in(void)
{
    CHECK_STR(decoded("a\r\x7f\t", false), "T61:0 K13:0 K8:0 K9:0 ");
    CHECK_STR(decoded("\x1bh", false), "K72:4 "); /* Alt+H */
    CHECK_STR(decoded("\x1bH", false), "K72:5 "); /* Alt+Shift+H */
    CHECK_STR(decoded("\x1b[A\x1bOB", false), "K38:0 K40:0 ");
    CHECK_STR(decoded("\x1b[1;5C", false), "K39:2 "); /* Ctrl+Right */
    CHECK_STR(decoded("\x1b[3~\x1b[2;3~", false), "K46:0 K45:4 ");
    CHECK_STR(decoded("\x1bOP\x1b[24~", false), "K112:0 K123:0 ");
    CHECK_STR(decoded("\x1b[Z", false), "K9:1 ");
    CHECK_STR(decoded("\x01\x1d", false), "K65:2 M ");
    CHECK_STR(decoded("\xc3\xa6", false), "Te6:0 ");
    CHECK_STR(decoded("\x1b", false), "");
    CHECK_STR(decoded("\x1b", true), "K27:0 ");
    CHECK_STR(decoded("\x1b[", true), "T5b:4 "); /* Alt+[ */
    CHECK_STR(decoded("\xc3", true), "Tfffd:0 ");
    CHECK_STR(decoded("\x1b[99~x", false), "T78:0 ");  /* not a key: dropped */
    CHECK_STR(decoded("\x1b\x1b[A", false), "K38:4 "); /* Alt+Up */

    /* A sequence cut in two by the window is put together. */
    KeysIn in = {0};
    KeyEvent events[4];

    CHECK_INT(keys_in_feed(&in, (const uint8_t *)"\x1b[1", 3u, events, 4), 0);
    CHECK(keys_in_waiting(&in));
    CHECK_INT(keys_in_feed(&in, (const uint8_t *)"5~", 2u, events, 4), 1);
    CHECK_INT(events[0].host, RT_HOST_F1 + 4);
    CHECK(!keys_in_waiting(&in));
}

static KeymenuAction type_line(Keymenu *menu, const char *line)
{
    KeyEvent event = {.kind = KEY_EVENT_TEXT};
    KeymenuAction action = KEYMENU_NONE;

    keymenu_open(menu);
    for (const char *c = line; *c != '\0'; c++)
    {
        event.codepoint = (uint8_t)*c;
        (void)keymenu_event(menu, &event);
    }
    event.kind = KEY_EVENT_KEY;
    event.host = RT_HOST_RETURN;
    action = keymenu_event(menu, &event);
    return action;
}

static void test_keymenu(void)
{
    Keymenu menu = {0};
    char prompt[160];

    CHECK_INT(type_line(&menu, "hjelp"), KEYMENU_PRESS);
    CHECK_INT(menu.key, rt_keys_find_name("HJELP"));
    CHECK_INT(menu.mods, 0);
    CHECK(!menu.open);
    CHECK_INT(type_line(&menu, "shift push1"), KEYMENU_PRESS);
    CHECK_INT(menu.mods, RT_MOD_SHIFT);
    CHECK_INT(type_line(&menu, "Break"), KEYMENU_BREAK);
    CHECK_INT(type_line(&menu, "quit"), KEYMENU_QUIT);
    CHECK_INT(type_line(&menu, ""), KEYMENU_CLOSE);
    CHECK_INT(type_line(&menu, "nokey"), KEYMENU_NONE);
    CHECK(menu.open);
    keymenu_prompt(&menu, prompt, sizeof prompt);
    CHECK(strstr(prompt, "unknown key: nokey") != NULL);
    const KeyEvent escape = {.kind = KEY_EVENT_KEY, .host = RT_HOST_ESCAPE};

    CHECK_INT(keymenu_event(&menu, &escape), KEYMENU_CLOSE);
    CHECK(!menu.open);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"options", test_options},           {"ansi_text", test_ansi_text},
        {"ansi_changes", test_ansi_changes}, {"ansi_char", test_ansi_char},
        {"keys_in", test_keys_in},           {"keymenu", test_keymenu},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
