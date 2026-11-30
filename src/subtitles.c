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
 * the letters from translation/font/intro-font.txt, both read at start-up, so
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
#include "snes_osd.h"
#include "mod_runtime.h"

/* Where a line's Japanese is drawn, and so how we recognise it. */
enum { SRC_BG3, SRC_OBJ };
/* Fingerprints of the intro's text screens -> sheet ids. SRC_BG3: what BG3
 * shows (IntroTextFingerprint). SRC_OBJ: the sprites in the bottom text band
 * (SpriteTextFingerprint; the Mr. Glory scene draws its lines as sprites).
 * top: the Japanese sits at the bottom of the screen, so the English goes at
 * the top instead of covering it. */
static const struct { uint64_t fp; const char *id; uint8_t src, top; } kLines[] = {
    { 0xb238e2541f8d9d6cull, "intro.01", SRC_BG3, 0 },
    { 0x4609e241ebb54acdull, "intro.02", SRC_BG3, 0 },
    { 0xdcddac14d7786089ull, "intro.03", SRC_BG3, 0 },
    { 0x7cbabffd59be6452ull, "intro.04", SRC_BG3, 0 },
    { 0x3f719b99f58f1f30ull, "intro.05", SRC_BG3, 0 },
    { 0x2d5eed43645be381ull, "intro.06", SRC_BG3, 0 },
    { 0x4cdd0dac039e0cf8ull, "intro.07", SRC_BG3, 0 },
    { 0x01afb3dddfb938adull, "intro.08", SRC_BG3, 0 },
    { 0xec1c5a07c52bef85ull, "intro.09", SRC_BG3, 1 },
    { 0xa3dbc37afb1ddd8cull, "intro.10", SRC_BG3, 0 },
    { 0x577983c0ae6955d3ull, "intro.11", SRC_OBJ, 1 },
    { 0x699649191c27c58full, "intro.12", SRC_OBJ, 1 },
    { 0x57a893372154f7c2ull, "intro.13", SRC_BG3, 0 },
    { 0x643230d397250421ull, "intro.14", SRC_BG3, 0 },
    { 0xd9278b714d1a663bull, "intro.15", SRC_BG3, 0 },
    { 0xba42ece2c6d75c43ull, "intro.16", SRC_BG3, 0 },
    { 0x953ce4d7494fcf41ull, "intro.17", SRC_BG3, 0 },
    { 0x8202a1bc1290b38full, "intro.18", SRC_BG3, 0 },
    { 0xb06e2f8c57f1869eull, "intro.19", SRC_BG3, 0 },
};
#define N_LINES (sizeof kLines / sizeof kLines[0])

/* ---- font ---------------------------------------------------------------- */

#define GLYPH_ROWS 13
#define MAX_GLYPH_W 16
typedef struct { uint32_t cp; int w; uint16_t rows[GLYPH_ROWS]; } Glyph;
static Glyph s_glyphs[160];
static int s_nglyphs;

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
    int row = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "char: ", 6)) {
            if (s_nglyphs >= (int)(sizeof s_glyphs / sizeof s_glyphs[0])) break;
            g = &s_glyphs[s_nglyphs++];
            memset(g, 0, sizeof *g);
            const char *n = line + 6;
            g->cp = !strcmp(n, "space") ? ' ' : Utf8Next(&n);
            row = 0;
        } else if (!line[0] || (line[0] == '#' && !g)) {
            if (!line[0]) g = NULL;
        } else if (g && row < GLYPH_ROWS) {
            int w = (int)strlen(line);
            if (w > MAX_GLYPH_W) w = MAX_GLYPH_W;
            if (w > g->w) g->w = w;
            for (int i = 0; i < w; i++) if (line[i] == '#') g->rows[row] |= (uint16_t)(1u << i);
            row++;
        }
    }
    fclose(f);
    return s_nglyphs;
}

/* ---- script -------------------------------------------------------------- */

static char *s_english[N_LINES];
/* The scribble joke: intro.19's bracketed word ("Will [mankind] ...") is
 * struck out and intro.20's English is written over it. */
#define SCRIBBLE_LINE "intro.19"
#define SCRIBBLE_WORD "intro.20"
static int s_mark_from[N_LINES], s_mark_to[N_LINES];   /* byte offsets, -1 none */
static char *s_scribble_word;

static int LoadScript(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static char line[8192];
    int found = 0;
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
        if (!strcmp(col[0], SCRIBBLE_WORD) && col[4][0]) {
            free(s_scribble_word);
            s_scribble_word = strdup(col[4]);
        }
        for (size_t i = 0; i < N_LINES; i++) {
            if (strcmp(col[0], kLines[i].id) || !col[4][0]) continue;
            /* The sheet export writes line breaks as a literal "\n". */
            char *e = malloc(strlen(col[4]) + 1), *o = e;
            s_mark_from[i] = s_mark_to[i] = -1;
            for (const char *p = col[4]; *p; p++) {
                if (p[0] == '\\' && p[1] == 'n') { *o++ = '\n'; p++; }
                else if (*p == '[' && s_mark_from[i] < 0) s_mark_from[i] = (int)(o - e);
                else if (*p == ']' && s_mark_from[i] >= 0 && s_mark_to[i] < 0) s_mark_to[i] = (int)(o - e);
                else *o++ = *p;
            }
            if (s_mark_to[i] < 0) s_mark_from[i] = -1;
            *o = 0;
            free(s_english[i]);
            s_english[i] = e;
            found++;
        }
    }
    fclose(f);
    return found;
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
static unsigned s_shown_level;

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
            if (w && w + add > MAX_TEXT_W) break;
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

/* Draws text[from, to) at (x, y0) in `ink` with the intro's shadow; returns
 * the x after it. */
static int DrawRun(int w, int x, int y0, const char *from, const char *to,
                   uint32_t ink, uint32_t shadow)
{
    for (const char *p = from; p < to;) {
        const Glyph *g = FindGlyph(Utf8Next(&p));
        if (!g) continue;
        for (int y = 0; y < GLYPH_ROWS; y++)
            for (int i = 0; i < g->w; i++)
                if (g->rows[y] >> i & 1) {
                    if (!(y + 1 < GLYPH_ROWS && g->rows[y + 1] >> (i + 1) & 1))
                        Put(w, x + i + 1, y0 + y + 1, shadow);
                    Put(w, x + i, y0 + y, ink);
                }
        x += g->w + 1;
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

static void Draw(const char *text, unsigned level, int top, const Scribble *sc)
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
    /* The game's own fade: everything scales with the text's brightness. */
    const unsigned k = level > 255u ? 255u : level;
    const uint32_t box = (uint32_t)(150u * k / 255u) << 24;
    const uint32_t white = Scaled(0xFFFFFF, k), shadow = Scaled(0x313131, k);
    for (int i = 0; i < w * h; i++) s_img[i] = box;
    for (int r = 0; r < rows; r++) {
        const int x0 = PAD + (maxw - widths[r]) / 2, y0 = PAD + extra + r * LINE_H;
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
            Put(w, x, y0 + 5, red);
            Put(w, x, y0 + 6, red);
        }
        if (sc->scribble >= 2 && sc->above && sc->above[0]) {
            const char *end = sc->above + strlen(sc->above);
            const int aw = RunWidth(sc->above, end);
            DrawRun(w, mx + (mw - aw) / 2, y0 - LINE_H + 3, sc->above, end,
                    Scaled(0xF8D800, k), Scaled(0x704000, k));
        }
    }
    snes_osd_set_caption(s_img, w, h, (FIELD_W - w) / 2,
                         top ? TOP_MARGIN : FIELD_H - BOTTOM_MARGIN - h);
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
    if (!TryLoad(LoadFont, "PARODIUS_SUBTITLE_FONT", "translation/font/intro-font.txt")) {
        fprintf(stderr, "[subtitles] font not found; subtitles off\n");
        return;
    }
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

void SubtitlesAfterFrame(void)
{
    if (!s_loaded || !g_ppu) return;
    if (!(s_force >= 0 ? s_force : s_mod_on)) {
        if (s_shown >= 0) { snes_osd_set_caption(NULL, 0, 0, 0, 0); s_shown = -1; }
        return;
    }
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
            if (fp && kLines[i].fp == fp && s_english[i]) { line = (int)i; break; }
        }
        if (line >= 0) level = TextLevel(kLines[line].src);
    }
    /* The intro's text is white at full brightness, so its level is ours. */
    const unsigned shown = level;
    /* The scribble is drawn with sprites over intro.19, stroke by stroke: the
     * red X first, then タコ (5 sprites in all). */
    int scribble = 0;
    if (line >= 0 && !strcmp(kLines[line].id, SCRIBBLE_LINE)) {
        int n = 0;
        for (int i = 0; i < 128; i++) {
            const int y = g_ppu->oam[i * 2] >> 8;
            const int xhigh = g_ppu->highOam[i >> 2] >> ((i & 3) * 2) & 1;
            if (y < FIELD_H && !xhigh) n++;
        }
        scribble = n >= 4 ? 2 : n >= 1 ? 1 : 0;
    }
    static int s_shown_scribble;
    if (line == s_shown && (line < 0 || (shown == s_shown_level && scribble == s_shown_scribble)))
        return;
    s_shown = line;
    s_shown_level = shown;
    s_shown_scribble = scribble;
    if (line < 0 || !shown) { snes_osd_set_caption(NULL, 0, 0, 0, 0); return; }
    const char *t = s_english[line];
    Scribble sc = { NULL, NULL, s_scribble_word, scribble };
    if (s_mark_from[line] >= 0) { sc.mark_from = t + s_mark_from[line]; sc.mark_to = t + s_mark_to[line]; }
    Draw(t, shown, kLines[line].top, &sc);
}
