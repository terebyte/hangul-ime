/* SPDX-License-Identifier: MIT
 *
 * LD_PRELOAD bridge for APPLaunch and the apps it starts.
 *
 * The keyboard thread of cp0_lvgl reads keys with
 *   libinput_get_event -> get_type -> get_keyboard_event -> get_key
 *   -> get_key_state -> process_key (xkbcommon) -> libinput_event_destroy
 * This file wraps those public libinput/xkbcommon functions only:
 *  - a physical key can be dropped, or replaced by a short list of virtual
 *    key events (the real event object is reused until the list is drained);
 *  - a virtual event that carries a Hangul character makes xkbcommon report
 *    that character for CH_TEXT_CARRIER_KEY.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "engine.h"

#define EXPORT __attribute__((visibility("default")))

struct libinput;
struct libinput_event;
struct libinput_event_keyboard;
struct xkb_state;
struct xkb_keymap;
struct xkb_rule_names;
typedef uint32_t xkb_keycode_t;
typedef uint32_t xkb_keysym_t;

#define LIBINPUT_EVENT_KEYBOARD_KEY 300
#define XKB_STATE_MODS_EFFECTIVE (1 << 3)
#define EVDEV_OFFSET 8

/* ---- real functions ---------------------------------------------------- */

static struct libinput_event *(*real_get_event)(struct libinput *);
static void (*real_event_destroy)(struct libinput_event *);
static int (*real_get_type)(struct libinput_event *);
static struct libinput_event_keyboard *(*real_get_keyboard_event)(struct libinput_event *);
static uint32_t (*real_get_key)(struct libinput_event_keyboard *);
static int (*real_get_key_state)(struct libinput_event_keyboard *);

static struct xkb_state *(*real_xkb_state_new)(struct xkb_keymap *);
static int (*real_xkb_get_syms)(struct xkb_state *, xkb_keycode_t, const xkb_keysym_t **);
static xkb_keysym_t (*real_xkb_get_one_sym)(struct xkb_state *, xkb_keycode_t);
static int (*real_xkb_get_utf8)(struct xkb_state *, xkb_keycode_t, char *, size_t);
static uint32_t (*real_xkb_get_utf32)(struct xkb_state *, xkb_keycode_t);
static int (*real_xkb_key_repeats)(struct xkb_keymap *, xkb_keycode_t);
static int (*real_xkb_mod_name_is_active)(struct xkb_state *, const char *, int);

#define RESOLVE(var, name) \
    do { if (!(var)) *(void **)(&(var)) = dlsym(RTLD_NEXT, name); } while (0)

/* ---- state (keyboard thread only) -------------------------------------- */

static ch_engine engine;
static int engine_ready;
static time_t config_mtime = -1;

static struct libinput_event *held;     /* real event reused for virtual ones */
static ch_vkey queue[CH_VKEY_MAX];
static int queue_len, queue_pos;
static int virtual_active;              /* the event being processed is virtual */
static ch_vkey current;

static struct xkb_state *kbd_state;     /* latest xkb_state created */

static void config_path(char *buf, size_t size)
{
    const char *home = getenv("HOME");
    snprintf(buf, size, "%s/.config/hangul-ime/config", home ? home : "");
}

/* config file: lines "toggle=ctrl+space|shift+space", "start=en|ko" */
static void load_config(int force)
{
    char path[512];
    config_path(path, sizeof(path));
    struct stat st;
    time_t mtime = (stat(path, &st) == 0) ? st.st_mtime : 0;
    if (!force && mtime == config_mtime) return;
    config_mtime = mtime;

    ch_toggle toggle = CH_TOGGLE_CTRL_SPACE;
    int start_korean = 0;
    FILE *f = fopen(path, "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "toggle=shift+space", 18) == 0) toggle = CH_TOGGLE_SHIFT_SPACE;
            if (strncmp(line, "toggle=ctrl+space", 17) == 0) toggle = CH_TOGGLE_CTRL_SPACE;
            if (strncmp(line, "start=ko", 8) == 0) start_korean = 1;
            if (strncmp(line, "start=en", 8) == 0) start_korean = 0;
        }
        fclose(f);
    }
    if (!engine_ready) {
        ch_engine_init(&engine, toggle, start_korean);
        engine_ready = 1;
    } else {
        engine.toggle = toggle;
    }
}

static ch_mods xkb_mods(void)
{
    ch_mods m = {0, 0, 0};
    RESOLVE(real_xkb_mod_name_is_active, "xkb_state_mod_name_is_active");
    if (kbd_state && real_xkb_mod_name_is_active) {
        m.shift = real_xkb_mod_name_is_active(kbd_state, "Shift", XKB_STATE_MODS_EFFECTIVE) > 0;
        m.ctrl = real_xkb_mod_name_is_active(kbd_state, "Control", XKB_STATE_MODS_EFFECTIVE) > 0;
        m.alt = real_xkb_mod_name_is_active(kbd_state, "Mod1", XKB_STATE_MODS_EFFECTIVE) > 0;
    }
    return m;
}

static void resolve_libinput(void)
{
    RESOLVE(real_get_event, "libinput_get_event");
    RESOLVE(real_event_destroy, "libinput_event_destroy");
    RESOLVE(real_get_type, "libinput_event_get_type");
    RESOLVE(real_get_keyboard_event, "libinput_event_get_keyboard_event");
    RESOLVE(real_get_key, "libinput_event_keyboard_get_key");
    RESOLVE(real_get_key_state, "libinput_event_keyboard_get_key_state");
}

/* ---- libinput wrappers ------------------------------------------------- */

EXPORT struct libinput_event *libinput_get_event(struct libinput *li)
{
    resolve_libinput();
    for (;;) {
        if (queue_pos < queue_len) {
            current = queue[queue_pos++];
            virtual_active = 1;
            return held;
        }
        virtual_active = 0;
        if (held) {
            real_event_destroy(held);
            held = NULL;
        }

        struct libinput_event *ev = real_get_event(li);
        if (!ev) return NULL;
        if (real_get_type(ev) != LIBINPUT_EVENT_KEYBOARD_KEY) return ev;

        struct libinput_event_keyboard *kev = real_get_keyboard_event(ev);
        uint32_t code = real_get_key(kev);
        int pressed = real_get_key_state(kev) == 1;

        load_config(0);
        int n = 0;
        const int was_korean = engine.korean;
        ch_verdict v = ch_engine_key(&engine, code, pressed, xkb_mods(), queue, &n);
        if (engine.korean != was_korean)
            fprintf(stderr, "[hangul-ime] mode=%s\n", engine.korean ? "ko" : "en");
        if (v == CH_PASS) return ev;
        if (v == CH_REPLACE && n > 0) {
            /* keep the real keyboard event alive as the carrier object */
            held = ev;
            queue_len = n;
            queue_pos = 0;
            continue;
        }
        real_event_destroy(ev);
    }
}

EXPORT void libinput_event_destroy(struct libinput_event *ev)
{
    resolve_libinput();
    if (ev && ev == held) return; /* freed once the virtual list is drained */
    real_event_destroy(ev);
}

EXPORT uint32_t libinput_event_keyboard_get_key(struct libinput_event_keyboard *kev)
{
    resolve_libinput();
    if (virtual_active && held && kev == real_get_keyboard_event(held))
        return current.code;
    return real_get_key(kev);
}

EXPORT int libinput_event_keyboard_get_key_state(struct libinput_event_keyboard *kev)
{
    resolve_libinput();
    if (virtual_active && held && kev == real_get_keyboard_event(held))
        return current.pressed ? 1 : 0;
    return real_get_key_state(kev);
}

/* ---- xkbcommon wrappers ------------------------------------------------ */

static int carrying_text(xkb_keycode_t keycode)
{
    return virtual_active && current.text &&
           keycode == CH_TEXT_CARRIER_KEY + EVDEV_OFFSET;
}

static xkb_keysym_t text_keysym(void)
{
    return 0x01000000u | current.text; /* Unicode keysym */
}

EXPORT struct xkb_state *xkb_state_new(struct xkb_keymap *keymap)
{
    RESOLVE(real_xkb_state_new, "xkb_state_new");
    struct xkb_state *s = real_xkb_state_new(keymap);
    kbd_state = s;
    return s;
}

EXPORT int xkb_state_key_get_syms(struct xkb_state *state, xkb_keycode_t key,
                                  const xkb_keysym_t **syms_out)
{
    RESOLVE(real_xkb_get_syms, "xkb_state_key_get_syms");
    if (carrying_text(key)) {
        static xkb_keysym_t sym;
        sym = text_keysym();
        *syms_out = &sym;
        return 1;
    }
    return real_xkb_get_syms(state, key, syms_out);
}

EXPORT xkb_keysym_t xkb_state_key_get_one_sym(struct xkb_state *state, xkb_keycode_t key)
{
    RESOLVE(real_xkb_get_one_sym, "xkb_state_key_get_one_sym");
    if (carrying_text(key)) return text_keysym();
    return real_xkb_get_one_sym(state, key);
}

static int encode_utf8(uint32_t c, char *buf, size_t size)
{
    if (c < 0x80 && size >= 2) { buf[0] = (char)c; buf[1] = 0; return 1; }
    if (c < 0x800 && size >= 3) {
        buf[0] = (char)(0xC0 | (c >> 6)); buf[1] = (char)(0x80 | (c & 0x3F));
        buf[2] = 0; return 2;
    }
    if (c < 0x10000 && size >= 4) {
        buf[0] = (char)(0xE0 | (c >> 12)); buf[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        buf[2] = (char)(0x80 | (c & 0x3F)); buf[3] = 0; return 3;
    }
    if (size) buf[0] = 0;
    return 0;
}

EXPORT int xkb_state_key_get_utf8(struct xkb_state *state, xkb_keycode_t key,
                                  char *buffer, size_t size)
{
    RESOLVE(real_xkb_get_utf8, "xkb_state_key_get_utf8");
    if (carrying_text(key)) return encode_utf8(current.text, buffer, size);
    return real_xkb_get_utf8(state, key, buffer, size);
}

EXPORT uint32_t xkb_state_key_get_utf32(struct xkb_state *state, xkb_keycode_t key)
{
    RESOLVE(real_xkb_get_utf32, "xkb_state_key_get_utf32");
    if (carrying_text(key)) return current.text;
    return real_xkb_get_utf32(state, key);
}

EXPORT int xkb_keymap_key_repeats(struct xkb_keymap *keymap, xkb_keycode_t key)
{
    RESOLVE(real_xkb_key_repeats, "xkb_keymap_key_repeats");
    if (carrying_text(key)) return 0; /* a carried character never repeats */
    return real_xkb_key_repeats(keymap, key);
}
