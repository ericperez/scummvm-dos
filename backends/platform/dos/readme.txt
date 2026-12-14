ScummVM 2026.4.1git for DOS
=========================

This is a port of ScummVM (https://www.scummvm.org), a program which allows you
to run certain classic graphical adventure and role-playing games, to 32-bit
DOS (FreeDOS, MS-DOS, or a compatible DOS, including the DOS prompt of
Windows 9x).

The full documentation of the DOS port is at
https://docs.scummvm.org/en/latest/other_platforms/dos.html
and the list of supported games at https://www.scummvm.org/compatibility/


What you need
-------------

- A Pentium or faster. Games with high color or 3D graphics need much more:
  a Pentium III or an AMD K6-3.
- 64 MB of RAM is recommended. ScummVM needs about 30 MB to show the
  Launcher; smaller games may run on 32 MB.
- A VGA graphics card. A VESA card is needed for the high resolution Launcher
  and for games larger than 320x200 or in high color.
- A mouse, with a DOS mouse driver such as CuteMouse.
- Optional: a Sound Blaster (or Pro, 16, or compatible) for digital sound and
  speech, and its FM chip for AdLib music.
- Optional: an MPU-401 MIDI interface, for a Roland MT-32 or a General MIDI
  sound module.
- Optional: a CD-ROM drive with MSCDEX, for CD audio.
- Optional: a network card with a packet driver, for the local web server
  (only in builds made with networking, see Network below).


Installing and starting
-----------------------

Extract the archive at the root of a hard disk: everything is in a SCUMMVM
folder, so extracting it at C:\ makes C:\SCUMMVM. Then:

    C:
    CD \SCUMMVM
    SCUMMVM

ScummVM looks for its plug-ins, data files and configuration file in the
current folder. SCUMMVM.EXE takes the same command line options as ScummVM on
other platforms.

The folder holds:

    SCUMMVM.EXE    The main program
    CWSDPMI.EXE    The DPMI host, started when no other one is running
                   (CWSDPMI is free software; you have the right to its source:
                   https://sandmann.dotster.com/cwsdpmi/, csdpmi7s.zip;
                   license: LICENSES\INDEX.TXT, LICENSES\CWSDPMI\CWSDPMI.DOC)
    PLUGINS        The game engines, one .DXE file each; only the engine of
                   the game being played is loaded into memory
    OPENMPT.DXE    Tracker music player (MOD, S3M, XM, IT), loaded only for
                   the games that use it
    DATA           Engine data files and translations
    *.ZIP          The Launcher's themes
    SCUMMVM.ICO    ScummVM icon
    SCUMMVM.PIF    Windows 9x settings for SCUMMVM.EXE: full-screen, the icon
    DOSBOX.CONF    Settings for DOSBox-X; start it in this folder with
                   dosbox-x -conf DOSBOX.CONF
    DOC            ScummVM's documentation
    LICENSES       Licenses for embedded software


Game files
----------

Copy the game files from the original disks or CDs, or use the local web
server (see Network below).

Without a long file name (LFN) driver such as DOSLFN, DOS file names are
limited to "8.3": eight characters, a dot and three more characters. Game files
with longer names can only be used with an LFN driver loaded, or from the DOS
command prompt on Windows 95 or later. Saved games whose names do not fit into
"8.3" get a unique "8.3" name of their own.


Two builds
----------

The DOS build (the default) drives the graphics card, the keyboard, the
mouse, the game port and the Sound Blaster itself. The SDL3 build uses the
DOS drivers of the SDL3 library for graphics, input and digital sound
instead; it is optional, as SDL3's DOS support is at an early stage. Once
SDL3's DOS support is more mature, that build will likely become the default.
Where they differ, this file says so.


Controls
--------

The keyboard and the mouse, as on other platforms. The mouse wheel works with
drivers that support it (CuteMouse 1.9 and later).

The DOS build follows the keyboard layout loaded with KEYB, including AltGr
and dead keys. The SDL3 build always works as a US keyboard.

A joystick on the game port moves the cursor; buttons 1 and 2 are the left
and right mouse buttons. The SDL3 build finds it by itself; the DOS build
reads the game port only when asked to: start SCUMMVM --joystick=0, or put
joystick_num=0 in SCUMMVM.INI.

Alt+S saves a screenshot. Controls can be changed in the Keymaps tab.


Graphics
--------

ScummVM always runs full-screen. The Launcher uses the largest high color mode
the card offers, up to 1024x768 or the monitor's own maximum resolution.

On the DOS build, the picture is drawn to a hidden display page and shown at
the monitor's refresh so it does not tear. A high color (15/16-bit) game the
video card has no high color mode for is shown dithered in 256 colors. Games
are shown at their own size and the monitor scales them; there are no
scalers. A high or true color game is doubled when the card's smallest mode
in its colors is at least twice as wide. The SDL3 build offers the scalers and V-Sync in the Graphics tab, and
games fill the screen: by default they are scaled as large as a video mode
holds.

There is no OpenGL on DOS: 3D games use the software renderer, which needs a
fast processor.


Sound
-----

The Sound Blaster's settings come from the BLASTER variable, which the card's
setup program normally sets in AUTOEXEC.BAT, for example:

    SET BLASTER=A220 I5 D1 H5 P330 T6

FM music plays on the card's own OPL2 or OPL3 chip when one is found
("DOS FM hardware"); otherwise the DOSBox or MAME emulator is used.

For MIDI, choose "Roland MT-32 [DOS MPU-401 MIDI]" or "General MIDI [DOS
MPU-401 MIDI]" in the Audio tab. They are only listed when ScummVM finds an
MPU-401, and are never chosen by themselves. With a real MT-32, tick "True
Roland MT-32". The port is the mpu_port setting, else the P value of BLASTER,
else 330.

CD audio plays from the game's CD in the drive, through MSCDEX, unless the
game folder has ripped tracks. The drive plays through its audio cable to the
sound card: if a Sound Blaster Pro or 16 has its CD input muted, ScummVM turns
it up while CD audio plays. The cdrom setting picks the drive, as a number or
a letter such as D:.

Compressed audio (MP3, OGG, FLAC) needs more processing power: on a slow
machine, prefer uncompressed audio or CD audio.


Network
-------

ScummVM for DOS is built without networking by default. The TCP/IP stack it
would use, Watt-32, is under license terms not yet confirmed to be compatible
with ScummVM's GPLv3 license, so a build with networking support built in
(configured with DOS_NO_NETWORK=0; see the documentation) is for your own use
and must not be distributed.

In such a build, the local web server (Global Options, LAN) is an easy way to
copy game files to the DOS machine from another computer's browser.

Load the network card's packet driver first, for example:

    NE2000 0x60 10 0x300

and put a WATTCP.CFG file in the SCUMMVM folder:

    my_ip = dhcp

Without a packet driver the server does not start.


Files
-----

SCUMMVM.INI    the configuration file
SCUMMVM.LOG    the log. While ScummVM is in a graphics mode, messages go to the
               log instead of the screen: look there first if something does
               not work.
Saved games are kept in the SCUMMVM folder, unless a save path is set.


DOS settings
------------

These go in SCUMMVM.INI, in the [scummvm] section:

dos_gui_mode=auto        the Launcher resolution: auto, a size such as
                         800x600, or 320x200 (which also keeps the menus
                         of 320x200 games at 320x200)
dos_gui_max=1024x768     the largest resolution auto chooses
dos_gui_edid=true        ask the monitor for its resolution
dos_gui_depth=auto       DOS build: 8 keeps the Launcher and game menus in 256
                         colors
dos_16bit=true           DOS build: false turns high and true color modes off
dos_truecolor=true       DOS build: false turns 24/32-bit true color modes off
dos_16bit_fallback=true  DOS build: false turns the dithered 256 color
                         fallback off
dos_pageflip=true        DOS build: false draws straight to the screen
dos_game_mode=auto       DOS build: 640x480 shows 320x200/240 games in 640x480
dos_mode13=auto          DOS build: how mode 13h is set: bios, vbe or text
dos_mode_max=            SDL3 build: the largest video mode, such as 800x600
output_rate=22050        DOS build: 11025 halves the work of mixing
sb_bits=                 DOS build: empty is automatic; 8 plays 8-bit mono,
                         16 asks for SB16 16-bit stereo
sb_irq=true              DOS build: false does not use the card's IRQ
mpu_port=330             the MPU-401 port, in hexadecimal
cdrom=0                  the CD drive: a number, or a letter such as D:


Known limitations
-----------------

- In the DOS prompt of Windows 9x, ScummVM runs in full-screen mode only:
  running it in a window (Alt+Enter) may or may not work properly.
- No cloud saves (DOS does not have HTTPS support). The local web server works
  only in builds made with networking (see Network).
- Hpl1, Thimbleweed Park and The Watchmaker need OpenGL, and Macs2 needs a
  debugger DOS cannot run: they are not included.
- The VP8/VP9 cutscenes of some SLUDGE games are skipped.
- fonts-cjk.dat (Chinese, Japanese and Korean text) is left out for its size.
- SDL3 build: KEYB layouts are not used, and sound can play up to a quarter of
  a second behind the picture (SET SDL_AUDIO_DEVICE_SAMPLE_FRAMES=1024
  shortens it, with more risk of gaps on a slow machine).
