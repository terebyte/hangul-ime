/* SPDX-License-Identifier: MIT
 *
 * Drives the engine with physical key presses and applies its output to a
 * simulated text field, the way an APPLaunch text box would.
 */
#include "../src/engine.h"

#include <stdio.h>
#include <string.h>

static int failures;

typedef struct {
    uint32_t text[256];
    int len;
} field;

static void field_apply_code(field *f, uint32_t code, int pressed, int shift)
{
    if (!pressed) return;
    if (code == CH_KEY_BACKSPACE) {
        if (f->len > 0) f->len--;
        return;
    }
    if (code == CH_KEY_SPACE) { f->text[f->len++] = ' '; return; }
    char letter = ch_letter_for_code(code);
    if (letter) f->text[f->len++] = (uint32_t)(shift ? letter - 'a' + 'A' : letter);
}

static uint32_t code_for_letter(char c)
{
    char lower = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    for (uint32_t code = 0; code < 64; code++)
        if (ch_letter_for_code(code) == lower) return code;
    return 0;
}

static void key(ch_engine *e, field *f, uint32_t code, int pressed)
{
    ch_vkey out[CH_VKEY_MAX];
    int n = 0;
    ch_mods extra = {0, 0, 0};
    ch_verdict v = ch_engine_key(e, code, pressed, extra, out, &n);
    if (v == CH_PASS) {
        field_apply_code(f, code, pressed, e->shift_down);
    } else if (v == CH_REPLACE) {
        for (int i = 0; i < n; i++) {
            if (out[i].text) {
                if (out[i].pressed) f->text[f->len++] = out[i].text;
            } else {
                field_apply_code(f, out[i].code, out[i].pressed, 0);
            }
        }
    }
}

static void tap(ch_engine *e, field *f, uint32_t code)
{
    key(e, f, code, 1);
    key(e, f, code, 0);
}

/* Types ASCII keys. '<' is backspace, ' ' is space, uppercase uses shift,
 * '^' is the Ctrl+Space toggle. */
static void type(ch_engine *e, field *f, const char *keys)
{
    for (const char *p = keys; *p; p++) {
        if (*p == '<') { tap(e, f, CH_KEY_BACKSPACE); continue; }
        if (*p == ' ') { tap(e, f, CH_KEY_SPACE); continue; }
        if (*p == '^') {
            key(e, f, CH_KEY_LEFTCTRL, 1);
            tap(e, f, CH_KEY_SPACE);
            key(e, f, CH_KEY_LEFTCTRL, 0);
            continue;
        }
        int upper = (*p >= 'A' && *p <= 'Z');
        if (upper) key(e, f, CH_KEY_LEFTSHIFT, 1);
        tap(e, f, code_for_letter(*p));
        if (upper) key(e, f, CH_KEY_LEFTSHIFT, 0);
    }
}

static void to_utf8(const field *f, char *buf, size_t size)
{
    size_t o = 0;
    for (int i = 0; i < f->len && o + 4 < size; i++) {
        uint32_t c = f->text[i];
        if (c < 0x80) {
            buf[o++] = (char)c;
        } else if (c < 0x800) {
            buf[o++] = (char)(0xC0 | (c >> 6));
            buf[o++] = (char)(0x80 | (c & 0x3F));
        } else {
            buf[o++] = (char)(0xE0 | (c >> 12));
            buf[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            buf[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    buf[o] = '\0';
}

static void expect(const char *keys, const char *want, int start_korean)
{
    ch_engine e;
    field f = {{0}, 0};
    ch_engine_init(&e, CH_TOGGLE_CTRL_SPACE, start_korean);
    type(&e, &f, keys);
    char got[1024];
    to_utf8(&f, got, sizeof(got));
    if (strcmp(got, want) != 0) {
        failures++;
        printf("FAIL keys=\"%s\" want=\"%s\" got=\"%s\"\n", keys, want, got);
    }
}

int main(void)
{
    /* basic syllables */
    expect("gksrmf", "한글", 1);
    expect("dkssudgktpdy", "안녕하세요", 1);
    expect("rkqt", "값", 1);
    /* final consonant moves to the next syllable */
    expect("rkrk", "가가", 1);
    expect("dlfrdj", "읽어", 1);
    expect("rkqtdl", "값이", 1);
    /* compound vowels */
    expect("rhkdhl", "과외", 1);
    expect("dml", "의", 1);
    expect("dnjs", "원", 1);
    /* shift: double consonants and vowels */
    expect("Tkfkd", "싸랑", 1);
    expect("tkfkd", "사랑", 1);
    expect("Rk", "까", 1);
    expect("dO", "얘", 1);
    /* lone jamo */
    expect("rr", "ㄱㄱ", 1);
    expect("kk", "ㅏㅏ", 1);
    expect("zzz", "ㅋㅋㅋ", 1);
    /* backspace undoes one jamo while composing */
    expect("gks<", "하", 1);
    expect("gks<<", "ㅎ", 1);
    expect("gks<<<", "", 1);
    expect("rhk<", "고", 1);
    expect("dlfr<", "일", 1);
    /* backspace after composition ends deletes a whole character */
    expect("gks <", "한", 1);
    expect("gksrmf<<", "한ㄱ", 1);
    expect("gksrmf<<<", "한", 1);
    expect("gksrmf<<<<", "", 1);
    /* space ends composition */
    expect("gks rmf", "한 글", 1);
    /* toggle */
    expect("hi^gks", "hi한", 0);
    expect("gks^hi", "한hi", 1);
    expect("hello", "hello", 0);

    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
