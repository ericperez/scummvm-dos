# The DOS port: developer notes

ScummVM for 32-bit protected-mode DOS (DJGPP, a DPMI host). The user guide is `doc/docportal/other_platforms/dos.rst`;
`readme.txt` in this folder is the short version shipped in the release. These notes are for working on the port.

## Two backends

`--backend=dos` (the default) is the port's own: it drives the VGA/VESA card, the keyboard (IRQ 1), the mouse (INT 33h),
the game port and the Sound Blaster itself. `--backend=sdl` is ScummVM's ordinary SDL backend on SDL3's DOS driver for
video, input and PCM; SDL3's DOS support is still pre-alpha, so that build is optional. Everything else is shared.

| Part | `--backend=dos` | `--backend=sdl` |
|---|---|---|
| Entry point, `OSystem` | `backends/platform/dos/dos.cpp` | `backends/platform/sdl/dos/dos.cpp`, `dos-main.cpp` (an `OSystem_SDL`) |
| Video | `backends/graphics/dos/` (`dos-graphics.cpp`, `dos-vesa.cpp`) | SDL3 (VGA 13h, VBE 1.2+); `backends/graphics/dossdl/` |
| Keyboard, mouse, joystick | `backends/events/dos/` (`dos-events.cpp`, `dos-input.cpp`, `dos-keyboard.cpp`) | SDL3; `backends/events/dossdl/` |
| PCM sound | `backends/mixer/dos/` (`dos-sb.cpp`, `dos-mixer.cpp`) | SDL3 (Sound Blaster, Pro, 16 from `BLASTER`) |
| FM music (OPL2 / OPL3 chip) | `backends/platform/dos/dos-opl.cpp` | same |
| MIDI (MPU-401) | `backends/midi/dos.cpp` | same |
| Audio CD (MSCDEX) | `backends/audiocd/dos/dos-audiocd.cpp` | same |
| File system, drives | `backends/fs/dos/` | same |
| 8.3 names, data files | `backends/platform/dos/dos-files.cpp` | same |
| Savegames | `backends/saves/dos/dos-saves.cpp` | same |
| Local web server (Watt-32) | `backends/platform/dos/dos-net.cpp` | same |
| Plug-ins (DXE3) | `backends/plugins/dos/` | same |
| Out of memory | `backends/platform/dos/dos-memory.cpp` | same |

The parts that are arithmetic or byte layouts are kept in headers with no DOS calls in them (`dos-keymap.h`,
`dos-scancodes.h`, `dos-cd.h`, `dos-blaster.h`, `dos-dmaclock.h`, `dos-vesainfo.h`, `dos-dither.h`, `dos-modes.h`,
`dos-names.h`, ...), so they are unit tested on the build machine; see `tests/README.md`.

## Building

You need DJGPP's cross-compiler (`i586-pc-msdosdjgpp-g++`, found through `DJGPP_HOME` or `PATH`) and the libraries
built for it (`deps/build-all.sh`, into `build-dos-deps/prefix`; `deps/README.md` lists them). `dos-env.sh` sets both up.

    backends/platform/dos/configure-dos.sh stable
    make -C build-dos-stable -j8
    make -C build-dos-stable dosdist

`configure-dos.sh` runs ScummVM's `configure` with `--host=i586-pc-msdosdjgpp`, the engine list of `engines.conf`, the
engines as plug-ins, and the library prefixes. The platform defaults (`-march=i586 -mtune=pentium`, the features a DOS
machine cannot use, `dos.mk` in place of `ports.mk`) are in `configure`'s `msdosdjgpp` case, so a plain `configure
--host=i586-pc-msdosdjgpp` gets them too. Settings of `configure-dos.sh` (see its header): `DOS_BACKEND=sdl` (the SDL3
build, in `build-dos-stable-sdl`; needs `deps/build-sdl3.sh`), `DOS_STATIC=1` (engines inside the program),
`ENGINES_ONLY="scumm agi sci"` or `EXTRA_ENGINES="testbed"` (with a build folder as second argument),
`DOS_NO_NETWORK=0` (adds the local web server; off by default, see below), `DOS_NO_TRANSLATION`, `DOS_NO_OPENMPT`,
`DOS_MT32EMU`.

`make dosdist` runs `make-dist.sh`, which assembles `dist/` (the program, `CWSDPMI.EXE`, `PLUGINS`, `OPENMPT.DXE`, the
themes, `DATA` with 8.3 names, `readme.txt` as `README.TXT`, `DOC` with ScummVM's documents as DOS text, the libraries'
licenses), and zips it inside a `SCUMMVM` folder as `scummvm-<version>-dos.zip`.

### Engines

`engines.conf` holds the `stable` list: every engine ScummVM builds by default except the ones a DOS machine cannot run.
Hpl1 and Thimbleweed Park need OpenGL with shaders, The Watchmaker classic OpenGL, and Macs2 the Dear ImGui debugger.
High color and software 3D are not exclusions: the backend has 15/16-bit modes and TinyGL runs in plain C (slowly). An
engine whose library was not cross-built is skipped by `configure` with a warning naming the library. DJGPP needed three
small fixes in engines: Hypno (`PI` from `<math.h>`), Ultima/Nuvie (no `nearbyint()`), AGS/alfont (no `wcslen()`).

## Plug-ins: engines as DXE modules

DOS loads a whole program into memory before it starts, so with every engine inside it the program needs about 110 MB
to reach the launcher. Every DOS build therefore makes the engines and the detection tables DXE3 modules in a `PLUGINS`
folder, loaded one at a time with DJGPP's `dlopen`: 32 MB at the launcher for all 112 engines (`tests/check-plugin-ram.sh`).
`DOS_STATIC=1` builds the all-in-one program, kept as the control the plug-in checks measure against.

* **ScummVM's uncached plug-in manager**, as on the 3DS and Miyoo: the detection tables are one plug-in, loaded for the
  launcher and `--add` and unloaded when a game starts; one engine is in memory at a time.
* **The loader** (`backends/plugins/dos/dos-provider.cpp`): lists `PLUGINS`, `dlopen`s, finds the entry points with
  `dlsym`.
* **The link** (`dxe-link.sh`, configure's linker for `plugins/*.dxe`): `dxe3gen` with unresolved symbols allowed (the
  program supplies them) and only the `PLUGIN_` entry points exported. It links in `backends/plugins/dos/dos-plugin-eh.cpp`,
  which registers the module's exception unwind tables (`dlopen` does not, so an exception thrown in a plug-in would
  abort) and gives each module its own `atexit()` list (the destructors of function-local statics must run when the
  module is unloaded, not after). Each module is linked in a folder of its own, as `dxe3gen` writes a temporary file in
  the current folder.
* **The export table** (`dos.mk`, `dxe-exports.sh`): `dxe3res` reads what the finished plug-ins leave unresolved and
  writes the table of those symbols, linked first in the program; that is also what keeps the library code the plug-ins
  call in the program. The table is written only when it changes, so the program is not linked again for a change inside
  one engine.
* **8.3 names**: `PLUGIN_NAME` (Makefile.common) cuts a plug-in's file name to 8 characters, `PLUGIN_NAME_MAX`
  (base/plugins.cpp) the lookup by engine id, and the detection plug-in is `DETECTIO.DXE` (`PLUGIN_DETECTION_NAME`).
* **Outside the DOS folder**: `rules.mk` and `Makefile.common` (`PLUGIN_NAME`), `base/plugins.cpp` (`PLUGIN_NAME_MAX`,
  and a search for a game by id that looks once when all detection is loaded, `PluginManager::isAllDetectionLoaded()`).

A plug-in takes 0.1 to 1 s to load under DOSBox-X (`dlopen` looks up each exported symbol), and unloading gives all of its
memory back.

### Rebuilding after a change

Each engine is its own plug-in, so `make` compiles and links only the engines a change touches; the program is linked
again only if the export table changed. `tests/rebuild-builds.sh` reconfigures only when something `configure` reads
changed (`FORCE_CONFIGURE=1` to force it) and remakes `dist/` only when the program or a plug-in is newer.

### Tracker music: OPENMPT.DXE

libopenmpt 0.8.9 (MOD, S3M, XM, IT and the other module formats, for AGS, SLUDGE and Testbed) is a module of its own in a
plug-in build, `OPENMPT.DXE` next to the program, 2.8 MB the launcher and other engines never load. It is loaded when a
game of an engine whose `configure.engine` needs `universaltracker` starts (`OSystem::engineInit()`, `dos-openmpt.cpp`,
the list in `dos-openmpt.h`, kept right by `tests/check-openmpt-dxe.sh`) and unloaded with the engine. `dos.mk` takes
`-lopenmpt` off the program's link and links it into the module instead. Without the file tracker music is off, with one
warning. ScummVM's tracker stream (`audio/mods/universaltracker.cpp`) needed two fixes found by the DOS test: it reported
the end of the stream at the end of the *file* (so MOD and XM files played nothing), and its read callback dropped the
last bytes of a file.

## Graphics (`--backend=dos`)

* **Modes**: VGA 13h, VGA Mode X (320x240), and VBE 2.0 modes with a linear framebuffer or banked. The launcher uses the largest high color mode
  up to 1024x768 that the monitor (EDID) and the video memory allow (`dos_gui_mode`, `dos_gui_max`, `dos_gui_edid`,
  `dos_gui_depth`). A game is not scaled: it gets a mode of its own size, else the smallest that holds it, centered. The
  exception is a high or true color game on a card whose smallest such mode is at least twice as wide: it is doubled.
  A 320x240 game gets a 320x240 VESA mode, else Mode X (planar, not page flipped). 640x480 and smaller are only held to the video memory. The menus of
  a 320x200 or 320x240 game are raised to 640x480, in high color when the card has that mode (`dos_gui_depth=8`: 256
  colors); `dos_gui_mode=320x200` keeps them in the game's mode.
* **Leaving a VESA mode**: the first page is shown again, and mode 13h is set through VBE function 02h: a GeForce under
  Windows 98 kept the VESA mode's line pitch through the plain BIOS call. Mode 13h from text mode is still the BIOS
  call. Windows 9x is supported in full-screen mode only; windowed mode may or may not work as expected. The VGA
  registers after setting 13h are logged (debug level 1), and a wrong mode, line offset or start is warned;
  `dos_mode13=bios|vbe|text` picks the way, to try it on a card. `dos_game_mode=640x480` shows a 320x200 or 320x240 game
  centered in 640x480 instead, for a card whose 13h does not work.
* **True color** (24/32-bit): a 24 or 32-bit game gets the card's smallest true color mode that holds it, in the
  game's own format if the card has it, else converted with `crossBlit()` (`dos_truecolor`). A 32-bit mode's free byte
  counts as alpha, so its format is the usual ARGB8888. A 24-bit mode is offered to engines as 32 bits and converted
  (ScummVM's thumbnails and screenshots take no 3-byte pixels), after the 16-bit formats: a game that takes 16 bits,
  as Blade Runner, gets a 16-bit mode, without the conversion. With no true color mode that holds it, such a game is converted to the smallest high color mode that does.
* **High color** (15/16-bit): the card's direct color modes, RGB565 ahead of 555 (`dos_16bit`). When no high color mode
  holds the game, it is dithered into 256 colors (`dos-dither.h`: a fixed 6x7x6 palette and a 4x4 Bayer pattern tied to
  the screen position; `dos_16bit_fallback`). The overlay uses a fixed 3-3-2 palette in 256 color modes.
* **Crashes**: a fatal signal (SIGSEGV, SIGFPE, SIGILL, SIGABRT) first gives back the screen, the Sound Blaster, the OPL
  and the interrupts, then DJGPP's own handler prints its traceback. At start-up, before anything else, the card a
  crashed program left playing is stopped (its BLASTER DMA channels masked, the DSP reset).
* **Page flipping**: in a VESA mode with room for two pages, the picture is drawn to the hidden page and shown at the
  vertical retrace with the new palette (VBE function 07h), so it does not tear (`dos_pageflip`). Mode 13h is not flipped.
* **Not offered**: scalers, filtering and stretch modes (the game is shown 1:1 and the monitor scales), V-Sync and aspect ratio options (13h is 4:3 on the monitor). OpenGL does not exist on DOS.
* Screenshots (Alt+S, the Graphics keymap's "Save screenshot") are PNG; without long file names they are `SCUM0000.PNG`...

## Sound

* **Sound Blaster** (`dos-sb.cpp`): Sound Blaster, Pro and 16 through DMA, from the `BLASTER` variable; 22 kHz 16-bit
  stereo on an SB16 (`output_rate`, `sb_bits`, `sb_irq`). `dos-dmaclock.h` follows where the card has got to in its ring.
  The log warns of the first five times the program fell behind the card (not the silence it plays while the program
  starts) and gives the total as the program leaves.
* **OPL** (`dos-opl.cpp`, `opl_driver=dosopl`, the default when a chip answers): the card's real OPL2, dual OPL2 or OPL3.
  An OPL3 is told from an OPL2 by the status register after a timer reset; on an OPL3 a dual-OPL2 request becomes the two
  halves of the one chip. Nuked OPL is left out (far too slow); the DOSBox and MAME emulators are the fallback.
* **MIDI** (`backends/midi/dos.cpp`): an MPU-401 in UART mode, port from `mpu_port`, the `P` of `BLASTER`, or 330. Two
  devices, `dosmidi_Roland MT-32` and `dosmidi_General MIDI`, offered only when an interface answers and never chosen as
  the default. Bytes go out at MIDI speed; while the driver waits it keeps the sound card fed, and a byte that waits
  200 ms is dropped. The software MT-32 (`DOS_MT32EMU=1`) needs a Pentium II.
* **CD audio** (`dos-audiocd.cpp`): MSCDEX (INT 2Fh AX=1510h): table of contents, play from an HSG start sector with a
  length, stop, volume, repeats; `cdrom` picks the drive (a number or a letter). Rips in the game folder still win.
  `AudioCDManager::isAudioDiscInDrive()` (a new call, false elsewhere) lets engines skip the "rip your tracks" dialog
  when a disc with music is in the drive. The drive plays into the sound card's CD input, so when `BLASTER` names an SB16
  or SB Pro with that input muted, it is raised while CD audio plays and put back on exit.

## Out of memory

A failed `malloc()`, `calloc()`, `realloc()` or `new` leaves the program with status 1 and a message: the size asked for,
what is in use, and the RAM the system has (`dos-memory.cpp`). The linker's `--wrap` (`module.mk`) catches the calls of
the program, its libraries and the plug-ins, so code that would carry on after a failed allocation does not get to.
Sizes of 2 GB or more, which only a bug or a damaged file asks for, still fail as usual. With less than about 13 MB
free (SDL3 build: 15 MB) and no swap file the program does not load at all: DJGPP's loader says `Load error: no DPMI
memory`, or nothing if only the stack does not fit.

## Input

* **Keyboard** (`dos-keyboard.cpp`, `dos-scancodes.h`): an IRQ 1 hook for presses and releases. The layout loaded with
  `KEYB` is followed: KEYB puts the character of the active code page in the BIOS buffer, the backend pairs it with the
  scan code and converts it to Unicode (`dos-codepages.h`, generated by `tools/gen-codepages.py`; the code page is asked
  of DOS with INT 21h AX=6601h). AltGr and dead keys work. The SDL3 build stays a US keyboard.
* **Mouse**: INT 33h, the wheel with drivers that support it (CuteMouse 1.9+). Without a driver the program warns once,
  and again on exit.
* **Joystick** (`dos-joystick.h`): the game port (0x201), two axes and four buttons as ScummVM joystick events, so the
  keymapper's virtual mouse moves the cursor. Off unless `joystick_num` is set (the DOS backend's default is -1); the SDL3 build uses SDL's
  driver.
* `DOSEventSource` (`backends/events/dos/dos-events.cpp`) turns all of this into ScummVM events for `DefaultEventManager`.
  `OSystem_DOS::update()` runs at each poll: timers (not from inside a timer callback), the audio pump, the testing aids.

## Files

* **8.3 names** (`dos-names.h`): without a long file name driver, DOS cuts names to 8.3. Engine data asked for by a long
  name is found under its 8.3 name (`DOSShortNameArchive`, `dos-filesys.h`; `make-dist.sh` writes `DATA` with those
  names). A save whose name does not fit gets a hashed 8.3 name of its own; a name DOS or Windows cut to (`blader~1.000`,
  `bladerun.000`) is used only if no other configured target's save, and no other save of the same target, cuts to the
  same name (`dos-saves.cpp`). Screenshots use `SCUMnnnn.PNG` without long names.
* **Drives** (`backends/fs/dos/`, `dos-drives.h`): above `C:\` the file browser lists only drives that exist, and reads only those that
  can be empty, so DOS never asks for a diskette.
* `SCUMMVM.INI`, `SCUMMVM.LOG` and the saves are in the current folder. While the screen is in a graphics mode nothing is
  printed over it; the last error is printed again on exit.

## Network: the local web server

Builds have no network by default (`DOS_NO_NETWORK=1`, no LAN tab). Watt-32's license is not yet confirmed
GPLv3-compatible: its own files carry a 4-clause BSD notice with an advertising clause, and the WATTCP core still has its
original "may not sell or distribute modified versions" terms, though their authors agreed to MIT in 2023
(https://github.com/gvanem/Watt-32/issues/70). So a build with networking (`DOS_NO_NETWORK=0`) is for local use and
testing, not for distribution; the plan is to move to a GPLv3-compatible TCP/IP stack. The DynDNS client (`dynip.c`,
Artistic License) is left out of the Watt-32 build. The `net` test uses its own build, `testbed-net`.

Watt-32 (`deps/build-extra-libs.sh`) gives TCP/IP over a packet driver. `backends/platform/dos/sdl-net/SDL_net.h` and
`dos-net.cpp` are the part of SDL_net the server uses, over Watt-32 sockets (no SDL needed); `configure` takes
`--with-sdlnet-prefix` as Watt-32's folder. At start-up the program only looks for a packet driver (with none, one warning,
and running the server fails); the stack starts the first time the server is run, from `WATTCP.CFG` in the current folder (an address,
or `my_ip = dhcp`; Watt-32 waits about 30 s when DHCP gets no answer, see `BOOTP_TO`). `deps/tests/nettest.c` tries a
card and its configuration without ScummVM.

## The SDL3 build

`DOS_BACKEND=sdl` builds `--backend=sdl` on SDL3's DOS driver (a snapshot of SDL's main branch; 3.4 has no DOS driver).
It gives up the backend's VBE 2.0 path, the dithered fallback, the page flipping and mode choice of `dos-graphics.cpp`
(SDL keeps its own mode list; the port only hides modes larger than the monitor, the video memory or `dos_mode_max`), KEYB layouts and
the mouse wheel. It gains the scalers and V-Sync. Unless `scale_factor` is set, a game gets the largest factor of its
scaler whose screen fits a video mode; a factor that is set is lowered until it fits, as SDL has no renderer to shrink
the picture. There is no aspect ratio correction. SDL's DOS threads are cooperative: each event
poll gives the sound thread several turns (`DOSAudioPumpEventSource`, `backends/events/dossdl/`) and the device buffer is
2048 frames, so sound can lag the picture by up to a quarter of a second (`SDL_AUDIO_DEVICE_SAMPLE_FRAMES` trades margin
back). SDL's drivers need `__djgpp_nearptr_enable()`, which turns off the DPMI host's memory protection.

## Tests

Unit tests in `test/backends/dos/` (part of `make test`) and runtime tests that run the program in DOSBox-X: see
`tests/README.md`. The testing aids are environment variables read by the backend: `SCUMMVM_DOS_SHOTS`,
`SCUMMVM_DOS_RTL`, `SCUMMVM_DOS_QUITAT`, `SCUMMVM_DOS_CLICKS`, `SCUMMVM_DOS_TESTEXIT`, `SCUMMVM_DOS_PLUGINTEST`,
`SCUMMVM_DOS_KBDTEST`, `SCUMMVM_DOS_CDTEST`, `SCUMMVM_DOS_JOYTEST`, `SCUMMVM_DOS_MENU`, `SCUMMVM_DOS_CRASHAT` and the
others named there. `-d2` logs each plug-in's load time and memory; `--debugflags=ggraphics` checks video memory against
a full redraw after every update (dos backend).

## What is left

* libvpx, for the VP8/VP9 cutscenes of SLUDGE games (skipped now).
* Real hardware: tried on a Pentium 200 MMX with an OPL3 Sound Blaster Pro compatible under FreeDOS. Not yet tried on
  real hardware: the joystick, KEYB layouts, MIDI out, a network card, high color games on a real card. CD audio on a real
  drive was silent before the HSG and CD input fixes, which are tested in DOSBox-X only.
