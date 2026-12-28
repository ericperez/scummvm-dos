# Tests of the DOS port

Two kinds: unit tests that run on the build machine (the way ScummVM tests everything else), and a few runtime tests that run the DOS program in DOSBox-X for what needs a DOS machine. None of the tests needs a game.
Every test prints one decisive line (`SUITE OK ...`, `DOSTEST <name> OK ...`) and exits non-zero otherwise.

## Unit tests (CxxTest, part of `make test`)

The DOS port keeps its arithmetic and byte layouts in headers with no DOS calls in them, so they build on any machine.
The suites are in `test/backends/dos/` (`test/module.mk` takes every `*.h` there):

| Suite | Tests | Of |
|---|---|---|
| `DosKeymapTestSuite` | keyboard layouts: BIOS character + scan code to a key, in the DOS code page | `dos-keymap.h`, `dos-bioskey.h`, `dos-codepages.h` |
| `DosCdTestSuite` | CD audio: Red Book addresses, HSG sectors, tracks, MSCDEX requests and answers, volume, repeats, the sound card's CD input (BLASTER, SB16 and SB Pro mixers) | `dos-cd.h` |
| `DosBlasterTestSuite` | the BLASTER variable (port, IRQ, DMA channels, MIDI port, type), MIDI port numbers, the DSP's 8-bit time constant and 16-bit rate | `dos-blaster.h` |
| `DosDmaClockTestSuite` | the Sound Blaster's DMA: the controller's count to a place in the ring, following it round the ring (laps the clock saw but the program did not), noticing a card that stopped; the mixer's clock without a card | `dos-dmaclock.h` |
| `DosScanCodesTestSuite` | IRQ 1 scan codes: prefixes, releases, repeats, modifier and lock keys; key codes by place; the BIOS keyboard fallback | `dos-scancodes.h` |
| `DosVesaTestSuite` | VESA BIOS blocks: mode fields, usable modes, high color fields, display pages, memory banks | `dos-vesainfo.h` |
| `DosDitherTestSuite` | 256-color dithering: palette, tables, the line converter against the plain one; the overlay's fixed 3-3-2 palette | `dos-dither.h` |
| `DosModesTestSuite` | choosing the launcher's resolution (EDID, VESA mode lists), the SDL build's scale factor and video modes, and which modes the monitor and the video memory can take | `dos-modes.h` |
| `DosNamesTestSuite` | 8.3 names, screenshot names with and without long file names, CONFIG.SYS country to language | `dos-names.h` |
| `DosNetParseTestSuite` | dotted addresses in network byte order, as SDL_net holds them | `dos-netparse.h` |
| `DosJoystickTestSuite` | game port buttons and the joystick buttons they are, calibration, axis positions (the dead zone, the full range) | `dos-joystick.h` |
| `DosFileSysTestSuite` | engine data found by its long name when DOS lists it under the 8.3 one; savegames with long names found, written and renamed with and without a long file name driver, in both directions; a name DOS cuts to another save's (two targets, or a cut extension) or a hashed name two targets share is not taken for the save; savegames already in the current folder (the empty save path) listed (a folder made for the test, `test/system/temp_directory.h`) | `dos-filesys.h`, `dos-saves.h` |
| `DosDrivesTestSuite` | the drives the file browser lists above `C:\`: letters DOS does not have left out, one floppy drive listed once (not as B: too), only drives that can be empty have their disk read | `dos-drives.h` |
| `DosMemoryTestSuite` | the out of memory message: the size asked for next to the RAM the system has, without the heap; sizes that are bugs, not a shortage | `dos-memory.h` |
| `DosBannerTestSuite` | the message shown while a game starts: its size on each resolution, broken into lines that fit the screen | `dos-banner.h` |

They need a native build tree (default `build-host-test` in the source folder, or `SCUMMVM_HOST_TREE=...`), configured from this source
folder with a backend that needs no screen. Make it from the source folder with:

    mkdir build-host-test && cd build-host-test
    ../configure --backend=null --disable-all-engines --enable-engine=twine,wintermute,ultima \
      --enable-release --disable-debug --disable-nasm --disable-fluidsynth --disable-fluidlite --disable-sonivox \
      --disable-mt32emu --disable-libcurl --disable-cloud --disable-sdlnet --disable-discord --disable-tts \
      --disable-taskbar --disable-system-dialogs --disable-sparkle --disable-openmpt --disable-mikmod

(`check-host-tree.sh` checks it.) The generator for the test runner starts `python`; macOS has `python3` only, so
`common.sh` puts a link called `python` in the tree's `bin/`.

    sh host-suite.sh DosCdTestSuite 8     # one suite: builds the runner, checks it has at least 8 tests, runs them
    sh host-make-test.sh                  # `make test`: all of ScummVM's tests and these; MIN_TESTS (default 679) must run
    sh check-dos-suites.sh                # every DOS suite above exists, is part of the build, has enough tests and passes

## Runtime tests (DOSBox-X)

    sh run-dos-test.sh <name>             # one
    sh run-dos-tests.sh                   # all, one after the other: prints ALL DOS TESTS OK

`DOS_BUILD` is the build folder whose `dist/` is run (default `build-dos-stable` in the source folder; `make-dist.sh` makes `dist/`).
The builds these tests use (`build-dos-stable` with the engines as plug-ins, as every build is made by default, and `build-dos-stable-static` with them inside the program, the control the plug-in checks measure against)
are made from their recipes in `common.sh` (`configure_named_build`) by `sh rebuild-builds.sh stable stable-static testbed sdl-testbed testbed-net`, so a fresh clone needs
only the DJGPP cross-compiler and the cross-built libraries, found through `DJGPP_HOME` and `DEPS` (see `../dos-env.sh`).
All the folders the tests make are `build-...` folders in the source folder, which `/build*` in `.gitignore` keeps out of git status.
Each test works in `build-dos-tests/run-<name>`, in a clean copy of the distribution, and reads the program's own log
(`SCUMMVM.LOG`) for the lines the self-test hooks write.

| Name | What it proves | Hook |
|---|---|---|
| `nodpmi` | without dist's `CWSDPMI.EXE` the program stops at start-up with DJGPP's "no DPMI" message: the test machine has no other DPMI host (every test leaves DOSBox-X's own `Z:\BIN\CWSDPMI.EXE` off the `PATH`), so the other tests ran on the one `make-dist.sh` shipped | none |
| `kbd` | with `KEYB GR` loaded, keys give the German layout's characters | `SCUMMVM_DOS_KBDTEST` |
| `cd` | MSCDEX: a CD image of three audio tracks is found, read, played (at the right place), timed, stopped; the rip-the-tracks warning only logs with it in; a silent SB16 CD input is raised and put back | `SCUMMVM_DOS_CDTEST=drive` |
| `nocd` | no CD drive: one WARNING, no audio CD reported, and the track file plays instead | `SCUMMVM_DOS_CDTEST=nodrive` |
| `net` | a browser on the host gets the launcher's web server through an emulated NE2000 card (the `testbed-net` build, or `NET_BUILD`: the only one made with `DOS_NO_NETWORK=0`, as the default builds have no network) | `SCUMMVM_DOS_CLICKS` |
| `pageflip`, `pageflipbanked`, `pageflip16` | page flipping: the launcher draws to a hidden display page; on every frame, with the cursor moving, video memory matches the picture (640x480 in 256 colors, linear, or banked on DOSBox-X's `machine=vesa_nolfb`, which has no linear framebuffer; 800x600 in high color) | `--debugflags=ggraphics` |
| `plugins` | the plug-in build (`build-dos-stable`, or `PLUGIN_BUILD`) finds its PLUGINS folder, the detection plug-in and an engine plug-in for each engine, and loads the detection plug-in for the launcher | `-d2` |
| `plugload` | every engine plug-in, and the detection plug-in, loaded and unloaded three times: found by engine id, one in memory at a time, the heap back to where it was; the program then ends with status 0 | `SCUMMVM_DOS_PLUGINTEST` |
| `plugall` | the stable plug-in build (`PLUGIN_BUILD`): every one of its engine plug-ins (about 110) loads and unloads once, found by its file name, and the heap comes back to where it was | `SCUMMVM_DOS_PLUGINTEST=all` |
| `plugadd` | `--add --path=... --recursive` with no game data: a folder holding only an empty file `TESTBED` is found through the detection plug-in, added as `testbed`, and the plug-in is unloaded again (the `testbed` build, `TESTBED_BUILD`) | `-d2` |
| `plugsmoke` | with no game data: the Testbed engine runs through its plug-in, draws, and is left from inside it with the plug-in unloaded; there is no warning about a missing mouse driver | Testbed, non-interactive |
| `smoke` | the launcher comes up and draws (`SCUMMVM_DOS_SHOTS` screenshots are `SHOT0001.PNG`, ... on both backends; `png-info.py` reads them) | `SCUMMVM_DOS_SHOTS` |
| `mpt` | libopenmpt on four module formats: a MOD, an S3M, an XM and an IT file (`gen-test-mod.py`) each open through ScummVM's tracker stream (`audio/mods/universaltracker.cpp`) and give sound, in Testbed's non-interactive `TrackerModules` test, which plays each module in the game folder (`build-dos-testbed`, or `TESTBED_BUILD`) | Testbed (`testbed.log`) |
| `mptdxe` | tracker music in the plug-in build (`build-dos-testbed`, or `TESTBED_BUILD`) is `OPENMPT.DXE`, next to the program and not taken for a plug-in: the launcher alone does not load it; a Testbed game does, a MOD file (`gen-test-mod.py`) plays through it with sound, and it is unloaded after the engine's plug-in; the program ends with status 0 | `-d2`, Testbed's `TrackerModules` |
| `mptdxesdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |
| `sdl` | the SDL3 build (`--backend=sdl`, `build-dos-sdl-testbed`, or `SDL_BUILD`): SDL's VESA video and Sound Blaster audio drivers start, the launcher draws, the program is left cleanly, and there is no warning about a missing mouse driver | `SCUMMVM_DOS_SHOTS`, `SCUMMVM_DOS_QUITAT` |
| `rtlsdl` | the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`): a Testbed game run at `--scale-factor=1` (320x200 at 1x) and sent back to the launcher, which must come back at its own 800x600 (`dos_gui_mode`), not at 2x | `SCUMMVM_DOS_RTL`, `SCUMMVM_DOS_QUITAT` |
| `scalesdl` | the SDL3 build: `scale_factor=3` with the video modes above 800x600 hidden: the 800x600 launcher stays at 1x, the 320x200 Testbed game is lowered to 2x (640x400) instead of a 960x600 screen no mode holds, and the launcher comes back at 800x600; V-Sync is on | `dos_mode_max`, `SCUMMVM_DOS_RTL`, `SCUMMVM_DOS_QUITAT` |
| `fillsdl` | the SDL3 build: no `scale_factor` set, with the video modes above 1024x768 hidden: the 800x600 launcher stays at 1x, the 320x200 Testbed game is raised from the default 2x to 3x (960x600), the largest factor that fits, the log says so, and the launcher comes back at 800x600 | `dos_mode_max`, `dos_gui_mode`, `SCUMMVM_DOS_RTL`, `SCUMMVM_DOS_QUITAT` |
| `edidsdl` | the SDL3 build: `scale_factor=3` with a monitor that reports 800x600 (`SCUMMVM_DOS_EDID_SIZE`) on a card with modes up to 1280x1024: the launcher is 800x600, the 320x200 Testbed game is lowered to 2x (640x400) rather than 960x600 in a 1024x768 mode, the launcher comes back at 800x600, no video mode larger than 800x600 is set, and the log says why | `SCUMMVM_DOS_EDID_SIZE`, `SCUMMVM_DOS_RTL`, `SCUMMVM_DOS_QUITAT` |
| `edid` | the dos backend (`build-dos-stable`, or `DOS_BUILD`): a monitor that reports 640x480 and menus configured for 800x600: the 800x600 mode is left out, the menus use 640x480 | `SCUMMVM_DOS_EDID_SIZE`, `SCUMMVM_DOS_QUITAT` |
| `palsdl` | the SDL3 build: a 320x200 screen in 256 colors, filled with color 200, then a palette update of colors 0-15 only, as SCUMM games make every frame: in a screenshot color 200 is still as it was, not white | `SCUMMVM_DOS_PALTEST`, Testbed, non-interactive |
| `nomouse` | with DOSBox-X's own mouse driver off (`int33=false`; the `testbed` build, or `TESTBED_BUILD`): one WARNING in the log that no mouse driver is loaded, the same reminder printed again once the program has left, and the program still ends with status 0 | Testbed, non-interactive |
| `nomousesdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |
| `drives` | above `C:\` the file browser lists only the drives that have a disk (a floppy drive as A: and not B: too, the hard disk, a CD-ROM drive, DOSBox-X's Z:), that list is the top, and DOS asks for no diskette (`drivessdl`: the same on the SDL3 build) | `SCUMMVM_DOS_DRIVETEST` |
| `names` | without a long file name driver (`lfn=false`; the `testbed` build, or `TESTBED_BUILD`): Testbed's non-interactive `LongSaveNames` test writes, reads back, lists and removes `testbed-first.000` and `testbed-other.000` (both cut to `TESTBED-.000`) and `testbed.s100` (cut to `TESTBED.S10`, save 10's name) through the save manager without one save's file being taken for another's; files left under the cut names are untouched; no name longer than 8.3 is written | Testbed (`testbed.log`) |
| `namessdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |
| `nameslfn` | the same with long file names (`lfn=true`) | the same |
| `joy` | the joystick's events go through the keymapper (the `testbed` build, or `TESTBED_BUILD`): a stick scripted by `SCUMMVM_DOS_JOYTEST` (button 1 pressed and let go, then pushed all the way right) gives axis and button events, the left click of the default keymap, and the virtual mouse moves the launcher's cursor to the right | `--joystick=0`, `SCUMMVM_DOS_JOYTEST`, `SCUMMVM_DOS_QUITAT` |
| `joyport` | DOSBox-X's own joystick (`joysticktype=2axis`) is found on the game port, and the keymapper knows the joystick's inputs | `--joystick=0`, `SCUMMVM_DOS_QUITAT` |
| `joysdl` | the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`): SDL's DOS joystick driver finds DOSBox-X's joystick and ScummVM opens it; the keymapper knows its inputs | `SCUMMVM_DOS_QUITAT` |
| `features` | the OSystem features the dos backend (the `testbed` build, or `TESTBED_BUILD`) reports are exactly `CursorPalette`: no system clipboard, no openUrl, no window to iconify, no system file browser, no log viewer, no DLC; text copied to the clipboard is kept by the program's own clipboard, and openUrl() opens nothing | `SCUMMVM_DOS_FEATURES`, `SCUMMVM_DOS_TESTEXIT` |
| `featuressdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`), whose features are those and the scalers, aspect ratio correction, V-Sync and the cursor kinds of SDL's surface renderer: `AspectRatioCorrection CursorPalette CursorAlpha CursorMask VSync Scalers` | `SCUMMVM_DOS_FEATURES`, `SCUMMVM_DOS_QUITAT` |
| `shot` | without a long file name driver (`lfn=false`; the `testbed` build, or `TESTBED_BUILD`): the two screenshots Testbed's non-interactive `Screenshots` test takes as Alt+S takes them (`g_system->saveScreenshot()`) are PNG files of the screen named `SCUM0000.PNG`, `SCUM0001.PNG`, not one long name cut to `SCUMMVM-.PNG` (after which no free name is found); the program ends with status 0 | Testbed (`testbed.log`) |
| `shotsdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |
| `shake` | `setShakePos()`: the screen Testbed's non-interactive `ShakeOffsets` test shakes 16 rows down is shown lower, with black above it (its screenshot starts at least 16 more black rows down than one of the still screen) | Testbed (`testbed.log`) |
| `truecolor`, `notruecolor`, `truecolor2x`, `truecolor24` | true color on the dos backend: the 320x240 RGBA8888 screen Testbed's non-interactive `TrueColorScreen` test asks for (Griffon's format) gets a 32-bit VESA mode, video memory matches the picture on every frame, and the screenshot's red, green and blue thirds are exactly those colors; with `dos_truecolor=false` it is converted to a 16-bit mode, still exactly those colors; with DOSBox-X's VESA modes below 640x480 hidden (`allow low resolution vesa modes=false`), the game is doubled in 640x480; `truecolor24`: on a card with 24-bit modes from 640x480 up and no 32-bit ones, as a P200's S3 card, the game is converted to a 24-bit mode and doubled (engines are offered 32-bit formats only: ScummVM's thumbnails take no 3-byte pixels) | Testbed (`testbed.log`), `--debugflags=ggraphics`, `dos_truecolor` |
| `overlaytwice`, `overlaytwice8` | with DOSBox-X's VESA modes below 640x480 hidden, as on a P200's card: the Global Main Menu of a 320x200 game (Testbed's interactive `KeyboardEvents` test, its two dialogs clicked through) opened, closed, opened and closed again is raised to 640x480 in high color each time, with mode 13h back in between; the second opening used to hit an assertion; `overlaytwice8`: the same in 256 colors (`dos_gui_depth=8`) | `SCUMMVM_DOS_MENU`, `SCUMMVM_DOS_CLICKS`, `SCUMMVM_DOS_QUITAT` |
| `crash` | a crash in the launcher (`abort()`) while the Sound Blaster plays: DJGPP still prints its traceback, and `DMACHECK.EXE` (`dos-programs/dmacheck.c`), run after it, finds the card's DMA channels stopped and masked | `SCUMMVM_DOS_CRASHAT` |
| `lowmem` | with 20 MB of RAM and CWSDPMI's swap file off (the `testbed` build, or `TESTBED_BUILD`), the program ends with status 1 and one message naming the size it tried to allocate and the RAM the system has; no traceback | |
| `lowmemsdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | |
| `sbsilence` | the card left playing in 16-bit auto-init DMA by `DMACHECK.EXE start`, as by a crashed program: `SCUMMVM.EXE --version`, which ends before the backend sets up sound, has masked the channel (DOSBox-X reports DMA masks) | |
| `audiolag` | DOSBox-X's SB16 plays from the start: the silence it plays while the program starts (over 4 seconds there) is not counted as falling behind (no warning of 2 seconds or more), while shorter stalls are, such as the launcher's mode change as it leaves; the times the program fell behind, if any, are totaled once as it leaves, no fewer times and milliseconds than its warnings (the first five) say | `SCUMMVM_DOS_QUITAT` |
| `testbed` | Testbed's non-interactive tests of the backend pass: file system (`ReadingFile` in folders and files named in any case, `WritingFile`, `CreateDir`), `Datetime`, `Timers`, `Mutexes`, and the savegame tests (`OpeningSaveFile`, `RemovingSaveFile`, `RenamingSaveFile`, `ListingSaveFile`, `VerifyErrorMessages`, `LongSaveNames`) | Testbed (`testbed.log`) |
| `testbedsdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |
| `config` | the configuration survives restarts: started twice from the launcher and left, the program keeps a setting (`music_volume=77`) and a game target of `SCUMMVM.INI` in the current folder, writes that file each time and no other | `SCUMMVM_DOS_QUITAT` |
| `configsdl` | the same on the SDL3 build (`build-dos-sdl-testbed`, or `SDL_BUILD`) | the same |

`SCUMMVM_DOS_TESTEXIT=1` makes the program leave as soon as the self-tests have run.
A non-interactive Testbed session (`interactive-mode=false`, `testbed_target`) ends by itself once its tests have run;
the tests that need the launcher instead end with `SCUMMVM_DOS_QUITAT=seconds`, which quits at that time (the launcher
never ends by itself).

Test data is made by `gen-test-cd.py` (a cue/bin CD image of three
audio tracks of 300, 450 and 225 frames, and a WAV of track 2) and `gen-test-mod.py` (a small module in the format
its file's extension names: MOD, S3M, XM or IT); nothing is downloaded.

## Support

* `check-openmpt-lib.sh`: libopenmpt is cross-built where `configure` looks for it
* `rebuild-builds.sh`, `check-builds.sh`: rebuild the DOS builds; check they are current (`BUILDS="stable stable-sdl ..."`: the program newer than the sources it is made of, `dist/` holding it as `make-dist.sh` strips it, its backend's self-test hooks, and libopenmpt, or `OPENMPT.DXE`, wherever an engine whose `configure.engine` needs `universaltracker` is built)
* `check-openmpt-dxe.sh [build ...]`: the engines OPENMPT.DXE is loaded for are those whose `configure.engine` needs `universaltracker`; in each plug-in build given, the program has no libopenmpt code, `openmpt.dxe` exports only its entry point and `dist/` has it next to the program
* `run-dxe-experiment.sh` (with `dos-programs/dxetest/`): a C++ module linked by the plug-in build's own script (`dxe-link.sh`) and loaded with DJGPP's `dlopen` does what an engine plug-in does: virtual calls, global constructors and destructors, `std::string`, exceptions in both directions, `dlclose`.
* `check-plugin-config.sh`, `check-plugin-build.sh`, `check-plugin-ram.sh`: the plug-in build is configured (and a static one left alone), built (plug-ins with 8.3 names, the program free of engines, the export table complete), and needs less RAM to reach the launcher: see `../README.md`. `check-no-regression.sh`: `make test` and the DOS tests of the static build still pass
* `png-info.py`: reads the tests' screenshots (signature, size, pixels that are not black) with nothing but Python's own modules
* `check-docs.sh`: the notes (`../README.md`, this file, the libraries' README) describe what the port does now
* `tools/gen-codepages.py` (one folder up) regenerates `backends/events/dos/dos-codepages.h` from Python's codecs
