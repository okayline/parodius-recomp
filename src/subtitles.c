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

/* BG3 fingerprints of the intro's text screens -> sheet ids. */
static const struct { uint64_t fp; const char *id; } kLines[] = {
    { 0xb238e2541f8d9d6cull, "intro.01" },
    { 0x4609e241ebb54acdull, "intro.02" },
    { 0xdcddac14d7786089ull, "intro.03" },
    { 0x7cbabffd59be6452ull, "intro.04" },
    { 0x3f719b99f58f1f30ull, "intro.05" },
    { 0x2d5eed43645be381ull, "intro.06" },
    { 0x4cdd0dac039e0cf8ull, "intro.07" },
    { 0x01afb3dddfb938adull, "intro.08" },
    { 0xec1c5a07c52bef85ull, "intro.09" },
    { 0xa3dbc37afb1ddd8cull, "intro.10" },
    { 0x57a893372154f7c2ull, "intro.13" },
    { 0x643230d397250421ull, "intro.14" },
    { 0xd9278b714d1a663bull, "intro.15" },
    { 0xba42ece2c6d75c43ull, "intro.16" },
    { 0x953ce4d7494fcf41ull, "intro.17" },
    { 0x8202a1bc1290b38full, "intro.18" },
    { 0xb06e2f8c57f1869eull, "intro.19" },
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
        for (size_t i = 0; i < N_LINES; i++) {
            if (strcmp(col[0], kLines[i].id) || !col[4][0]) continue;
            /* The sheet export writes line breaks as a literal "\n". */
            char *e = malloc(strlen(col[4]) + 1), *o = e;
            for (const char *p = col[4]; *p; p++) {
                if (p[0] == '\\' && p[1] == 'n') { *o++ = '\n'; p++; }
                else *o++ = *p;
            }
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

static uint32_t s_img[FIELD_W * FIELD_H];
static int s_shown = -1, s_shown_bright = -1;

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

static void Draw(const char *text, int bright)
{
    const char *starts[MAX_ROWS], *ends[MAX_ROWS];
    int widths[MAX_ROWS];
    int rows = Layout(text, starts, ends, widths);
    if (!rows) { snes_osd_set_caption(NULL, 0, 0, 0, 0); return; }
    int maxw = 0;
    for (int r = 0; r < rows; r++) if (widths[r] > maxw) maxw = widths[r];
    const int w = maxw + 2 * PAD + 1, h = rows * LINE_H + 2 * PAD - 2;
    /* The game's own fade: everything scales with the screen brightness. */
    const unsigned k = (unsigned)bright * 255u / 15u;
    const uint32_t box = (uint32_t)(150u * k / 255u) << 24;
    const uint32_t white = 0xFF000000u | (k << 16) | (k << 8) | k;
    const unsigned s = 0x31u * k / 255u;
    const uint32_t shadow = 0xFF000000u | (s << 16) | (s << 8) | s;
    for (int i = 0; i < w * h; i++) s_img[i] = box;
    for (int r = 0; r < rows; r++) {
        int x = PAD + (maxw - widths[r]) / 2, y0 = PAD + r * LINE_H;
        for (const char *p = starts[r]; p < ends[r];) {
            const Glyph *g = FindGlyph(Utf8Next(&p));
            if (!g) continue;
            for (int y = 0; y < GLYPH_ROWS; y++)
                for (int i = 0; i < g->w; i++)
                    if (g->rows[y] >> i & 1) {
                        if (!(y + 1 < GLYPH_ROWS && g->rows[y + 1] >> (i + 1) & 1))
                            Put(w, x + i + 1, y0 + y + 1, shadow);
                        Put(w, x + i, y0 + y, white);
                    }
            x += g->w + 1;
        }
    }
    snes_osd_set_caption(s_img, w, h, (FIELD_W - w) / 2, FIELD_H - BOTTOM_MARGIN - h);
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

void SubtitlesAfterFrame(void)
{
    if (!s_loaded || !g_ppu) return;
    if (!(s_force >= 0 ? s_force : s_mod_on)) {
        if (s_shown >= 0) { snes_osd_set_caption(NULL, 0, 0, 0, 0); s_shown = -1; }
        return;
    }
    int line = -1;
    const int bright = PPU_forcedBlank(g_ppu) ? 0 : PPU_brightness(g_ppu);
    const int bg3_on = (g_ppu->screenEnabled[0] | g_ppu->screenEnabled[1]) & 4;
    if (bright && bg3_on) {
        const uint64_t fp = IntroTextFingerprint();
        for (size_t i = 0; i < N_LINES; i++)
            if (kLines[i].fp == fp && s_english[i]) { line = (int)i; break; }
    }
    if (line == s_shown && (line < 0 || bright == s_shown_bright)) return;
    s_shown = line;
    s_shown_bright = bright;
    if (line < 0) snes_osd_set_caption(NULL, 0, 0, 0, 0);
    else Draw(s_english[line], bright);
}
