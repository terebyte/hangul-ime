/* SPDX-License-Identifier: MIT */
#include "hangul.h"

#include <string.h>

/* Compatibility jamo code points */
#define J_G   0x3131 /* ㄱ */
#define J_GG  0x3132 /* ㄲ */
#define J_GS  0x3133 /* ㄳ */
#define J_N   0x3134 /* ㄴ */
#define J_NJ  0x3135 /* ㄵ */
#define J_NH  0x3136 /* ㄶ */
#define J_D   0x3137 /* ㄷ */
#define J_DD  0x3138 /* ㄸ */
#define J_R   0x3139 /* ㄹ */
#define J_RG  0x313A /* ㄺ */
#define J_RM  0x313B /* ㄻ */
#define J_RB  0x313C /* ㄼ */
#define J_RS  0x313D /* ㄽ */
#define J_RT  0x313E /* ㄾ */
#define J_RP  0x313F /* ㄿ */
#define J_RH  0x3140 /* ㅀ */
#define J_M   0x3141 /* ㅁ */
#define J_B   0x3142 /* ㅂ */
#define J_BB  0x3143 /* ㅃ */
#define J_BS  0x3144 /* ㅄ */
#define J_S   0x3145 /* ㅅ */
#define J_SS  0x3146 /* ㅆ */
#define J_NG  0x3147 /* ㅇ */
#define J_J   0x3148 /* ㅈ */
#define J_JJ  0x3149 /* ㅉ */
#define J_C   0x314A /* ㅊ */
#define J_K   0x314B /* ㅋ */
#define J_T   0x314C /* ㅌ */
#define J_P   0x314D /* ㅍ */
#define J_H   0x314E /* ㅎ */

#define V_FIRST 0x314F /* ㅏ */
#define V_LAST  0x3163 /* ㅣ */
#define V(n) (V_FIRST + (n))
/* vowel order: ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ */
#define V_A   V(0)
#define V_AE  V(1)
#define V_YA  V(2)
#define V_YAE V(3)
#define V_EO  V(4)
#define V_E   V(5)
#define V_YEO V(6)
#define V_YE  V(7)
#define V_O   V(8)
#define V_WA  V(9)
#define V_WAE V(10)
#define V_OE  V(11)
#define V_YO  V(12)
#define V_U   V(13)
#define V_WEO V(14)
#define V_WE  V(15)
#define V_WI  V(16)
#define V_YU  V(17)
#define V_EU  V(18)
#define V_UI  V(19)
#define V_I   V(20)

static const uint32_t CHO[19] = {
    J_G, J_GG, J_N, J_D, J_DD, J_R, J_M, J_B, J_BB, J_S,
    J_SS, J_NG, J_J, J_JJ, J_C, J_K, J_T, J_P, J_H,
};

/* index 0 means "no final"; entries start at index 1 */
static const uint32_t JONG[28] = {
    0, J_G, J_GG, J_GS, J_N, J_NJ, J_NH, J_D, J_R, J_RG,
    J_RM, J_RB, J_RS, J_RT, J_RP, J_RH, J_M, J_B, J_BS, J_S,
    J_SS, J_NG, J_J, J_C, J_K, J_T, J_P, J_H,
};

static const struct { uint32_t a, b, r; } VOWEL_PAIRS[] = {
    {V_O, V_A, V_WA}, {V_O, V_AE, V_WAE}, {V_O, V_I, V_OE},
    {V_U, V_EO, V_WEO}, {V_U, V_E, V_WE}, {V_U, V_I, V_WI},
    {V_EU, V_I, V_UI},
};

static const struct { uint32_t a, b, r; } FINAL_PAIRS[] = {
    {J_G, J_S, J_GS}, {J_N, J_J, J_NJ}, {J_N, J_H, J_NH},
    {J_R, J_G, J_RG}, {J_R, J_M, J_RM}, {J_R, J_B, J_RB},
    {J_R, J_S, J_RS}, {J_R, J_T, J_RT}, {J_R, J_P, J_RP},
    {J_R, J_H, J_RH}, {J_B, J_S, J_BS},
};

static int is_vowel(uint32_t j) { return j >= V_FIRST && j <= V_LAST; }

static int cho_index(uint32_t j)
{
    for (int i = 0; i < 19; i++)
        if (CHO[i] == j) return i;
    return -1;
}

static int jong_index(uint32_t j)
{
    for (int i = 1; i < 28; i++)
        if (JONG[i] == j) return i;
    return -1;
}

static uint32_t combine_vowel(uint32_t a, uint32_t b)
{
    for (size_t i = 0; i < sizeof(VOWEL_PAIRS) / sizeof(VOWEL_PAIRS[0]); i++)
        if (VOWEL_PAIRS[i].a == a && VOWEL_PAIRS[i].b == b) return VOWEL_PAIRS[i].r;
    return 0;
}

static uint32_t combine_final(uint32_t a, uint32_t b)
{
    for (size_t i = 0; i < sizeof(FINAL_PAIRS) / sizeof(FINAL_PAIRS[0]); i++)
        if (FINAL_PAIRS[i].a == a && FINAL_PAIRS[i].b == b) return FINAL_PAIRS[i].r;
    return 0;
}

static uint32_t render(const hg_syllable *s)
{
    if (s->cho && s->jung) {
        int c = cho_index(s->cho);
        int v = (int)(s->jung - V_FIRST);
        int f = s->jong ? jong_index(s->jong) : 0;
        return 0xAC00 + (uint32_t)((c * 21 + v) * 28 + f);
    }
    if (s->cho) return s->cho;
    if (s->jung) return s->jung;
    return 0;
}

static int is_empty(const hg_syllable *s)
{
    return !s->cho && !s->jung && !s->jong;
}

void hg_reset(hg_ctx *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
}

uint32_t hg_key_to_jamo(char key)
{
    switch (key) {
    case 'q': return J_B;   case 'Q': return J_BB;
    case 'w': return J_J;   case 'W': return J_JJ;
    case 'e': return J_D;   case 'E': return J_DD;
    case 'r': return J_G;   case 'R': return J_GG;
    case 't': return J_S;   case 'T': return J_SS;
    case 'y': case 'Y': return V_YO;
    case 'u': case 'U': return V_YEO;
    case 'i': case 'I': return V_YA;
    case 'o': return V_AE;  case 'O': return V_YAE;
    case 'p': return V_E;   case 'P': return V_YE;
    case 'a': case 'A': return J_M;
    case 's': case 'S': return J_N;
    case 'd': case 'D': return J_NG;
    case 'f': case 'F': return J_R;
    case 'g': case 'G': return J_H;
    case 'h': case 'H': return V_O;
    case 'j': case 'J': return V_EO;
    case 'k': case 'K': return V_A;
    case 'l': case 'L': return V_I;
    case 'z': case 'Z': return J_K;
    case 'x': case 'X': return J_T;
    case 'c': case 'C': return J_C;
    case 'v': case 'V': return J_P;
    case 'b': case 'B': return V_YU;
    case 'n': case 'N': return V_U;
    case 'm': case 'M': return V_EU;
    default: return 0;
    }
}

/* Replaces the current syllable, remembering the previous one for backspace. */
static void step(hg_ctx *ctx, hg_syllable next)
{
    if (ctx->depth < HG_HISTORY_MAX)
        ctx->history[ctx->depth++] = ctx->cur;
    ctx->cur = next;
}

static void feed_jamo(hg_ctx *ctx, uint32_t j);

/* Commits the current syllable and starts a new one from the given jamo. */
static void restart(hg_ctx *ctx, uint32_t *commit, const hg_syllable *finished,
                    uint32_t j1, uint32_t j2)
{
    *commit = render(finished);
    hg_reset(ctx);
    if (j1) feed_jamo(ctx, j1);
    if (j2) feed_jamo(ctx, j2);
}

static void feed_jamo_commit(hg_ctx *ctx, uint32_t j, uint32_t *commit)
{
    hg_syllable s = ctx->cur;

    if (!is_vowel(j)) {
        if (is_empty(&s)) {
            s.cho = j;
            step(ctx, s);
        } else if (s.cho && s.jung && !s.jong) {
            if (jong_index(j) > 0) {
                s.jong = j;
                step(ctx, s);
            } else {
                restart(ctx, commit, &ctx->cur, j, 0);
            }
        } else if (s.jong && !s.jong_first) {
            uint32_t c = combine_final(s.jong, j);
            if (c) {
                s.jong_first = s.jong;
                s.jong = c;
                step(ctx, s);
            } else {
                restart(ctx, commit, &ctx->cur, j, 0);
            }
        } else {
            /* consonant only, vowel only, or compound final already */
            restart(ctx, commit, &ctx->cur, j, 0);
        }
        return;
    }

    /* vowel */
    if (is_empty(&s) || (s.cho && !s.jung)) {
        s.jung = j;
        step(ctx, s);
    } else if (s.jung && !s.jong) {
        uint32_t c = combine_vowel(s.jung, j);
        if (c) {
            s.jung = c;
            step(ctx, s);
        } else {
            restart(ctx, commit, &ctx->cur, j, 0);
        }
    } else if (s.jong) {
        /* the final consonant moves to the next syllable */
        hg_syllable finished = s;
        uint32_t moved;
        if (s.jong_first) {
            finished.jong = s.jong_first;
            finished.jong_first = 0;
            moved = 0;
            /* second part of the compound final */
            for (size_t i = 0; i < sizeof(FINAL_PAIRS) / sizeof(FINAL_PAIRS[0]); i++)
                if (FINAL_PAIRS[i].r == s.jong && FINAL_PAIRS[i].a == s.jong_first)
                    moved = FINAL_PAIRS[i].b;
        } else {
            finished.jong = 0;
            moved = s.jong;
        }
        restart(ctx, commit, &finished, moved, j);
    }
}

static void feed_jamo(hg_ctx *ctx, uint32_t j)
{
    uint32_t ignored = 0;
    feed_jamo_commit(ctx, j, &ignored);
}

int hg_feed(hg_ctx *ctx, char key, uint32_t *commit)
{
    uint32_t j = hg_key_to_jamo(key);
    *commit = 0;
    if (!j) return 0;
    feed_jamo_commit(ctx, j, commit);
    return 1;
}

uint32_t hg_preedit(const hg_ctx *ctx)
{
    return render(&ctx->cur);
}

int hg_backspace(hg_ctx *ctx)
{
    if (is_empty(&ctx->cur)) return 0;
    if (ctx->depth > 0) {
        ctx->cur = ctx->history[--ctx->depth];
    } else {
        memset(&ctx->cur, 0, sizeof(ctx->cur));
    }
    return 1;
}

uint32_t hg_flush(hg_ctx *ctx)
{
    uint32_t c = render(&ctx->cur);
    hg_reset(ctx);
    return c;
}
