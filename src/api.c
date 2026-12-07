/* SPDX-License-Identifier: MIT
 *
 * Small C API over the key engine, for the settings app's practice box
 * (Python ctypes). It runs the same engine the LD_PRELOAD bridge uses, so
 * practice typing behaves like typing in a real app.
 */
#include <stdlib.h>

#include "engine.h"

#define EXPORT __attribute__((visibility("default")))

EXPORT void *hangul_ime_new(int toggle, int start_korean)
{
    ch_engine *e = malloc(sizeof(*e));
    if (e) ch_engine_init(e, toggle ? CH_TOGGLE_SHIFT_SPACE : CH_TOGGLE_CTRL_SPACE, start_korean);
    return e;
}

EXPORT void hangul_ime_free(void *e)
{
    free(e);
}

EXPORT void hangul_ime_set_toggle(void *e, int toggle)
{
    ((ch_engine *)e)->toggle = toggle ? CH_TOGGLE_SHIFT_SPACE : CH_TOGGLE_CTRL_SPACE;
}

EXPORT int hangul_ime_korean(void *e)
{
    return ((ch_engine *)e)->korean;
}

/* Returns a ch_verdict. out must hold CH_VKEY_MAX entries. */
EXPORT int hangul_ime_key(void *e, unsigned code, int pressed, ch_vkey *out, int *n_out)
{
    ch_mods none = {0, 0, 0};
    *n_out = 0;
    return ch_engine_key(e, code, pressed, none, out, n_out);
}
