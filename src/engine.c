/* SPDX-License-Identifier: MIT */
#include "engine.h"

#include <string.h>

void ch_engine_init(ch_engine *e, ch_toggle toggle, int start_korean)
{
    memset(e, 0, sizeof(*e));
    e->toggle = toggle;
    e->korean = start_korean ? 1 : 0;
    hg_reset(&e->hg);
}

char ch_letter_for_code(uint32_t code)
{
    static const char row1[] = "qwertyuiop"; /* 16..25 */
    static const char row2[] = "asdfghjkl";  /* 30..38 */
    static const char row3[] = "zxcvbnm";    /* 44..50 */
    if (code >= 16 && code <= 25) return row1[code - 16];
    if (code >= 30 && code <= 38) return row2[code - 30];
    if (code >= 44 && code <= 50) return row3[code - 44];
    return 0;
}

static int is_modifier(uint32_t code)
{
    switch (code) {
    case CH_KEY_LEFTCTRL: case CH_KEY_RIGHTCTRL:
    case CH_KEY_LEFTSHIFT: case CH_KEY_RIGHTSHIFT:
    case CH_KEY_LEFTALT: case CH_KEY_RIGHTALT:
    case CH_KEY_LEFTMETA: case CH_KEY_RIGHTMETA:
    case CH_KEY_CAPSLOCK: case CH_KEY_FN:
        return 1;
    default:
        return 0;
    }
}

static void track_modifier(ch_engine *e, uint32_t code, int pressed)
{
    switch (code) {
    case CH_KEY_LEFTSHIFT: case CH_KEY_RIGHTSHIFT: e->shift_down = pressed; break;
    case CH_KEY_LEFTCTRL: case CH_KEY_RIGHTCTRL: e->ctrl_down = pressed; break;
    case CH_KEY_LEFTALT: case CH_KEY_RIGHTALT: e->alt_down = pressed; break;
    case CH_KEY_FN: e->fn_down = pressed; break;
    default: break;
    }
}

static void push(ch_vkey *out, int *n, uint32_t code, int pressed, uint32_t text)
{
    if (*n >= CH_VKEY_MAX) return;
    out[*n].code = code;
    out[*n].pressed = pressed;
    out[*n].text = text;
    (*n)++;
}

static void push_backspace(ch_vkey *out, int *n)
{
    push(out, n, CH_KEY_BACKSPACE, 1, 0);
    push(out, n, CH_KEY_BACKSPACE, 0, 0);
}

static void push_text(ch_vkey *out, int *n, uint32_t cp)
{
    if (cp) push(out, n, CH_TEXT_CARRIER_KEY, 1, cp);
}

/* The screen shows `shown` (or nothing). Make it show commit + preedit. */
static void emit_update(uint32_t shown, uint32_t commit, uint32_t preedit,
                        ch_vkey *out, int *n)
{
    if (shown && commit == shown) {
        push_text(out, n, preedit);
        return;
    }
    if (shown) push_backspace(out, n);
    push_text(out, n, commit);
    push_text(out, n, preedit);
}

ch_verdict ch_engine_key(ch_engine *e, uint32_t code, int pressed, ch_mods extra,
                         ch_vkey *out, int *n_out)
{
    *n_out = 0;
    if (code >= CH_KEY_MAX) return CH_PASS;

    if (!pressed) {
        track_modifier(e, code, 0);
        if (e->consumed[code]) {
            e->consumed[code] = 0;
            return CH_SWALLOW;
        }
        return CH_PASS;
    }

    if (is_modifier(code)) {
        track_modifier(e, code, 1);
        return CH_PASS;
    }

    const int shift = e->shift_down || extra.shift;
    const int ctrl = e->ctrl_down || extra.ctrl;
    const int alt = e->alt_down || extra.alt;

    if (code == CH_KEY_SPACE) {
        const int toggle = (e->toggle == CH_TOGGLE_CTRL_SPACE) ? ctrl : shift;
        if (toggle) {
            hg_flush(&e->hg);
            e->korean = !e->korean;
            e->consumed[code] = 1;
            return CH_SWALLOW;
        }
    }

    if (!e->korean) return CH_PASS;

    if (ctrl || alt || e->fn_down) {
        hg_flush(&e->hg);
        return CH_PASS;
    }

    char letter = ch_letter_for_code(code);
    if (letter) {
        if (shift) letter = (char)(letter - 'a' + 'A');
        uint32_t shown = hg_preedit(&e->hg);
        uint32_t commit = 0;
        hg_feed(&e->hg, letter, &commit);
        emit_update(shown, commit, hg_preedit(&e->hg), out, n_out);
        e->consumed[code] = 1;
        return CH_REPLACE;
    }

    if (code == CH_KEY_BACKSPACE && hg_preedit(&e->hg)) {
        hg_backspace(&e->hg);
        push_backspace(out, n_out);
        push_text(out, n_out, hg_preedit(&e->hg));
        e->consumed[code] = 1;
        return CH_REPLACE;
    }

    /* any other key ends composition; the composed character stays as typed */
    hg_flush(&e->hg);
    return CH_PASS;
}
