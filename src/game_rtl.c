/*
 * Jikkyou Oshaberi Parodius — per-game runtime glue.
 *
 * THIS FILE IS THE PORT. Everything else the scaffold produced is layout,
 * build wiring, and packaging; this is where the actual work happens.
 *
 * The framework does not, and cannot, drive an arbitrary SNES game on its
 * own. Two responsibilities always land on the game host:
 *
 *   1. Deciding what "one frame" means for THIS title, and returning from
 *      run_frame() at that boundary. A real ROM's reset vector never
 *      returns — it enters a main loop that waits on vblank — so somebody
 *      has to choose the yield point.
 *   2. Delivering NMI/IRQ at the hardware edge (see
 *      snesrecomp/docs/FRAME_MODEL_HOSTS.md).
 *
 * A new port starts on the framework's beam-aligned driver
 * (runner/src/beam_frame_driver.h): one frame is one PPU field, cut at the
 * beam's vblank edge; interrupts -- raster splits and a coprocessor's IRQ
 * line -- are taken where the beam latches them; parked time still runs the
 * beam, APU and coprocessors; and the field is rasterized from the raster
 * journal with real HDMA. It is the framework's, so a fix to it reaches this
 * port on a submodule pull.
 *
 * This file used to hold its own copy of a simpler driver: frames measured
 * from wherever the CPU last stopped, NMI delivered at an arbitrary beam
 * position, the field drawn with end-of-frame register state. A game that
 * uploads in vblank between INIDISP=$80 and $0F flickered black, and one
 * that chains raster splits fell apart. Replace these calls only for what
 * the driver does not do; MetalWarriorsSNESRecomp's src/mw_rtl.c and
 * GundamWingEndlessDuelSNESRecomp's src/game_rtl.c are developed examples of
 * title-specific drivers.
 */

#include "game_rtl.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "debug_cmds.h"
#include "intro_text.h"
#include "subtitles.h"
#include "voices.h"
#include "mod_runtime.h"
#include "common_cpu_infra.h"
#include "snes/cart.h"
#include "snes/snes.h"
#include "snes/ppu.h"
#include "snes/sa1.h"
#include "snes/dsp.h"
#include "snes/apu.h"
#include "snes_text_xlate.h"

#include <stdio.h>
#include <stdlib.h>

/* Runtime translation table (snesrecomp docs/RUNTIME_LOCALIZATION.md): bytes
 * swapped in memory, the game file untouched. For now only a local test
 * switch: PARODIUS_XLATE_TABLE=<table.toml> [PARODIUS_XLATE_LANG=en]. */
static int s_xlate_on;


/* The sound CPU runs on the master-clock APU timeline.
 *
 * On the framework's default (relative catch-up) APU pacing the SPC700 is
 * never clocked during this game's boot: the S-CPU sits at $80:F5CF polling
 * $2140 for the IPL ROM's $BBAA, the SPC stays at its reset PC $FFC0 with 0
 * cycles run, and the game never leaves forced blank (black screen, no sound).
 * On the master-clock timeline every CPU read of an APU port runs the SPC up
 * to that access, so the handshake completes and the game boots to the Konami
 * logo and its intro (checked Nov 29, 2026, 1200 headless frames).
 * Not yet known: why the default pacing never advances here (the boot runs
 * entirely in the interpreter, behind the SA-1 setup), and whether audio
 * output is right on this timeline. Lead 0 = the access at the instruction's
 * start, as with SNESRECOMP_APU_MASTER_CLOCK=1. */
static void GameInitialize(void)
{
    RtlApuUseMasterClock(true, 0);
    /* Test switch: PARODIUS_SA1_SPEED=<percent of the real SA-1, 100..400>. */
    { const char *sp = getenv("PARODIUS_SA1_SPEED"); if (sp && sp[0]) sa1_set_overclock_percent((unsigned)atoi(sp)); }
    ParodiusDebugCommandsInit();
    /* Test switch: the game's hidden stage select (The Cutting Room Floor:
     * Pro Action Replay 80CDC940, then on character select Select, Select,
     * Up, Up, Select, Select, R, L, R, L). $80:CDC8 is BIT #$0020 before the
     * call to $82:CA86; the code makes it test bit $40. In memory only. Not
     * in translated code (checked); if a regen ever compiles it, this needs
     * the interpreter for that instruction. Works (Nov 30): the code (table
     * at $81:C9D3) on character select sets $0860 = 1; starting the game then
     * opens PLAYER SELECT / STAGE SELECT MODE (VER 6.0). In the original, L
     * clears the button history ($82:CA86) and the code contains L, so it can
     * never be completed; the change moves that to X. */
    IntroTextInit();
    SubtitlesInit();
    const char *table = getenv("PARODIUS_XLATE_TABLE");
    if (table && table[0] && !s_xlate_on) {
        const char *lang = getenv("PARODIUS_XLATE_LANG");
        if (snes_text_xlate_init_c(table, lang && lang[0] ? lang : "en")) {
            s_xlate_on = 1;
            fprintf(stderr, "[parodius] translation table %s loaded\n", table);
        } else {
            fprintf(stderr, "[parodius] translation table %s failed: %s\n", table,
                    snes_text_xlate_last_error_c());
        }
    }
}

/* Test switch PARODIUS_TEST_INFINITE_LIVES=1: keep the lives ("REST")
 * at 2 or more: WRAM $00AC (main CPU) and BW-RAM $1706 (SA-1 side). */
static int s_test_lives = -1, s_test_trace = -1;
/* PARODIUS_TEST_RAMDUMP=<dir> (with optional _FROM/_EVERY/_TO frame numbers):
 * writes wram/bwram/iram snapshots as <dir>/<frame>.{wram,bwram,iram}, for
 * finding where the game keeps a value by diffing snapshots. */
static void TestRamDump(void)
{
    static const char *dir; static int init, from, every = 60, to = 1 << 30;
    if (!init) {
        init = 1; dir = getenv("PARODIUS_TEST_RAMDUMP");
        const char *e;
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_FROM"))) from = atoi(e);
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_EVERY"))) every = atoi(e);
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_TO"))) to = atoi(e);
        if (every < 1) every = 1;
    }
    int f = snes_frame_counter;
    if (!dir || f < from || f > to || (f - from) % every) return;
    char path[512]; FILE *fp;
    snprintf(path, sizeof path, "%s/%06d.wram", dir, f);
    if ((fp = fopen(path, "wb"))) { fwrite(g_ram, 1, 0x20000, fp); fclose(fp); }
    if (g_sram && g_sram_size > 0) {
        snprintf(path, sizeof path, "%s/%06d.bwram", dir, f);
        if ((fp = fopen(path, "wb"))) { fwrite(g_sram, 1, g_sram_size, fp); fclose(fp); }
    }
    if (g_ppu) {
        /* VRAM, CGRAM, OAM (+ high table), and a text line with the PPU
         * layer setup. */
        snprintf(path, sizeof path, "%s/%06d.vram", dir, f);
        if ((fp = fopen(path, "wb"))) { fwrite(g_ppu->vram, 2, 0x8000, fp); fwrite(g_ppu->cgram, 2, 0x100, fp);
                                       fwrite(g_ppu->oam, 2, 0x100, fp); fwrite(g_ppu->highOam, 1, 0x20, fp); fclose(fp); }
        snprintf(path, sizeof path, "%s/%06d.ppu", dir, f);
        if ((fp = fopen(path, "w"))) {
            fprintf(fp, "mode=%d main=%02x sub=%02x inidisp=%02x", PPU_mode(g_ppu),
                    g_ppu->screenEnabled[0], g_ppu->screenEnabled[1], g_ppu->inidisp);
            for (int l = 0; l < 4; l++)
                fprintf(fp, " bg%d:map=%04x chr=%04x h=%d v=%d", l + 1, PPU_bgTilemapAdr(g_ppu, l),
                        PPU_bgTileAdr(g_ppu, l), g_ppu->hScroll[l], g_ppu->vScroll[l]);
            fprintf(fp, "\n");
            fclose(fp);
        }
    }
    if (g_snes && g_snes->apu) {
        /* Sound chip: its 64 KB RAM and the 128 DSP registers. */
        snprintf(path, sizeof path, "%s/%06d.aram", dir, f);
        if ((fp = fopen(path, "wb"))) {
            fwrite(g_snes->apu->ram, 1, 0x10000, fp);
            for (int r = 0; r < 0x80; r++) fputc(dsp_read(g_snes->apu->dsp, (uint8_t)r), fp);
            fclose(fp);
        }
    }
    Sa1 *sa1 = (g_snes && g_snes->cart) ? g_snes->cart->sa1 : NULL;
    if (sa1) {
        Sa1DebugView v; sa1_debug_view(sa1, &v);
        if (v.iram) {
            snprintf(path, sizeof path, "%s/%06d.iram", dir, f);
            if ((fp = fopen(path, "wb"))) { fwrite(v.iram, 1, 0x800, fp); fclose(fp); }
        }
    }
}

/* Cheats: switches on the launcher's Mods page (package parodius.cheats in
 * mods/preloaded) or, for test runs, the PARODIUS_TEST_* environment
 * variables. */
static int s_cheat_stage_select, s_cheat_lives;
static void CheatStageSelectOn(void) { s_cheat_stage_select = 1; }
static void CheatLivesOn(void) { s_cheat_lives = 1; }
static void CheatsReset(void) { s_cheat_stage_select = s_cheat_lives = 0; }
SNES_MOD_CONSTRUCTOR(register_parodius_cheats)
{
    snes_mod_register_reset_callback(CheatsReset);
    snes_mod_register_activation_plugin("parodius.stage_select", CheatStageSelectOn);
    snes_mod_register_activation_plugin("parodius.infinite_lives", CheatLivesOn);
}

/* Slowdown. The game's heavy frames run out of MAIN CPU time (the 3.58 MHz
 * 65816), not SA-1 time: running the SA-1 up to 4x faster changed nothing on
 * stage 7. So by default the main CPU runs at 200%: each instruction costs
 * half the master clocks, the beam, sound chip and SA-1 keep real time, and
 * the game finishes every frame (no late frames on stages 2-8 in our tests;
 * stage 7 had 110-226 per 1200). "Original slowdown" on the Mods page
 * (package parodius.speed, "CPU speed") puts it back to 100%. Test switch:
 * PARODIUS_CPU_SPEED=<100..400> overrides both. */
enum { kCpuSpeedDefault = 200 };
static int s_original_slowdown;
static void OriginalSlowdownOn(void) { s_original_slowdown = 1; }
static void SpeedReset(void) { s_original_slowdown = 0; }
SNES_MOD_CONSTRUCTOR(register_parodius_speed)
{
    snes_mod_register_reset_callback(SpeedReset);
    snes_mod_register_activation_plugin("parodius.original_slowdown", OriginalSlowdownOn);
}

static void ApplyCpuSpeed(void)
{
    static int env = -1;
    if (env < 0) {
        const char *e = getenv("PARODIUS_CPU_SPEED");
        env = (e && e[0]) ? atoi(e) : 0;
    }
    unsigned want = env ? (unsigned)env
                        : (s_original_slowdown ? 100u : (unsigned)kCpuSpeedDefault);
    if (cpu_main_overclock_percent() != want) cpu_set_main_overclock_percent(want);
}

static void TestCheats(void)
{
    /* Hidden stage select (TCRF code 80CDC940): the character select screen
     * takes Select, Select, Up, Up, Select, Select, R, L, R, L; starting then
     * opens PLAYER SELECT / STAGE SELECT MODE (VER 6.0). In the original, L
     * clears the button history ($82:CA86) and the code contains L, so it can
     * never be completed; the change moves that to X. Undone when switched
     * off. */
    static int env_ss = -1;
    if (env_ss < 0) env_ss = getenv("PARODIUS_TEST_STAGE_SELECT") != NULL;
    if (g_snes && g_snes->cart && g_snes->cart->rom) {
        uint8_t *b = &g_snes->cart->rom[0x4DC9];
        const int want = s_cheat_stage_select || env_ss;
        if (want && *b == 0x20) *b = 0x40;
        else if (!want && *b == 0x40) *b = 0x20;
    }
    if (s_test_trace < 0) s_test_trace = getenv("PARODIUS_TEST_TRACE") != NULL;
    if (s_test_trace && g_ppu && snes_frame_counter % 60 == 0)
        fprintf(stderr, "[trace] f=%d lives=%d/%d hs=%d,%d,%d vs=%d,%d,%d\n", snes_frame_counter,
                g_ram[0xAC], g_sram ? g_sram[0x1706] : -1, g_ppu->hScroll[0], g_ppu->hScroll[1],
                g_ppu->hScroll[2], g_ppu->vScroll[0], g_ppu->vScroll[1], g_ppu->vScroll[2]);
    TestRamDump();
    static int last_mode = -1;
    if (s_test_trace && g_ppu && PPU_mode(g_ppu) != last_mode) {
        fprintf(stderr, "[trace] f=%d bgmode=%d\n", snes_frame_counter, PPU_mode(g_ppu));
        last_mode = PPU_mode(g_ppu);
    }
    if (s_test_lives < 0) s_test_lives = getenv("PARODIUS_TEST_INFINITE_LIVES") != NULL;
    if (!s_test_lives && !s_cheat_lives) return;
    if (g_ram[0xAC] < 2) g_ram[0xAC] = 2;
    if (g_sram && g_sram_size > 0x1706 && g_sram[0x1706] < 2) g_sram[0x1706] = 2;
}

void GameRunOneFrame(void)
{
    ApplyCpuSpeed();
    TestCheats();
    if (s_xlate_on) snes_text_xlate_on_frame_c();
    snes_beam_frame_driver_run_frame();
    /* Test switch: PARODIUS_TEST_LATE=1 counts the frames that end with the
     * game's logic for the frame still unfinished ($3A set; its vblank
     * handler then skips a logic frame = slowdown) and prints the count
     * every 1200 frames. */
    {
        static int on = -1; static unsigned late, total;
        if (on < 0) on = getenv("PARODIUS_TEST_LATE") != NULL;
        if (on) {
            total++; if (g_ram[0x3A]) late++;
            if (total % 1200 == 0) {
                extern int snes_frame_counter;
                fprintf(stderr, "[late] f=%d late=%u of %u\n", snes_frame_counter, late, total);
                late = total = 0;
            }
        }
    }
    IntroTextAfterFrame();
    SubtitlesAfterFrame();
    VoicesAfterFrame();
}

void GameDrawPpuFrame(void)
{
    snes_beam_frame_driver_draw_ppu_frame();
}

void GameSessionReset(void)
{
    /* Rematch / soft-return: clear anything that must not survive a new
     * session. recomp-ai-rules/NETPLAY.md §3 — sticky state that "has always
     * been fine" is the usual desync culprit, because single-player never
     * re-enters the boot path twice in one process. */
    snes_beam_frame_driver_reset();
}

const RtlGameInfo kGameInfo = {
    .title = "jikkyouoshaberiparodius",
    .initialize = &GameInitialize,
    .run_frame = &GameRunOneFrame,
    .draw_ppu_frame = &GameDrawPpuFrame,
    .save_name_prefix = "save",
    .session_reset = &GameSessionReset,
    .hardware_reset = &GameSessionReset,
    .state_save_extra = &snes_beam_frame_driver_state_save,
    .state_load_extra = &snes_beam_frame_driver_state_load,
    .on_state_loaded = &snes_beam_frame_driver_state_loaded,
    .snapshot_guard_identity = &snes_beam_frame_driver_state_identity,
    .snapshot_preflight = &snes_beam_frame_driver_state_preflight,
};
