/*
 * main.c - ndtermx: a TDV 2200 or VT100 terminal in a window of its own, with SDL 2, connected
 * by telnet or a serial port. The command line is that of ndterm.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The window, from the top:
 *
 *   the screen     drawn by rt_render_paint with the fonts of the terminal (8 x 14 TDV ROM font)
 *   the status bar two rows: the status line of app.c, and the buttons Menu, Keyboard,
 *                  Disconnect and Quit
 *   the keyboard   the TDV 2200 keyboard of rt_vk_render_font, shown and hidden with F11 or
 *                  the Keyboard button; in VT100 mode too, where a key types the character of
 *                  its label (rt_vkeyboard.h has no VT100 keyboard). It
 *                  is as wide as the screen and drawn at the pixels it has in the window, so it
 *                  stays sharp at any window size; its labels are DejaVu Sans (key_font.c).
 *
 * The window can be made any size; the picture is scaled to it, without blur, keeping its
 * shape. F12 opens the menu of app.c, drawn over the screen. The menu box and the status bar
 * are not drawn by code of their own: their ANSI text goes into small VT100 terminals of the
 * library (the menu box is made by menu_draw, the same as in ndterm) and those are drawn by
 * rt_render_paint too. Text marked with the mouse is copied to the clipboard.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "key_font.h"
#include "screen_font.h"
#include "retroterm/rt_colours.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_vk_render.h"
#include "sdl_keys.h"
#include "version.h"

#define PROGRAM      "ndtermx"
#define WAIT_MS      10 /* longest wait for an event; the line is read this often */
#define PIXEL_BYTES  4u
#define BAR_ROWS     2  /* rows of the status bar */
#define OVERLAY_ROWS 24 /* rows of the VT100 that the menu box is drawn on */
#define MENU_BYTES   32768u
#define BAR_BYTES    1024u
#define COPY_BYTES   16384u
#define KEY_KEYBOARD (RT_HOST_F1 + 10) /* F11 */
#define LED_ON       0xFF40FF40u       /* lamp lit: bright green, 0xAARRGGBB as the surfaces */
#define LED_OFF      0xFF1C3C1Cu       /* lamp out: dark green */
#define LED_RING     0xFF101010u       /* the ring round a lamp: near black */
#define LED_CELL_W   8                 /* width of a cell of the TDV font, in pixels at scale 1 */
/* The smallest keyboard where every label of every language fits whole in DejaVu Sans, measured
 * 4 December 2026 (test_key_font). PC keys held at once that light drawn keys, and the time after
 * which all lit keys go back without a key-up (EnsureMirrorReleaseTimer of the C# RetroTerm). */
#define KEYS_PERCENT_MIN 48
#define LIT_MAX          16
#define LIT_MS           2000u

/* The buttons of the second row of the status bar, with their columns, from 0. */
typedef enum
{
    BUTTON_NONE,
    BUTTON_MENU,
    BUTTON_KEYBOARD,
    BUTTON_DISCONNECT,
    BUTTON_QUIT
} Button;

#define BUTTONS_TEXT " [ Menu F12 ]  [ Keyboard F11 ]  [ Disconnect ]  [ Quit Ctrl+F12 ]"

/* A VT100 of the library that some text is written into, drawn with the TDV ROM font (8 x 14)
 * so that the menu, the status line and the buttons match the terminal screen (Ronny,
 * 4 December 2026; a TrueType font may come later). The VT100 reads the ANSI text of menu.c; the
 * TDV font has every box drawing character that text uses. */
typedef struct
{
    RtTerm *term; /* Window.text_term, shared by both layers; not owned */
    RtScreen screen;
    RtPainter painter;
    RtLook look;
    RtSurface surface;
    SDL_Texture *texture;
} Layer;

/* The program; one of it, used by its one thread. */
typedef struct
{
    App app;
    SDL_Window *window;
    SDL_Renderer *renderer;
    /* The terminal's screen. */
    RtScreen screen;
    RtPainter painter;
    RtLook look;
    RtSurface surface; /* room for the largest screen: 132 columns of a VT100 */
    SDL_Texture *texture;
    RtSelection selection;
    bool selecting;
    /* The status bar and the menu box. They share one VT100 (Ronny, 5 December 2026: a whole
       terminal each is about 122 KB on the RP2350pc): every paint_layer clears it and writes the
       layer's whole text, so nothing of one layer is left in it for the other. */
    RtTerm *text_term;
    Layer bar;
    Layer overlay;
    /* The drawn keyboard. */
    RtVKeyboard keyboard;
    RtSurface keyboard_surface;
    SDL_Texture *keyboard_texture;
    int keyboard_percent;
    bool keyboard_shown;
    bool asking; /* the question box of ask_user is shown in the overlay */
    bool keyboard_dirty;
    bool ttf;          /* SDL_ttf started: labels in DejaVu Sans, else the ROM font */
    RtColours colours; /* the colours the screen was last drawn in */
    char font[SETTINGS_LAST_MAX + 1u]; /* the screen font in use: settings "font" */
    bool screen_ttf;                   /* the screen is drawn in TrueType (screen_font.c) */
    int screen_k; /* the screen is drawn this many times larger than the picture */
    RtLampState keyboard_lamps[RT_LAMPS]; /* the lamps as last drawn on the keyboard */
    /* Keys lit while a key of the PC is down (RetroTerm's MirrorKeyEvent): which PC key lit which
       drawn key, so that its key-up puts back the same ones whatever is held then. */
    struct
    {
        int host;
        int index;
    } lit[LIT_MAX];
    int lit_count;
    uint32_t lit_until; /* SDL_GetTicks when all go back; 0: no timer running */
    bool swallow_text;  /* the key was carried out: the text SDL gives for it is left out */
    int width;          /* logical size of the window as last set */
    int height;
} Window;

/* The icon of the window, 32 x 32: a terminal screen with "ND" in green on dark green, in a
 * grey frame of 2 pixels. Drawn here because the repository has no picture files. Each letter
 * is 5 x 7 cells of 2 x 3 pixels (10 x 21); a row is 5 bits, the leftmost cell in bit 4. */
#define ICON_SIZE   32
#define ICON_FRAME  0xFF606060u
#define ICON_SCREEN 0xFF0A2A0Au
#define ICON_TEXT   0xFF40FF40u

static void set_icon(SDL_Window *window)
{
    static const uint8_t k_letters[2][7] = {
        {0x11u, 0x19u, 0x15u, 0x13u, 0x11u, 0x11u, 0x11u}, /* N */
        {0x1Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x1Eu}, /* D */
    };
    static uint32_t pixels[ICON_SIZE * ICON_SIZE];

    for (int y = 0; y < ICON_SIZE; y++)
    {
        for (int x = 0; x < ICON_SIZE; x++)
        {
            const bool frame =
                (x < 2) || (y < 2) || (x >= (ICON_SIZE - 2)) || (y >= (ICON_SIZE - 2));

            pixels[(y * ICON_SIZE) + x] = frame ? ICON_FRAME : ICON_SCREEN;
        }
    }
    for (int letter = 0; letter < 2; letter++)
    {
        for (int row = 0; row < 7; row++)
        {
            for (int bit = 0; bit < 5; bit++)
            {
                if ((k_letters[letter][row] & (0x10u >> (unsigned)bit)) == 0u)
                {
                    continue;
                }
                /* N in x 5 to 14, D in x 17 to 26, y 5 to 25: inside the frame (2 to 29). */
                const int x0 = 5 + (letter * 12) + (bit * 2);
                const int y0 = 5 + (row * 3);

                for (int dy = 0; dy < 3; dy++)
                {
                    for (int dx = 0; dx < 2; dx++)
                    {
                        pixels[((y0 + dy) * ICON_SIZE) + x0 + dx] = ICON_TEXT;
                    }
                }
            }
        }
    }
    SDL_Surface *icon = SDL_CreateRGBSurfaceWithFormatFrom(pixels, ICON_SIZE, ICON_SIZE, 32,
                                                           ICON_SIZE * 4, SDL_PIXELFORMAT_ARGB8888);

    if (icon != NULL) /* without an icon the window still works */
    {
        SDL_SetWindowIcon(window, icon);
        SDL_FreeSurface(icon);
    }
}

/* Large: kept out of the stack. */
static char s_bytes[MENU_BYTES];

static RtSurface make_surface(int width, int height)
{
    RtSurface s = {NULL, width, height, (size_t)width * PIXEL_BYTES, RT_PIXEL_ARGB32};

    s.pixels = calloc((size_t)width * (size_t)height, PIXEL_BYTES);
    return s;
}

static SDL_Texture *make_texture(SDL_Renderer *renderer, const RtSurface *surface)
{
    SDL_Texture *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                          surface->width, surface->height);

    if (texture != NULL)
    {
        (void)SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest); /* only looks */
    }
    return texture;
}

/* Draw the copy of a layer's VT100 with the TDV font: the renderer takes the font of the model
 * in the copy, and the TDV font finds a glyph by the Unicode character of each cell. */
static void use_tdv_font(Layer *layer)
{
    layer->screen.model = RT_MODEL_TDV2200;
}

/* A layer drawn from the shared text VT100 with the TDV font; false without memory or
 * texture. */
static bool make_layer(SDL_Renderer *renderer, Layer *layer, RtTerm *term)
{
    int width = 0;
    int height = 0;

    layer->term = term;
    if (layer->term == NULL)
    {
        return false;
    }
    layer->look = rt_render_look(RT_MODEL_TDV2200);
    (void)rt_term_copy(layer->term, &layer->screen);
    use_tdv_font(layer);
    rt_render_size(&layer->screen, &layer->look, &width, &height);
    layer->surface = make_surface(width, height);
    layer->texture =
        (layer->surface.pixels != NULL) ? make_texture(renderer, &layer->surface) : NULL;
    return layer->texture != NULL;
}

static void free_layer(Layer *layer)
{
    if (layer->texture != NULL)
    {
        SDL_DestroyTexture(layer->texture);
    }
    free(layer->surface.pixels);
    layer->term = NULL; /* Window.text_term: freed by close_window */
}

/* Write ANSI text on a clean layer and draw it all. */
static void paint_layer(Layer *layer, const char *text, size_t length)
{
    static const char k_clear[] = "\x1b[0m\x1b[H\x1b[2J\x1b[?25l";

    rt_term_feed(layer->term, (const uint8_t *)k_clear, sizeof k_clear - 1u);
    rt_term_feed(layer->term, (const uint8_t *)text, length);
    (void)rt_term_copy(layer->term, &layer->screen);
    use_tdv_font(layer);
    memset(&layer->painter, 0, sizeof layer->painter); /* small: drawn whole each time */
    (void)rt_render_paint(&layer->painter, &layer->screen, &layer->look, &layer->surface, NULL);
}

/* The menu layer shows only the box: every cell with the default background and no inverse is
   made clear, so that the screen of the terminal shows through it. */
static void clear_around_box(Layer *layer)
{
    const int cell_w = 8 * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;

    for (int row = 0; row < layer->screen.rows; row++)
    {
        for (int col = 0; col < layer->screen.cols; col++)
        {
            const RtCell *cell = &layer->screen.cells[row][col];

            if ((cell->bg != 0u) || ((cell->attrs & RT_ATTR_REVERSE) != 0u))
            {
                continue;
            }
            for (int y = row * cell_h; y < ((row + 1) * cell_h); y++)
            {
                uint8_t *line =
                    (uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride);
                uint32_t *pixel =
                    (uint32_t *)(void *)&line[(size_t)col * (size_t)cell_w * PIXEL_BYTES];

                for (int x = 0; x < cell_w; x++)
                {
                    pixel[x] &= 0x00FFFFFFu; /* alpha 0 */
                }
            }
        }
    }
}

/* The keyboard drawn at a width in pixels of the window (not of the picture, which SDL scales),
 * so that it is sharp at any size. A new surface and texture only when the scale changes. */
static void size_keyboard(Window *w, int pixels_wide)
{
    int width = 0;
    int height = 0;

    rt_vk_render_size(100, &width, &height);
    int percent = (width > 0) ? ((100 * pixels_wide) / width) : 100;

    /* Smaller than that, SDL scales the keyboard down instead: the labels stay whole. */
    percent = (percent < KEYS_PERCENT_MIN) ? KEYS_PERCENT_MIN : percent;
    percent = (percent > RT_VK_PERCENT_MAX) ? RT_VK_PERCENT_MAX : percent;
    if ((percent == w->keyboard_percent) && (w->keyboard_texture != NULL))
    {
        return;
    }
    if (w->keyboard_texture != NULL)
    {
        SDL_DestroyTexture(w->keyboard_texture);
        w->keyboard_texture = NULL;
    }
    free(w->keyboard_surface.pixels);
    rt_vk_render_size(percent, &width, &height);
    w->keyboard_surface = make_surface(width, height);
    w->keyboard_percent = percent;
    w->keyboard_dirty = true;
    if (w->keyboard_surface.pixels != NULL)
    {
        w->keyboard_texture = make_texture(w->renderer, &w->keyboard_surface);
    }
}

/* The look of the screen: that of the model, in the colours of the settings (rt_colours.h). */
static void make_look(Window *w)
{
    w->look = rt_render_look(w->app.session.settings.model);
    rt_colours_apply(&w->app.session.settings.colours, &w->look);
    w->colours = w->app.session.settings.colours;
}

/* --shot: the screen as ndtermx draws it (colours and screen font of the settings) at scale 1
 * and time 0, as rt_dump draws it, written as P6 PPM. No window is opened, so it also runs where
 * there is no display. False when the picture can not be made or written. */
static bool shoot(Window *w, const char *path)
{
    const RtCellFont cell_font = {screen_font_draw, NULL};
    RtPainter painter;
    int width = 0;
    int height = 0;
    bool ok = false;

    make_look(w);
    const bool ttf =
        (key_font_open() == 0) && (screen_font_choose(w->app.session.settings.font) == 1);
    const RtPaint job = {.font = ttf ? &cell_font : NULL};

    memset(&painter, 0, sizeof painter);
    (void)rt_term_copy(w->app.session.term, &w->screen);
    rt_render_size(&w->screen, &w->look, &width, &height);
    RtSurface surface = make_surface(width, height);
    FILE *f = (surface.pixels != NULL) ? fopen(path, "wb") : NULL;

    if ((f != NULL) && (rt_render_paint(&painter, &w->screen, &w->look, &surface, &job) >= 0))
    {
        ok = fprintf(f, "P6\n%d %d\n255\n", width, height) > 0;
        for (int y = 0; ok && (y < height); y++)
        {
            const uint32_t *row = (const uint32_t *)(const void *)((const uint8_t *)surface.pixels +
                                                                   ((size_t)y * surface.stride));

            for (int x = 0; ok && (x < width); x++)
            {
                const uint8_t rgb[3] = {(uint8_t)((row[x] >> 16u) & 0xFFu),
                                        (uint8_t)((row[x] >> 8u) & 0xFFu),
                                        (uint8_t)(row[x] & 0xFFu)};

                ok = fwrite(rgb, 1, sizeof rgb, f) == sizeof rgb;
            }
        }
    }
    ok = (f != NULL) && (fclose(f) == 0) && ok;
    free(surface.pixels);
    screen_font_close();
    key_font_close();
    return ok;
}

static bool open_window(Window *w)
{
    int width = 0;
    int height = 0;

    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        return false;
    }
    make_look(w);
    w->ttf = (key_font_open() == 0); /* without it the labels are in the ROM font */
    /* Room for 132 columns of a VT100 (8 x 20 cells) and for 25 rows of a TDV (8 x 14). */
    w->surface = make_surface(RT_MAX_COLS * 8, 25 * 20);
    w->window = SDL_CreateWindow(PROGRAM, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640 * 2,
                                 (350 + (BAR_ROWS * 14)) * 2, SDL_WINDOW_RESIZABLE);
    if (w->window != NULL)
    {
        set_icon(w->window);
    }
    w->renderer = (w->window != NULL) ? SDL_CreateRenderer(w->window, -1, 0) : NULL;
    if ((w->renderer == NULL) || (w->surface.pixels == NULL))
    {
        return false;
    }
    w->texture = make_texture(w->renderer, &w->surface);
    w->screen_k = 1;
    w->text_term = rt_term_create(RT_MODEL_VT100, NULL, NULL);
    if ((w->texture == NULL) || !make_layer(w->renderer, &w->bar, w->text_term) ||
        !make_layer(w->renderer, &w->overlay, w->text_term) ||
        (SDL_SetTextureBlendMode(w->overlay.texture, SDL_BLENDMODE_BLEND) != 0))
    {
        return false;
    }
    rt_render_size(&w->screen, &w->look, &width, &height);
    size_keyboard(w, width);
    SDL_StartTextInput();
    return w->keyboard_texture != NULL;
}

static void close_window(Window *w)
{
    free_layer(&w->bar);
    free_layer(&w->overlay);
    rt_term_destroy(w->text_term);
    w->text_term = NULL;
    if (w->keyboard_texture != NULL)
    {
        SDL_DestroyTexture(w->keyboard_texture);
    }
    if (w->texture != NULL)
    {
        SDL_DestroyTexture(w->texture);
    }
    if (w->renderer != NULL)
    {
        SDL_DestroyRenderer(w->renderer);
    }
    if (w->window != NULL)
    {
        SDL_DestroyWindow(w->window);
    }
    free(w->surface.pixels);
    free(w->keyboard_surface.pixels);
    screen_font_close();
    key_font_close();
    SDL_Quit();
}

/* Sizes of the parts of the window, in logical pixels. */
typedef struct
{
    int screen_w;
    int screen_h;
    int bar_h;
    int keys_h;
    int width;
    int height;
} Layout;

static Layout layout_of(const Window *w)
{
    Layout l = {0};
    /* Also in VT100 mode: there it shows where the special characters are (vk_press). */
    const bool keys = w->keyboard_shown;

    rt_render_size(&w->screen, &w->look, &l.screen_w, &l.screen_h);
    l.bar_h = w->bar.surface.height / w->bar.screen.rows * BAR_ROWS;
    /* The keyboard is as wide as the screen in the picture, with its own shape. */
    int kw = 0;
    int kh = 0;

    rt_vk_render_size(100, &kw, &kh);
    l.keys_h = (keys && (kw > 0)) ? ((l.screen_w * kh) / kw) : 0;
    l.width = l.screen_w;
    /* The bar is not counted: it is cut to the width of the screen. */
    l.height = l.screen_h + l.bar_h + l.keys_h;
    return l;
}

static unsigned mods_of(unsigned mod)
{
    return (((mod & KMOD_SHIFT) != 0) ? RT_MOD_SHIFT : 0u) |
           (((mod & KMOD_CTRL) != 0) ? RT_MOD_CTRL : 0u) |
           (((mod & KMOD_ALT) != 0) ? RT_MOD_ALT : 0u) |
           (((mod & KMOD_CAPS) != 0) ? RT_MOD_CAPS : 0u);
}

/* The button at a column of the second row of the status bar. */
static Button button_at(int col)
{
    static const struct
    {
        const char *label;
        Button button;
    } k_buttons[] = {{"[ Menu", BUTTON_MENU},
                     {"[ Keyboard", BUTTON_KEYBOARD},
                     {"[ Disconnect", BUTTON_DISCONNECT},
                     {"[ Quit", BUTTON_QUIT}};

    for (size_t i = 0u; i < (sizeof k_buttons / sizeof k_buttons[0]); i++)
    {
        const char *start = strstr(BUTTONS_TEXT, k_buttons[i].label);
        const char *end = (start != NULL) ? strchr(start, ']') : NULL;

        if ((end != NULL) && (col >= (int)(start - BUTTONS_TEXT)) &&
            (col <= (int)(end - BUTTONS_TEXT)))
        {
            return k_buttons[i].button;
        }
    }
    return BUTTON_NONE;
}

static void toggle_keyboard(Window *w)
{
    w->keyboard_shown = !w->keyboard_shown;
    w->keyboard_dirty = true;
}

static void press_button(Window *w, Button button)
{
    const KeyEvent f12 = {.kind = KEY_EVENT_KEY, .host = RT_HOST_F1 + 11};

    switch (button)
    {
    case BUTTON_MENU:
        (void)app_event(&w->app, &f12);
        break;
    case BUTTON_KEYBOARD:
        toggle_keyboard(w);
        break;
    case BUTTON_DISCONNECT:
        app_disconnect(&w->app);
        break;
    case BUTTON_QUIT:
        app_ask_quit(&w->app);
        break;
    case BUTTON_NONE:
    default:
        break;
    }
}

/* Copy the marked text to the clipboard, as UTF-8. */
static void copy_selection(Window *w)
{
    static char text[COPY_BYTES];

    if (!w->selection.on)
    {
        return;
    }
    (void)rt_screen_text(&w->screen, &w->selection, text, sizeof text);
    (void)SDL_SetClipboardText(text); /* nothing to do when the clipboard does not take it */
}

/* A key of the drawn keyboard pressed with the mouse. On a TDV it sends its TDV code. On a VT100
 * (Ronny, 4 December 2026: the TDV keyboard there for now) it types the character of its label
 * in the keyboard language, a key with a word on it (RETURN, TAB, the arrows) acts as its PC key,
 * and one with no meaning there (HJELP, the PUSH keys) sends nothing. SHIFT, CTRL, CAPS and LOCK
 * keep working on the keyboard itself (rt_vkeyboard_press). */
static void vk_press(Window *w, int index, uint8_t *bytes)
{
    const bool shift = w->keyboard.shift;
    const bool ctrl = w->keyboard.ctrl;
    const bool caps = w->keyboard.caps;
    const RtKeyPress press = rt_vkeyboard_press(&w->keyboard, index, 0u, bytes, RT_KEYS_MAX);
    Session *session = &w->app.session;
    RtVKey vkey;

    w->keyboard.held = index + 1;
    w->keyboard_dirty = true;
    if (session->settings.model == RT_MODEL_TDV2200)
    {
        session_send_press(session, &press, bytes);
        return;
    }
    if ((press.bytes == RT_KEYS_E_LOCAL) || (rt_vkeyboard_key(index, &vkey) < 0))
    {
        return; /* SHIFT, CTRL, CAPS, LOCK and the other keys of the terminal itself */
    }
    const uint32_t c = rt_vkeyboard_char(vkey.key, session->settings.language, shift, caps);
    const RtKeyInfo *info = rt_keys_info(vkey.key);
    const unsigned mods =
        (shift ? (unsigned)RT_MOD_SHIFT : 0u) | (ctrl ? (unsigned)RT_MOD_CTRL : 0u);

    if ((c != 0u) && !ctrl)
    {
        session_text(session, c, 0u);
    }
    else if ((info != NULL) && (info->host != 0u))
    {
        (void)session_key(session, (int)info->host, mods); /* CTRL and a letter: its code */
    }
    else
    {
        /* no VT100 meaning */
    }
}

/* The mouse: mark text on the screen, press a button of the bar or a key of the keyboard. The
   logical size makes SDL give the mouse in pixels of the picture. */
static void mouse(Window *w, int x, int y, bool down, bool move)
{
    const Layout l = layout_of(w);
    int row = 0;
    int col = 0;

    if (!down)
    {
        w->keyboard_dirty = w->keyboard_dirty || (w->keyboard.held != 0);
        w->keyboard.held = 0;
        if (w->selecting)
        {
            copy_selection(w);
        }
        w->selecting = false;
        return;
    }
    if (!move && (y >= (l.screen_h + (l.bar_h / 2))) && (y < (l.screen_h + l.bar_h)))
    {
        press_button(w, button_at(x / (8 * w->bar.look.scale_x)));
        return;
    }
    if (!move && (l.keys_h > 0) && (y >= (l.screen_h + l.bar_h)))
    {
        uint8_t bytes[RT_KEYS_MAX];
        /* from the picture to the pixels the keyboard is drawn in */
        const int kx = (x * w->keyboard_surface.width) / l.width;
        const int ky = ((y - l.screen_h - l.bar_h) * w->keyboard_surface.height) / l.keys_h;
        const int index = rt_vk_render_at(w->keyboard_percent, kx, ky);

        if (index >= 0)
        {
            vk_press(w, index, bytes);
        }
        return;
    }
    if (!rt_render_cell_at(&w->screen, &w->look, x, y, &row, &col))
    {
        return;
    }
    if (!move)
    {
        w->selection = (RtSelection){.row0 = row, .col0 = col, .row1 = row, .col1 = col};
        w->selecting = true;
    }
    else if (w->selecting)
    {
        w->selection.on = true;
        w->selection.row1 = row;
        w->selection.col1 = col;
    }
    else
    {
        /* the mouse moved with the button down from outside the screen */
    }
}

/* The PC key of an SDL key for lighting the drawn keyboard: the table of the examples, and
 * SHIFT and CTRL alone, which that table leaves out because they type nothing. */
static int mirror_host(SDL_Scancode scancode)
{
    switch (scancode)
    {
    case SDL_SCANCODE_LSHIFT:
        return RT_HOST_LSHIFT;
    case SDL_SCANCODE_RSHIFT:
        return RT_HOST_RSHIFT;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
        return RT_HOST_LCTRL;
    default:
        return sdl_host_key((int)scancode);
    }
}

/* A key of the PC went down: light the keys it reaches, and (re)start the timer. */
static void light_keys(Window *w, const SDL_KeyboardEvent *key)
{
    const int host = mirror_host(key->keysym.scancode);
    int found[2] = {0, 0};
    const int count = (host != 0) ? rt_vkeyboard_mirror(&w->app.session.settings.keys, host,
                                                        mods_of(key->keysym.mod), found, 2)
                                  : 0;

    for (int i = 0; (i < count) && (w->lit_count < LIT_MAX); i++)
    {
        rt_vkeyboard_light(&w->keyboard, found[i], true);
        w->lit[w->lit_count].host = host;
        w->lit[w->lit_count].index = found[i];
        w->lit_count++;
        w->keyboard_dirty = true;
    }
    if (count > 0)
    {
        w->lit_until = SDL_GetTicks() + LIT_MS;
        w->lit_until += (w->lit_until == 0u) ? 1u : 0u; /* 0 means no timer */
    }
}

/* A key of the PC came up: put back the keys it lit; a proper key-up stops the timer, as in
 * RetroTerm. A key still held by another PC key stays lit. */
static void unlight_keys(Window *w, const SDL_KeyboardEvent *key)
{
    const int host = mirror_host(key->keysym.scancode);
    int kept = 0;

    w->lit_until = 0u;
    for (int i = 0; i < w->lit_count; i++)
    {
        if (w->lit[i].host != host)
        {
            w->lit[kept] = w->lit[i];
            kept++;
        }
    }
    w->lit_count = kept;
    rt_vkeyboard_light_none(&w->keyboard);
    for (int i = 0; i < w->lit_count; i++)
    {
        rt_vkeyboard_light(&w->keyboard, w->lit[i].index, true);
    }
    w->keyboard_dirty = true;
}

static void key_down(Window *w, const SDL_KeyboardEvent *key)
{
    if (key->repeat == 0)
    {
        light_keys(w, key);
    }
    else if (w->lit_count > 0)
    {
        /* A held key repeats: lit once, but each repeat starts the timer again, as each KeyDown
           does in RetroTerm, so a key held long stays lit. */
        w->lit_until = SDL_GetTicks() + LIT_MS;
        w->lit_until += (w->lit_until == 0u) ? 1u : 0u;
    }
    const int host = sdl_host_key((int)key->keysym.scancode);
    const KeyEvent event = {.kind = KEY_EVENT_KEY, .host = host, .mods = mods_of(key->keysym.mod)};

    w->swallow_text = false;
    if (host == 0)
    {
        return;
    }
    if ((host == KEY_KEYBOARD) && !w->app.menu.open)
    {
        toggle_keyboard(w);
        w->swallow_text = true;
        return;
    }
    w->swallow_text = app_event(&w->app, &event);
}

/* The next character of UTF-8 from SDL, which is valid; 0 at the end. */
static uint32_t next_char(const char **text)
{
    const uint8_t *at = (const uint8_t *)*text;
    const int more = (at[0] < 0xC0u) ? 0 : ((at[0] < 0xE0u) ? 1 : ((at[0] < 0xF0u) ? 2 : 3));
    uint32_t c = (more == 0) ? at[0] : (at[0] & (0x3Fu >> (unsigned)more));

    for (int i = 1; (i <= more) && (at[i] != 0u); i++)
    {
        c = (c << 6u) | (at[i] & 0x3Fu);
        (*text)++;
    }
    *text += (c != 0u) ? 1 : 0;
    return c;
}

static void text_input(Window *w, const char *text)
{
    for (uint32_t c = next_char(&text); (c != 0u) && !w->swallow_text; c = next_char(&text))
    {
        const KeyEvent event = {.kind = KEY_EVENT_TEXT, .codepoint = c};

        (void)app_event(&w->app, &event);
    }
}

static void handle(Window *w, const SDL_Event *event)
{
    switch (event->type)
    {
    case SDL_QUIT:
        app_ask_quit(&w->app);
        break;
    case SDL_KEYDOWN:
        key_down(w, &event->key);
        break;
    case SDL_KEYUP:
        unlight_keys(w, &event->key);
        break;
    case SDL_TEXTINPUT:
        text_input(w, event->text.text);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (event->button.button == SDL_BUTTON_LEFT)
        {
            mouse(w, event->button.x, event->button.y, event->type == SDL_MOUSEBUTTONDOWN, false);
        }
        break;
    case SDL_MOUSEMOTION:
        if ((event->motion.state & SDL_BUTTON_LMASK) != 0)
        {
            mouse(w, event->motion.x, event->motion.y, true, true);
        }
        break;
    default:
        break;
    }
}

/* Mix two colours 0xAARRGGBB: part of 16 parts of a, the rest of b. */
static uint32_t mix(uint32_t a, uint32_t b, int part)
{
    uint32_t out = 0xFF000000u;

    for (unsigned shift = 0u; shift < 24u; shift += 8u)
    {
        const int ca = (int)((a >> shift) & 0xFFu);
        const int cb = (int)((b >> shift) & 0xFFu);

        out |= (uint32_t)(((ca * part) + (cb * (16 - part))) / 16) << shift;
    }
    return out;
}

/* A round lamp in one cell of the status line: bright green when on, dark when off, with a
 * dark ring round it and smooth edges (each pixel is cut in 4 x 4 points and mixed with what is
 * under it by how many fall inside). A blinking lamp is on in the first half of each second. */
static void draw_led(Layer *layer, int col, RtLampState state, uint32_t now_ms)
{
    const bool on =
        (state == RT_LAMP_ON) || ((state == RT_LAMP_BLINK) && ((now_ms % 1000u) < 500u));
    const uint32_t colour = on ? LED_ON : LED_OFF;
    const int cell_w = LED_CELL_W * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;
    const int size = ((cell_w < cell_h) ? cell_w : cell_h) - 2; /* across, in pixels */
    const int r4 = size * 2;                                    /* radius in quarter pixels */
    const int cx4 = ((col * cell_w) * 4) + (cell_w * 2);
    const int cy4 = cell_h * 2;

    for (int y = (cy4 - r4) / 4; y <= ((cy4 + r4) / 4); y++)
    {
        uint32_t *row =
            (uint32_t *)((uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride));

        for (int x = (cx4 - r4) / 4; (y >= 0) && (y < cell_h) && (x <= ((cx4 + r4) / 4)); x++)
        {
            int inside = 0;
            int core = 0;

            for (int sy = 0; sy < 4; sy++)
            {
                for (int sx = 0; sx < 4; sx++)
                {
                    const int dx = ((x * 4) + sx) - cx4;
                    const int dy = ((y * 4) + sy) - cy4;
                    const int d = (dx * dx) + (dy * dy);

                    inside += (d <= (r4 * r4)) ? 1 : 0;
                    core += (d <= ((r4 - 4) * (r4 - 4))) ? 1 : 0; /* one pixel in from the edge */
                }
            }
            if ((inside > 0) && (x >= 0) && (x < layer->surface.width))
            {
                const uint32_t lamp = mix(colour, LED_RING, core);

                row[x] = mix(lamp, row[x], inside);
            }
        }
    }
}

/* A line down the middle of a cell of the first row of the bar, in place of a "|" of the font:
 * one pixel of the font wide, the full height of the row, in the colour of the text. */
static void draw_bar_line(Layer *layer, int col, uint32_t colour)
{
    const int cell_w = LED_CELL_W * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;
    const int x0 = (col * cell_w) + ((cell_w - layer->look.scale_x) / 2);

    for (int y = 0; y < cell_h; y++)
    {
        uint32_t *row =
            (uint32_t *)((uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride));

        for (int x = x0; (x < (x0 + layer->look.scale_x)) && (x < layer->surface.width); x++)
        {
            row[x] = colour;
        }
    }
}

static void paint_bar(Window *w, uint32_t now_ms)
{
    char status[APP_STATUS_MAX + 1u];
    char text[BAR_BYTES];
    AppLeds leds;
    int lines[APP_STATUS_MAX];
    int line_count = 0;

    /* As wide as the bar is: parts that do not fit drop out (app_status). */
    app_status(&w->app, w->screen.lamps, &leds, w->bar.screen.cols, status, sizeof status);
    for (int i = 0; status[i] != '\0'; i++)
    {
        if (status[i] == '|')
        {
            status[i] = ' '; /* drawn as a line below */
            lines[line_count] = i;
            line_count++;
        }
    }
    (void)snprintf(text, sizeof text, "\x1b[1;1H\x1b[7m%-*s\x1b[2;1H\x1b[0m%s", w->bar.screen.cols,
                   status, BUTTONS_TEXT);
    paint_layer(&w->bar, text, strlen(text));
    for (int i = 0; i < line_count; i++)
    {
        /* the row is in reverse: its text has the colour of the background */
        draw_bar_line(&w->bar, lines[i], w->bar.look.background);
    }
    for (int i = 0; i < leds.count; i++)
    {
        if (leds.col[i] < w->bar.screen.cols)
        {
            draw_led(&w->bar, leds.col[i], leds.state[i], now_ms);
        }
    }
}

static void paint_menu(Window *w)
{
    App *app = &w->app;

    app_prepare_menu(app);
    paint_layer(
        &w->overlay, s_bytes,
        menu_draw(&app->menu, OVERLAY_ROWS, w->overlay.screen.cols, s_bytes, sizeof s_bytes));
    clear_around_box(&w->overlay);
}

/* Bring the pixels up to date. Returns false on a failure of SDL. */
/* The width in pixels of the window that the picture gets: SDL scales the picture by the
 * smaller of the two ratios of window to picture (SDL_RenderSetLogicalSize). 0 when not known. */
static int pixels_wide(const Window *w)
{
    const Layout l = layout_of(w);
    int out_w = 0;
    int out_h = 0;

    if ((SDL_GetRendererOutputSize(w->renderer, &out_w, &out_h) != 0) || (l.width <= 0) ||
        (l.height <= 0))
    {
        return 0;
    }
    return ((out_w * l.height) <= (out_h * l.width)) ? out_w : ((out_h * l.width) / l.height);
}

/* The surface and texture of the screen for a scale: room for 132 columns of a VT100 (8 x 20
 * cells) and 25 rows of a TDV (8 x 14), k times larger. False without memory or texture. */
static bool size_screen(Window *w, int k)
{
    if (w->texture != NULL)
    {
        SDL_DestroyTexture(w->texture);
        w->texture = NULL;
    }
    free(w->surface.pixels);
    w->surface = make_surface(RT_MAX_COLS * 8 * k, 25 * 20 * k);
    w->texture = (w->surface.pixels != NULL) ? make_texture(w->renderer, &w->surface) : NULL;
    if (w->texture != NULL)
    {
        /* Larger than the window by part of a pixel at most: mixed, not dropped. */
        (void)SDL_SetTextureScaleMode(w->texture,
                                      (k > 1) ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    }
    w->screen_k = k;
    memset(&w->painter, 0, sizeof w->painter);
    return w->texture != NULL;
}

/* The screen font of the settings (rom, truetype or a file) and the scale it is drawn at: with
 * TrueType the screen is drawn as many whole times larger as the window has room for, so the
 * letters are drawn at the pixels they are seen at; the ROM font stays at scale 1, for SDL to
 * make larger without blur. False when the surface can not be made. */
static bool use_screen_font(Window *w)
{
    const char *font = w->app.session.settings.font;

    if (strcmp(w->font, font) != 0)
    {
        w->screen_ttf = (screen_font_choose(font) == 1); /* a bad file: the ROM font */
        (void)snprintf(w->font, sizeof w->font, "%s", font);
        memset(&w->painter, 0, sizeof w->painter);
    }
    const Layout l = layout_of(w);
    const int wide = pixels_wide(w);
    int k = (w->screen_ttf && (l.screen_w > 0) && (wide > 0)) ? (wide / l.screen_w) : 1;

    k = (k < 1) ? 1 : ((k > 4) ? 4 : k); /* 4: a 132 column screen on a window of 4224 pixels */
    return (k == w->screen_k) || size_screen(w, k);
}

/* The question box of ask_user: the text wrapped in the box, then the answer (stars for a
 * password) and the keys that end it. Drawn as inverse rows, as the menu box, in the overlay. */
static void paint_question(Window *w, const char *text, const char *answer, bool hidden)
{
    const int width = w->overlay.screen.cols - 8; /* 4 columns of margin each side */
    char bytes[2048];
    size_t used = 0u;
    int row = 8;
    const char *at = text;

    while ((at != NULL) && (*at != '\0') && (row < 16))
    {
        int take = (int)strlen(at);

        if (take > (width - 2))
        {
            take = width - 2;
            while ((take > 0) && (at[take] != ' '))
            {
                take--; /* break at a blank */
            }
            take = (take > 0) ? take : (width - 2);
        }
        const int n = snprintf(bytes + used, sizeof bytes - used, "\x1b[%d;5H\x1b[7m %-*.*s ",
                               row++, width - 2, take, at);

        used += ((n > 0) && ((size_t)n < (sizeof bytes - used))) ? (size_t)n : 0u;
        at += take;
        at += (*at == ' ') ? 1 : 0;
    }
    char shown[128];
    size_t length = strlen(answer);

    length = (length < (sizeof shown - 1u)) ? length : (sizeof shown - 1u);
    for (size_t i = 0u; i < length; i++)
    {
        shown[i] = hidden ? '*' : answer[i];
    }
    shown[length] = '\0';
    const int n =
        snprintf(bytes + used, sizeof bytes - used,
                 "\x1b[%d;5H\x1b[7m %-*s \x1b[%d;5H\x1b[7m %-*.*s \x1b[%d;5H\x1b[7m %-*s ", row,
                 width - 2, "", row + 1, width - 2, width - 2, shown, row + 2, width - 2,
                 hidden ? "Return: send   Esc: none" : "Type yes and Return; Esc: no");

    used += ((n > 0) && ((size_t)n < (sizeof bytes - used))) ? (size_t)n : 0u;
    paint_layer(&w->overlay, bytes, used);
    clear_around_box(&w->overlay);
}

static bool update(Window *w, uint32_t now_ms);
static bool open_window(Window *w);
static bool present(Window *w);

/* The ask of rt_conn.h: SSH asks about an unknown host key, or for a password, while it
 * connects, and waits for the answer. A box over the screen with its own small event loop:
 * typed text goes into the answer, Backspace takes the last character (all bytes of it), Return
 * ends, Esc or closing the window gives no answer. An address on the command line connects
 * inside app_start, before the window is open: the window is opened here then. */
static int ask_user(void *ctx, RtConnAsk kind, const char *text, char *answer, size_t cap)
{
    Window *w = ctx;
    const bool hidden = (kind == RT_CONN_ASK_PASSWORD);
    size_t used = 0u;
    int result = -2; /* not answered yet */

    if ((answer == NULL) || (cap == 0u) || (text == NULL) ||
        ((w->renderer == NULL) && !open_window(w)))
    {
        return -1;
    }
    answer[0] = '\0';
    w->asking = true;
    while (result == -2)
    {
        SDL_Event e;

        paint_question(w, text, answer, hidden);
        if (!update(w, SDL_GetTicks()) ||
            (SDL_UpdateTexture(w->overlay.texture, NULL, w->overlay.surface.pixels,
                               (int)w->overlay.surface.stride) != 0) ||
            !present(w))
        {
            result = -1;
            break;
        }
        SDL_RenderPresent(w->renderer);
        while ((result == -2) && (SDL_WaitEventTimeout(&e, WAIT_MS) != 0))
        {
            if (e.type == SDL_QUIT)
            {
                result = -1;
            }
            else if ((e.type == SDL_TEXTINPUT) && ((used + strlen(e.text.text)) < cap))
            {
                memcpy(answer + used, e.text.text, strlen(e.text.text) + 1u);
                used += strlen(e.text.text);
            }
            else if (e.type == SDL_KEYDOWN)
            {
                const SDL_Keycode key = e.key.keysym.sym;

                if ((key == SDLK_RETURN) || (key == SDLK_KP_ENTER))
                {
                    result = 0;
                }
                else if (key == SDLK_ESCAPE)
                {
                    result = -1;
                }
                else if ((key == SDLK_BACKSPACE) && (used > 0u))
                {
                    do
                    {
                        used--; /* a UTF-8 character: back to its first byte */
                    } while ((used > 0u) && ((((uint8_t)answer[used]) & 0xC0u) == 0x80u));
                    answer[used] = '\0';
                }
                else
                {
                    /* other keys are not taken */
                }
            }
            else
            {
                /* other events wait until the answer is given */
            }
        }
    }
    w->asking = false;
    if (result != 0)
    {
        answer[0] = '\0';
    }
    return result;
}

static bool update(Window *w, uint32_t now_ms)
{
    App *app = &w->app;
    const RtCellFont cell_font = {screen_font_draw, NULL};
    bool ok = use_screen_font(w);
    const RtPaint job = {
        .selection = &w->selection, .now_ms = now_ms, .font = w->screen_ttf ? &cell_font : NULL};
    RtLook look = w->look;

    if (app->model_changed ||
        (memcmp(&w->colours, &app->session.settings.colours, sizeof w->colours) != 0))
    {
        /* another terminal or other colours: copy and draw all again */
        memset(&w->screen, 0, sizeof w->screen);
        memset(&w->painter, 0, sizeof w->painter);
        make_look(w);
        w->selection.on = false;
        app->model_changed = false;
    }
    (void)rt_term_copy(app->session.term, &w->screen);
    look.scale_x *= w->screen_k;
    look.scale_y *= w->screen_k;
    if (ok && (rt_render_paint(&w->painter, &w->screen, &look, &w->surface, &job) > 0))
    {
        ok = SDL_UpdateTexture(w->texture, NULL, w->surface.pixels, (int)w->surface.stride) == 0;
    }
    paint_bar(w, now_ms);
    ok = ok && (SDL_UpdateTexture(w->bar.texture, NULL, w->bar.surface.pixels,
                                  (int)w->bar.surface.stride) == 0);
    if (app->menu.open)
    {
        paint_menu(w);
        ok = ok && (SDL_UpdateTexture(w->overlay.texture, NULL, w->overlay.surface.pixels,
                                      (int)w->overlay.surface.stride) == 0);
    }
    /* The keys show the labels of the language and the lamps of the terminal: a change of
       either, or a blinking lamp, draws the keyboard again. */
    bool blink = false;

    for (int i = 0; i < RT_LAMPS; i++)
    {
        blink = blink || (w->screen.lamps[i] == RT_LAMP_BLINK);
    }
    w->keyboard_dirty = w->keyboard_dirty || blink ||
                        (w->keyboard.language != app->session.settings.language) ||
                        (memcmp(w->keyboard_lamps, w->screen.lamps, sizeof w->keyboard_lamps) != 0);
    /* No key-up for LIT_MS after the last key went down (Alt+Tab took it): all lit keys back. */
    if ((w->lit_until != 0u) && ((int32_t)(SDL_GetTicks() - w->lit_until) >= 0))
    {
        w->lit_until = 0u;
        w->lit_count = 0;
        rt_vkeyboard_light_none(&w->keyboard);
        w->keyboard_dirty = true;
    }
    if (w->keyboard_shown && (pixels_wide(w) > 0))
    {
        size_keyboard(w, pixels_wide(w));
    }
    if (w->keyboard_shown && w->keyboard_dirty)
    {
        w->keyboard.language = app->session.settings.language;
        memcpy(w->keyboard_lamps, w->screen.lamps, sizeof w->keyboard_lamps);
        const RtVkFont font = {w->ttf ? key_font_draw : NULL, NULL};

        ok = ok && (w->keyboard_texture != NULL) &&
             (rt_vk_render_font(&w->keyboard, w->screen.lamps, w->keyboard_percent, now_ms,
                                &w->keyboard_surface, &font) >= 0) &&
             (SDL_UpdateTexture(w->keyboard_texture, NULL, w->keyboard_surface.pixels,
                                (int)w->keyboard_surface.stride) == 0);
        w->keyboard_dirty = false;
    }
    app->menu_changed = false;
    return ok;
}

/* Put the parts in the window. Returns false on a failure of SDL. */
static bool present(Window *w)
{
    const Layout l = layout_of(w);
    const SDL_Rect screen_part = {0, 0, l.screen_w * w->screen_k, l.screen_h * w->screen_k};
    const SDL_Rect screen_at = {0, 0, l.screen_w, l.screen_h};
    const SDL_Rect bar_part = {
        0, 0, (l.width < w->bar.surface.width) ? l.width : w->bar.surface.width, l.bar_h};
    const SDL_Rect overlay_at = {(l.screen_w - w->overlay.surface.width) / 2,
                                 (l.screen_h - w->overlay.surface.height) / 2,
                                 w->overlay.surface.width, w->overlay.surface.height};
    const SDL_Rect bar_at = {0, l.screen_h, bar_part.w, l.bar_h};
    const SDL_Rect keys_at = {0, l.screen_h + l.bar_h, l.width, l.keys_h};

    if ((l.width != w->width) || (l.height != w->height))
    {
        /* The picture keeps its shape in a window of any size, scaled without blur. */
        if (SDL_RenderSetLogicalSize(w->renderer, l.width, l.height) != 0)
        {
            return false;
        }
        w->width = l.width;
        w->height = l.height;
    }
    return (SDL_RenderClear(w->renderer) == 0) &&
           (SDL_RenderCopy(w->renderer, w->texture, &screen_part, &screen_at) == 0) &&
           (!(w->app.menu.open || w->asking) ||
            (SDL_RenderCopy(w->renderer, w->overlay.texture, NULL, &overlay_at) == 0)) &&
           (SDL_RenderCopy(w->renderer, w->bar.texture, &bar_part, &bar_at) == 0) &&
           ((l.keys_h == 0) ||
            (SDL_RenderCopy(w->renderer, w->keyboard_texture, NULL, &keys_at) == 0));
}

static bool run(Window *w)
{
    bool ok = true;
    char title[RT_CONN_TEXT_MAX + 16u];
    RtConnStatus status;

    while (ok && !w->app.quit)
    {
        SDL_Event event;
        bool got = SDL_WaitEventTimeout(&event, WAIT_MS) != 0;

        while (got)
        {
            handle(w, &event);
            got = SDL_PollEvent(&event) != 0;
        }
        app_tick(&w->app, SDL_GetTicks64());
        session_status(&w->app.session, &status);
        (void)snprintf(title, sizeof title, "%s - %s", PROGRAM, status.text);
        SDL_SetWindowTitle(w->window, title);
        ok = update(w, SDL_GetTicks()) && present(w);
        SDL_RenderPresent(w->renderer);
    }
    return ok;
}

int main(int argc, char **argv)
{
    static Window w;
    AppOptions options;
    char error[APP_PATH_MAX + 64u];

    if (options_parse(argc, argv, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\nusage: %s %s\n", PROGRAM, error, PROGRAM, options_usage());
        return 2;
    }
    if (options.help || options.version)
    {
        (void)printf(options.help ? "usage: %s %s\n" : "%s %s\n", PROGRAM,
                     options.help ? options_usage()
                                  : APP_VERSION " (" APP_COMMIT ", " APP_BUILD_DATE ")");
        return 0;
    }
    w.app.text_from_window = true;     /* SDL gives the typed text, in the layout of the PC */
    app_set_ask(&w.app, ask_user, &w); /* before app_start: it may connect */
    if (app_start(&w.app, PROGRAM, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        return 1;
    }
    w.app.menu.has_colours = true; /* the menu shows its Colours page: this window draws them */
    if (error[0] != '\0')
    {
        (void)fprintf(stderr, "%s: %s; the line is left out\n", PROGRAM, error);
    }
    if (options.shot != NULL)
    {
        const bool shot = shoot(&w, options.shot);

        if (!shot)
        {
            (void)fprintf(stderr, "%s: --shot: %s can not be written\n", PROGRAM, options.shot);
        }
        app_stop(&w.app);
        return shot ? 0 : 1;
    }
    /* ask_user may have opened the window already, while app_start connected */
    const bool ok = ((w.renderer != NULL) || open_window(&w)) && run(&w);

    if (!ok)
    {
        (void)fprintf(stderr, "%s: SDL failed: %s\n", PROGRAM, SDL_GetError());
    }
    close_window(&w);
    app_stop(&w.app);
    return ok ? 0 : 1;
}
