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
#include "debug_cmds.h"
#include "intro_text.h"
#include "common_cpu_infra.h"
#include "snes/cart.h"
#include "snes/snes.h"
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
    ParodiusDebugCommandsInit();
    /* Test switch: the game's hidden stage select (The Cutting Room Floor:
     * Pro Action Replay 80CDC940, then on character select Select, Select,
     * Up, Up, Select, Select, R, L, R, L). $80:CDC8 is BIT #$0020 before the
     * call to $82:CA86; the code makes it test bit $40. In memory only. Not
     * in translated code (checked); if a regen ever compiles it, this needs
     * the interpreter for that instruction. NOT WORKING YET (Nov 30): the
     * code (table at $81:C9D3) entered on character select, then X, did not
     * open it; next: find when 80:CDA0 runs. */
    if (getenv("PARODIUS_TEST_STAGE_SELECT") && g_snes && g_snes->cart && g_snes->cart->rom &&
        g_snes->cart->rom[0x4DC9] == 0x20) {
        g_snes->cart->rom[0x4DC9] = 0x40;
        fprintf(stderr, "[parodius] test: stage select enabled\n");
    }
    IntroTextInit();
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

void GameRunOneFrame(void)
{
    if (s_xlate_on) snes_text_xlate_on_frame_c();
    snes_beam_frame_driver_run_frame();
    IntroTextAfterFrame();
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
