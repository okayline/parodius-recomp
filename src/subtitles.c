/*
 * English subtitles (translation prototype).
 *
 * Instead of redrawing the game's Japanese text pictures, we recognise which
 * line is on screen and draw kura's English underneath it, as a caption the
 * host composites over the picture (snes_osd_set_caption, our framework
 * patch on the parodius branch of our snesrecomp fork). The game itself is untouched.
 *
 * Recognising a line: the intro draws each line into BG3 in one go and leaves
 * it there while the screen fades in and out. IntroTextFingerprint() hashes
 * what BG3 shows; kLines maps those fingerprints to sheet ids (found with the
 * PARODIUS_TEXT_SURVEY dumps, docs/NOTES.md "Subtitles").
 *
 * The English comes from translation/script.tsv (the Google Sheet export) and
 * the letters from translation/font/subtitle-font.txt (DotGothic16), both read at start-up, so
 * a changed line or letter needs no rebuild. The caption follows the game's
 * screen brightness, so it fades in and out with the Japanese line.
 *
 * On/off: the "English subtitles (preview)" switch on the launcher's Mods
 * page (package parodius.translation), off by default
 * while the translation is still changing. PARODIUS_SUBTITLES=1 or =0
 * overrides it for test runs. PARODIUS_SUBTITLE_FILE and
 * PARODIUS_SUBTITLE_FONT point at other files.
 */
#include "subtitles.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "common_rtl.h"
#include "intro_text.h"
#include "snes/ppu.h"
#include "snes/cart.h"
#include "snes/snes.h"
#include "common_cpu_infra.h"
#include "snes_osd.h"
#include "voices.h"
#include "mod_runtime.h"

/* Where a line's Japanese is drawn, and so how we recognise it. */
enum { SRC_BG3, SRC_OBJ };
/* Fingerprints of the intro's text screens -> sheet ids. SRC_BG3: what BG3
 * shows (IntroTextFingerprint). SRC_OBJ: the sprites in the bottom text band
 * (SpriteTextFingerprint; the Mr. Glory scene draws its lines as sprites).
 * top: the Japanese sits at the bottom of the screen, so the English goes at
 * the top instead of covering it. */
/* after: the line continues that one's sentence (the game swaps the first
 * half for the second); the earlier half stays on top while the second fades
 * in underneath. */
static const struct { uint64_t fp; const char *id; uint8_t src, top; const char *after; } kLines[] = {
    { 0xb238e2541f8d9d6cull, "intro.01", SRC_BG3, 0 },
    { 0x4609e241ebb54acdull, "intro.02", SRC_BG3, 0 },
    { 0xdcddac14d7786089ull, "intro.03", SRC_BG3, 0 },
    { 0x7cbabffd59be6452ull, "intro.04", SRC_BG3, 0 },
    { 0x3f719b99f58f1f30ull, "intro.05", SRC_BG3, 0, "intro.04" },
    { 0x2d5eed43645be381ull, "intro.06", SRC_BG3, 0 },
    { 0x4cdd0dac039e0cf8ull, "intro.07", SRC_BG3, 0, "intro.06" },
    { 0x01afb3dddfb938adull, "intro.08", SRC_BG3, 0 },
    { 0xec1c5a07c52bef85ull, "intro.09", SRC_BG3, 1 },
    { 0xa3dbc37afb1ddd8cull, "intro.10", SRC_BG3, 0 },
    { 0x577983c0ae6955d3ull, "intro.11", SRC_OBJ, 0 },
    { 0x699649191c27c58full, "intro.12", SRC_OBJ, 0 },
    { 0x57a893372154f7c2ull, "intro.13", SRC_BG3, 0 },
    { 0x643230d397250421ull, "intro.14", SRC_BG3, 0 },
    { 0xd9278b714d1a663bull, "intro.15", SRC_BG3, 0 },
    { 0xba42ece2c6d75c43ull, "intro.16", SRC_BG3, 0 },
    { 0x953ce4d7494fcf41ull, "intro.17", SRC_BG3, 0 },
    { 0x8202a1bc1290b38full, "intro.18", SRC_BG3, 0 },
    { 0xb06e2f8c57f1869eull, "intro.19", SRC_BG3, 0 },
    /* The endings (one shared scene; see NOTES). The Japanese sits under and
     * over the bottom of the picture, so the English goes at the top. Lines
     * two characters share have one fingerprint and one row: Vic Viper's
     * second line is Lord British's, Upa's are Rupa's 3 and 2, Mike's are
     * Ran's 3 and 2. The dots-only lines get no subtitle. Doitsu and Soitsu
     * speak a made-up script, left as it is. */
    { 0xff603f2e4159e25eull, "ending.door", SRC_BG3, 1 },
    { 0x4d6c814ec72920efull, "ending.bomb.2", SRC_BG3, 1 },
    { 0x75686c77b609556aull, "ending.bomb.3", SRC_BG3, 1 },
    { 0xb0d4e9cee3465a2eull, "ending.end", SRC_BG3, 1 },
    { 0x1bfa2ebf7bee3de5ull, "ending.pentarou", SRC_BG3, 1 },
    { 0xc67837f118173f80ull, "ending.lordb.1", SRC_BG3, 1 },
    { 0xf60228b2fe3f6521ull, "ending.lordb.2", SRC_BG3, 1 },
    { 0x86e9c511948edf17ull, "ending.vicviper.1", SRC_BG3, 1 },
    { 0x9f2e692e43cac218ull, "ending.memim", SRC_BG3, 1 },
    { 0x2d5158c19537dddeull, "ending.sue", SRC_BG3, 1 },
    { 0x7afb2a2a70b2be2cull, "ending.belial", SRC_BG3, 1 },
    { 0x60865ac3cc262acdull, "ending.twinbee", SRC_BG3, 1 },
    { 0x3c048c480ed9a802ull, "ending.winbee", SRC_BG3, 1 },
    { 0x83ef255379eb771aull, "ending.hanako", SRC_BG3, 1 },
    { 0x804af56dccf38c2full, "ending.takohiko.1", SRC_BG3, 1 },
    { 0xe4f23ef9808f1ccfull, "ending.takohiko.2", SRC_BG3, 1 },
    { 0xc64b1a50cd400237ull, "ending.rupa.1", SRC_BG3, 1 },
    { 0x5a94b17aa3662f7full, "ending.rupa.2", SRC_BG3, 1 },
    { 0x664232c8604465c0ull, "ending.rupa.3", SRC_BG3, 1 },
    { 0x6a4d0cbc986fa470ull, "ending.upa.1", SRC_BG3, 1 },
    { 0x3b8bdabcdda26921ull, "ending.ran.1", SRC_BG3, 1 },
    { 0x461ce074c480c952ull, "ending.ran.2", SRC_BG3, 1 },
    { 0x06769e81b85a08fdull, "ending.ran.3", SRC_BG3, 1 },
    { 0xb8b567f259af1ae6ull, "ending.mike.1", SRC_BG3, 1 },
};
#define N_LINES (sizeof kLines / sizeof kLines[0])

/* ---- font ---------------------------------------------------------------- */

/* A font file's glyphs may be up to MAX_GLYPH_ROWS tall; s_font_rows is the
 * tallest in the loaded font, and sets the line height. */
#define MAX_GLYPH_ROWS 24
#define MAX_GLYPH_W 31
#define GLYPH_ROWS s_font_rows
typedef struct { uint32_t cp; int w; uint32_t rows[MAX_GLYPH_ROWS]; } Glyph;
/* Three fonts: [0] the subtitles, [1] smaller labels (the continue question),
 * [2] tiny labels for the thin strips under menu titles.
 * s_font is the one in use; the names below all refer to it. */
typedef struct {
    Glyph glyphs[160];
    int n, rows, outline;   /* outline: 0 drop shadow, 1 dark outline all round */
} Font;
static Font s_fonts[3] = { { .rows = 13 }, { .rows = 13 }, { .rows = 13 } };
static Font *s_font = &s_fonts[0];
#define s_glyphs s_font->glyphs
#define s_nglyphs s_font->n
#define s_font_rows s_font->rows
#define s_outline s_font->outline

static uint32_t Utf8Next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = *s++;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (extra) c &= 0x3F >> extra;
    while (extra-- && (*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    *p = (const char *)s;
    return c;
}

static const Glyph *FindGlyph(uint32_t cp)
{
    /* Typographic punctuation from the sheet falls back to what the font has. */
    if (cp == 0x201C || cp == 0x201D) cp = '"';
    if (cp == 0x2018 || cp == 0x2019) cp = '\'';
    if (cp == 0x2013 || cp == 0x2014) cp = '-';
    for (int i = 0; i < s_nglyphs; i++) if (s_glyphs[i].cp == cp) return &s_glyphs[i];
    if (cp != '?') return FindGlyph('?');
    return NULL;
}

static int LoadFont(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[256];
    Glyph *g = NULL;
    int row = 0, max_rows = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "char: ", 6)) {
            if (s_nglyphs >= (int)(sizeof s_glyphs / sizeof s_glyphs[0])) break;
            g = &s_glyphs[s_nglyphs++];
            memset(g, 0, sizeof *g);
            const char *n = line + 6;
            g->cp = !strcmp(n, "space") ? ' ' : Utf8Next(&n);
            row = 0;
        } else if (!g && !strncmp(line, "# style:", 8)) {
            /* "# style: outline" or "# style: shadow" in the file's header. */
            s_outline = strstr(line + 8, "outline") != NULL;
        } else if (!line[0] || (line[0] == '#' && !g)) {
            if (!line[0]) g = NULL;
        } else if (g && row < MAX_GLYPH_ROWS) {
            int w = (int)strlen(line);
            if (w > MAX_GLYPH_W) w = MAX_GLYPH_W;
            if (w > g->w) g->w = w;
            for (int i = 0; i < w; i++) if (line[i] == '#') g->rows[row] |= 1u << i;
            row++;
            if (row > max_rows) max_rows = row;
        }
    }
    fclose(f);
    if (max_rows) s_font_rows = max_rows;
    return s_nglyphs;
}

/* ---- script -------------------------------------------------------------- */

/* Every line of the sheet that has English: id, English (sheet "\n" turned
 * into line breaks, [brackets] removed and remembered as the mark). */
typedef struct { char *id, *en; int mark_from, mark_to; } Entry;
static Entry s_entries[1024];
static int s_nentries;

static const Entry *Find(const char *id)
{
    for (int i = 0; i < s_nentries; i++)
        if (!strcmp(s_entries[i].id, id)) return &s_entries[i];
    return NULL;
}

/* The scribble joke: intro.19's bracketed part ("Will [man]kind ...") is
 * struck out and intro.20's English is written over it. */
#define SCRIBBLE_LINE "intro.19"
#define SCRIBBLE_WORD "intro.20"

static int LoadScript(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static char line[8192];
    for (int i = 0; i < s_nentries; i++) { free(s_entries[i].id); free(s_entries[i].en); }
    s_nentries = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        /* id, scene, kind, japanese, english, ... */
        char *col[5] = { line };
        int n = 1;
        for (char *p = line; *p && n < 5; p++)
            if (*p == '\t') { *p = 0; col[n++] = p + 1; }
        if (n < 5) continue;
        char *tab = strchr(col[4], '\t');
        if (tab) *tab = 0;
        if (!col[4][0] || s_nentries >= (int)(sizeof s_entries / sizeof s_entries[0])) continue;
        Entry *en = &s_entries[s_nentries++];
        char *e = malloc(strlen(col[4]) + 1), *o = e;
        en->mark_from = en->mark_to = -1;
        for (const char *p = col[4]; *p; p++) {
            if (p[0] == '\\' && p[1] == 'n') { *o++ = '\n'; p++; }
            else if (*p == '[' && en->mark_from < 0) en->mark_from = (int)(o - e);
            else if (*p == ']' && en->mark_from >= 0 && en->mark_to < 0) en->mark_to = (int)(o - e);
            else *o++ = *p;
        }
        if (en->mark_to < 0) en->mark_from = -1;
        *o = 0;
        en->id = strdup(col[0]);
        en->en = e;
        /* Lines whose number the game draws itself: drop a trailing number
         * from the English ("Ranking: 2" -> "Ranking:"). */
        if (!strcmp(en->id, "name.rank")) {
            size_t n = strlen(e);
            while (n && (e[n - 1] == ' ' || (e[n - 1] >= '0' && e[n - 1] <= '9'))) n--;
            e[n] = 0;
        }
    }
    fclose(f);
    return s_nentries;
}

/* ---- drawing ------------------------------------------------------------- */

#define FIELD_W 256
#define FIELD_H 224
#define MAX_TEXT_W 232          /* wrap width, in pixels */
#define MAX_ROWS 4
#define LINE_H (GLYPH_ROWS + 2)
#define PAD 3
#define BOTTOM_MARGIN 10
#define TOP_MARGIN 14

static uint32_t s_img[FIELD_W * FIELD_H];
static int s_shown = -1;

static int WordWidth(const char *p, const char **end)
{
    int w = 0;
    while (*p && *p != ' ' && *p != '\n') {
        const Glyph *g = FindGlyph(Utf8Next(&p));
        w += (g ? g->w : 0) + 1;
    }
    *end = p;
    return w;
}

/* Break text into rows of at most MAX_TEXT_W pixels: row starts/ends. */
/* The announcer's line wraps narrower and sits left-aligned in the top right
 * corner, beside the score (see VoiceCaption). */
static int s_wrap_w, s_left_x;
static int Layout(const char *text, const char *starts[], const char *ends[], int widths[])
{
    const Glyph *sp = FindGlyph(' ');
    const int space_w = (sp ? sp->w : 4) + 1;
    int n = 0;
    const char *p = text;
    while (*p && n < MAX_ROWS) {
        const char *row_start = p, *row_end = p;
        int w = 0;
        while (*p && *p != '\n') {
            const char *we;
            int ww = WordWidth(p, &we);
            int add = (w ? space_w : 0) + ww;
            if (w && w + add > (s_wrap_w ? s_wrap_w : MAX_TEXT_W)) break;
            w += add;
            row_end = we;
            p = we;
            while (*p == ' ') p++;
        }
        if (*p == '\n') p++;
        starts[n] = row_start; ends[n] = row_end; widths[n] = w > 0 ? w - 1 : 0;
        n++;
    }
    return n;
}

static void Put(int w, int x, int y, uint32_t c)
{
    if (x >= 0 && x < w && y >= 0 && y < FIELD_H) s_img[y * w + x] = c;
}

/* Draws text[from, to) at (x, y0) in `ink`, with the font's edge (drop
 * shadow or dark outline) in `shadow`; returns the x after it. Edges go down
 * first for the whole run, so a letter's edge never covers its neighbour. */
static int DrawRun(int w, int x, int y0, const char *from, const char *to,
                   uint32_t ink, uint32_t shadow)
{
    for (int pass = 0; pass < 2; pass++) {
        int xx = x;
        for (const char *p = from; p < to;) {
            const Glyph *g = FindGlyph(Utf8Next(&p));
            if (!g) continue;
            for (int y = 0; y < GLYPH_ROWS; y++)
                for (int i = 0; i < g->w; i++) {
                    if (!(g->rows[y] >> i & 1)) continue;
                    if (pass == 1) { Put(w, xx + i, y0 + y, ink); continue; }
                    if (!s_outline) { Put(w, xx + i + 1, y0 + y + 1, shadow); continue; }
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) Put(w, xx + i + dx, y0 + y + dy, shadow);
                }
            xx += g->w + 1;
        }
        if (pass == 1) return xx;
    }
    return x;
}

static int RunWidth(const char *from, const char *to)
{
    int w = 0;
    for (const char *p = from; p < to;) {
        const Glyph *g = FindGlyph(Utf8Next(&p));
        if (g) w += g->w + 1;
    }
    return w > 0 ? w - 1 : 0;
}

static uint32_t Scaled(uint32_t rgb, unsigned k)
{
    return 0xFF000000u | ((rgb >> 16 & 255) * k / 255u) << 16 |
           ((rgb >> 8 & 255) * k / 255u) << 8 | (rgb & 255) * k / 255u;
}

/* The scribble joke (intro.19/20): `mark` is the bracketed word in the sheet's
 * English. scribble 1 strikes it through in red, 2 also writes `above` over
 * it in yellow, as the game does to 人 with タコ. */
typedef struct { const char *mark_from, *mark_to, *above; int scribble; } Scribble;

/* Where the story box last went. Over plain black the box would only be a
 * darker patch (kura), so it is drawn only where the picture shows through;
 * the letters' own shadow is enough on black. */
static int s_box_x, s_box_y, s_box_w, s_box_h;
/* Lines kura wants with no box at all, just the letters and their outline:
 * the war, the fighting, the horror and "Ow!" (intro.04-09). Also the title name. */
static int s_nobox;
/* Overrides BOTTOM_MARGIN for the announcer's line, which goes lower (below
 * the power-up gauge). */
static int s_bottom_margin;
/* Likewise for the top: the announcer's line sits under the score. */
static int s_top_margin;
static int NoBoxLine(const char *id)
{
    static const char *const kIds[] = { "intro.04", "intro.05", "intro.06", "intro.07", "intro.08", "intro.09" };
    for (size_t i = 0; i < sizeof kIds / sizeof kIds[0]; i++)
        if (!strcmp(id, kIds[i])) return 1;
    return 0;
}

static int UnderBlack(int x, int y)
{
    if (!g_ppu || !g_ppu->renderBuffer || x < 0 || x >= FIELD_W || y < 0 || y >= FIELD_H) return 1;
    const uint8_t *p = g_ppu->renderBuffer + (size_t)y * g_ppu->renderPitch +
                       (size_t)(x + g_ppu->extraFrameLeft) * 4;
    return p[0] <= 12 && p[1] <= 12 && p[2] <= 12;
}

/* A fingerprint of which pixels under the box are black, to redraw when the
 * picture under a line changes. */
static uint64_t UnderBlackHash(void)
{
    uint64_t hsh = 1469598103934665603ull;
    for (int y = 0; y < s_box_h; y++)
        for (int x = 0; x < s_box_w; x++)
            hsh = (hsh ^ (uint64_t)UnderBlack(s_box_x + x, s_box_y + y)) * 1099511628211ull;
    return hsh;
}

static void Draw(const char *text, int top, const Scribble *sc, const char *split,
                 unsigned a_old, unsigned a_new, const char *pending)
{
    const char *starts[MAX_ROWS], *ends[MAX_ROWS];
    int widths[MAX_ROWS];
    int rows = Layout(text, starts, ends, widths);
    if (!rows) { snes_osd_set_caption(NULL, 0, 0, 0, 0); return; }
    int maxw = 0;
    for (int r = 0; r < rows; r++) if (widths[r] > maxw) maxw = widths[r];
    /* A line with a scribble keeps a row free above it for the new word. */
    const int extra = sc && sc->mark_from ? LINE_H - 3 : 0;
    const int w = maxw + 2 * PAD + 1, h = rows * LINE_H + 2 * PAD - 2 + extra;
    /* Full colours; fading is done with opacity below. */
    const unsigned k = 255u;
    /* Rows from y_split down belong to the newest part of the sentence (all
     * of it when the sentence has one part). */
    int y_split = split ? h : 0;
    int y_pend = h;    /* and from here down to the part still to come */
    const int bx = s_left_x ? s_left_x : (FIELD_W - w) / 2,
              by = top ? (s_top_margin ? s_top_margin : TOP_MARGIN) : FIELD_H - (s_bottom_margin ? s_bottom_margin : BOTTOM_MARGIN) - h;
    s_box_x = bx; s_box_y = by; s_box_w = w; s_box_h = h;
    const uint32_t box = s_nobox ? 0u : (uint32_t)(150u * k / 255u) << 24;
    const uint32_t white = Scaled(0xFFFFFF, k), shadow = Scaled(0x313131, k);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            s_img[y * w + x] = UnderBlack(bx + x, by + y) ? 0u : box;
    for (int r = 0; r < rows; r++) {
        const int x0 = PAD + (s_left_x ? 0 : (maxw - widths[r]) / 2), y0 = PAD + extra + r * LINE_H;
        if (split && starts[r] >= split && y_split == h) y_split = y0 - 1;
        if (pending && starts[r] >= pending && y_pend == h) y_pend = y0 - 1;
        DrawRun(w, x0, y0, starts[r], ends[r], white, shadow);
        if (!sc || !sc->scribble || !sc->mark_from ||
            sc->mark_from < starts[r] || sc->mark_from >= ends[r]) continue;
        /* The struck word: a red line through its middle, two pixels thick,
         * a little past each end like a pen stroke. */
        const int mx = x0 + (sc->mark_from > starts[r] ? RunWidth(starts[r], sc->mark_from) + 1 : 0);
        const int mw = RunWidth(sc->mark_from, sc->mark_to);
        const uint32_t red = Scaled(0xF84018, k);
        /* Overshoot only where the mark ends a word: "[man]kind" must not
         * strike into the k. */
        const int left = sc->mark_from > starts[r] && sc->mark_from[-1] != ' ' ? 0 : 2;
        const int right = sc->mark_to < ends[r] && *sc->mark_to != ' ' ? 0 : 2;
        for (int x = mx - left; x < mx + mw + right; x++) {
            Put(w, x, y0 + GLYPH_ROWS * 2 / 5, red);
            Put(w, x, y0 + GLYPH_ROWS * 2 / 5 + 1, red);
        }
        if (sc->scribble >= 2 && sc->above && sc->above[0]) {
            const char *end = sc->above + strlen(sc->above);
            const int aw = RunWidth(sc->above, end);
            /* kura's colours: orange inside, the Japanese タコ's lemon
             * yellow (a touch darker, kura) as the outline, and a 1-pixel purple drop shadow to the
             * lower right (the word drawn once in purple, offset, below). */
            const int ax = mx + (mw - aw) / 2, ay = y0 - LINE_H + 3;
            const uint32_t purple = Scaled(0x311884, k);
            DrawRun(w, ax + 1, ay + 1, sc->above, end, purple, purple);
            DrawRun(w, ax, ay, sc->above, end, Scaled(0xFF9A30, k), Scaled(0xE6E032, k));
        }
    }
    /* The fade, as opacity (see-through rather than dark over a picture):
     * a_old above y_split, a_new for the newest part of the sentence. */
    for (int y = 0; y < h; y++) {
        const unsigned a = y >= y_pend ? 0u : y < y_split ? a_old : a_new;
        if (a >= 255u) continue;
        for (int x = 0; x < w; x++) {
            uint32_t *q = &s_img[y * w + x];
            *q = (*q & 0xFFFFFFu) | ((*q >> 24) * a / 255u) << 24;
        }
    }
    snes_osd_set_caption(s_img, w, h, bx, by);
}

/* ---- files --------------------------------------------------------------- */

static void ExeDir(char *out, size_t n)
{
    out[0] = 0;
#ifdef _WIN32
    DWORD len = GetModuleFileNameA(NULL, out, (DWORD)n);
    if (!len || len >= n) { out[0] = 0; return; }
#else
    ssize_t len = readlink("/proc/self/exe", out, n - 1);
    if (len <= 0) { out[0] = 0; return; }
    out[len] = 0;
#endif
    char *slash = strrchr(out, '/'), *bslash = strrchr(out, '\\');
    if (bslash > slash) slash = bslash;
    if (slash) slash[1] = 0; else out[0] = 0;
}

static int TryLoad(int (*load)(const char *), const char *env, const char *rel)
{
    const char *e = getenv(env);
    if (e && e[0]) return load(e);
    char path[1024], dir[900];
    ExeDir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s%s", dir, rel);
    if (load(path)) return 1;
    return load(rel);
}

static int s_loaded, s_mod_on, s_force = -1;   /* s_force: -1 follow the switch */

static void SubtitlesModOn(void) { s_mod_on = 1; }
static void SubtitlesModReset(void) { s_mod_on = 0; }
SNES_MOD_CONSTRUCTOR(register_parodius_subtitles)
{
    snes_mod_register_reset_callback(SubtitlesModReset);
    snes_mod_register_presentation_plugin("parodius.subtitles", SubtitlesModOn);
}

void SubtitlesInit(void)
{
    const char *e = getenv("PARODIUS_SUBTITLES");
    if (e && e[0]) s_force = e[0] != '0';
    if (!TryLoad(LoadFont, "PARODIUS_SUBTITLE_FONT", "translation/font/subtitle-font.txt")) {
        fprintf(stderr, "[subtitles] font not found; subtitles off\n");
        return;
    }
    s_font = &s_fonts[1];
    if (!TryLoad(LoadFont, "PARODIUS_SUBTITLE_FONT_SMALL", "translation/font/subtitle-font-small.txt"))
        s_fonts[1] = s_fonts[0];
    s_font = &s_fonts[2];
    if (!TryLoad(LoadFont, "PARODIUS_SUBTITLE_FONT_TINY", "translation/font/subtitle-font-tiny.txt"))
        s_fonts[2] = s_fonts[1];
    s_font = &s_fonts[0];
    if (!TryLoad(LoadScript, "PARODIUS_SUBTITLE_FILE", "translation/script.tsv")) {
        fprintf(stderr, "[subtitles] translation/script.tsv not found; subtitles off\n");
        return;
    }
    s_loaded = 1;
}

/* The sprites in the bottom text band ($90-$DF), as shown: FNV-1a 64 over
 * each one's position and tile word, in OAM order. */
#define OBJ_BAND_TOP 0x90
static uint64_t SpriteTextFingerprint(void)
{
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 128; i++) {
        const uint16_t xy = g_ppu->oam[i * 2], t = g_ppu->oam[i * 2 + 1];
        const int y = xy >> 8;
        if (y < OBJ_BAND_TOP || y >= FIELD_H) continue;
        h ^= xy; h *= 1099511628211ull;
        h ^= t;  h *= 1099511628211ull;
    }
    return h;
}

/* How bright the Japanese text is right now, 0-255: the brightest colour of
 * the palette its first tile uses, times the screen brightness. The intro
 * fades lines in and out through their palette, not only the screen. */
static unsigned ColourLevel(uint16_t c)
{
    unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31, m = r > g ? r : g;
    return (m > b ? m : b) * 255u / 31u;
}
static unsigned TextLevel(int src)
{
    unsigned level = 0;
    if (src == SRC_BG3) {
        const uint16_t *map = g_ppu->vram + (PPU_bgTilemapAdr(g_ppu, 2) & 0x7FFFu);
        const uint16_t *chr = g_ppu->vram + (PPU_bgTileAdr(g_ppu, 2) & 0x7FFFu);
        unsigned seen = 0;
        for (unsigned i = 0; i < 32 * 28; i++) {
            const uint16_t e = map[i], *t = chr + (((e & 0x3FFu) * 8u) & 0x7FFFu);
            uint16_t any = 0;
            for (unsigned r = 0; r < 8; r++) any |= t[r];
            if (!any) continue;
            /* Every palette in use, not just the first tile's: some screens
             * also hold invisible (black) leftover tiles on BG3. */
            const unsigned pal = (e >> 10) & 7;
            if (seen & 1u << pal) continue;
            seen |= 1u << pal;
            for (unsigned c = 1; c < 4; c++) {
                unsigned l = ColourLevel(g_ppu->cgram[pal * 4 + c]);
                if (l > level) level = l;
            }
        }
    } else {
        for (int i = 0; i < 128; i++) {
            const int y = g_ppu->oam[i * 2] >> 8;
            if (y < OBJ_BAND_TOP || y >= FIELD_H) continue;
            const unsigned pal = (g_ppu->oam[i * 2 + 1] >> 9) & 7;
            for (unsigned c = 1; c < 16; c++) {
                unsigned l = ColourLevel(g_ppu->cgram[128 + pal * 16 + c]);
                if (l > level) level = l;
            }
            break;
        }
    }
    return level * (unsigned)PPU_brightness(g_ppu) / 15u;
}

/* ---- menu screens: English beside the Japanese -------------------------- */

/* What BG1 shows in tile rows [row0, row1): map entries and 4bpp tile data. */
static uint64_t Bg1RowsFingerprint(int row0, int row1)
{
    const uint16_t *map = g_ppu->vram + (PPU_bgTilemapAdr(g_ppu, 0) & 0x7FFFu);
    const uint16_t *chr = g_ppu->vram + (PPU_bgTileAdr(g_ppu, 0) & 0x7FFFu);
    uint64_t h = 1469598103934665603ull;
    for (int i = row0 * 32; i < row1 * 32; i++) {
        const uint16_t e = map[i], *t = chr + (((e & 0x3FFu) * 16u) & 0x7FFFu);
        if (!(e & 0x3FF)) continue;
        h ^= (uint64_t)i; h *= 1099511628211ull;
        h ^= e; h *= 1099511628211ull;
        for (int r = 0; r < 16; r++) { h ^= t[r]; h *= 1099511628211ull; }
    }
    return h;
}

/* A label on the full-field canvas: text centred on cx (or starting at x when
 * cx < 0), top at y, on a translucent box like the subtitles. */
static void Label(const char *text, int cx, int x, int y, uint32_t ink, uint32_t shadow, unsigned k)
{
    const char *end = text + strlen(text);
    const int tw = RunWidth(text, end);
    if (cx >= 0) x = cx - tw / 2;
    const uint32_t box = s_nobox ? 0u : (uint32_t)(150u * k / 255u) << 24;
    for (int yy = y - 1; yy < y + GLYPH_ROWS; yy++)
        for (int xx = x - 2; xx < x + tw + 3; xx++)
            if (xx >= 0 && xx < FIELD_W && yy >= 0 && yy < FIELD_H) s_img[yy * FIELD_W + xx] = box;
    DrawRun(FIELD_W, x, y, text, end, ink, shadow);
}

/* ---- menu screens drawn from a list of labels ---------------------------- */

typedef struct {
    const char *id;     /* sheet id; skipped while its English is empty */
    int cx, x, y;       /* centred on cx, or from x when cx < 0; top at y */
    int small;          /* font: 0 subtitles, 1 small, 2 tiny */
    uint32_t rgb;       /* ink */
} MenuLabel;

#define PINK 0xFF6BAAu
#define GREY 0xA0A0A0u
#define WHITE 0xFFFFFFu

/* Draws the labels as the caption when `key` (screen and state) changes;
 * screen ids are negative s_shown values, so leaving the screen clears it. */
static int ShowMenu(int screen, int key, const MenuLabel *labels, int n)
{
    const unsigned k = (unsigned)PPU_brightness(g_ppu) * 255u / 15u;
    static int s_key = -1;
    const int full = key << 8 | (int)k;
    if (s_shown == screen && full == s_key) return 0;
    s_key = full;
    s_shown = screen;
    memset(s_img, 0, sizeof s_img);
    for (int i = 0; i < n; i++) {
        const Entry *e = Find(labels[i].id);
        if (!e) continue;
        s_font = &s_fonts[labels[i].small];
        Label(e->en, labels[i].cx, labels[i].x, labels[i].y, Scaled(labels[i].rgb, k),
              Scaled(0x313131, k), k);
    }
    s_font = &s_fonts[0];
    snes_osd_set_caption(s_img, FIELD_W, FIELD_H, 0, 0);
    return 1;   /* redrawn: a caller may add more to s_img */
}

static int ScreenVisible(void)
{
    return !PPU_forcedBlank(g_ppu) && PPU_brightness(g_ppu);
}

/* Character select: BG1 (map $5000 here) shows だれにしようかな？ in rows 1-2;
 * the English goes in the tiny font in the thin strip under it. */
#define CHARSELECT_FP 0x707b9e21ba13ba6eull
/* Play setup: どっちでやろうかな？ (rows 1-2), the player, the button layout
 * and the two power-up modes らくちんオート / やるぜマニュアル; the mode chosen
 * is WRAM $0792 (0 auto, 1 manual). The free strip is under the boxes. */
#define SETUP_FP 0x63d7ba140d9ca268ull
#define RANKMENU_FP 0xd04c2709b90e9348ull
/* Name entry (after a game over with a high score): なまえをとーろくしてね!!
 * (rows 1-2); on the right ぷれいやー☆１, the name and らんきんぐ：N (y 80-95,
 * x 104-200); the name boxes at x 48-80, y 104-120; the letter grid below. */
#define NAMEENTRY_FP 0x5779e1b33af71683ull
#define RANKTABLE_FP 0x74072cef2aa99149ull
#define RECORDLIST_FP 0xf64b1dbb03051057ull
/* A character's report card: the title row also shows the character, so it
 * is recognised by its first stats line instead (BG1 rows 10-11,
 * つかったかいすう). Lines in rows 10-11, 16-17, 22-23; English under each. */
#define RECORDPAGE_FP 0xf1feaf656f3f69b4ull
/* The title screen: BG1 rows 10-12 run through the logo. */
#define TITLELOGO_FP 0x02a0105f092c97f8ull

static int TitleScreens(uint64_t fp_title)
{
    if (fp_title == CHARSELECT_FP) {
        /* In the strip between the title (rows 1-2) and the gauge (row 4). */
        const MenuLabel l[] = { { "select.title", FIELD_W / 2, 0, 28 - s_fonts[2].rows / 2, 2, WHITE } };
        ShowMenu(-4, 0, l, 1);
        return 1;
    }
    if (fp_title == NAMEENTRY_FP) {
        const MenuLabel l[] = {
            { "name.title", FIELD_W / 2, 0, 28 - s_fonts[2].rows / 2, 2, WHITE },
            /* "Ranking: 2": the game shows the real number beside the
             * Japanese, so only the words are drawn (see DropNumber). */
            { "name.rank", 136, 0, 97, 2, WHITE },
        };
        ShowMenu(-11, 0, l, 2);
        return 1;
    }
    /* Rankings menu (じゅんいをみちゃおー): title rows 1-2, choices in rows 9-10,
     * 12-13 and 22-23, each with a free row under it. */
    if (fp_title == RANKMENU_FP) {
        const int t = s_fonts[2].rows;
        const MenuLabel l[] = {
            { "menu.ranking", FIELD_W / 2, 0, 28 - t / 2, 2, WHITE },
            { "ranking.mode", FIELD_W / 2, 0, 88, 2, WHITE },
            { "ranking.level", FIELD_W / 2, 0, 112, 2, WHITE },
            { "ranking.cancel", FIELD_W / 2, 0, 192, 2, WHITE },
        };
        ShowMenu(-7, 0, l, 4);
        return 1;
    }
    /* Ranking table: title rows 1-2, れべる☆N rows 4-5, then RANK SCORE NAME. */
    if (fp_title == RANKTABLE_FP) {
        const int t = s_fonts[2].rows;
        const MenuLabel l[] = {
            { "ranking.table", FIELD_W / 2, 0, 28 - t / 2, 2, WHITE },
            { "ranking.level", FIELD_W / 2, 0, 49, 2, WHITE },
        };
        ShowMenu(-8, 0, l, 2);
        return 1;
    }
    /* Report card list (せいせきひょうだよ): like character select. */
    if (fp_title == RECORDLIST_FP) {
        const MenuLabel l[] = { { "menu.records", FIELD_W / 2, 0, 28 - s_fonts[2].rows / 2, 2, WHITE } };
        ShowMenu(-9, 0, l, 1);
        return 1;
    }
    if (fp_title == SETUP_FP) {
        const int manual = g_ram[0x792] == 1;
        const MenuLabel l[] = {
            { "setup.title", FIELD_W / 2, 0, 28 - s_fonts[2].rows / 2, 2, WHITE },
            { "setup.auto", -1, 16, 209, 1, manual ? GREY : PINK },
            { "setup.manual", -1, 112, 209, 1, manual ? PINK : GREY },
        };
        ShowMenu(-5, manual, l, 3);
        return 1;
    }
    return 0;
}

static int RecordPage(uint64_t fp)
{
    static uint64_t last;
    if (getenv("PARODIUS_TEXT_TRACE") && fp != last) {
        extern int snes_frame_counter;
        fprintf(stderr, "[subtitles] f=%d bg1rows10=%016llx\n", snes_frame_counter, (unsigned long long)fp);
    }
    last = fp;
    if (fp != RECORDPAGE_FP) return 0;
    const MenuLabel l[] = {
        { "records.title", 168, 0, 28 - s_fonts[2].rows / 2, 2, WHITE },
        { "records.used", -1, 16, 97, 2, WHITE },
        { "records.best", -1, 16, 145, 2, WHITE },
        { "records.stage", -1, 16, 193, 2, WHITE },
    };
    const int redrawn = ShowMenu(-10, 0, l, 4);
    /* The last line, 〇しゅうめ　〇すてーじまで: the game draws the two numbers
     * as sprites (x 32 and 128) before しゅうめ (x 48-111) and すてーじまで
     * (x 144-239). kura's English "Playthrough ○ stage ○" is split at the ○:
     * each word goes under its number and Japanese word, so the game's own
     * numbers stand with them. Drawn onto the caption ShowMenu just made. */
    const Entry *v = Find("records.stage_value");
    if (v && redrawn) {
        char part[2][64] = { "", "" };
        const char *p = v->en;
        for (int k = 0; k < 2; k++) {
            const char *q = strstr(p, "\xe2\x97\x8b");   /* ○ */
            size_t n = q ? (size_t)(q - p) : strlen(p);
            while (n && p[0] == ' ') p++, n--;
            while (n && p[n - 1] == ' ') n--;
            if (n >= sizeof part[k]) n = sizeof part[k] - 1;
            memcpy(part[k], p, n);
            part[k][n] = 0;
            if (!q) break;
            p = q + 3;
        }
        const unsigned k = (unsigned)PPU_brightness(g_ppu) * 255u / 15u;
        s_font = &s_fonts[2];
        if (part[0][0]) Label(part[0], 72, 0, 214, Scaled(0xFFFFFF, k), Scaled(0x313131, k), k);
        if (part[1][0]) Label(part[1], 184, 0, 214, Scaled(0xFFFFFF, k), Scaled(0x313131, k), k);
        s_font = &s_fonts[0];
        snes_osd_set_caption(s_img, FIELD_W, FIELD_H, 0, 0);
    }
    return 1;
}

/* Option 1 is already in English, except the announcer switch OSHABERI. The
 * screen's text is a table in the ROM: screen position, letter codes (A =
 * $1A ..., '.' = $0A), $FF. "OSHABERI.." for the two players is at file
 * offsets $4F752 and $4F75F (each after its line's 2-byte position), 10 codes;
 * they become "ANNOUNCER." (kura first chose COMMENTARY, but with OFF, which
 * the game draws one letter wider than ".ON", it ran into the value). Swapped in the loaded ROM image while the translation is on (so the
 * game draws it, highlight included), put back when it is off. */
static void OptionsCommentary(int on)
{
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom || g_snes->cart->romSize < 0x50000) return;
    static const uint8_t kOld[10] = { 0x28, 0x2c, 0x21, 0x1a, 0x1b, 0x1e, 0x2b, 0x22, 0x0a, 0x0a };
    static const char kNew[] = "ANNOUNCER.";   /* kura's pick: always leaves a gap */
    static const uint32_t kAt[2] = { 0x4f752, 0x4f75f };
    for (int k = 0; k < 2; k++) {
        uint8_t *p = g_snes->cart->rom + kAt[k];
        uint8_t now[10];
        /* Letter codes A = $1A ...; Y is $03 (the game's Y tile is elsewhere),
         * '.' is $0A. */
        for (int i = 0; i < 10; i++)
            now[i] = kNew[i] == '.' ? 0x0a : kNew[i] == 'Y' ? 0x03 : (uint8_t)(0x1a + (kNew[i] - 'A'));
        if (on && !memcmp(p, kOld, 10)) memcpy(p, now, 10);
        else if (!on && !memcmp(p, now, 10)) memcpy(p, kOld, 10);
    }
}

/* Stage start: CREDITS, the character's portrait, and on the right three
 * rows of sprites: ぷれいやー☆１ (y 80), the name (y 104) and いきまーす!!
 * (y 128, tiles $002 $004 at x 104, 120). */
static int StageStartScreen(void)
{
    int a = 0, b = 0;
    for (int i = 0; i < 128; i++) {
        const int x = g_ppu->oam[i * 2] & 0xFF, y = g_ppu->oam[i * 2] >> 8;
        const int t = g_ppu->oam[i * 2 + 1] & 0x1FF;
        if (y != 128) continue;
        if (x == 104 && t == 0x002) a = 1;
        if (x == 120 && t == 0x004) b = 1;
    }
    if (!(a && b)) return 0;
    static const MenuLabel l[] = { { "start.go", 152, 0, 147, 0, WHITE } };
    ShowMenu(-6, 0, l, 1);
    return 1;
}

/* The main menu: BG1 holds the title めにゅ～だよ　どれかえらんでね！ in tile rows
 * 1-2 and seven choices in rows 4-5, 7-8, ... 22-23; the cursor is a group
 * of sprites left of the choices, 24 lines per choice. The menu fills the
 * screen, so the English goes in the strip under the last choice: the title,
 * and the choice the cursor is on, in pink. */
#define MAINMENU_FP 0xca6510e57db60045ull
static const char *const kMainMenuIds[7] = {
    "menu.1p", "menu.2p", "menu.continue", "menu.ranking", "menu.records",
    "menu.option1", "menu.option2",
};
static int MainMenuScreen(int layers)
{
    if (!(layers & 1) || PPU_forcedBlank(g_ppu) || !PPU_brightness(g_ppu)) return 0;
    const uint64_t fp = Bg1RowsFingerprint(1, 3);
    static uint64_t last;
    if (getenv("PARODIUS_TEXT_TRACE") && fp != last) {
        extern int snes_frame_counter;
        fprintf(stderr, "[subtitles] f=%d bg1title=%016llx\n", snes_frame_counter, (unsigned long long)fp);
    }
    last = fp;
    if (fp != MAINMENU_FP) return 0;
    /* The cursor: the little penguin left of the choices (its sprite tile
     * $010; the red figure that always stands by the first choice uses
     * other tiles). */
    int top = 999;
    for (int i = 0; i < 128; i++) {
        const int x = g_ppu->oam[i * 2] & 0xFF, y = g_ppu->oam[i * 2] >> 8;
        const int xhigh = g_ppu->highOam[i >> 2] >> ((i & 3) * 2) & 1;
        if (!xhigh && x < 72 && y < 200 && (g_ppu->oam[i * 2 + 1] & 0x1FF) == 0x010) { top = y; break; }
    }
    /* The penguin blinks: while it is hidden, keep the last choice. */
    static int s_last_sel;
    int sel = top < 999 ? (top - 26 + 12) / 24 : s_last_sel;
    if (sel < 0) sel = 0;
    if (sel > 6) sel = 6;
    s_last_sel = sel;
    const unsigned k = (unsigned)PPU_brightness(g_ppu) * 255u / 15u;
    static int s_state = -1;
    const int state = (int)k << 3 | sel;
    if (state == s_state && s_shown == -3) return 1;
    s_state = state;
    s_shown = -3;
    memset(s_img, 0, sizeof s_img);
    const Entry *t = Find("menu.title"), *c = Find(kMainMenuIds[sel]);
    s_font = &s_fonts[1];
    const uint32_t shadow = Scaled(0x313131, k);
    /* The title in the tiny cut, in the strip above the Japanese title
     * (kura); the choice under the cursor stays under the menu. */
    if (t) { s_font = &s_fonts[2]; Label(t->en, FIELD_W / 2, 0, 0, Scaled(0xFFFFFF, k), shadow, k); s_font = &s_fonts[1]; }
    if (c) Label(c->en, FIELD_W / 2, 0, 200, Scaled(0xFF6BAA, k), shadow, k);
    s_font = &s_fonts[0];
    snes_osd_set_caption(s_img, FIELD_W, FIELD_H, 0, 0);
    return 1;
}

/* The continue screen (after a game over): BG1 holds the question
 * つづけてやるかい？ in tile rows 4-5 and the choices やるよ～ん / やだも～ん in rows
 * 19-20 and 22-23. The chosen one is shown by swapping palettes 2 and 4
 * between pink and grey. */
#define CONTINUE_FP 0xd4dabdeba80b812full
static int ContinueScreen(void)
{
    const int layers = g_ppu->screenEnabled[0] | g_ppu->screenEnabled[1];
    if (!(layers & 1) || PPU_forcedBlank(g_ppu) || !PPU_brightness(g_ppu)) return 0;
    const uint64_t fp = Bg1RowsFingerprint(4, 6);
    static uint64_t last;
    if (getenv("PARODIUS_TEXT_TRACE") && fp != last) {
        extern int snes_frame_counter;
        fprintf(stderr, "[subtitles] f=%d bg1q=%016llx\n", snes_frame_counter, (unsigned long long)fp);
    }
    last = fp;
    if (fp != CONTINUE_FP) return 0;
    const Entry *q = Find("continue.question"), *yes = Find("continue.yes"), *no = Find("continue.no");
    /* Which palette is pink: red full, green low. */
    const uint16_t c2 = g_ppu->cgram[2 * 16 + 1];
    const int yes_selected = (c2 & 31) > 20 && (c2 >> 5 & 31) < 10;
    const unsigned k = (unsigned)PPU_brightness(g_ppu) * 255u / 15u;
    static int s_state = -1;
    const int state = (int)k << 1 | yes_selected;
    if (state == s_state && s_shown == -2) return 1;
    s_state = state;
    s_shown = -2;
    memset(s_img, 0, sizeof s_img);
    const uint32_t white = Scaled(0xFFFFFF, k), shadow = Scaled(0x313131, k);
    const uint32_t pink = Scaled(0xFF6BAA, k), grey = Scaled(0xA0A0A0, k);
    /* The question, in the small font, in the strip between CREDITS (BG3)
     * and the Japanese question (BG1 rows 4-5, from y 32). */
    if (q) {
        s_font = &s_fonts[1];
        Label(q->en, FIELD_W / 2, 0, 31 - GLYPH_ROWS, white, shadow, k);
        s_font = &s_fonts[0];
    }
    if (yes) Label(yes->en, -1, 172, 153, yes_selected ? pink : grey, shadow, k);
    if (no) Label(no->en, -1, 172, 177, yes_selected ? grey : pink, shadow, k);
    snes_osd_set_caption(s_img, FIELD_W, FIELD_H, 0, 0);
    return 1;
}

/* The sentence on screen: its lines (indices into kLines), oldest first, and
 * whether its newest line has fully faded in yet. */
static int s_group[4], s_ngroup, s_peaked;

/* The game's name in English, in the cloud strip above the logo (kura
 * picked the top over the gap above PRESS START). */
static int TitleLogo(uint64_t fp)
{
    if (fp != TITLELOGO_FP) return 0;
    const MenuLabel l[] = { { "title.name", FIELD_W / 2, 0, 10, 2, WHITE } };
    s_nobox = 1;
    ShowMenu(-12, 0, l, 1);
    s_nobox = 0;
    return 1;
}


/* The announcer's line (kura: bottom centre above the power-up gauge, white, 10 px). Shown while his
 * clip plays and a moment after, fading out, only when nothing else is on
 * screen. Rows without an English line show nothing, so the sheet decides. */
static int s_voice_shown, s_voice_alpha = -1;
static int VoiceCaption(void)
{
    int *const pshown = &s_voice_shown, *const palpha = &s_voice_alpha;
#define shown (*pshown)
#define last_alpha (*palpha)
    int left = 0, total = 0;
    const int clip = VoiceActiveClip(&left, &total);
    char id[16];
    const Entry *e = NULL;
    if (clip) { snprintf(id, sizeof id, "voice.%03d", clip); e = Find(id); }
    if (!clip || !e || !e->en[0]) {
        if (shown) { snes_osd_set_caption(NULL, 0, 0, 0, 0); shown = 0; last_alpha = -1; }
        return 0;
    }
    const unsigned alpha = left >= 12 ? 255u : (unsigned)(left * 255 / 12);
    if (shown == clip && (int)alpha == last_alpha) return 1;
    shown = clip; last_alpha = (int)alpha;
    static const Scribble none;
    Font *keep = s_font;
    s_font = &s_fonts[2];
    s_nobox = 0;   /* the light box (kura), over the busy city */
    /* Bottom centre, just above the power-up gauge (kura). The caption layer
     * does not reach the black strip under the gauge: it is drawn into the
     * picture's own 192-line area. */
    s_bottom_margin = 14;
    Draw(e->en, 0, &none, NULL, alpha, alpha, NULL);
    s_bottom_margin = 0;
    s_nobox = 0;
    s_font = keep;
    return 1;
#undef shown
#undef last_alpha
}

void SubtitlesAfterFrame(void)
{
    if (!s_loaded || !g_ppu) return;
    OptionsCommentary(s_force >= 0 ? s_force : s_mod_on);
    if (!(s_force >= 0 ? s_force : s_mod_on)) {
        if (s_shown >= 0) { snes_osd_set_caption(NULL, 0, 0, 0, 0); s_shown = -1; }
        return;
    }
    const int layers = g_ppu->screenEnabled[0] | g_ppu->screenEnabled[1];
    if (ContinueScreen() || MainMenuScreen(layers) ||
        (ScreenVisible() && (layers & 1) && TitleScreens(Bg1RowsFingerprint(1, 3))) ||
        (ScreenVisible() && (layers & 1) && (RecordPage(Bg1RowsFingerprint(10, 12)) ||
                                              TitleLogo(Bg1RowsFingerprint(10, 12)))) ||
        (ScreenVisible() && (layers & 0x10) && StageStartScreen())) {
        s_ngroup = 0;
        return;
    }
    if (s_shown <= -2) { snes_osd_set_caption(NULL, 0, 0, 0, 0); s_shown = -1; }
    int line = -1;
    unsigned level = 0;
    if (!PPU_forcedBlank(g_ppu) && PPU_brightness(g_ppu)) {
        const int layers = g_ppu->screenEnabled[0] | g_ppu->screenEnabled[1];
        const uint64_t fp_bg3 = layers & 4 ? IntroTextFingerprint() : 0;
        const uint64_t fp_obj = layers & 0x10 ? SpriteTextFingerprint() : 0;
        static uint64_t last_bg3, last_obj;
        if (getenv("PARODIUS_TEXT_TRACE") && (fp_bg3 != last_bg3 || fp_obj != last_obj)) {
            extern int snes_frame_counter;
            fprintf(stderr, "[subtitles] f=%d bg3=%016llx obj=%016llx\n", snes_frame_counter,
                    (unsigned long long)fp_bg3, (unsigned long long)fp_obj);
        }
        last_bg3 = fp_bg3; last_obj = fp_obj;
        for (size_t i = 0; i < N_LINES; i++) {
            const uint64_t fp = kLines[i].src == SRC_BG3 ? fp_bg3 : fp_obj;
            if (fp && kLines[i].fp == fp && Find(kLines[i].id)) { line = (int)i; break; }
        }
        if (line >= 0) level = TextLevel(kLines[line].src);
        static int tl_line = -2; static unsigned tl_level;
        if (getenv("PARODIUS_TEXT_TRACE") && (line != tl_line || level != tl_level)) {
            extern int snes_frame_counter;
            fprintf(stderr, "[subtitles] f=%d line=%s level=%u\n", snes_frame_counter,
                    line >= 0 ? kLines[line].id : "-", level);
            tl_line = line; tl_level = level;
        }
    }
    /* The subtitle fades exactly with the Japanese: its opacity is the
     * Japanese text's brightness (TextLevel) on every frame. */
    const int target = line >= 0 && level ? line : -1;
    /* The scribble is drawn with sprites over intro.19, stroke by stroke: the
     * red X first, then タコ (5 sprites in all). */
    int scribble = 0;
    if (target >= 0 && !strcmp(kLines[target].id, SCRIBBLE_LINE)) {
        int n = 0;
        for (int i = 0; i < 128; i++) {
            const int y = g_ppu->oam[i * 2] >> 8;
            const int xhigh = g_ppu->highOam[i >> 2] >> ((i & 3) * 2) & 1;
            if (y < FIELD_H && !xhigh) n++;
        }
        scribble = n >= 4 ? 2 : n >= 1 ? 1 : 0;
    }
    /* Sentence groups: a line that continues the newest one joins it. */
    if (target >= 0) {
        int in_group = 0;
        for (int i = 0; i < s_ngroup; i++) if (s_group[i] == target) in_group = 1;
        if (!in_group) {
            const char *after = kLines[target].after;
            if (s_ngroup && s_ngroup < 4 && after && !strcmp(after, kLines[s_group[s_ngroup - 1]].id)) {
                s_group[s_ngroup++] = target;
            } else {
                s_group[0] = target;
                s_ngroup = 1;
            }
            s_peaked = 0;
        }
        if (target == s_group[s_ngroup - 1] && level >= 255u) s_peaked = 1;
        if (target != s_group[s_ngroup - 1]) s_peaked = 1;   /* an earlier half came back */
    }
    /* Earlier halves stay fully visible until the newest has fully appeared;
     * after that the whole sentence fades with the Japanese. */
    if (target < 0 && VoiceCaption()) return;
    const unsigned a_new = target >= 0 ? level : 0, a_old = s_peaked ? a_new : 255u;
    static int last_target = -1, last_scribble = -1, last_n;
    static uint64_t last_black;
    static unsigned last_old, last_new;
    /* The picture can change under a line that stays (a scene fading in). */
    const uint64_t black = target >= 0 ? UnderBlackHash() : 0;
    if (target == last_target && (target < 0 || (a_new == last_new && a_old == last_old &&
        scribble == last_scribble && s_ngroup == last_n && black == last_black)))
        return;
    last_target = target; last_new = a_new; last_old = a_old; last_scribble = scribble; last_n = s_ngroup;
    last_black = black;
    s_shown = target;
    s_voice_shown = 0;   /* a story line took the caption; redraw the announcer's after */
    if (target < 0) { snes_osd_set_caption(NULL, 0, 0, 0, 0); return; }
    /* The sentence so far, its parts on their own lines. */
    static char text[2048];
    const char *split = NULL;
    size_t n = 0;
    text[0] = 0;
    for (int i = 0; i < s_ngroup; i++) {
        const Entry *e = Find(kLines[s_group[i]].id);
        if (!e) continue;
        if (n && n + 1 < sizeof text) text[n++] = '\n';
        if (i == s_ngroup - 1 && i > 0) split = text + n;
        n += (size_t)snprintf(text + n, sizeof text - n, "%s", e->en);
        if (n >= sizeof text) n = sizeof text - 1;
    }
    /* Lines that will continue this sentence are laid out already (but not
     * shown), so the box keeps its size and the top line does not move. */
    const char *pending = NULL;
    for (int last = s_group[s_ngroup - 1], more = 1; more;) {
        more = 0;
        for (size_t i = 0; i < N_LINES; i++) {
            if (!kLines[i].after || strcmp(kLines[i].after, kLines[last].id)) continue;
            const Entry *e = Find(kLines[i].id);
            if (!e) break;
            if (n + 1 < sizeof text) text[n++] = '\n';
            if (!pending) pending = text + n;
            n += (size_t)snprintf(text + n, sizeof text - n, "%s", e->en);
            if (n >= sizeof text) n = sizeof text - 1;
            last = (int)i;
            more = 1;
            break;
        }
    }
    const Entry *en = Find(kLines[target].id), *word = Find(SCRIBBLE_WORD);
    Scribble sc = { NULL, NULL, word ? word->en : NULL, scribble };
    if (s_ngroup == 1 && en && en->mark_from >= 0) {
        sc.mark_from = text + en->mark_from;
        sc.mark_to = text + en->mark_to;
    }
    /* Story subtitles use the 13-pixel cut (kura: the 16-pixel one covered
     * too much of the pictures). */
    s_font = &s_fonts[1];
    s_nobox = NoBoxLine(kLines[target].id);
    Draw(text, kLines[target].top, &sc, split, a_old, a_new, pending);
    s_nobox = 0;
    s_font = &s_fonts[0];
}
