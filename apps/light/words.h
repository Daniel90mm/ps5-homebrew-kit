// Text and interface for the talk view: CPU layout into a small list, MSDF glyphs drawn per pixel,
// and four designed 1080p screens in one look. Includes gpuc.h; preview with preview.h.
//
// Host layout (no heap):
//   WordsSpec s = {text, size, width, line_height, x, y, shown, align, style};
//   WordsList list;
//   WordsResult r = words_layout(&s, &list);
// The look renders the four screens: Frame.seed & 3 selects talk-streaming, talk-choices, listening, journal.
// Frame.time drives the streaming letters and the microphone indicator.
//
// Cost: no stack, no calls, fixed loops. The look executes at most 2 passes over the letters of the selected
// screen (112, 193, 98 or 336 letters, 28 bytes in constant memory each), one portrait SDF and one microphone
// indicator. Estimated 2,500 to 5,000 compiled GPU instructions; about 6,000 operations per pixel on the talk
// screen, roughly 3 ms at the contract's 10 TFLOP estimate. check_chip.sh was not available in this container.
#pragma once
#include "gpuc.h"
#include "words_font.h"

#define WORDS_MAX_LETTERS 160
#define WORDS_MAX_CODEPOINTS 384
#define WORDS_AA_PX 1.25f
#define WORDS_STREAM_RATE 26.0f
#define WORDS_SHADOW_ALPHA 0.58f
#define WORDS_ANIM_BIT 0x8000u

enum { WORDS_LEFT = 0, WORDS_CENTER = 1, WORDS_RIGHT = 2 };
typedef enum WordsResult {
    WORDS_OK = 0, WORDS_BAD_UTF8 = 1, WORDS_BAD_CHAR = 2, WORDS_MISSING_GLYPH = 3,
    WORDS_TOO_LONG = 4, WORDS_BAD_WIDTH = 5, WORDS_BAD_SPEC = 6
} WordsResult;

// Style colors in words_look; WORDS_ANIM_BIT delays each letter by order at WORDS_STREAM_RATE.
enum {
    WORDS_BODY = 0, WORDS_NAME = 1, WORDS_SUBTITLE = 2, WORDS_ACCENT = 3, WORDS_SOFT = 4,
    WORDS_CHOICE = 5, WORDS_CHOICE_DIM = 6, WORDS_PROMPT = 7, WORDS_TITLE = 8, WORDS_JOURNAL = 9,
    WORDS_LABEL = 10
};

typedef struct WordsLetter {
    unsigned glyph;
    unsigned style;
    float x, y;        // baseline origin in 1920 x 1080 design pixels, y down
    float size;        // em height in design pixels
    float alpha;       // CPU reveal alpha, 0 to 1
    float order;       // Unicode scalar index in the source text
} WordsLetter;

#ifndef __OPENCL_C_VERSION__

typedef struct WordsSpec {
    const char *text;     // UTF-8; a trailing incomplete sequence waits for more bytes
    float size;           // em height in pixels
    float width;          // wrap width in pixels
    float line_height;    // baseline step in pixels
    float x, y;           // left edge of the box and baseline of the first line
    float shown;          // number of Unicode scalars revealed; fractional fades the last one
    int align;            // WORDS_LEFT, WORDS_CENTER or WORDS_RIGHT
    unsigned style;       // style passed through, and OR WORDS_ANIM_BIT for the look
} WordsSpec;

typedef struct WordsList {
    WordsResult result;
    unsigned error_code;  // bad byte, control code, or missing code point
    unsigned consumed;    // UTF-8 bytes laid out (or before the error)
    int need_more;        // 1: text ended inside a multibyte letter
    int lines;
    int count;
    float width_used;     // widest line in pixels
    float height;         // lines * line_height
    WordsLetter letters[WORDS_MAX_LETTERS];
} WordsList;

FN const char *words_result_text(WordsResult r)
{
    switch (r) {
    case WORDS_OK: return "ok";
    case WORDS_BAD_UTF8: return "invalid UTF-8";
    case WORDS_BAD_CHAR: return "unsupported control character";
    case WORDS_MISSING_GLYPH: return "missing glyph";
    case WORDS_TOO_LONG: return "text does not fit the list";
    case WORDS_BAD_WIDTH: return "width is too narrow for one letter";
    default: return "bad layout spec";
    }
}

FN int words_find_glyph(unsigned code)
{
    int lo = 0, hi = WORDS_GLYPH_COUNT - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const unsigned at = WORDS_GLYPHS[mid].code;
        if (at == code) return mid;
        if (at < code) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

FN int words_kern_value(unsigned left, unsigned right)
{
    const unsigned key = (left << 16) | right;
    int lo = 0, hi = WORDS_KERN_COUNT - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const unsigned at = WORDS_KERN[mid].pair;
        if (at == key) return WORDS_KERN[mid].value;
        if (at < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

// 1: one scalar; 0: input ends inside it; -1: invalid UTF-8.
FN int words_decode(const unsigned char *s, int *used, unsigned *code)
{
    const unsigned b0 = s[0];
    if (b0 < 0x80u) {
        *used = 1;
        *code = b0;
        return 1;
    }
    int need;
    unsigned cp, lo = 0x80u, hi = 0xBFu;
    if (b0 >= 0xC2u && b0 <= 0xDFu) { need = 2; cp = b0 & 0x1Fu; }
    else if (b0 == 0xE0u) { need = 3; cp = 0; lo = 0xA0u; }
    else if (b0 >= 0xE1u && b0 <= 0xECu) { need = 3; cp = b0 & 0x0Fu; }
    else if (b0 == 0xEDu) { need = 3; cp = 0; hi = 0x9Fu; }
    else if (b0 >= 0xEEu && b0 <= 0xEFu) { need = 3; cp = b0 & 0x0Fu; }
    else if (b0 == 0xF0u) { need = 4; cp = 0; lo = 0x90u; }
    else if (b0 >= 0xF1u && b0 <= 0xF3u) { need = 4; cp = b0 & 0x07u; }
    else if (b0 == 0xF4u) { need = 4; cp = 0; hi = 0x8Fu; }
    else return -1;
    for (int k = 1; k < need; k++) if (s[k] == 0) return 0;
    for (int k = 1; k < need; k++) {
        const unsigned b = s[k];
        if (k == 1) {
            if (b < lo || b > hi) return -1;
        } else if (b < 0x80u || b > 0xBFu) {
            return -1;
        }
        cp = (cp << 6) | (b & 0x3Fu);
    }
    if (cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) return -1;
    *used = need;
    *code = cp;
    return 1;
}

FN void words_clear(WordsList *out)
{
    out->result = WORDS_OK;
    out->error_code = 0;
    out->consumed = 0;
    out->need_more = 0;
    out->lines = 0;
    out->count = 0;
    out->width_used = 0;
    out->height = 0;
}

FN WordsResult words_fail(WordsList *out, WordsResult r, unsigned code, unsigned consumed)
{
    words_clear(out);
    out->result = r;
    out->error_code = code;
    out->consumed = consumed;
    return r;
}

FN WordsResult words_put(WordsList *out, const WordsSpec *spec, int index, int glyph, float x, float baseline)
{
    float alpha = spec->shown - (float)index;
    if (alpha <= 0.0f) return WORDS_OK;
    if (alpha > 1.0f) alpha = 1.0f;
    if (out->count >= WORDS_MAX_LETTERS) return WORDS_TOO_LONG;
    WordsLetter *l = &out->letters[out->count++];
    l->glyph = (unsigned)glyph;
    l->style = spec->style;
    l->x = spec->x + x;
    l->y = baseline;
    l->size = spec->size;
    l->alpha = alpha;
    l->order = (float)index;
    return WORDS_OK;
}

FN void words_flush_line(const WordsSpec *spec, WordsList *out, int line_first, float pen, int *lines, float *width_used)
{
    if (pen > *width_used) *width_used = pen;
    if (spec->align != WORDS_LEFT) {
        const float factor = spec->align == WORDS_CENTER ? 0.5f : 1.0f;
        const float shift = (spec->width - pen) * factor;
        for (int m = line_first; m < out->count; m++) out->letters[m].x += shift;
    }
    (*lines)++;
}

FN WordsResult words_layout(const WordsSpec *spec, WordsList *out)
{
    words_clear(out);
    if (!spec || !spec->text || !(spec->size > 0.0f) || !(spec->width > 0.0f) ||
        !(spec->line_height > 0.0f) || spec->align < WORDS_LEFT || spec->align > WORDS_RIGHT)
        return words_fail(out, WORDS_BAD_SPEC, 0, 0);

    const unsigned char *text = (const unsigned char *)spec->text;
    unsigned cps[WORDS_MAX_CODEPOINTS];
    unsigned offs[WORDS_MAX_CODEPOINTS];
    int ncp = 0, i = 0, need_more = 0;
    unsigned consumed = 0;
    while (text[i] != 0) {
        if (ncp >= WORDS_MAX_CODEPOINTS) return words_fail(out, WORDS_TOO_LONG, 0, (unsigned)i);
        int used = 0;
        unsigned code = 0;
        const int got = words_decode(text + i, &used, &code);
        if (got == 0) { need_more = 1; break; }
        if (got < 0) return words_fail(out, WORDS_BAD_UTF8, text[i], (unsigned)i);
        if (code < 0x20u && code != (unsigned)'\n') return words_fail(out, WORDS_BAD_CHAR, code, (unsigned)i);
        cps[ncp] = code;
        offs[ncp] = (unsigned)i;
        ncp++;
        i += used;
        consumed = (unsigned)i;
    }
    out->consumed = consumed;
    out->need_more = need_more;

    const int space_glyph = words_find_glyph((unsigned)' ');
    if (space_glyph < 0) return words_fail(out, WORDS_MISSING_GLYPH, 0x20u, 0);
    for (int k = 0; k < ncp; k++) {
        if (cps[k] == (unsigned)'\n' || cps[k] == (unsigned)' ') continue;
        if (words_find_glyph(cps[k]) < 0) return words_fail(out, WORDS_MISSING_GLYPH, cps[k], offs[k]);
    }
    if (ncp == 0) return WORDS_OK;

    const float scale = spec->size / 1000.0f;
    const float eps = 0.0001f;
    const float space_w = (float)WORDS_GLYPHS[space_glyph].advance * scale;
    int lines = 0, line_first = 0, line_used = 0;
    float pen = 0.0f, width_used = 0.0f;
    int at = 0;
    while (at < ncp) {
        if (cps[at] == (unsigned)'\n') {
            words_flush_line(spec, out, line_first, pen, &lines, &width_used);
            line_first = out->count;
            pen = 0.0f;
            line_used = 0;
            at++;
            continue;
        }
        if (cps[at] == (unsigned)' ') { at++; continue; }
        int end = at;
        while (end < ncp && cps[end] != (unsigned)' ' && cps[end] != (unsigned)'\n') end++;

        float word_w = 0.0f;
        int prev_g = -1;
        unsigned prev_cp = 0;
        for (int k = at; k < end; k++) {
            const int g = words_find_glyph(cps[k]);
            const int kern = prev_g >= 0 ? words_kern_value(prev_cp, cps[k]) : 0;
            word_w += (float)(kern + WORDS_GLYPHS[g].advance) * scale;
            prev_g = g;
            prev_cp = cps[k];
        }
        if (word_w <= spec->width + eps) {
            if (line_used && pen + space_w + word_w > spec->width + eps) {
                words_flush_line(spec, out, line_first, pen, &lines, &width_used);
                line_first = out->count;
                pen = 0.0f;
                line_used = 0;
            }
            if (line_used) pen += space_w;
            prev_g = -1;
            prev_cp = 0;
            const float base_now = spec->y + (float)lines * spec->line_height;
            for (int k = at; k < end; k++) {
                const int g = words_find_glyph(cps[k]);
                const int kern = prev_g >= 0 ? words_kern_value(prev_cp, cps[k]) : 0;
                const float gx = pen + (float)kern * scale;
                const WordsResult put = words_put(out, spec, k, g, gx, base_now);
                if (put != WORDS_OK) return words_fail(out, put, 0, offs[k]);
                pen += (float)(kern + WORDS_GLYPHS[g].advance) * scale;
                prev_g = g;
                prev_cp = cps[k];
            }
            line_used = 1;
        } else {
            if (line_used) {
                words_flush_line(spec, out, line_first, pen, &lines, &width_used);
                line_first = out->count;
                pen = 0.0f;
                line_used = 0;
            }
            prev_g = -1;
            prev_cp = 0;
            for (int k = at; k < end; k++) {
                const int g = words_find_glyph(cps[k]);
                int kern = prev_g >= 0 ? words_kern_value(prev_cp, cps[k]) : 0;
                float advance = (float)WORDS_GLYPHS[g].advance * scale;
                if (line_used && pen + (float)kern * scale + advance > spec->width + eps) {
                    words_flush_line(spec, out, line_first, pen, &lines, &width_used);
                    line_first = out->count;
                    pen = 0.0f;
                    line_used = 0;
                    prev_g = -1;
                    prev_cp = 0;
                    kern = 0;
                }
                if (!line_used && advance > spec->width + eps)
                    return words_fail(out, WORDS_BAD_WIDTH, cps[k], offs[k]);
                const float base_now = spec->y + (float)lines * spec->line_height;
                const float gx = pen + (float)kern * scale;
                const WordsResult put = words_put(out, spec, k, g, gx, base_now);
                if (put != WORDS_OK) return words_fail(out, put, 0, offs[k]);
                pen = gx + advance;
                line_used = 1;
                prev_g = g;
                prev_cp = cps[k];
            }
        }
        at = end;
    }
    words_flush_line(spec, out, line_first, pen, &lines, &width_used);
    out->lines = lines;
    out->width_used = width_used;
    out->height = (float)lines * spec->line_height;
    out->result = WORDS_OK;
    return WORDS_OK;
}

#endif  // host layout

#ifndef WORDS_LAYOUT_ONLY
// ---- Linear palette from apps/island/art.h colours, converted from sRGB to linear light. ----
#define WC_BG_TOP f3(0.0008f, 0.0066f, 0.0070f)
#define WC_BG_BOTTOM f3(0.0038f, 0.0290f, 0.0280f)
#define WC_BG_GLOW f3(0.0658f, 0.0385f, 0.0152f)
#define WC_CREAM f3(0.9075f, 0.8434f, 0.7012f)
#define WC_CREAM2 f3(0.7893f, 0.7227f, 0.5732f)
#define WC_MUTED f3(0.2801f, 0.4313f, 0.3537f)
#define WC_MUTED2 f3(0.4045f, 0.5480f, 0.4647f)
#define WC_AMBER f3(1.0000f, 0.5418f, 0.1390f)
#define WC_AMBER2 f3(0.8122f, 0.3587f, 0.0738f)
#define WC_ORANGE f3(1.0000f, 0.2632f, 0.0430f)
#define WC_TEAL f3(0.1247f, 0.4591f, 0.4205f)
#define WC_TEAL_DIM f3(0.0242f, 0.2120f, 0.2195f)
#define WC_SEA f3(0.0242f, 0.1768f, 0.2888f)
#define WC_PANEL f3(0.0023f, 0.0152f, 0.0119f)
#define WC_PANEL2 f3(0.0055f, 0.0385f, 0.0303f)
#define WC_PANEL_EDGE f3(0.0265f, 0.0963f, 0.0781f)
#define WC_SHADOW f3(0.0001f, 0.0006f, 0.0005f)
#define WC_CHOICE f3(0.0072f, 0.0511f, 0.0415f)
#define WC_CHOICE_SEL f3(0.0152f, 0.0915f, 0.0738f)
#define WC_CHOICE_EDGE f3(0.6800f, 0.3787f, 0.1113f)
#define WC_SKIN_SHADOW f3(0.1573f, 0.0582f, 0.0399f)
#define WC_SKIN_LIGHT f3(0.6800f, 0.3297f, 0.1701f)
#define WC_SKIN_RIM f3(1.0000f, 0.6524f, 0.3297f)
#define WC_HAIR f3(0.0189f, 0.0127f, 0.0111f)
#define WC_HAIR_HI f3(0.1480f, 0.0658f, 0.0356f)
#define WC_SHAWL f3(0.0029f, 0.0385f, 0.0430f)
#define WC_SHAWL_HI f3(0.0127f, 0.0987f, 0.1036f)
#define WC_CLASP f3(0.8913f, 0.4591f, 0.1036f)
#define WC_BTN_CROSS f3(0.2271f, 0.5795f, 0.6800f)
#define WC_BTN_CIRCLE f3(0.7372f, 0.2977f, 0.2590f)
#define WC_BTN_SQUARE f3(0.6661f, 0.3636f, 0.5605f)
#define WC_BTN_TRIANGLE f3(0.2716f, 0.5989f, 0.3489f)
#define WC_BTN_SHOULDER f3(0.7893f, 0.5924f, 0.2801f)
#define WC_DISC f3(0.0037f, 0.0290f, 0.0242f)
#define WC_DISC_EDGE f3(0.1139f, 0.2508f, 0.2195f)
#define WC_JOURNAL f3(0.8200f, 0.7593f, 0.6253f)

// ---- SDF helpers (design pixels or unit space, y down) ----
FN float w_cov(float sd_px)
{
    return g_smooth(0.0f, 1.0f, g_sat(0.5f - sd_px / 1.15f));
}

FN float3 w_over(float3 dst, float3 src, float alpha)
{
    return mix3(dst, src, g_sat(alpha));
}

FN float w_sd_circle(float2 p, float2 c, float r) { return length2(f2(p.x - c.x, p.y - c.y)) - r; }

FN float w_sd_ellipse(float2 p, float2 c, float2 r)
{
    const float2 d = f2((p.x - c.x) / r.x, (p.y - c.y) / r.y);
    return (length2(d) - 1.0f) * g_min(r.x, r.y);
}

FN float w_sd_box(float2 p, float2 c, float2 half_size, float r)
{
    const float dx = g_abs(p.x - c.x) - half_size.x + r;
    const float dy = g_abs(p.y - c.y) - half_size.y + r;
    const float ox = g_max(dx, 0.0f), oy = g_max(dy, 0.0f);
    return g_min(g_max(dx, dy), 0.0f) + length2(f2(ox, oy)) - r;
}

FN float w_sd_capsule(float2 p, float2 a, float2 b, float r)
{
    const float2 pa = f2(p.x - a.x, p.y - a.y);
    const float2 ba = f2(b.x - a.x, b.y - a.y);
    const float den = g_max(dot2(ba, ba), 1e-6f);
    const float h = g_sat(dot2(pa, ba) / den);
    return length2(f2(pa.x - ba.x * h, pa.y - ba.y * h)) - r;
}

FN float w_sd_ring(float2 p, float2 c, float r, float w)
{
    return g_abs(w_sd_circle(p, c, r)) - w;
}

FN float3 w_rule(float x, float y, float3 col, float x0, float x1, float yy, float thick, float3 ink, float alpha)
{
    const float sd = w_sd_capsule(f2(x, y), f2(x0, yy), f2(x1, yy), thick * 0.5f);
    return w_over(col, ink, w_cov(sd) * alpha);
}

FN float3 w_vrule(float x, float y, float3 col, float xx, float y0, float y1, float thick, float3 ink, float alpha)
{
    const float sd = w_sd_capsule(f2(x, y), f2(xx, y0), f2(xx, y1), thick * 0.5f);
    return w_over(col, ink, w_cov(sd) * alpha);
}

FN float w_median3(float3 c)
{
    return g_max(g_min(c.x, c.y), g_min(g_max(c.x, c.y), c.z));
}

FN float3 w_texel(unsigned at)
{
    const unsigned v = WORDS_ATLAS[at];
    return f3((float)(v & 255u), (float)((v >> 8) & 255u), (float)((v >> 16) & 255u)) * (1.0f / 255.0f);
}

// Signed distance in grid pixels, positive inside, from the bilinear median of the three channels.
FN float w_field(unsigned glyph, float gx, float gy)
{
    const WordsGlyph g = WORDS_GLYPHS[glyph];
    if (g.width == 0u || g.height == 0u) return -WORDS_SPREAD;
    const float tx = gx - (float)g.left;
    const float ty = (float)g.top - gy;
    if (tx < 0.0f || ty < 0.0f || tx > (float)(g.width - 1u) || ty > (float)(g.height - 1u))
        return -WORDS_SPREAD;
    const int ix = (int)g_floor(tx), iy = (int)g_floor(ty);
    const float fx = tx - (float)ix, fy = ty - (float)iy;
    const int ix1 = ix + 1 < (int)g.width ? ix + 1 : (int)g.width - 1;
    const int iy1 = iy + 1 < (int)g.height ? iy + 1 : (int)g.height - 1;
    const unsigned stride = g.width;
    const unsigned row0 = g.at + (unsigned)iy * stride;
    const unsigned row1 = g.at + (unsigned)iy1 * stride;
    const float3 c00 = w_texel(row0 + (unsigned)ix);
    const float3 c10 = w_texel(row0 + (unsigned)ix1);
    const float3 c01 = w_texel(row1 + (unsigned)ix);
    const float3 c11 = w_texel(row1 + (unsigned)ix1);
    const float3 top = mix3(c00, c10, fx);
    const float3 bot = mix3(c01, c11, fx);
    const float m = w_median3(mix3(top, bot, fy));
    return (0.5f - m) * (2.0f * WORDS_SPREAD);
}

FN float w_letter_cover_raw(WordsLetter l, float x, float y)
{
    const WordsGlyph g = WORDS_GLYPHS[l.glyph];
    if (g.width == 0u) return 0.0f;
    const float scale = l.size / (float)WORDS_GRID;
    const float gx = (x - l.x) / scale;
    const float gy = (l.y - y) / scale;
    const float d = w_field(l.glyph, gx, gy);
    return g_smooth(0.0f, 1.0f, g_sat(0.5f + (d * scale) / WORDS_AA_PX));
}

FN float w_letter_shadow_raw(WordsLetter l, float x, float y)
{
    const float scale = l.size / (float)WORDS_GRID;
    const float dx = l.size * 0.055f, dy = l.size * 0.085f;
    const float gx = (x - dx - l.x) / scale;
    const float gy = (l.y - (y - dy)) / scale;
    const float d = w_field(l.glyph, gx, gy);
    const float soft = 2.3f;
    return g_smooth(0.0f, 1.0f, g_sat(0.5f + d / (2.0f * soft)));
}

// Public per-pixel helpers, also used by test_words.c.
FN float words_letter_coverage(WordsLetter l, float x, float y)
{
    return w_letter_cover_raw(l, x, y) * l.alpha;
}

FN float words_letter_shadow(WordsLetter l, float x, float y)
{
    return w_letter_shadow_raw(l, x, y) * l.alpha * WORDS_SHADOW_ALPHA;
}

FN float3 words_style_color(unsigned style)
{
    switch (style & 0x7FFFu) {
    case WORDS_NAME: return WC_CREAM;
    case WORDS_SUBTITLE: return WC_MUTED;
    case WORDS_ACCENT: return WC_AMBER;
    case WORDS_SOFT: return WC_CREAM2;
    case WORDS_CHOICE: return WC_CREAM;
    case WORDS_CHOICE_DIM: return WC_MUTED2;
    case WORDS_PROMPT: return WC_MUTED2;
    case WORDS_TITLE: return WC_CREAM;
    case WORDS_JOURNAL: return WC_JOURNAL;
    case WORDS_LABEL: return WC_MUTED;
    default: return WC_CREAM;
    }
}

// ---- Baked CPU layouts for the four preview screens: generated by test_words --demo. ----
/* WORDS_DEMO_BEGIN */
/* Generated by test_words --demo from the CPU layout of the screen texts. */
WORDS_TABLE WordsLetter WORDS_DEMO0[] = {
    {45,1,590.00f,316.00f,86.00f,1.00f,0.00f},
    {73,1,672.47f,316.00f,86.00f,1.00f,1.00f},
    {82,1,699.39f,316.00f,86.00f,1.00f,2.00f},
    {65,1,734.39f,316.00f,86.00f,1.00f,3.00f},
    {70,2,596.00f,362.00f,30.00f,1.00f,0.00f},
    {73,2,606.26f,362.00f,30.00f,1.00f,1.00f},
    {83,2,615.65f,362.00f,30.00f,1.00f,2.00f},
    {72,2,628.61f,362.00f,30.00f,1.00f,3.00f},
    {69,2,646.07f,362.00f,30.00f,1.00f,4.00f},
    {82,2,660.59f,362.00f,30.00f,1.00f,5.00f},
    {12,2,671.00f,362.00f,30.00f,1.00f,6.00f},
    {69,2,686.00f,362.00f,30.00f,1.00f,8.00f},
    {65,2,700.67f,362.00f,30.00f,1.00f,9.00f},
    {83,2,715.34f,362.00f,30.00f,1.00f,10.00f},
    {84,2,728.00f,362.00f,30.00f,1.00f,11.00f},
    {68,2,746.12f,362.00f,30.00f,1.00f,13.00f},
    {79,2,762.89f,362.00f,30.00f,1.00f,14.00f},
    {67,2,779.24f,362.00f,30.00f,1.00f,15.00f},
    {75,2,793.61f,362.00f,30.00f,1.00f,16.00f},
    {52,32768,590.00f,430.00f,54.00f,1.00f,0.00f},
    {72,32768,626.40f,430.00f,54.00f,1.00f,1.00f},
    {69,32768,657.82f,430.00f,54.00f,1.00f,2.00f},
    {83,32768,697.46f,430.00f,54.00f,1.00f,4.00f},
    {84,32768,720.25f,430.00f,54.00f,1.00f,5.00f},
    {79,32768,739.36f,430.00f,54.00f,1.00f,6.00f},
    {82,32768,768.52f,430.00f,54.00f,1.00f,7.00f},
    {77,32768,789.96f,430.00f,54.00f,1.00f,8.00f},
    {87,32768,849.90f,430.00f,54.00f,1.00f,10.00f},
    {69,32768,890.56f,430.00f,54.00f,1.00f,11.00f},
    {78,32768,916.70f,430.00f,54.00f,1.00f,12.00f},
    {84,32768,948.13f,430.00f,54.00f,1.00f,13.00f},
    {82,32768,980.74f,430.00f,54.00f,1.00f,15.00f},
    {73,32768,1002.18f,430.00f,54.00f,1.00f,16.00f},
    {71,32768,1019.08f,430.00f,54.00f,1.00f,17.00f},
    {72,32768,1048.03f,430.00f,54.00f,1.00f,18.00f},
    {84,32768,1079.46f,430.00f,54.00f,1.00f,19.00f},
    {84,32768,1112.07f,430.00f,54.00f,1.00f,21.00f},
    {72,32768,1131.19f,430.00f,54.00f,1.00f,22.00f},
    {82,32768,1162.62f,430.00f,54.00f,1.00f,23.00f},
    {79,32768,1184.05f,430.00f,54.00f,1.00f,24.00f},
    {85,32768,1213.21f,430.00f,54.00f,1.00f,25.00f},
    {71,32768,1243.51f,430.00f,54.00f,1.00f,26.00f},
    {72,32768,1272.45f,430.00f,54.00f,1.00f,27.00f},
    {77,32768,1317.38f,430.00f,54.00f,1.00f,29.00f},
    {89,32768,1363.28f,430.00f,54.00f,1.00f,30.00f},
    {78,32768,1402.70f,430.00f,54.00f,1.00f,32.00f},
    {69,32768,1434.13f,430.00f,54.00f,1.00f,33.00f},
    {84,32768,1460.26f,430.00f,54.00f,1.00f,34.00f},
    {83,32768,1479.38f,430.00f,54.00f,1.00f,35.00f},
    {14,32768,1502.17f,430.00f,54.00f,1.00f,36.00f},
    {41,32768,1529.17f,430.00f,54.00f,1.00f,38.00f},
    {70,32768,1550.23f,430.00f,54.00f,1.00f,39.00f},
    {89,32768,1582.20f,430.00f,54.00f,1.00f,41.00f},
    {79,32768,1608.12f,430.00f,54.00f,1.00f,42.00f},
    {85,32768,1637.28f,430.00f,54.00f,1.00f,43.00f},
    {70,32768,590.00f,506.00f,54.00f,1.00f,45.00f},
    {73,32768,608.47f,506.00f,54.00f,1.00f,46.00f},
    {78,32768,625.37f,506.00f,54.00f,1.00f,47.00f},
    {68,32768,656.80f,506.00f,54.00f,1.00f,48.00f},
    {84,32768,700.48f,506.00f,54.00f,1.00f,50.00f},
    {72,32768,719.60f,506.00f,54.00f,1.00f,51.00f},
    {69,32768,751.03f,506.00f,54.00f,1.00f,52.00f},
    {76,32768,790.66f,506.00f,54.00f,1.00f,54.00f},
    {69,32768,806.54f,506.00f,54.00f,1.00f,55.00f},
    {78,32768,832.68f,506.00f,54.00f,1.00f,56.00f},
    {83,32768,864.10f,506.00f,54.00f,1.00f,57.00f},
    {12,32768,886.89f,506.00f,54.00f,1.00f,58.00f},
    {41,32768,913.89f,506.00f,54.00f,1.00f,60.00f},
    {7,32768,934.95f,506.00f,54.00f,1.00f,61.00f},
    {76,32768,948.45f,506.00f,54.00f,1.00f,62.00f},
    {76,32768,964.33f,506.00f,54.00f,1.00f,63.00f},
    {84,32768,993.70f,506.00f,54.00f,1.00f,65.00f},
    {69,32768,1012.82f,506.00f,54.00f,1.00f,66.00f},
    {76,32768,1038.96f,506.00f,54.00f,1.00f,67.00f},
    {76,32768,1054.83f,506.00f,54.00f,1.00f,68.00f},
    {89,32768,1084.21f,506.00f,54.00f,1.00f,70.00f},
    {79,32768,1110.13f,506.00f,54.00f,1.00f,71.00f},
    {85,32768,1139.29f,506.00f,54.00f,1.00f,72.00f},
    {87,32768,1183.08f,506.00f,54.00f,1.00f,74.00f},
    {72,32768,1223.74f,506.00f,54.00f,1.00f,75.00f},
    {65,32768,1254.90f,506.00f,54.00f,1.00f,76.00f},
    {84,32768,1281.31f,506.00f,54.00f,1.00f,77.00f},
    {41,32768,1313.92f,506.00f,54.00f,1.00f,79.00f},
    {83,32768,1348.48f,506.00f,54.00f,1.00f,81.00f},
    {65,32768,1371.81f,506.00f,54.00f,1.00f,82.00f},
    {87,32768,1398.22f,506.00f,54.00f,1.00f,83.00f},
    {14,32768,1437.26f,506.00f,54.00f,1.00f,84.00f},
    {44,2,316.00f,886.00f,28.00f,1.00f,0.00f},
    {73,2,333.70f,886.00f,28.00f,1.00f,1.00f},
    {83,2,342.46f,886.00f,28.00f,1.00f,2.00f},
    {84,2,354.28f,886.00f,28.00f,1.00f,3.00f},
    {69,2,364.19f,886.00f,28.00f,1.00f,4.00f},
    {78,2,377.74f,886.00f,28.00f,1.00f,5.00f},
    {73,2,393.90f,886.00f,28.00f,1.00f,6.00f},
    {78,2,402.66f,886.00f,28.00f,1.00f,7.00f},
    {71,2,418.82f,886.00f,28.00f,1.00f,8.00f},
    {51,7,158.00f,1004.00f,32.00f,1.00f,0.00f},
    {80,7,174.99f,1004.00f,32.00f,1.00f,1.00f},
    {69,7,193.30f,1004.00f,32.00f,1.00f,2.00f},
    {65,7,208.94f,1004.00f,32.00f,1.00f,3.00f},
    {75,7,224.43f,1004.00f,32.00f,1.00f,4.00f},
    {34,7,378.00f,1004.00f,32.00f,1.00f,0.00f},
    {65,7,399.06f,1004.00f,32.00f,1.00f,1.00f},
    {67,7,414.70f,1004.00f,32.00f,1.00f,2.00f},
    {75,7,430.03f,1004.00f,32.00f,1.00f,3.00f},
    {42,7,598.00f,1004.00f,32.00f,1.00f,0.00f},
    {79,7,609.84f,1004.00f,32.00f,1.00f,1.00f},
    {85,7,627.12f,1004.00f,32.00f,1.00f,2.00f},
    {82,7,645.07f,1004.00f,32.00f,1.00f,3.00f},
    {78,7,657.78f,1004.00f,32.00f,1.00f,4.00f},
    {65,7,676.24f,1004.00f,32.00f,1.00f,5.00f},
    {76,7,691.73f,1004.00f,32.00f,1.00f,6.00f},
};
#define WORDS_DEMO0_COUNT 112

WORDS_TABLE WordsLetter WORDS_DEMO1[] = {
    {45,1,590.00f,316.00f,86.00f,1.00f,0.00f},
    {73,1,672.47f,316.00f,86.00f,1.00f,1.00f},
    {82,1,699.39f,316.00f,86.00f,1.00f,2.00f},
    {65,1,734.39f,316.00f,86.00f,1.00f,3.00f},
    {70,2,596.00f,362.00f,30.00f,1.00f,0.00f},
    {73,2,606.26f,362.00f,30.00f,1.00f,1.00f},
    {83,2,615.65f,362.00f,30.00f,1.00f,2.00f},
    {72,2,628.61f,362.00f,30.00f,1.00f,3.00f},
    {69,2,646.07f,362.00f,30.00f,1.00f,4.00f},
    {82,2,660.59f,362.00f,30.00f,1.00f,5.00f},
    {12,2,671.00f,362.00f,30.00f,1.00f,6.00f},
    {69,2,686.00f,362.00f,30.00f,1.00f,8.00f},
    {65,2,700.67f,362.00f,30.00f,1.00f,9.00f},
    {83,2,715.34f,362.00f,30.00f,1.00f,10.00f},
    {84,2,728.00f,362.00f,30.00f,1.00f,11.00f},
    {68,2,746.12f,362.00f,30.00f,1.00f,13.00f},
    {79,2,762.89f,362.00f,30.00f,1.00f,14.00f},
    {67,2,779.24f,362.00f,30.00f,1.00f,15.00f},
    {75,2,793.61f,362.00f,30.00f,1.00f,16.00f},
    {52,0,590.00f,430.00f,54.00f,1.00f,0.00f},
    {72,0,626.40f,430.00f,54.00f,1.00f,1.00f},
    {69,0,657.82f,430.00f,54.00f,1.00f,2.00f},
    {83,0,697.46f,430.00f,54.00f,1.00f,4.00f},
    {84,0,720.25f,430.00f,54.00f,1.00f,5.00f},
    {79,0,739.36f,430.00f,54.00f,1.00f,6.00f},
    {82,0,768.52f,430.00f,54.00f,1.00f,7.00f},
    {77,0,789.96f,430.00f,54.00f,1.00f,8.00f},
    {87,0,849.90f,430.00f,54.00f,1.00f,10.00f},
    {69,0,890.56f,430.00f,54.00f,1.00f,11.00f},
    {78,0,916.70f,430.00f,54.00f,1.00f,12.00f},
    {84,0,948.13f,430.00f,54.00f,1.00f,13.00f},
    {82,0,980.74f,430.00f,54.00f,1.00f,15.00f},
    {73,0,1002.18f,430.00f,54.00f,1.00f,16.00f},
    {71,0,1019.08f,430.00f,54.00f,1.00f,17.00f},
    {72,0,1048.03f,430.00f,54.00f,1.00f,18.00f},
    {84,0,1079.46f,430.00f,54.00f,1.00f,19.00f},
    {84,0,1112.07f,430.00f,54.00f,1.00f,21.00f},
    {72,0,1131.19f,430.00f,54.00f,1.00f,22.00f},
    {82,0,1162.62f,430.00f,54.00f,1.00f,23.00f},
    {79,0,1184.05f,430.00f,54.00f,1.00f,24.00f},
    {85,0,1213.21f,430.00f,54.00f,1.00f,25.00f},
    {71,0,1243.51f,430.00f,54.00f,1.00f,26.00f},
    {72,0,1272.45f,430.00f,54.00f,1.00f,27.00f},
    {77,0,1317.38f,430.00f,54.00f,1.00f,29.00f},
    {89,0,1363.28f,430.00f,54.00f,1.00f,30.00f},
    {78,0,1402.70f,430.00f,54.00f,1.00f,32.00f},
    {69,0,1434.13f,430.00f,54.00f,1.00f,33.00f},
    {84,0,1460.26f,430.00f,54.00f,1.00f,34.00f},
    {83,0,1479.38f,430.00f,54.00f,1.00f,35.00f},
    {14,0,1502.17f,430.00f,54.00f,1.00f,36.00f},
    {41,0,1529.17f,430.00f,54.00f,1.00f,38.00f},
    {70,0,1550.23f,430.00f,54.00f,1.00f,39.00f},
    {89,0,1582.20f,430.00f,54.00f,1.00f,41.00f},
    {79,0,1608.12f,430.00f,54.00f,1.00f,42.00f},
    {85,0,1637.28f,430.00f,54.00f,1.00f,43.00f},
    {70,0,590.00f,506.00f,54.00f,1.00f,45.00f},
    {73,0,608.47f,506.00f,54.00f,1.00f,46.00f},
    {78,0,625.37f,506.00f,54.00f,1.00f,47.00f},
    {68,0,656.80f,506.00f,54.00f,1.00f,48.00f},
    {84,0,700.48f,506.00f,54.00f,1.00f,50.00f},
    {72,0,719.60f,506.00f,54.00f,1.00f,51.00f},
    {69,0,751.03f,506.00f,54.00f,1.00f,52.00f},
    {76,0,790.66f,506.00f,54.00f,1.00f,54.00f},
    {69,0,806.54f,506.00f,54.00f,1.00f,55.00f},
    {78,0,832.68f,506.00f,54.00f,1.00f,56.00f},
    {83,0,864.10f,506.00f,54.00f,1.00f,57.00f},
    {12,0,886.89f,506.00f,54.00f,1.00f,58.00f},
    {41,0,913.89f,506.00f,54.00f,1.00f,60.00f},
    {7,0,934.95f,506.00f,54.00f,1.00f,61.00f},
    {76,0,948.45f,506.00f,54.00f,1.00f,62.00f},
    {76,0,964.33f,506.00f,54.00f,1.00f,63.00f},
    {84,0,993.70f,506.00f,54.00f,1.00f,65.00f},
    {69,0,1012.82f,506.00f,54.00f,1.00f,66.00f},
    {76,0,1038.96f,506.00f,54.00f,1.00f,67.00f},
    {76,0,1054.83f,506.00f,54.00f,1.00f,68.00f},
    {89,0,1084.21f,506.00f,54.00f,1.00f,70.00f},
    {79,0,1110.13f,506.00f,54.00f,1.00f,71.00f},
    {85,0,1139.29f,506.00f,54.00f,1.00f,72.00f},
    {87,0,1183.08f,506.00f,54.00f,1.00f,74.00f},
    {72,0,1223.74f,506.00f,54.00f,1.00f,75.00f},
    {65,0,1254.90f,506.00f,54.00f,1.00f,76.00f},
    {84,0,1281.31f,506.00f,54.00f,1.00f,77.00f},
    {41,0,1313.92f,506.00f,54.00f,1.00f,79.00f},
    {83,0,1348.48f,506.00f,54.00f,1.00f,81.00f},
    {65,0,1371.81f,506.00f,54.00f,1.00f,82.00f},
    {87,0,1398.22f,506.00f,54.00f,1.00f,83.00f},
    {14,0,1437.26f,506.00f,54.00f,1.00f,84.00f},
    {55,5,664.00f,638.00f,38.00f,1.00f,0.00f},
    {72,5,701.28f,638.00f,38.00f,1.00f,1.00f},
    {65,5,723.20f,638.00f,38.00f,1.00f,2.00f},
    {84,5,741.79f,638.00f,38.00f,1.00f,3.00f},
    {72,5,764.74f,638.00f,38.00f,1.00f,5.00f},
    {65,5,786.66f,638.00f,38.00f,1.00f,6.00f},
    {80,5,805.25f,638.00f,38.00f,1.00f,7.00f},
    {80,5,826.79f,638.00f,38.00f,1.00f,8.00f},
    {69,5,848.53f,638.00f,38.00f,1.00f,9.00f},
    {78,5,866.92f,638.00f,38.00f,1.00f,10.00f},
    {69,5,889.04f,638.00f,38.00f,1.00f,11.00f},
    {68,5,907.43f,638.00f,38.00f,1.00f,12.00f},
    {79,5,938.17f,638.00f,38.00f,1.00f,14.00f},
    {78,5,958.69f,638.00f,38.00f,1.00f,15.00f},
    {84,5,990.31f,638.00f,38.00f,1.00f,17.00f},
    {72,5,1003.76f,638.00f,38.00f,1.00f,18.00f},
    {69,5,1025.87f,638.00f,38.00f,1.00f,19.00f},
    {78,5,1053.77f,638.00f,38.00f,1.00f,21.00f},
    {73,5,1075.69f,638.00f,38.00f,1.00f,22.00f},
    {71,5,1087.59f,638.00f,38.00f,1.00f,23.00f},
    {72,5,1107.95f,638.00f,38.00f,1.00f,24.00f},
    {84,5,1130.07f,638.00f,38.00f,1.00f,25.00f},
    {79,5,1153.02f,638.00f,38.00f,1.00f,27.00f},
    {70,5,1173.54f,638.00f,38.00f,1.00f,28.00f},
    {84,5,1196.04f,638.00f,38.00f,1.00f,30.00f},
    {72,5,1209.49f,638.00f,38.00f,1.00f,31.00f},
    {69,5,1231.61f,638.00f,38.00f,1.00f,32.00f},
    {83,5,1259.50f,638.00f,38.00f,1.00f,34.00f},
    {84,5,1275.53f,638.00f,38.00f,1.00f,35.00f},
    {79,5,1288.99f,638.00f,38.00f,1.00f,36.00f},
    {82,5,1309.51f,638.00f,38.00f,1.00f,37.00f},
    {77,5,1324.59f,638.00f,38.00f,1.00f,38.00f},
    {31,5,1356.51f,638.00f,38.00f,1.00f,39.00f},
    {55,6,664.00f,724.00f,38.00f,1.00f,0.00f},
    {72,6,701.28f,724.00f,38.00f,1.00f,1.00f},
    {79,6,723.39f,724.00f,38.00f,1.00f,2.00f},
    {72,6,753.41f,724.00f,38.00f,1.00f,4.00f},
    {65,6,775.34f,724.00f,38.00f,1.00f,5.00f},
    {83,6,793.92f,724.00f,38.00f,1.00f,6.00f},
    {84,6,819.84f,724.00f,38.00f,1.00f,8.00f},
    {72,6,833.29f,724.00f,38.00f,1.00f,9.00f},
    {69,6,855.41f,724.00f,38.00f,1.00f,10.00f},
    {76,6,883.30f,724.00f,38.00f,1.00f,12.00f},
    {73,6,894.47f,724.00f,38.00f,1.00f,13.00f},
    {71,6,906.36f,724.00f,38.00f,1.00f,14.00f},
    {72,6,926.73f,724.00f,38.00f,1.00f,15.00f},
    {84,6,948.85f,724.00f,38.00f,1.00f,16.00f},
    {72,6,962.30f,724.00f,38.00f,1.00f,17.00f},
    {79,6,984.42f,724.00f,38.00f,1.00f,18.00f},
    {85,6,1004.94f,724.00f,38.00f,1.00f,19.00f},
    {83,6,1026.25f,724.00f,38.00f,1.00f,20.00f},
    {69,6,1042.67f,724.00f,38.00f,1.00f,21.00f},
    {76,6,1070.56f,724.00f,38.00f,1.00f,23.00f},
    {69,6,1081.73f,724.00f,38.00f,1.00f,24.00f},
    {78,6,1100.13f,724.00f,38.00f,1.00f,25.00f},
    {83,6,1122.24f,724.00f,38.00f,1.00f,26.00f},
    {31,6,1138.66f,724.00f,38.00f,1.00f,27.00f},
    {44,6,664.00f,810.00f,38.00f,1.00f,0.00f},
    {69,6,688.02f,810.00f,38.00f,1.00f,1.00f},
    {65,6,706.60f,810.00f,38.00f,1.00f,2.00f},
    {86,6,725.18f,810.00f,38.00f,1.00f,3.00f},
    {69,6,743.42f,810.00f,38.00f,1.00f,4.00f},
    {72,6,771.31f,810.00f,38.00f,1.00f,6.00f},
    {69,6,793.43f,810.00f,38.00f,1.00f,7.00f},
    {82,6,811.82f,810.00f,38.00f,1.00f,8.00f},
    {84,6,836.41f,810.00f,38.00f,1.00f,10.00f},
    {79,6,849.86f,810.00f,38.00f,1.00f,11.00f},
    {72,6,879.88f,810.00f,38.00f,1.00f,13.00f},
    {69,6,901.99f,810.00f,38.00f,1.00f,14.00f},
    {82,6,920.39f,810.00f,38.00f,1.00f,15.00f},
    {78,6,944.97f,810.00f,38.00f,1.00f,17.00f},
    {69,6,967.09f,810.00f,38.00f,1.00f,18.00f},
    {84,6,985.48f,810.00f,38.00f,1.00f,19.00f},
    {83,6,998.93f,810.00f,38.00f,1.00f,20.00f},
    {14,6,1014.97f,810.00f,38.00f,1.00f,21.00f},
    {44,2,316.00f,886.00f,28.00f,1.00f,0.00f},
    {73,2,333.70f,886.00f,28.00f,1.00f,1.00f},
    {83,2,342.46f,886.00f,28.00f,1.00f,2.00f},
    {84,2,354.28f,886.00f,28.00f,1.00f,3.00f},
    {69,2,364.19f,886.00f,28.00f,1.00f,4.00f},
    {78,2,377.74f,886.00f,28.00f,1.00f,5.00f},
    {73,2,393.90f,886.00f,28.00f,1.00f,6.00f},
    {78,2,402.66f,886.00f,28.00f,1.00f,7.00f},
    {71,2,418.82f,886.00f,28.00f,1.00f,8.00f},
    {35,7,158.00f,1004.00f,32.00f,1.00f,0.00f},
    {72,7,181.23f,1004.00f,32.00f,1.00f,1.00f},
    {79,7,199.86f,1004.00f,32.00f,1.00f,2.00f},
    {79,7,217.30f,1004.00f,32.00f,1.00f,3.00f},
    {83,7,234.58f,1004.00f,32.00f,1.00f,4.00f},
    {69,7,248.40f,1004.00f,32.00f,1.00f,5.00f},
    {51,7,404.00f,1004.00f,32.00f,1.00f,0.00f},
    {80,7,420.99f,1004.00f,32.00f,1.00f,1.00f},
    {69,7,439.30f,1004.00f,32.00f,1.00f,2.00f},
    {65,7,454.94f,1004.00f,32.00f,1.00f,3.00f},
    {75,7,470.43f,1004.00f,32.00f,1.00f,4.00f},
    {42,7,650.00f,1004.00f,32.00f,1.00f,0.00f},
    {79,7,661.84f,1004.00f,32.00f,1.00f,1.00f},
    {85,7,679.12f,1004.00f,32.00f,1.00f,2.00f},
    {82,7,697.07f,1004.00f,32.00f,1.00f,3.00f},
    {78,7,709.78f,1004.00f,32.00f,1.00f,4.00f},
    {65,7,728.24f,1004.00f,32.00f,1.00f,5.00f},
    {76,7,743.73f,1004.00f,32.00f,1.00f,6.00f},
    {34,7,896.00f,1004.00f,32.00f,1.00f,0.00f},
    {65,7,917.06f,1004.00f,32.00f,1.00f,1.00f},
    {67,7,932.70f,1004.00f,32.00f,1.00f,2.00f},
    {75,7,948.03f,1004.00f,32.00f,1.00f,3.00f},
};
#define WORDS_DEMO1_COUNT 193

WORDS_TABLE WordsLetter WORDS_DEMO2[] = {
    {45,10,824.00f,302.00f,28.00f,1.00f,0.00f},
    {41,10,850.85f,302.00f,28.00f,1.00f,1.00f},
    {35,10,861.77f,302.00f,28.00f,1.00f,2.00f},
    {50,10,882.10f,302.00f,28.00f,1.00f,3.00f},
    {47,10,900.61f,302.00f,28.00f,1.00f,4.00f},
    {48,10,923.20f,302.00f,28.00f,1.00f,5.00f},
    {40,10,941.07f,302.00f,28.00f,1.00f,6.00f},
    {47,10,963.75f,302.00f,28.00f,1.00f,7.00f},
    {46,10,986.34f,302.00f,28.00f,1.00f,8.00f},
    {37,10,1008.44f,302.00f,28.00f,1.00f,9.00f},
    {44,8,820.00f,392.00f,86.00f,1.00f,0.00f},
    {73,8,874.35f,392.00f,86.00f,1.00f,1.00f},
    {83,8,901.27f,392.00f,86.00f,1.00f,2.00f},
    {84,8,937.56f,392.00f,86.00f,1.00f,3.00f},
    {69,8,968.01f,392.00f,86.00f,1.00f,4.00f},
    {78,8,1009.63f,392.00f,86.00f,1.00f,5.00f},
    {73,8,1059.25f,392.00f,86.00f,1.00f,6.00f},
    {78,8,1086.17f,392.00f,86.00f,1.00f,7.00f},
    {71,8,1135.79f,392.00f,86.00f,1.00f,8.00f},
    {51,2,824.00f,452.00f,30.00f,1.00f,0.00f},
    {80,2,839.93f,452.00f,30.00f,1.00f,1.00f},
    {69,2,857.09f,452.00f,30.00f,1.00f,2.00f},
    {65,2,871.76f,452.00f,30.00f,1.00f,3.00f},
    {75,2,886.28f,452.00f,30.00f,1.00f,4.00f},
    {14,2,902.42f,452.00f,30.00f,1.00f,5.00f},
    {57,2,917.42f,452.00f,30.00f,1.00f,7.00f},
    {79,2,936.86f,452.00f,30.00f,1.00f,8.00f},
    {85,2,953.06f,452.00f,30.00f,1.00f,9.00f},
    {82,2,969.89f,452.00f,30.00f,1.00f,10.00f},
    {87,2,989.30f,452.00f,30.00f,1.00f,12.00f},
    {79,2,1011.89f,452.00f,30.00f,1.00f,13.00f},
    {82,2,1028.09f,452.00f,30.00f,1.00f,14.00f},
    {68,2,1040.00f,452.00f,30.00f,1.00f,15.00f},
    {83,2,1056.77f,452.00f,30.00f,1.00f,16.00f},
    {65,2,1077.23f,452.00f,30.00f,1.00f,18.00f},
    {80,2,1091.90f,452.00f,30.00f,1.00f,19.00f},
    {80,2,1108.91f,452.00f,30.00f,1.00f,20.00f},
    {69,2,1126.07f,452.00f,30.00f,1.00f,21.00f},
    {65,2,1140.74f,452.00f,30.00f,1.00f,22.00f},
    {82,2,1155.41f,452.00f,30.00f,1.00f,23.00f},
    {72,2,1174.82f,452.00f,30.00f,1.00f,25.00f},
    {69,2,1192.28f,452.00f,30.00f,1.00f,26.00f},
    {82,2,1206.80f,452.00f,30.00f,1.00f,27.00f},
    {69,2,1218.71f,452.00f,30.00f,1.00f,28.00f},
    {14,2,1232.93f,452.00f,30.00f,1.00f,29.00f},
    {57,3,824.00f,532.00f,28.00f,1.00f,0.00f},
    {47,3,842.98f,532.00f,28.00f,1.00f,1.00f},
    {53,3,865.30f,532.00f,28.00f,1.00f,2.00f},
    {55,32768,820.00f,592.00f,52.00f,1.00f,0.00f},
    {72,32768,871.01f,592.00f,52.00f,1.00f,1.00f},
    {65,32768,901.02f,592.00f,52.00f,1.00f,2.00f},
    {84,32768,926.44f,592.00f,52.00f,1.00f,3.00f},
    {72,32768,957.85f,592.00f,52.00f,1.00f,5.00f},
    {65,32768,987.86f,592.00f,52.00f,1.00f,6.00f},
    {80,32768,1013.28f,592.00f,52.00f,1.00f,7.00f},
    {80,32768,1042.77f,592.00f,52.00f,1.00f,8.00f},
    {69,32768,1072.51f,592.00f,52.00f,1.00f,9.00f},
    {78,32768,1097.68f,592.00f,52.00f,1.00f,10.00f},
    {69,32768,1127.94f,592.00f,52.00f,1.00f,11.00f},
    {68,32768,1153.11f,592.00f,52.00f,1.00f,12.00f},
    {79,32768,1195.18f,592.00f,52.00f,1.00f,14.00f},
    {78,32768,1223.26f,592.00f,52.00f,1.00f,15.00f},
    {84,32768,1266.52f,592.00f,52.00f,1.00f,17.00f},
    {72,32768,1284.93f,592.00f,52.00f,1.00f,18.00f},
    {69,32768,1315.20f,592.00f,52.00f,1.00f,19.00f},
    {78,32768,1353.36f,592.00f,52.00f,1.00f,21.00f},
    {73,32768,1383.37f,592.00f,52.00f,1.00f,22.00f},
    {71,32768,1399.64f,592.00f,52.00f,1.00f,23.00f},
    {72,32768,1427.52f,592.00f,52.00f,1.00f,24.00f},
    {84,32768,1457.78f,592.00f,52.00f,1.00f,25.00f},
    {79,32768,1489.19f,592.00f,52.00f,1.00f,27.00f},
    {70,32768,1517.27f,592.00f,52.00f,1.00f,28.00f},
    {84,32768,1548.05f,592.00f,52.00f,1.00f,30.00f},
    {72,32768,1566.46f,592.00f,52.00f,1.00f,31.00f},
    {69,32768,1596.72f,592.00f,52.00f,1.00f,32.00f},
    {83,32768,820.00f,664.00f,52.00f,1.00f,34.00f},
    {84,32768,841.94f,664.00f,52.00f,1.00f,35.00f},
    {79,32768,860.35f,664.00f,52.00f,1.00f,36.00f},
    {82,32768,888.43f,664.00f,52.00f,1.00f,37.00f},
    {77,32768,909.08f,664.00f,52.00f,1.00f,38.00f},
    {31,32768,952.76f,664.00f,52.00f,1.00f,39.00f},
    {51,7,158.00f,1004.00f,32.00f,1.00f,0.00f},
    {69,7,175.63f,1004.00f,32.00f,1.00f,1.00f},
    {78,7,191.12f,1004.00f,32.00f,1.00f,2.00f},
    {68,7,209.74f,1004.00f,32.00f,1.00f,3.00f},
    {35,7,378.00f,1004.00f,32.00f,1.00f,0.00f},
    {65,7,401.23f,1004.00f,32.00f,1.00f,1.00f},
    {78,7,416.88f,1004.00f,32.00f,1.00f,2.00f},
    {67,7,435.50f,1004.00f,32.00f,1.00f,3.00f},
    {69,7,450.83f,1004.00f,32.00f,1.00f,4.00f},
    {76,7,466.32f,1004.00f,32.00f,1.00f,5.00f},
    {42,7,598.00f,1004.00f,32.00f,1.00f,0.00f},
    {79,7,609.84f,1004.00f,32.00f,1.00f,1.00f},
    {85,7,627.12f,1004.00f,32.00f,1.00f,2.00f},
    {82,7,645.07f,1004.00f,32.00f,1.00f,3.00f},
    {78,7,657.78f,1004.00f,32.00f,1.00f,4.00f},
    {65,7,676.24f,1004.00f,32.00f,1.00f,5.00f},
    {76,7,691.73f,1004.00f,32.00f,1.00f,6.00f},
};
#define WORDS_DEMO2_COUNT 98

WORDS_TABLE WordsLetter WORDS_DEMO3[] = {
    {42,8,230.00f,210.00f,76.00f,1.00f,0.00f},
    {79,8,258.12f,210.00f,76.00f,1.00f,1.00f},
    {85,8,299.16f,210.00f,76.00f,1.00f,2.00f},
    {82,8,341.80f,210.00f,76.00f,1.00f,3.00f},
    {78,8,371.97f,210.00f,76.00f,1.00f,4.00f},
    {65,8,415.82f,210.00f,76.00f,1.00f,5.00f},
    {76,8,452.60f,210.00f,76.00f,1.00f,6.00f},
    {18,2,232.00f,254.00f,30.00f,1.00f,0.00f},
    {22,2,247.00f,254.00f,30.00f,1.00f,1.00f},
    {36,2,269.50f,254.00f,30.00f,1.00f,3.00f},
    {69,2,292.75f,254.00f,30.00f,1.00f,4.00f},
    {67,2,307.27f,254.00f,30.00f,1.00f,5.00f},
    {69,2,321.64f,254.00f,30.00f,1.00f,6.00f},
    {77,2,336.16f,254.00f,30.00f,1.00f,7.00f},
    {66,2,361.66f,254.00f,30.00f,1.00f,8.00f},
    {69,2,378.61f,254.00f,30.00f,1.00f,9.00f},
    {82,2,393.13f,254.00f,30.00f,1.00f,10.00f},
    {12,2,403.54f,254.00f,30.00f,1.00f,11.00f},
    {69,2,418.54f,254.00f,30.00f,1.00f,13.00f},
    {86,2,433.06f,254.00f,30.00f,1.00f,14.00f},
    {69,2,447.46f,254.00f,30.00f,1.00f,15.00f},
    {78,2,461.98f,254.00f,30.00f,1.00f,16.00f},
    {73,2,479.29f,254.00f,30.00f,1.00f,17.00f},
    {78,2,488.68f,254.00f,30.00f,1.00f,18.00f},
    {71,2,505.99f,254.00f,30.00f,1.00f,19.00f},
    {46,3,1324.00f,208.00f,32.00f,1.00f,0.00f},
    {79,3,1349.57f,208.00f,32.00f,1.00f,1.00f},
    {84,3,1366.85f,208.00f,32.00f,1.00f,2.00f},
    {69,3,1378.18f,208.00f,32.00f,1.00f,3.00f},
    {83,3,1393.66f,208.00f,32.00f,1.00f,4.00f},
    {48,2,1474.00f,208.00f,32.00f,1.00f,0.00f},
    {69,2,1493.78f,208.00f,32.00f,1.00f,1.00f},
    {79,2,1509.26f,208.00f,32.00f,1.00f,2.00f},
    {80,2,1526.54f,208.00f,32.00f,1.00f,3.00f},
    {76,2,1544.69f,208.00f,32.00f,1.00f,4.00f},
    {69,2,1554.10f,208.00f,32.00f,1.00f,5.00f},
    {48,2,1640.00f,208.00f,32.00f,1.00f,0.00f},
    {76,2,1660.42f,208.00f,32.00f,1.00f,1.00f},
    {65,2,1669.82f,208.00f,32.00f,1.00f,2.00f},
    {67,2,1685.47f,208.00f,32.00f,1.00f,3.00f},
    {69,2,1700.80f,208.00f,32.00f,1.00f,4.00f},
    {83,2,1716.29f,208.00f,32.00f,1.00f,5.00f},
    {45,3,230.00f,352.00f,36.00f,1.00f,0.00f},
    {73,3,264.52f,352.00f,36.00f,1.00f,1.00f},
    {82,3,275.79f,352.00f,36.00f,1.00f,2.00f},
    {65,3,290.44f,352.00f,36.00f,1.00f,3.00f},
    {12,3,308.05f,352.00f,36.00f,1.00f,4.00f},
    {69,3,326.05f,352.00f,36.00f,1.00f,6.00f},
    {65,3,343.65f,352.00f,36.00f,1.00f,7.00f},
    {83,3,361.26f,352.00f,36.00f,1.00f,8.00f},
    {84,3,376.45f,352.00f,36.00f,1.00f,9.00f},
    {68,3,398.19f,352.00f,36.00f,1.00f,11.00f},
    {79,3,418.32f,352.00f,36.00f,1.00f,12.00f},
    {67,3,437.94f,352.00f,36.00f,1.00f,13.00f},
    {75,3,455.18f,352.00f,36.00f,1.00f,14.00f},
    {52,9,230.00f,404.00f,38.00f,1.00f,0.00f},
    {72,9,255.61f,404.00f,38.00f,1.00f,1.00f},
    {69,9,277.73f,404.00f,38.00f,1.00f,2.00f},
    {83,9,305.62f,404.00f,38.00f,1.00f,4.00f},
    {84,9,321.66f,404.00f,38.00f,1.00f,5.00f},
    {79,9,335.11f,404.00f,38.00f,1.00f,6.00f},
    {82,9,355.63f,404.00f,38.00f,1.00f,7.00f},
    {77,9,370.71f,404.00f,38.00f,1.00f,8.00f},
    {84,9,412.89f,404.00f,38.00f,1.00f,10.00f},
    {79,9,426.35f,404.00f,38.00f,1.00f,11.00f},
    {79,9,447.06f,404.00f,38.00f,1.00f,12.00f},
    {75,9,467.58f,404.00f,38.00f,1.00f,13.00f},
    {72,9,498.28f,404.00f,38.00f,1.00f,15.00f},
    {69,9,520.40f,404.00f,38.00f,1.00f,16.00f},
    {82,9,538.79f,404.00f,38.00f,1.00f,17.00f},
    {78,9,563.37f,404.00f,38.00f,1.00f,19.00f},
    {69,9,585.49f,404.00f,38.00f,1.00f,20.00f},
    {84,9,603.88f,404.00f,38.00f,1.00f,21.00f},
    {83,9,617.33f,404.00f,38.00f,1.00f,22.00f},
    {14,9,633.37f,404.00f,38.00f,1.00f,23.00f},
    {51,9,652.37f,404.00f,38.00f,1.00f,25.00f},
    {72,9,672.55f,404.00f,38.00f,1.00f,26.00f},
    {69,9,694.66f,404.00f,38.00f,1.00f,27.00f},
    {72,9,722.56f,404.00f,38.00f,1.00f,29.00f},
    {65,9,744.48f,404.00f,38.00f,1.00f,30.00f},
    {83,9,763.06f,404.00f,38.00f,1.00f,31.00f},
    {84,9,788.98f,404.00f,38.00f,1.00f,33.00f},
    {72,9,802.43f,404.00f,38.00f,1.00f,34.00f},
    {69,9,824.55f,404.00f,38.00f,1.00f,35.00f},
    {76,9,230.00f,460.00f,38.00f,1.00f,37.00f},
    {69,9,241.17f,460.00f,38.00f,1.00f,38.00f},
    {78,9,259.56f,460.00f,38.00f,1.00f,39.00f},
    {83,9,281.68f,460.00f,38.00f,1.00f,40.00f},
    {12,9,297.72f,460.00f,38.00f,1.00f,41.00f},
    {65,9,316.72f,460.00f,38.00f,1.00f,43.00f},
    {78,9,335.30f,460.00f,38.00f,1.00f,44.00f},
    {68,9,357.41f,460.00f,38.00f,1.00f,45.00f},
    {87,9,388.16f,460.00f,38.00f,1.00f,47.00f},
    {65,9,416.77f,460.00f,38.00f,1.00f,48.00f},
    {78,9,435.35f,460.00f,38.00f,1.00f,49.00f},
    {84,9,457.47f,460.00f,38.00f,1.00f,50.00f},
    {83,9,470.92f,460.00f,38.00f,1.00f,51.00f},
    {84,9,496.84f,460.00f,38.00f,1.00f,53.00f},
    {87,9,510.29f,460.00f,38.00f,1.00f,54.00f},
    {73,9,538.90f,460.00f,38.00f,1.00f,55.00f},
    {78,9,550.80f,460.00f,38.00f,1.00f,56.00f},
    {69,9,572.91f,460.00f,38.00f,1.00f,57.00f},
    {70,9,600.80f,460.00f,38.00f,1.00f,59.00f},
    {79,9,613.80f,460.00f,38.00f,1.00f,60.00f},
    {82,9,634.32f,460.00f,38.00f,1.00f,61.00f},
    {73,9,658.91f,460.00f,38.00f,1.00f,63.00f},
    {84,9,670.80f,460.00f,38.00f,1.00f,64.00f},
    {14,9,684.25f,460.00f,38.00f,1.00f,65.00f},
    {52,3,230.00f,608.00f,36.00f,1.00f,0.00f},
    {79,3,252.46f,608.00f,36.00f,1.00f,1.00f},
    {82,3,280.90f,608.00f,36.00f,1.00f,3.00f},
    {69,3,295.20f,608.00f,36.00f,1.00f,4.00f},
    {77,3,312.62f,608.00f,36.00f,1.00f,5.00f},
    {69,3,343.58f,608.00f,36.00f,1.00f,6.00f},
    {77,3,361.00f,608.00f,36.00f,1.00f,7.00f},
    {66,3,391.60f,608.00f,36.00f,1.00f,8.00f},
    {69,3,411.94f,608.00f,36.00f,1.00f,9.00f},
    {82,3,429.37f,608.00f,36.00f,1.00f,10.00f},
    {52,9,274.00f,688.00f,36.00f,1.00f,0.00f},
    {72,9,298.26f,688.00f,36.00f,1.00f,1.00f},
    {69,9,319.22f,688.00f,36.00f,1.00f,2.00f},
    {76,9,345.64f,688.00f,36.00f,1.00f,4.00f},
    {73,9,356.22f,688.00f,36.00f,1.00f,5.00f},
    {71,9,367.49f,688.00f,36.00f,1.00f,6.00f},
    {72,9,386.79f,688.00f,36.00f,1.00f,7.00f},
    {84,9,407.74f,688.00f,36.00f,1.00f,8.00f},
    {83,9,429.48f,688.00f,36.00f,1.00f,10.00f},
    {84,9,444.68f,688.00f,36.00f,1.00f,11.00f},
    {65,9,457.42f,688.00f,36.00f,1.00f,12.00f},
    {89,9,474.84f,688.00f,36.00f,1.00f,13.00f},
    {83,9,492.12f,688.00f,36.00f,1.00f,14.00f},
    {68,9,516.68f,688.00f,36.00f,1.00f,16.00f},
    {65,9,536.80f,688.00f,36.00f,1.00f,17.00f},
    {82,9,554.40f,688.00f,36.00f,1.00f,18.00f},
    {75,9,568.70f,688.00f,36.00f,1.00f,19.00f},
    {14,9,588.06f,688.00f,36.00f,1.00f,20.00f},
    {47,9,274.00f,742.00f,36.00f,1.00f,0.00f},
    {84,9,303.05f,742.00f,36.00f,1.00f,1.00f},
    {84,9,315.80f,742.00f,36.00f,1.00f,2.00f},
    {79,9,328.54f,742.00f,36.00f,1.00f,3.00f},
    {75,9,356.98f,742.00f,36.00f,1.00f,5.00f},
    {69,9,376.35f,742.00f,36.00f,1.00f,6.00f},
    {69,9,393.77f,742.00f,36.00f,1.00f,7.00f},
    {80,9,411.20f,742.00f,36.00f,1.00f,8.00f},
    {83,9,431.61f,742.00f,36.00f,1.00f,9.00f},
    {84,9,456.16f,742.00f,36.00f,1.00f,11.00f},
    {72,9,468.90f,742.00f,36.00f,1.00f,12.00f},
    {69,9,489.86f,742.00f,36.00f,1.00f,13.00f},
    {71,9,516.28f,742.00f,36.00f,1.00f,15.00f},
    {69,9,535.58f,742.00f,36.00f,1.00f,16.00f},
    {65,9,553.18f,742.00f,36.00f,1.00f,17.00f},
    {82,9,570.78f,742.00f,36.00f,1.00f,18.00f},
    {14,9,583.28f,742.00f,36.00f,1.00f,19.00f},
    {34,9,274.00f,796.00f,36.00f,1.00f,0.00f},
    {69,9,298.05f,796.00f,36.00f,1.00f,1.00f},
    {65,9,315.65f,796.00f,36.00f,1.00f,2.00f},
    {72,9,342.26f,796.00f,36.00f,1.00f,4.00f},
    {65,9,363.03f,796.00f,36.00f,1.00f,5.00f},
    {83,9,380.63f,796.00f,36.00f,1.00f,6.00f},
    {84,9,405.18f,796.00f,36.00f,1.00f,8.00f},
    {72,9,417.93f,796.00f,36.00f,1.00f,9.00f},
    {69,9,438.88f,796.00f,36.00f,1.00f,10.00f},
    {76,9,465.30f,796.00f,36.00f,1.00f,12.00f},
    {65,9,475.89f,796.00f,36.00f,1.00f,13.00f},
    {77,9,493.49f,796.00f,36.00f,1.00f,14.00f},
    {80,9,524.45f,796.00f,36.00f,1.00f,15.00f},
    {79,9,553.86f,796.00f,36.00f,1.00f,17.00f},
    {73,9,573.30f,796.00f,36.00f,1.00f,18.00f},
    {76,9,584.57f,796.00f,36.00f,1.00f,19.00f},
    {14,9,595.16f,796.00f,36.00f,1.00f,20.00f},
    {33,3,1010.00f,352.00f,36.00f,1.00f,0.00f},
    {84,3,1035.92f,352.00f,36.00f,1.00f,1.00f},
    {84,3,1057.66f,352.00f,36.00f,1.00f,3.00f},
    {72,3,1070.41f,352.00f,36.00f,1.00f,4.00f},
    {69,3,1091.36f,352.00f,36.00f,1.00f,5.00f},
    {72,3,1117.78f,352.00f,36.00f,1.00f,7.00f},
    {65,3,1138.56f,352.00f,36.00f,1.00f,8.00f},
    {82,3,1156.16f,352.00f,36.00f,1.00f,9.00f},
    {66,3,1170.45f,352.00f,36.00f,1.00f,10.00f},
    {79,3,1190.79f,352.00f,36.00f,1.00f,11.00f},
    {85,3,1210.23f,352.00f,36.00f,1.00f,12.00f},
    {82,3,1230.43f,352.00f,36.00f,1.00f,13.00f},
    {52,9,1010.00f,404.00f,38.00f,1.00f,0.00f},
    {72,9,1035.61f,404.00f,38.00f,1.00f,1.00f},
    {69,9,1057.73f,404.00f,38.00f,1.00f,2.00f},
    {83,9,1085.62f,404.00f,38.00f,1.00f,4.00f},
    {84,9,1101.66f,404.00f,38.00f,1.00f,5.00f},
    {79,9,1115.11f,404.00f,38.00f,1.00f,6.00f},
    {82,9,1135.63f,404.00f,38.00f,1.00f,7.00f},
    {77,9,1150.71f,404.00f,38.00f,1.00f,8.00f},
    {66,9,1192.89f,404.00f,38.00f,1.00f,10.00f},
    {82,9,1214.17f,404.00f,38.00f,1.00f,11.00f},
    {79,9,1229.26f,404.00f,38.00f,1.00f,12.00f},
    {75,9,1249.78f,404.00f,38.00f,1.00f,13.00f},
    {69,9,1270.22f,404.00f,38.00f,1.00f,14.00f},
    {84,9,1298.12f,404.00f,38.00f,1.00f,16.00f},
    {72,9,1311.57f,404.00f,38.00f,1.00f,17.00f},
    {69,9,1333.68f,404.00f,38.00f,1.00f,18.00f},
    {76,9,1361.58f,404.00f,38.00f,1.00f,20.00f},
    {73,9,1372.75f,404.00f,38.00f,1.00f,21.00f},
    {71,9,1384.64f,404.00f,38.00f,1.00f,22.00f},
    {72,9,1405.01f,404.00f,38.00f,1.00f,23.00f},
    {84,9,1427.13f,404.00f,38.00f,1.00f,24.00f},
    {14,9,1440.58f,404.00f,38.00f,1.00f,25.00f},
    {47,9,1010.00f,462.00f,38.00f,1.00f,27.00f},
    {84,9,1040.67f,462.00f,38.00f,1.00f,28.00f},
    {84,9,1054.12f,462.00f,38.00f,1.00f,29.00f},
    {79,9,1067.57f,462.00f,38.00f,1.00f,30.00f},
    {87,9,1097.59f,462.00f,38.00f,1.00f,32.00f},
    {65,9,1126.20f,462.00f,38.00f,1.00f,33.00f},
    {83,9,1144.79f,462.00f,38.00f,1.00f,34.00f},
    {85,9,1170.70f,462.00f,38.00f,1.00f,36.00f},
    {80,9,1192.02f,462.00f,38.00f,1.00f,37.00f},
    {84,9,1223.07f,462.00f,38.00f,1.00f,39.00f},
    {72,9,1236.52f,462.00f,38.00f,1.00f,40.00f},
    {69,9,1258.63f,462.00f,38.00f,1.00f,41.00f},
    {82,9,1277.03f,462.00f,38.00f,1.00f,42.00f},
    {69,9,1292.11f,462.00f,38.00f,1.00f,43.00f},
    {66,9,1320.00f,462.00f,38.00f,1.00f,45.00f},
    {69,9,1341.47f,462.00f,38.00f,1.00f,46.00f},
    {70,9,1359.87f,462.00f,38.00f,1.00f,47.00f},
    {79,9,1372.86f,462.00f,38.00f,1.00f,48.00f},
    {82,9,1393.38f,462.00f,38.00f,1.00f,49.00f},
    {69,9,1408.47f,462.00f,38.00f,1.00f,50.00f},
    {73,9,1436.36f,462.00f,38.00f,1.00f,52.00f},
    {84,9,1448.25f,462.00f,38.00f,1.00f,53.00f},
    {14,9,1461.71f,462.00f,38.00f,1.00f,54.00f},
    {51,9,1010.00f,520.00f,38.00f,1.00f,56.00f},
    {84,9,1030.56f,520.00f,38.00f,1.00f,57.00f},
    {69,9,1044.01f,520.00f,38.00f,1.00f,58.00f},
    {78,9,1062.40f,520.00f,38.00f,1.00f,59.00f},
    {83,9,1094.02f,520.00f,38.00f,1.00f,61.00f},
    {65,9,1110.43f,520.00f,38.00f,1.00f,62.00f},
    {84,9,1129.02f,520.00f,38.00f,1.00f,63.00f},
    {87,9,1151.97f,520.00f,38.00f,1.00f,65.00f},
    {73,9,1180.58f,520.00f,38.00f,1.00f,66.00f},
    {84,9,1192.48f,520.00f,38.00f,1.00f,67.00f},
    {72,9,1205.93f,520.00f,38.00f,1.00f,68.00f},
    {72,9,1237.54f,520.00f,38.00f,1.00f,70.00f},
    {73,9,1259.47f,520.00f,38.00f,1.00f,71.00f},
    {83,9,1271.36f,520.00f,38.00f,1.00f,72.00f},
    {66,9,1297.28f,520.00f,38.00f,1.00f,74.00f},
    {65,9,1318.75f,520.00f,38.00f,1.00f,75.00f},
    {67,9,1337.33f,520.00f,38.00f,1.00f,76.00f},
    {75,9,1355.53f,520.00f,38.00f,1.00f,77.00f},
    {84,9,1386.24f,520.00f,38.00f,1.00f,79.00f},
    {85,9,1399.69f,520.00f,38.00f,1.00f,80.00f},
    {82,9,1421.01f,520.00f,38.00f,1.00f,81.00f},
    {78,9,1436.09f,520.00f,38.00f,1.00f,82.00f},
    {69,9,1458.21f,520.00f,38.00f,1.00f,83.00f},
    {68,9,1476.60f,520.00f,38.00f,1.00f,84.00f},
    {14,9,1497.84f,520.00f,38.00f,1.00f,85.00f},
    {48,9,1010.00f,578.00f,38.00f,1.00f,87.00f},
    {73,9,1034.24f,578.00f,38.00f,1.00f,88.00f},
    {80,9,1046.14f,578.00f,38.00f,1.00f,89.00f},
    {83,9,1077.18f,578.00f,38.00f,1.00f,91.00f},
    {65,9,1093.60f,578.00f,38.00f,1.00f,92.00f},
    {87,9,1112.18f,578.00f,38.00f,1.00f,93.00f},
    {65,9,1150.30f,578.00f,38.00f,1.00f,95.00f},
    {86,9,1178.38f,578.00f,38.00f,1.00f,97.00f},
    {69,9,1196.62f,578.00f,38.00f,1.00f,98.00f},
    {82,9,1215.01f,578.00f,38.00f,1.00f,99.00f},
    {89,9,1230.10f,578.00f,38.00f,1.00f,100.00f},
    {76,9,1257.84f,578.00f,38.00f,1.00f,102.00f},
    {65,9,1269.01f,578.00f,38.00f,1.00f,103.00f},
    {82,9,1287.59f,578.00f,38.00f,1.00f,104.00f},
    {71,9,1302.68f,578.00f,38.00f,1.00f,105.00f},
    {69,9,1323.04f,578.00f,38.00f,1.00f,106.00f},
    {71,9,1350.94f,578.00f,38.00f,1.00f,108.00f},
    {85,9,1371.68f,578.00f,38.00f,1.00f,109.00f},
    {76,9,1393.00f,578.00f,38.00f,1.00f,110.00f},
    {76,9,1404.17f,578.00f,38.00f,1.00f,111.00f},
    {14,9,1415.35f,578.00f,38.00f,1.00f,112.00f},
    {33,3,1010.00f,664.00f,36.00f,1.00f,0.00f},
    {76,3,1046.00f,664.00f,36.00f,1.00f,2.00f},
    {73,3,1056.58f,664.00f,36.00f,1.00f,3.00f},
    {78,3,1067.85f,664.00f,36.00f,1.00f,4.00f},
    {69,3,1088.80f,664.00f,36.00f,1.00f,5.00f},
    {84,3,1115.23f,664.00f,36.00f,1.00f,7.00f},
    {79,3,1127.97f,664.00f,36.00f,1.00f,8.00f},
    {75,3,1156.41f,664.00f,36.00f,1.00f,10.00f},
    {69,3,1175.78f,664.00f,36.00f,1.00f,11.00f},
    {69,3,1193.20f,664.00f,36.00f,1.00f,12.00f},
    {80,3,1210.63f,664.00f,36.00f,1.00f,13.00f},
    {52,9,1010.00f,720.00f,36.00f,1.00f,0.00f},
    {73,9,1034.26f,720.00f,36.00f,1.00f,1.00f},
    {68,9,1045.53f,720.00f,36.00f,1.00f,2.00f},
    {69,9,1065.66f,720.00f,36.00f,1.00f,3.00f},
    {84,9,1092.08f,720.00f,36.00f,1.00f,5.00f},
    {85,9,1104.82f,720.00f,36.00f,1.00f,6.00f},
    {82,9,1125.02f,720.00f,36.00f,1.00f,7.00f},
    {78,9,1139.31f,720.00f,36.00f,1.00f,8.00f},
    {83,9,1160.26f,720.00f,36.00f,1.00f,9.00f},
    {65,9,1184.82f,720.00f,36.00f,1.00f,11.00f},
    {70,9,1202.06f,720.00f,36.00f,1.00f,12.00f},
    {84,9,1214.37f,720.00f,36.00f,1.00f,13.00f},
    {69,9,1227.12f,720.00f,36.00f,1.00f,14.00f},
    {82,9,1244.54f,720.00f,36.00f,1.00f,15.00f},
    {68,9,1267.83f,720.00f,36.00f,1.00f,17.00f},
    {85,9,1287.96f,720.00f,36.00f,1.00f,18.00f},
    {83,9,1308.15f,720.00f,36.00f,1.00f,19.00f},
    {75,9,1323.70f,720.00f,36.00f,1.00f,20.00f},
    {14,9,1343.07f,720.00f,36.00f,1.00f,21.00f},
    {43,9,1361.07f,720.00f,36.00f,1.00f,23.00f},
    {69,9,1386.24f,720.00f,36.00f,1.00f,24.00f},
    {69,9,1403.66f,720.00f,36.00f,1.00f,25.00f},
    {80,9,1421.08f,720.00f,36.00f,1.00f,26.00f},
    {84,9,1450.50f,720.00f,36.00f,1.00f,28.00f},
    {72,9,1463.24f,720.00f,36.00f,1.00f,29.00f},
    {69,9,1484.19f,720.00f,36.00f,1.00f,30.00f},
    {76,9,1510.62f,720.00f,36.00f,1.00f,32.00f},
    {65,9,1521.20f,720.00f,36.00f,1.00f,33.00f},
    {77,9,1538.80f,720.00f,36.00f,1.00f,34.00f},
    {80,9,1569.76f,720.00f,36.00f,1.00f,35.00f},
    {84,9,1010.00f,774.00f,36.00f,1.00f,37.00f},
    {82,9,1023.10f,774.00f,36.00f,1.00f,38.00f},
    {73,9,1037.40f,774.00f,36.00f,1.00f,39.00f},
    {77,9,1048.66f,774.00f,36.00f,1.00f,40.00f},
    {77,9,1079.62f,774.00f,36.00f,1.00f,41.00f},
    {69,9,1110.58f,774.00f,36.00f,1.00f,42.00f},
    {68,9,1128.01f,774.00f,36.00f,1.00f,43.00f},
    {14,9,1148.13f,774.00f,36.00f,1.00f,44.00f},
    {17,2,1680.00f,872.00f,28.00f,1.00f,0.00f},
    {35,7,158.00f,1004.00f,32.00f,1.00f,0.00f},
    {76,7,181.23f,1004.00f,32.00f,1.00f,1.00f},
    {79,7,190.64f,1004.00f,32.00f,1.00f,2.00f},
    {83,7,207.92f,1004.00f,32.00f,1.00f,3.00f},
    {69,7,221.74f,1004.00f,32.00f,1.00f,4.00f},
    {52,7,494.00f,1004.00f,32.00f,1.00f,0.00f},
    {85,7,515.25f,1004.00f,32.00f,1.00f,1.00f},
    {82,7,533.20f,1004.00f,32.00f,1.00f,2.00f},
    {78,7,545.90f,1004.00f,32.00f,1.00f,3.00f},
    {80,7,572.53f,1004.00f,32.00f,1.00f,5.00f},
    {65,7,590.83f,1004.00f,32.00f,1.00f,6.00f},
    {71,7,606.32f,1004.00f,32.00f,1.00f,7.00f},
    {69,7,623.47f,1004.00f,32.00f,1.00f,8.00f},
};
#define WORDS_DEMO3_COUNT 336
/* WORDS_DEMO_END */

#define WORDS_DRAW_FN(ID, NAME, COUNT) \
FN float3 words_draw_##ID(Frame f, float x, float y, float3 col) \
{ \
    float shadow = 0.0f; \
    for (unsigned i = 0u; i < (COUNT); i++) { \
        const WordsLetter l = NAME[i]; \
        float a = l.alpha; \
        if (l.style & WORDS_ANIM_BIT) a *= g_sat(f.time * WORDS_STREAM_RATE - l.order); \
        if (a > 0.002f) { \
            const WordsGlyph g = WORDS_GLYPHS[l.glyph]; \
            if (g.width != 0u) { \
                const float scale = l.size / (float)WORDS_GRID; \
                const float pad = l.size * 0.17f; \
                const float gx0 = l.x + (float)g.left * scale - pad; \
                const float gx1 = l.x + (float)((int)g.left + (int)g.width) * scale + pad; \
                const float gy0 = l.y - (float)g.top * scale - pad; \
                const float gy1 = l.y - (float)((int)g.top - (int)g.height) * scale + pad; \
                if (x >= gx0 && x <= gx1 && y >= gy0 && y <= gy1) { \
                    const float s = w_letter_shadow_raw(l, x, y) * a * WORDS_SHADOW_ALPHA; \
                    if (s > shadow) shadow = s; \
                } \
            } \
        } \
    } \
    if (shadow > 0.0f) col = w_over(col, WC_SHADOW, shadow); \
    for (unsigned i = 0u; i < (COUNT); i++) { \
        const WordsLetter l = NAME[i]; \
        float a = l.alpha; \
        if (l.style & WORDS_ANIM_BIT) a *= g_sat(f.time * WORDS_STREAM_RATE - l.order); \
        if (a > 0.002f) { \
            const WordsGlyph g = WORDS_GLYPHS[l.glyph]; \
            if (g.width != 0u) { \
                const float scale = l.size / (float)WORDS_GRID; \
                const float gx0 = l.x + (float)g.left * scale - 2.0f; \
                const float gx1 = l.x + (float)((int)g.left + (int)g.width) * scale + 2.0f; \
                const float gy0 = l.y - (float)g.top * scale - 2.0f; \
                const float gy1 = l.y - (float)((int)g.top - (int)g.height) * scale + 2.0f; \
                if (x >= gx0 && x <= gx1 && y >= gy0 && y <= gy1) { \
                    const float cov = w_letter_cover_raw(l, x, y) * a; \
                    if (cov > 0.0f) col = w_over(col, words_style_color(l.style), cov); \
                } \
            } \
        } \
    } \
    return col; \
}

WORDS_DRAW_FN(0, WORDS_DEMO0, WORDS_DEMO0_COUNT)
WORDS_DRAW_FN(1, WORDS_DEMO1, WORDS_DEMO1_COUNT)
WORDS_DRAW_FN(2, WORDS_DEMO2, WORDS_DEMO2_COUNT)
WORDS_DRAW_FN(3, WORDS_DEMO3, WORDS_DEMO3_COUNT)

FN float3 words_backdrop(Frame f, float x, float y, float2 glow, float strength)
{
    const float u = x * (1.0f / 1920.0f), v = y * (1.0f / 1080.0f);
    const float3 seed = mix3(WC_BG_TOP, WC_BG_BOTTOM, g_smooth(0.0f, 1.0f, v));
    const float2 cool = f2(u - 0.80f, (v - 0.18f) * 1.15f);
    float3 col = seed + WC_SEA * (g_exp(-dot2(cool, cool) * 3.8f) * 0.045f);
    const float2 d = f2((u - glow.x * (1.0f / 1920.0f)) * 1.25f, v - glow.y * (1.0f / 1080.0f));
    const float breath = 0.94f + 0.06f * (0.5f + 0.5f * g_sin(f.time * 0.8f));
    const float nearby = g_smooth(0.47f, 0.10f, length2(d));
    const float halo = g_exp(-dot2(d, d) * 5.2f) * nearby * strength * breath;
    col = col + (WC_AMBER2 * 0.55f + WC_ORANGE * 0.45f) * halo;
    const float2 vc = f2((u - 0.5f) * 1.08f, (v - 0.5f) * 0.94f);
    const float vig = g_smooth(0.28f, 0.78f, length2(vc));
    return col * (1.0f - 0.36f * vig);
}

FN float words_button_mark(float2 p, float2 c, float r, int kind)
{
    const float stroke = r * 0.065f;
    if (kind == 0) {
        const float2 a = f2(r * 0.36f, r * 0.36f);
        const float s1 = w_sd_capsule(p, f2(c.x - a.x, c.y - a.y), f2(c.x + a.x, c.y + a.y), stroke);
        const float s2 = w_sd_capsule(p, f2(c.x - a.x, c.y + a.y), f2(c.x + a.x, c.y - a.y), stroke);
        return s1 < s2 ? s1 : s2;
    }
    if (kind == 1) return w_sd_ring(p, c, r * 0.39f, stroke);
    if (kind == 2) {
        const float sd = w_sd_box(p, c, f2(r * 0.33f, r * 0.33f), r * 0.05f);
        return g_abs(sd) - stroke;
    }
    if (kind == 3) {
        const float2 a = f2(c.x, c.y - r * 0.38f);
        const float2 b = f2(c.x - r * 0.36f, c.y + r * 0.30f);
        const float2 d = f2(c.x + r * 0.36f, c.y + r * 0.30f);
        const float s1 = w_sd_capsule(p, a, b, stroke);
        const float s2 = w_sd_capsule(p, b, d, stroke);
        const float s3 = w_sd_capsule(p, d, a, stroke);
        return g_min(s1, g_min(s2, s3));
    }
    const float sd = w_sd_box(p, c, f2(r * 0.52f, r * 0.28f), r * 0.14f);
    return g_abs(sd) - stroke;
}

FN float3 words_prompt_icon(float x, float y, float2 c, float r, int kind, float3 col)
{
    const float2 p = f2(x, y);
    const float disc = w_sd_circle(p, c, r);
    col = w_over(col, WC_DISC, w_cov(disc) * 0.90f);
    col = w_over(col, WC_DISC_EDGE, w_cov(g_abs(disc) - 1.2f) * 0.75f);
    float3 ink = WC_BTN_CROSS;
    if (kind == 1) ink = WC_BTN_CIRCLE;
    else if (kind == 2) ink = WC_BTN_SQUARE;
    else if (kind == 3) ink = WC_BTN_TRIANGLE;
    else if (kind == 4) ink = WC_BTN_SHOULDER;
    const float sd = words_button_mark(p, c, r, kind);
    return w_over(col, ink, w_cov(sd) * 0.92f);
}

FN float3 words_choice_panel(float x, float y, float x0, float y0, float x1, float y1, int selected, float3 col)
{
    const float2 p = f2(x, y);
    const float2 c = f2((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
    const float2 half_size = f2((x1 - x0) * 0.5f, (y1 - y0) * 0.5f);
    const float sd = w_sd_box(p, c, half_size, 17.0f);
    float3 fill = WC_CHOICE, border = WC_PANEL_EDGE;
    if (selected) { fill = WC_CHOICE_SEL; border = WC_CHOICE_EDGE; }
    col = w_over(col, fill, w_cov(sd) * (selected ? 0.92f : 0.78f));
    col = w_over(col, border, w_cov(g_abs(sd + 1.0f) - 1.3f) * (selected ? 0.85f : 0.55f));
    if (selected) {
        const float bar = w_sd_capsule(p, f2(x0 + 18.0f, y0 + 17.0f), f2(x0 + 18.0f, y1 - 17.0f), 3.2f);
        col = w_over(col, WC_AMBER, w_cov(bar) * 0.95f);
    }
    const float2 m = f2(x0 + 47.0f, (y0 + y1) * 0.5f);
    if (selected) {
        const float dia = (g_abs(x - m.x) + g_abs(y - m.y)) * 0.7071f - 7.5f;
        col = w_over(col, WC_AMBER, w_cov(dia) * 0.95f);
    } else {
        const float dia = g_abs((g_abs(x - m.x) + g_abs(y - m.y)) * 0.7071f - 6.5f) - 1.4f;
        col = w_over(col, WC_MUTED, w_cov(dia) * 0.75f);
    }
    return col;
}

FN float3 words_journal_panel(float x, float y, float3 col)
{
    const float2 p = f2(x, y);
    const float shadow_sd = w_sd_box(f2(x - 4.0f, y - 9.0f), f2(960.0f, 520.0f), f2(818.0f, 420.0f), 19.0f);
    const float sh = g_smooth(0.0f, 1.0f, g_sat(0.5f - shadow_sd / 34.0f));
    col = w_over(col, WC_SHADOW, sh * 0.45f);
    const float sd = w_sd_box(p, f2(960.0f, 514.0f), f2(810.0f, 414.0f), 16.0f);
    const float inside = w_cov(sd);
    col = w_over(col, WC_PANEL, inside * 0.93f);
    const float edge = w_cov(g_abs(sd + 1.0f) - 1.2f);
    col = w_over(col, WC_PANEL_EDGE, edge * 0.68f);
    const float binding = w_sd_box(p, f2(168.0f, 514.0f), f2(18.0f, 414.0f), 8.0f);
    col = w_over(col, WC_PANEL2, w_cov(g_max(binding, sd)) * 0.65f);
    col = w_over(col, WC_AMBER2, w_cov(g_max(w_sd_capsule(p, f2(186.0f, 132.0f), f2(186.0f, 896.0f), 1.1f), sd)) * 0.45f);
    return col;
}

FN float3 words_mic_shape(float x, float y, float2 c, float s, float3 col)
{
    const float2 p = f2(x, y);
    const float2 q = f2((x - c.x) / s, (y - c.y) / s);
    const float body = w_sd_box(q, f2(0.0f, -0.20f), f2(0.20f, 0.34f), 0.19f) * s;
    col = w_over(col, WC_CREAM, w_cov(body) * 0.96f);
    for (int i = 0; i < 3; i++) {
        const float yy = (-0.38f + (float)i * 0.15f) * s;
        const float line = w_sd_capsule(p, f2(c.x - 0.115f * s, c.y + yy), f2(c.x + 0.115f * s, c.y + yy), 0.018f * s);
        col = w_over(col, WC_DISC, w_cov(line) * 0.72f);
    }
    const float arc = g_max(w_sd_ring(q, f2(0.0f, -0.18f), 0.43f, 0.035f), -q.y - 0.10f) * s;
    col = w_over(col, WC_MUTED2, w_cov(arc) * 0.95f);
    const float stem = w_sd_capsule(q, f2(0.0f, 0.24f), f2(0.0f, 0.52f), 0.038f) * s;
    col = w_over(col, WC_MUTED2, w_cov(stem) * 0.95f);
    const float base = w_sd_capsule(q, f2(-0.25f, 0.54f), f2(0.25f, 0.54f), 0.04f) * s;
    return w_over(col, WC_MUTED2, w_cov(base) * 0.95f);
}

FN float3 words_mic_indicator(Frame f, float x, float y, float2 c, float s, float3 col)
{
    const float2 p = f2(x, y);
    const float pulse = 0.5f + 0.5f * g_sin(f.time * 1.9f);
    const float2 gv = f2((x - c.x) / (s * 2.3f), (y - c.y) / (s * 2.3f));
    const float glow = g_exp(-dot2(gv, gv) * 2.0f);
    col = col + WC_TEAL * (glow * (0.026f + 0.014f * pulse));
    const float disc = w_sd_circle(p, c, s * 1.06f);
    col = w_over(col, WC_DISC, w_cov(disc) * 0.88f);
    col = w_over(col, WC_DISC_EDGE, w_cov(g_abs(disc) - 1.3f) * 0.6f);
    return words_mic_shape(x, y, c, s, col);
}

FN float3 words_bars(Frame f, float x, float y, float2 c, float bar_w, float gap, float max_h, float3 col)
{
    for (int i = 0; i < 7; i++) {
        const float bx = c.x + ((float)i - 3.0f) * (bar_w + gap);
        const float wave = 0.5f + 0.5f * g_sin(f.time * 4.2f + (float)i * 1.63f + 0.4f);
        const float h = g_max(6.0f, max_h * (0.20f + 0.70f * wave));
        const float sd = w_sd_capsule(f2(x, y), f2(bx, c.y - h), f2(bx, c.y + h), bar_w * 0.5f);
        float3 ink = WC_TEAL;
        if (i == 3) ink = WC_AMBER;
        col = w_over(col, ink, w_cov(sd) * (0.55f + 0.35f * wave));
    }
    return col;
}

FN float3 words_ring_pulse(Frame f, float x, float y, float2 c, float base_r, float speed, float3 col)
{
    for (int i = 0; i < 3; i++) {
        const float phase = g_fract(f.time * speed + (float)i * (1.0f / 3.0f));
        const float r = base_r * (1.0f + 0.78f * phase);
        const float fade = g_sin(phase * PI);
        const float sd = g_abs(length2(f2(x - c.x, y - c.y)) - r) - 1.8f;
        float3 ink = WC_TEAL;
        if (i == 1) ink = WC_AMBER2;
        col = w_over(col, ink, w_cov(sd) * fade * 0.34f);
    }
    return col;
}

FN float3 words_head(Frame f, float x, float y, float2 c, float R, float3 col)
{
    const float2 q = f2((x - c.x) / R, (y - c.y) / R);
    const float pulse = 0.5f + 0.5f * g_sin(f.time * 1.15f);
    const float halo = g_exp(-dot2(q, q) * 0.82f);
    col = col + WC_AMBER2 * (halo * (0.016f + 0.004f * pulse));
    const float med_r = 1.14f;
    const float med = length2(q) - med_r;
    const float inside = w_cov(med * R);
    const float lit = g_sat(0.5f + 0.42f * q.x - 0.28f * q.y);
    const float3 base = mix3(WC_PANEL, WC_CHOICE, lit * 0.72f);
    col = w_over(col, base, inside);
    col = w_over(col, WC_AMBER2, w_cov(g_abs(med) * R - 1.35f) * 0.40f);
    const float clip = length2(q) - (med_r - 0.015f);

    // Hair behind the face and low bun.
    float back_hair = w_sd_ellipse(q, f2(-0.16f, -0.12f), f2(0.55f, 0.58f));
    back_hair = g_min(back_hair, w_sd_circle(q, f2(-0.56f, 0.13f), 0.21f));
    back_hair = g_max(back_hair, clip);
    const float back_lit = g_sat(0.40f + 0.65f * q.x - 0.15f * q.y);
    col = w_over(col, mix3(WC_HAIR, WC_HAIR_HI, back_lit * 0.65f), w_cov(back_hair * R));

    // Neck, then shoulders clipped to the medallion.
    const float neck = g_max(w_sd_box(q, f2(-0.02f, 0.55f), f2(0.19f, 0.30f), 0.14f), clip);
    const float neck_lit = g_sat(0.42f + 0.55f * q.x - 0.2f * q.y);
    col = w_over(col, mix3(WC_SKIN_SHADOW, WC_SKIN_LIGHT, neck_lit * 0.75f), w_cov(neck * R));

    float shoulders = w_sd_box(q, f2(0.02f, 0.98f), f2(0.84f, 0.38f), 0.26f);
    shoulders = g_max(shoulders, clip);
    const float sh_lit = g_sat(0.36f + 0.72f * q.x);
    col = w_over(col, mix3(WC_SHAWL, WC_SHAWL_HI, sh_lit * 0.72f), w_cov(shoulders * R));
    const float sh_depth = -shoulders;
    const float sh_band = g_smooth(0.0f, 0.020f, sh_depth) * (1.0f - g_smooth(0.035f, 0.085f, sh_depth));
    col = w_over(col, WC_AMBER2, sh_band * g_sat(q.x * 1.3f + 0.2f) * 0.22f);
    const float fold = w_sd_capsule(q, f2(-0.42f, 0.76f), f2(-0.16f, 1.05f), 0.018f);
    col = w_over(col, WC_SHAWL, w_cov(g_max(fold, shoulders) * R) * 0.75f);
    const float fold2 = w_sd_capsule(q, f2(0.34f, 0.72f), f2(0.56f, 1.02f), 0.016f);
    col = w_over(col, WC_SHAWL, w_cov(g_max(fold2, shoulders) * R) * 0.65f);

    // Face: forehead, jaw and nose in profile towards +x.
    float face = w_sd_ellipse(q, f2(0.06f, -0.04f), f2(0.43f, 0.52f));
    face = g_min(face, w_sd_ellipse(q, f2(0.20f, 0.27f), f2(0.27f, 0.22f)));
    face = g_min(face, w_sd_ellipse(q, f2(0.29f, 0.39f), f2(0.18f, 0.12f)));
    face = g_min(face, w_sd_capsule(q, f2(0.37f, 0.03f), f2(0.50f, 0.15f), 0.064f));
    face = g_min(face, w_sd_circle(q, f2(0.475f, 0.165f), 0.052f));
    const float face_lit = g_sat(0.42f + 0.62f * q.x - 0.16f * q.y + 0.055f * pulse);
    float3 skin = mix3(WC_SKIN_SHADOW, WC_SKIN_LIGHT, face_lit);
    const float cheek = g_exp(-dot2(f2((q.x - 0.23f) * 3.1f, (q.y - 0.12f) * 3.1f), f2((q.x - 0.23f) * 3.1f, (q.y - 0.12f) * 3.1f)));
    skin = skin + WC_AMBER2 * (cheek * 0.085f);
    const float face_depth = -face;
    const float face_rim = g_smooth(0.0f, 0.022f, face_depth) * (1.0f - g_smooth(0.035f, 0.080f, face_depth));
    skin = mix3(skin, WC_SKIN_RIM, face_rim * g_sat(0.2f + q.x * 1.5f) * 0.64f);
    col = w_over(col, skin, w_cov(face * R));

    // Hair over the forehead and crown.
    float fringe = w_sd_ellipse(q, f2(-0.10f, -0.34f), f2(0.51f, 0.30f));
    fringe = g_min(fringe, w_sd_ellipse(q, f2(-0.32f, 0.03f), f2(0.25f, 0.45f)));
    fringe = g_max(fringe, clip);
    const float fringe_lit = g_sat(0.32f + 0.78f * q.x - 0.25f * q.y);
    col = w_over(col, mix3(WC_HAIR, WC_HAIR_HI, fringe_lit * 0.55f), w_cov(fringe * R));
    const float hair_depth = -fringe;
    const float hair_rim = g_smooth(0.0f, 0.020f, hair_depth) * (1.0f - g_smooth(0.032f, 0.075f, hair_depth));
    col = w_over(col, WC_AMBER2, hair_rim * g_sat(0.25f + q.x * 1.1f - q.y * 0.35f) * 0.42f);

    // Calm closed eye, brow, nostril and mouth.
    float eye = w_sd_capsule(q, f2(0.17f, 0.012f), f2(0.245f, 0.032f), 0.0115f);
    eye = g_min(eye, w_sd_capsule(q, f2(0.245f, 0.032f), f2(0.315f, 0.015f), 0.0115f));
    col = w_over(col, WC_HAIR, w_cov(eye * R) * 0.85f);
    const float brow = w_sd_capsule(q, f2(0.145f, -0.095f), f2(0.325f, -0.105f), 0.012f);
    col = w_over(col, WC_HAIR, w_cov(g_max(brow, face) * R) * 0.62f);
    const float nostril = w_sd_ellipse(q, f2(0.445f, 0.205f), f2(0.026f, 0.017f));
    col = w_over(col, WC_HAIR, w_cov(nostril * R) * 0.62f);
    const float mouth = w_sd_capsule(q, f2(0.355f, 0.310f), f2(0.438f, 0.318f), 0.013f);
    col = w_over(col, mix3(WC_SKIN_SHADOW, WC_CHOICE_EDGE, 0.30f), w_cov(mouth * R) * 0.82f);

    // Shawl clasp and the thin medallion outline.
    const float clasp = w_sd_circle(q, f2(0.19f, 0.86f), 0.048f);
    col = w_over(col, WC_CLASP, w_cov(clasp * R) * 0.92f);
    col = w_over(col, WC_CREAM, w_cov((clasp + 0.014f) * R) * 0.30f);
    col = w_over(col, WC_AMBER2, w_cov(g_abs(med + 0.018f) * R - 1.4f) * 0.55f);
    return col;
}

FN float3 words_footer(Frame f, float x, float y, float3 col, int screen)
{
    (void)f;
    col = w_rule(x, y, col, 96.0f, 1824.0f, 944.0f, 1.4f, WC_PANEL_EDGE, 0.65f);
    if (screen == 0) {
        col = words_prompt_icon(x, y, f2(126.0f, 992.0f), 21.0f, 3, col);
        col = words_prompt_icon(x, y, f2(346.0f, 992.0f), 21.0f, 1, col);
        col = words_prompt_icon(x, y, f2(566.0f, 992.0f), 21.0f, 2, col);
    } else if (screen == 1) {
        col = words_prompt_icon(x, y, f2(126.0f, 992.0f), 21.0f, 0, col);
        col = words_prompt_icon(x, y, f2(372.0f, 992.0f), 21.0f, 3, col);
        col = words_prompt_icon(x, y, f2(618.0f, 992.0f), 21.0f, 2, col);
        col = words_prompt_icon(x, y, f2(864.0f, 992.0f), 21.0f, 1, col);
    } else if (screen == 2) {
        col = words_prompt_icon(x, y, f2(126.0f, 992.0f), 21.0f, 0, col);
        col = words_prompt_icon(x, y, f2(346.0f, 992.0f), 21.0f, 1, col);
        col = words_prompt_icon(x, y, f2(566.0f, 992.0f), 21.0f, 2, col);
    } else {
        col = words_prompt_icon(x, y, f2(126.0f, 992.0f), 21.0f, 2, col);
        col = words_prompt_icon(x, y, f2(408.0f, 992.0f), 21.0f, 4, col);
        col = words_prompt_icon(x, y, f2(460.0f, 992.0f), 21.0f, 4, col);
    }
    return col;
}

// ---- The four designed screens ----
FN float3 words_screen_0(Frame f, float x, float y)
{
    float3 col = words_backdrop(f, x, y, f2(350.0f, 430.0f), 0.060f);
    col = words_head(f, x, y, f2(330.0f, 420.0f), 168.0f, col);
    col = words_mic_indicator(f, x, y, f2(204.0f, 790.0f), 46.0f, col);
    col = words_bars(f, x, y, f2(360.0f, 792.0f), 8.0f, 13.0f, 31.0f, col);
    col = words_footer(f, x, y, col, 0);
    return words_draw_0(f, x, y, col);
}

FN float3 words_screen_1(Frame f, float x, float y)
{
    float3 col = words_backdrop(f, x, y, f2(350.0f, 430.0f), 0.060f);
    col = words_head(f, x, y, f2(330.0f, 420.0f), 168.0f, col);
    col = words_mic_indicator(f, x, y, f2(204.0f, 790.0f), 46.0f, col);
    col = words_bars(f, x, y, f2(360.0f, 792.0f), 8.0f, 13.0f, 31.0f, col);
    col = words_choice_panel(x, y, 590.0f, 590.0f, 1520.0f, 662.0f, 1, col);
    col = words_choice_panel(x, y, 590.0f, 676.0f, 1520.0f, 748.0f, 0, col);
    col = words_choice_panel(x, y, 590.0f, 762.0f, 1520.0f, 834.0f, 0, col);
    col = words_footer(f, x, y, col, 1);
    return words_draw_1(f, x, y, col);
}

FN float3 words_screen_2(Frame f, float x, float y)
{
    float3 col = words_backdrop(f, x, y, f2(430.0f, 470.0f), 0.050f);
    col = words_ring_pulse(f, x, y, f2(420.0f, 450.0f), 132.0f, 0.22f, col);
    col = words_mic_indicator(f, x, y, f2(420.0f, 450.0f), 108.0f, col);
    col = words_bars(f, x, y, f2(420.0f, 720.0f), 12.0f, 18.0f, 46.0f, col);
    col = words_footer(f, x, y, col, 2);
    return words_draw_2(f, x, y, col);
}

FN float3 words_screen_3(Frame f, float x, float y)
{
    float3 col = words_backdrop(f, x, y, f2(840.0f, 350.0f), 0.035f);
    col = words_journal_panel(x, y, col);
    col = w_rule(x, y, col, 230.0f, 1690.0f, 292.0f, 1.8f, WC_PANEL_EDGE, 0.85f);
    col = w_rule(x, y, col, 230.0f, 710.0f, 292.0f, 2.6f, WC_AMBER2, 0.85f);
    col = w_vrule(x, y, col, 950.0f, 340.0f, 830.0f, 1.4f, WC_PANEL_EDGE, 0.55f);
    col = w_rule(x, y, col, 1320.0f, 1400.0f, 220.0f, 2.6f, WC_AMBER, 0.85f);
    for (int i = 0; i < 3; i++) {
        const float by = 676.0f + (float)i * 54.0f;
        const float dia = (g_abs(x - 246.0f) + g_abs(y - by)) * 0.7071f - 6.0f;
        col = w_over(col, WC_AMBER, w_cov(dia) * 0.90f);
    }
    col = words_footer(f, x, y, col, 3);
    return words_draw_3(f, x, y, col);
}

// The look: 1920 x 1080 design scaled to the frame. Frame.seed & 3 picks the screen.
FN float3 words_look(Frame f, float x, float y)
{
    const float sx = x * (1920.0f / (float)f.width);
    const float sy = y * (1080.0f / (float)f.height);
    const unsigned screen = f.seed & 3u;
    if (screen == 1u) return words_screen_1(f, sx, sy);
    if (screen == 2u) return words_screen_2(f, sx, sy);
    if (screen == 3u) return words_screen_3(f, sx, sy);
    return words_screen_0(f, sx, sy);
}

#endif  // WORDS_LAYOUT_ONLY
