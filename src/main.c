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

/* The config.ini written on a first start: the framework's default text
 * (snesrecomp host_main.c kDefaultConfigIniContent, copied) plus our default
 * picture filter, Crisp (sharp bilinear), kura's pick. Keep it in step with
 * the framework's text when that changes. */
static const char kParodiusConfigIni[] =
  "[General]\n"
  "# Automatically save state on quit and reload on start\n"
  "Autosave = 0\n"
  "\n"
  "# Disable the SDL_Delay that happens each frame (slightly better\n"
  "# perf if your display is set to exactly 60hz)\n"
  "DisableFrameDelay = 0\n"
  "\n"
  "[Graphics]\n"
  "# Window size (Auto or WidthxHeight)\n"
  "WindowSize = Auto\n"
  "\n"
  "# Fullscreen mode (0=windowed, 1=desktop fullscreen, 2=fullscreen w/mode change)\n"
  "Fullscreen = 0\n"
  "\n"
  "# Window scale (1=100%, 2=200%, 3=300%, etc.)\n"
  "WindowScale = 3\n"
  "\n"
  "# Use the optimized SNES PPU implementation\n"
  "NewRenderer = 1\n"
  "\n"
  "# Don't keep the aspect ratio\n"
  "IgnoreAspectRatio = 0\n"
  "\n"
  "# Remove the sprite limits per scan line\n"
  "NoSpriteLimits = 1\n"
  "\n"
  "# Picture filter (Launcher, Settings, Shader). Crisp keeps every SNES\n"
  "# pixel the same size on any screen; empty = plain sharp pixels.\n"
  "Shader = assets/shaders/Crisp (sharp bilinear).glslp\n"
  "\n"
  "[Sound]\n"
  "EnableAudio = 1\n"
  "# 0..100; VolumeUp / VolumeDown move it in 5% steps and show a bar.\n"
  "Volume = 100\n"
  "AudioFreq = 32000\n"
  "AudioChannels = 2\n"
  "AudioSamples = 512\n"
  "\n"
  "[KeyMap]\n"
  "# This section is for system-level shortcuts (save/load state,\n"
  "# fullscreen, pause, etc.). The 12 SNES controller buttons live\n"
  "# in keybinds.ini next to the executable.\n"
  "Fullscreen = Alt+Return\n"
  "Reset = Ctrl+r\n"
  "Pause = Shift+p\n"
  "PauseDimmed = p\n"
  "Turbo = Tab\n"
  "WindowBigger = Ctrl+Up\n"
  "WindowSmaller = Ctrl+Down\n"
  "VolumeUp = Keypad +\n"
  "VolumeDown = Keypad -\n"
  "DisplayPerf = f\n"
  "ToggleRenderer = r\n"
  "SaveStateMenu = F11\n"
  "Rewind = F12\n"
  "Screenshot = PrintScreen\n"
  "Load =      F1,     F2,     F3,     F4,     F5,     F6,     F7,     F8,     F9,     F10\n"
  "Save = Shift+F1,Shift+F2,Shift+F3,Shift+F4,Shift+F5,Shift+F6,Shift+F7,Shift+F8,Shift+F9,Shift+F10\n"
  "\n"
  "[GamepadMap]\n"
  "# Enable each player's gamepad slot. SDL_GameController-compatible\n"
  "# controllers (Xbox, PlayStation, Switch Pro, etc.) auto-detect\n"
  "# when plugged in. Set to false to force keyboard-only.\n"
  "EnableGamepad1 = true\n"
  "EnableGamepad2 = true\n"
  "\n"
  "# Default Xbox-layout mapping. Order matches kKeys_Controls:\n"
  "#   Up, Down, Left, Right, Select, Start, A, B, X, Y, L, R\n"
  "# Edit + restart to rebind. Shoulder = L1/Lb (top), trigger = L2.\n"
  "Controls =   DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb\n"
  "ControlsP2 = DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb\n";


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
    .num_players         = 2,   /* 2-player mode takes turns; the launcher shows both pads */
    /* Battery-backed SRAM shows the launcher's SAVES panel. Leave NULL for a
     * title without one. The path is exe-relative. */
    .sram_path           = "saves/save.srm",
    /* The launcher's settings during play: Select + click the left stick
     * (the framework's own default) or Ctrl+L. The game freezes while it is
     * open. (Home/Guide was tried first, but Steam takes that button.) */
    .in_game_launcher    = 1,
    /* Launcher Settings offers the smoothing shaders in assets/shaders
     * (Crisp, Sharpen, Gentle, Smooth); the default is Crisp (sharp bilinear),
     * set in kParodiusConfigIni. */
    .shader_supported    = 1,
    .default_config_ini  = kParodiusConfigIni,
#if defined(RECOMP_LAUNCHER)
    .configure_launcher  = ConfigureLauncher,
#endif
};

#ifndef __ANDROID__
#undef main   /* desktop: keep plain main() even if SDL_main.h remapped it */
#endif
#if defined(RECOMP_LAUNCHER) && !defined(__ANDROID__)
#include <stdio.h>
#include "host_paths.h"
/* The launcher's first size: 900x700 instead of the framework's 1100x880
 * (kura: as small as possible while it keeps two columns and the box art;
 * smaller drops the box art, 780 wide goes to one scrolling column). The
 * launcher keeps its size in launcher-window.ini beside config.ini, so this
 * only writes the file when there is none: a size the player chose stays. */
static void SeedLauncherWindowSize(void)
{
    char path[1024];
    if (!snesrecomp_exe_dir_path("launcher-window.ini", path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return; }
    if ((f = fopen(path, "wb"))) {
        fputs("# Launcher dimensions in logical UI units.\nlogical_width=900\nlogical_height=700\n", f);
        fclose(f);
    }
}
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
    SeedLauncherWindowSize();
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
