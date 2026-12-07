/* SPDX-License-Identifier: MIT
 *
 * Dubeolsik (2-set) Hangul composition automaton.
 * Pure C, no dependencies. Characters are Unicode code points.
 */
#ifndef HANGUL_IME_HANGUL_H
#define HANGUL_IME_HANGUL_H

#include <stdint.h>

#define HG_HISTORY_MAX 8

typedef struct {
    uint32_t cho;        /* compatibility jamo (U+3131..) or 0 */
    uint32_t jung;       /* compatibility jamo (U+314F..) or 0 */
    uint32_t jong;       /* compatibility jamo or 0 */
    uint32_t jong_first; /* first part when jong is a compound final, else 0 */
} hg_syllable;

typedef struct {
    hg_syllable cur;
    hg_syllable history[HG_HISTORY_MAX];
    int depth;
} hg_ctx;

void hg_reset(hg_ctx *ctx);

/* Maps an ASCII key (a-z, A-Z) to a compatibility jamo on the dubeolsik
 * layout. Returns 0 when the key is not a jamo key. */
uint32_t hg_key_to_jamo(char key);

/* Feeds one ASCII key. Returns 1 when the key was a jamo key and consumed.
 * *commit receives a finished character (0 if none). */
int hg_feed(hg_ctx *ctx, char key, uint32_t *commit);

/* Current composing character, 0 if nothing is being composed. */
uint32_t hg_preedit(const hg_ctx *ctx);

/* Undoes the last jamo of the composing character.
 * Returns 1 when there was something to undo. */
int hg_backspace(hg_ctx *ctx);

/* Ends composition. Returns the character that was composing (or 0). */
uint32_t hg_flush(hg_ctx *ctx);

#endif
