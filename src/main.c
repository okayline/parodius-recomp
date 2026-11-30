/*
 * Jikkyou Oshaberi Parodius — desktop host shim.
 *
 * Identity and hooks, nothing else. The host itself is the framework's
 * (snesrecomp/runner/src/desktop/host_main.h): the pre-boot launcher, ROM
 * resolution and digest checks, config.ini and keybinds.ini, the window and
 * the SDL / OpenGL presenters, audio, gamepads, the in-game save-state
 * browser and rewind filmstrip, the OSD, the pacing clock, crash handlers and
 * the post-mortem report, mod packages, Generate & rebuild, and the netplay
 * barrier when the project is built with it. A fix there reaches this
 * project on a submodule pull; nothing in this file needs to change for it.
 *
 * This file used to BE the host -- a ~700-line copy made at scaffold time --
 * so every project scaffolded before a fix kept the bug. Two ports of the
 * same game, a week apart, had different hosts.
 *
 * Nothing here ever ships a ROM. The player supplies one; the host makes
 * that easy (launcher, then positional argument, then a copy beside the
 * executable, then the rom.cfg cache, then a file picker) and checks what it
 * is handed against the digests in rom_identity.txt.
 *
 * Grow this file only with what is specific to THIS title: a custom
 * presenter (prepare_frame / draw_frame), an SPC player, a pacing rule
 * (keep_pacing_debt), a Mods provider. See SnesDesktopHostGame for the
 * complete list of hooks and what each is for.
 */

#include "host_main.h"
#include "game_rtl.h"
#if defined(RECOMP_LAUNCHER)
#include "recomp_launcher.h"
#endif
#include "snesrecomp_rom_identity.h"  /* generated from rom_identity.txt */

#ifndef __ANDROID__
#define SDL_MAIN_HANDLED 1
#endif
#include "desktop/sdl_compat.h"
#ifdef __ANDROID__
/* SDLActivity loads libmain.so and dlsyms its SDL_main. */
#define main SDL_main
#endif

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

#if defined(RECOMP_LAUNCHER)
/* Box art: the launcher shows assets/img/boxart.png beside the executable
 * when there is one (staged from artwork/boxart.png, which is kept out of
 * the repository: it is Konami's artwork). Without it, the placeholder. */
static void ConfigureLauncher(struct RecompLauncherCGameInfo *info)
{
    info->boxart_path = "assets/img/boxart.png";
}
#endif

static const SnesDesktopHostGame kGameHost = {
    .display_name        = "Jikkyou Oshaberi Parodius",
    .window_title        = "Jikkyou Oshaberi Parodius",
    .region              = SNESRECOMP_ROM_REGION,
    .rom_file            = SNESRECOMP_ROM_FILE,
    .expected_sha256_hex = SNESRECOMP_ROM_EXPECTED_SHA256,
    .expected_crc32_hex  = SNESRECOMP_ROM_EXPECTED_CRC32,
    .game_id             = SNESRECOMP_ROM_GAME_ID,
    .build_version       = SNES_GAME_VERSION,
    .game_info           = &kGameInfo,
    .num_players         = 1,
    /* Battery-backed SRAM shows the launcher's SAVES panel. Leave NULL for a
     * title without one. The path is exe-relative. */
    .sram_path           = "saves/save.srm",
    /* The launcher's settings during play: Select + click the left stick
     * (the framework's own default) or Ctrl+L. The game freezes while it is
     * open. (Home/Guide was tried first, but Steam takes that button.) */
    .in_game_launcher    = 1,
    /* Launcher Settings offers the smoothing shaders in assets/shaders
     * (Gentle (OmniScale), Smooth (xBR)); the default is none, sharp pixels. */
    .shader_supported    = 1,
#if defined(RECOMP_LAUNCHER)
    .configure_launcher  = ConfigureLauncher,
#endif
};

#ifndef __ANDROID__
#undef main   /* desktop: keep plain main() even if SDL_main.h remapped it */
#endif
int main(int argc, char **argv)
{
#if defined(RECOMP_LAUNCHER) && !defined(__ANDROID__)
    /* The launcher always opens when the game is started on its own
     * (double-click): no "skip the launcher" checkbox, and an old
     * SkipLauncher=1 in config.ini is ignored. Starting with arguments
     * (a ROM path, --no-launcher, the test harness) behaves as before. */
    static RecompLauncherCHostControls controls = { .hide_skip_launcher = 1 };
    recomp_launcher_set_host_controls(&controls);
    if (argc == 1) {
        static char *forced[3];
        forced[0] = argv[0];
        forced[1] = "--launcher";
        forced[2] = NULL;
        argv = forced;
        argc = 2;
    }
#endif
    return snesrecomp_desktop_main(&kGameHost, argc, argv);
}
