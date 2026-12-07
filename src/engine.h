/* SPDX-License-Identifier: MIT
 *
 * Key decision logic, independent of libinput and xkbcommon so it can be
 * tested on any host. Key codes are Linux evdev codes.
 */
#ifndef HANGUL_IME_ENGINE_H
#define HANGUL_IME_ENGINE_H

#include <stdint.h>

#include "hangul.h"

/* Linux evdev codes used here (from linux/input-event-codes.h) */
#define CH_KEY_BACKSPACE  14
#define CH_KEY_LEFTCTRL   29
#define CH_KEY_LEFTSHIFT  42
#define CH_KEY_RIGHTSHIFT 54
#define CH_KEY_LEFTALT    56
#define CH_KEY_SPACE      57
#define CH_KEY_CAPSLOCK   58
#define CH_KEY_RIGHTCTRL  97
#define CH_KEY_RIGHTALT   100
#define CH_KEY_LEFTMETA   125
#define CH_KEY_RIGHTMETA  126
#define CH_KEY_FN         0x1d0
#define CH_KEY_MAX        0x300

/* Key code used to carry a Hangul character to the application.
 * KEY_B: an ordinary letter that no ZClaw shortcut uses. */
#define CH_TEXT_CARRIER_KEY 48

typedef enum {
    CH_TOGGLE_CTRL_SPACE = 0,
    CH_TOGGLE_SHIFT_SPACE = 1,
} ch_toggle;

typedef enum {
    CH_PASS,    /* deliver the physical event unchanged */
    CH_SWALLOW, /* drop the physical event */
    CH_REPLACE, /* drop it and deliver the virtual events instead */
} ch_verdict;

/* A virtual key event. When text != 0 the event is a press of
 * CH_TEXT_CARRIER_KEY whose character must read as `text`. */
typedef struct {
    uint32_t code;
    int pressed;
    uint32_t text;
} ch_vkey;

#define CH_VKEY_MAX 8

typedef struct {
    int shift, ctrl, alt; /* modifier state known outside the engine (xkb) */
} ch_mods;

typedef struct {
    int korean;
    ch_toggle toggle;
    hg_ctx hg;
    int shift_down, ctrl_down, alt_down, fn_down;
    uint8_t consumed[CH_KEY_MAX]; /* press was replaced; drop its release */
} ch_engine;

void ch_engine_init(ch_engine *e, ch_toggle toggle, int start_korean);

ch_verdict ch_engine_key(ch_engine *e, uint32_t code, int pressed, ch_mods extra,
                         ch_vkey *out, int *n_out);

/* lowercase ASCII letter for an evdev letter key, 0 otherwise */
char ch_letter_for_code(uint32_t code);

#endif
