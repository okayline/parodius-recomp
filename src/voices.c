/*
 * Which announcer clip is playing (for voice subtitles).
 *
 * The game copies a whole voice clip into the sound chip's RAM at $D700 just
 * before playing it (docs/NOTES.md, "The announcer's voice clips"). Each
 * frame we compare the start of that buffer with the start of every clip in
 * the ROM (offsets in voice_clips.h); a new match is a new line.
 *
 * PARODIUS_VOICE_TRACE=1 prints "[voice] f=<frame> clip=<n>" (n = sheet
 * voice.<n>).
 */
#include "voices.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/apu.h"
#include "snes/cart.h"
#include "snes/snes.h"
#include "voice_clips.h"

#define VOICE_BUF 0xD700u
#define MATCH_BYTES 36

static int s_current, s_trace = -1;

int VoiceCurrentClip(void) { return s_current; }

void VoicesAfterFrame(void)
{
    if (!g_snes || !g_snes->apu || !g_snes->cart || !g_snes->cart->rom) return;
    if (s_trace < 0) s_trace = getenv("PARODIUS_VOICE_TRACE") != NULL;
    const uint8_t *buf = g_snes->apu->ram + VOICE_BUF;
    static uint8_t last[MATCH_BYTES];
    if (!memcmp(buf, last, MATCH_BYTES)) return;
    memcpy(last, buf, MATCH_BYTES);
    const uint8_t *rom = g_snes->cart->rom;
    const uint32_t rom_size = g_snes->cart->romSize;
    int found = 0;
    for (int i = 0; i < VOICE_CLIPS; i++) {
        const uint32_t off = kVoiceClipOffsets[i];
        if (off + MATCH_BYTES <= rom_size && !memcmp(rom + off, buf, MATCH_BYTES)) { found = i + 1; break; }
    }
    if (found && found != s_current && s_trace) {
        extern int snes_frame_counter;
        fprintf(stderr, "[voice] f=%d clip=%03d\n", snes_frame_counter, found);
    }
    if (found) s_current = found;
}
