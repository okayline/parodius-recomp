/*
 * Intro text swap (translation). The intro's lines are pictures on BG3
 * (2 bpp): tile map at VRAM word $5000 (32x32), letter tiles at words
 * $5400-$5FFF (tiles $280-$3FF). The game fills them over several frames per
 * line (docs/NOTES.md, "The intro text is pictures").
 *
 * Survey mode (PARODIUS_TEXT_SURVEY=<dir>): every time that VRAM region has
 * been stable for 8 frames with new contents, write it and the palette to
 * <dir>/f<frame>_<fingerprint>.bin, to identify each line's fingerprint.
 */
#include "intro_text.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "snes/ppu.h"

#define REGION_WORD 0x5000u
#define REGION_WORDS 0x1000u      /* $5000-$5FFF: tile map + letter tiles */

static const char *s_survey_dir;
static uint64_t s_last_hash, s_last_dumped;
static int s_stable;

uint64_t IntroTextFingerprint(void)
{
    /* What BG3 shows, not the whole VRAM area: FNV-1a 64 over every tile map
     * entry whose tile has pixels, with that tile's 8 words. Other data the
     * game keeps loading into the same VRAM area does not change it. */
    uint64_t h = 1469598103934665603ull;
    /* BG3's current map and tile bases: the intro flips BG3SC between two maps
     * ($5000 and $1800) to switch lines within a scene. */
    const uint16_t *map = g_ppu->vram + (PPU_bgTilemapAdr(g_ppu, 2) & 0x7FFFu);
    const uint16_t *chr = g_ppu->vram + (PPU_bgTileAdr(g_ppu, 2) & 0x7FFFu);
    for (unsigned i = 0; i < 32 * 32; i++) {
        const uint16_t e = map[i], *t = chr + (((e & 0x3FFu) * 8u) & 0x7FFFu);
        uint16_t any = 0;
        for (unsigned r = 0; r < 8; r++) any |= t[r];
        if (!any) continue;
        h ^= i; h *= 1099511628211ull;
        h ^= e & 0xFC00u; h *= 1099511628211ull;   /* palette, priority, flips */
        for (unsigned r = 0; r < 8; r++) { h ^= t[r]; h *= 1099511628211ull; }
    }
    return h;
}

void IntroTextInit(void)
{
    const char *d = getenv("PARODIUS_TEXT_SURVEY");
    s_survey_dir = d && d[0] ? d : NULL;
}

void IntroTextAfterFrame(void)
{
    if (!g_ppu || !s_survey_dir) return;
    uint64_t h = IntroTextFingerprint();
    if (getenv("PARODIUS_TEXT_TRACE") && h != s_last_hash) {
        extern int snes_frame_counter;
        fprintf(stderr, "[introtext] f=%d fp=%016llx\n", snes_frame_counter, (unsigned long long)h);
    }
    if (h != s_last_hash) { s_last_hash = h; s_stable = 0; return; }
    if (++s_stable != 8 || h == s_last_dumped || h == 1469598103934665603ull) return;
    s_last_dumped = h;
    extern int snes_frame_counter;
    char path[512];
    snprintf(path, sizeof path, "%s/f%06d_%016llx.bin", s_survey_dir, snes_frame_counter,
             (unsigned long long)h);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint8_t regs[2] = { g_ppu->bgXsc[2], (uint8_t)(g_ppu->bgTileAdr >> 8) };
    fwrite(regs, 1, 2, f);                 /* BG3SC, BG34NBA */
    fwrite(g_ppu->vram, 2, 0x8000u, f);    /* all of VRAM */
    fwrite(g_ppu->cgram, 2, 0x100, f);
    fclose(f);
}
