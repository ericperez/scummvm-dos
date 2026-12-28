#!/bin/sh
# Run one of the DOS program's own tests under DOSBox-X: the checks that need a DOS machine (BIOS, MSCDEX,
# VESA, a packet driver, DXE loading). None needs a game. Usage: run-dos-test.sh <name>
#
#   kbd             layout characters reach the decoder (German layout, KEYB)
#   cd              CD audio tracks of a CD image play and stop through MSCDEX, with no rip-the-tracks dialog
#   nocd            without a CD drive the program says so and carries on
#   net             the local web server answers a browser (emulated network card)
#   pageflip        page flipping at 640x480x8: the display matches the picture every frame
#   pageflipbanked  the same with banked access (DOSBox-X's vesa_nolfb machine)
#   pageflip16      the same in 800x600 high color
#   plugadd         --add finds a folder holding an empty TESTBED file, through the detection plug-in
#   plugsmoke       the Testbed engine runs through its plug-in and is left cleanly
#   mpt             a MOD, an S3M, an XM and an IT file play with sound through ScummVM's tracker stream (libopenmpt)
#   mptdxe          tracker music is OPENMPT.DXE: not loaded for the launcher, loaded for a Testbed game, plays a
#                   MOD file, unloaded with the engine's plug-in (mptdxesdl: the same on the SDL3 build)
#   smoke           the launcher comes up and draws
#   nodpmi          without dist's CWSDPMI.EXE the program cannot start (so the other tests ran on it)
#   sdl             the SDL3 build: VESA video, Sound Blaster audio, the launcher draws, a clean exit
#   rtlsdl          the SDL3 build: back from a game played at 1x, the launcher has its own resolution again
#   scalesdl        the SDL3 build: a 3x scale factor on a card with nothing above 800x600: the launcher stays at 1x
#                   and the game is lowered to 2x, rather than set for a screen larger than every video mode
#   fillsdl         the SDL3 build: no scale factor set on a card with nothing above 1024x768: the game is raised to
#                   the largest factor that fits, 3x, and the launcher stays at 800x600
#   edidsdl         the SDL3 build: a 3x scale factor with a monitor that reports 800x600 (and a card with larger modes):
#                   the launcher is 800x600 and the game is lowered to 2x, no video mode larger than the monitor is used
#   edid            the dos backend: a monitor that reports 640x480 and dos_gui_mode=800x600: the menus use 640x480
#   palsdl          the SDL3 build: after a palette update of colors 0-15 only, the other colors on the screen
#                   stay as they were (not white)
#   nomouse         no mouse driver: one warning in the log, a reminder on leaving, a clean exit (nomousesdl: the same
#                   on the SDL3 build)
#   shot            without long file names, the two screenshots Testbed's Screenshots test takes as Alt+S takes them
#                   are two PNG files with 8.3 names, not one cut-down name written over (shotsdl: the same on the SDL3
#                   build)
#   names           without long file names: saves of two targets DOS cuts to the same 8.3 name, and save 100 of a
#                   game whose extension it cuts, are kept apart; the configuration is saved and read back (namessdl:
#                   the same on the SDL3 build; nameslfn: with long file names)
#   joy             the joystick's events go through the keymapper: its stick moves the cursor (the virtual mouse),
#                   its first button is a left click (a scripted stick, SCUMMVM_DOS_JOYTEST)
#   joyport         DOSBox-X's joystick on the game port is found, and the keymapper knows its inputs
#   joysdl          the SDL3 build opens the game port joystick through SDL's joystick driver
#   features        the OSystem features the dos backend reports are the expected ones: no system clipboard, no
#                   browser (openUrl), no window; the clipboard is the program's own (featuressdl: the SDL3 build)
#   truecolor       a 32-bit game screen (Testbed's TrueColorScreen test, Griffon's format) gets a 32-bit VESA mode;
#                   video memory matches the picture, and its red, green and blue thirds are those colors
#                   (notruecolor: with dos_truecolor=false it is converted to a 16-bit mode; truecolor2x:
#                   on a card with no VESA mode below 640x480, the game is doubled in 640x480; truecolor24: on a card
#                   with 24-bit modes and no 32-bit ones, the game is converted to a 24-bit mode)
#   overlaytwice    on a card with no VESA mode below 640x480, a 320x200 game's Global Main Menu, opened twice, is raised
#                   to 640x480 in high color each time and the game's mode comes back in between (overlaytwice8: the
#                   same in 256 colors, dos_gui_depth=8)
#   crash           a crash (SCUMMVM_DOS_CRASHAT) still prints DJGPP's traceback, and leaves the Sound Blaster silent:
#                   its DMA channel stops
#   lowmem          too little RAM, and no swap file: the program ends with a message naming the size it tried to
#                   allocate and the RAM the system has, not with a crash (lowmemsdl: the same on the SDL3 build)
#   sbsilence       the Sound Blaster left playing by another program (as after a crash) is stopped as the program
#                   starts, before anything else (--version)
#   audiolag        the silence the Sound Blaster plays while the program starts is not counted as falling behind it,
#                   and the times the program did fall behind are totaled as it leaves
#   drives          above C:\ the file browser lists the drives that have a disk: a floppy drive (A:, not its second
#                   letter B:), the hard disk, a CD-ROM drive; that list is the top; no diskette is asked for
#                   (drivessdl: the same on the SDL3 build)
#
# Prints "DOSTEST <name> OK". Environment:
#   DOS_BUILD       the build whose dist/ is run (default: build-dos-stable)
#   TESTBED_BUILD   for plugadd, plugsmoke, mpt, mptdxe, nomouse, shot, shake, truecolor, notruecolor, truecolor2x, truecolor24,
#                   overlaytwice, overlaytwice8, crash, lowmem, sbsilence, names, nameslfn, joy, joyport, features and drives
#                   (default: build-dos-testbed)
#   SDL_BUILD       for sdl, rtlsdl, scalesdl, fillsdl, edidsdl, palsdl, mptdxesdl, nomousesdl, shotsdl, namessdl, joysdl,
#                   featuressdl, drivessdl and lowmemsdl
#                   (default: build-dos-sdl-testbed)
#   KEEP=1          keep the run folder afterwards
. "$(dirname "$0")/common.sh"

NAME=$1
[ -n "$NAME" ] || { echo "usage: run-dos-test.sh <name>"; exit 2; }

DOS_BUILD=${DOS_BUILD:-$SRC/build-dos-stable}
# The plug-in tests run the plug-in build (engines and detection tables as DXE modules in PLUGINS)
case "$NAME" in
  # These need no game data: the Testbed engine (build-dos-testbed, made with ENGINES_ONLY=testbed) is detected by
  # an empty file called TESTBED
  plugadd|plugsmoke|mpt|mptdxe|nomouse|shot|shake|truecolor|notruecolor|truecolor2x|truecolor24|overlaytwice|overlaytwice8|crash|lowmem|sbsilence|testbed|config|names|nameslfn|joy|joyport|features|drives) DOS_BUILD=${TESTBED_BUILD:-$SRC/build-dos-testbed} ;;
  sdl|rtlsdl|scalesdl|fillsdl|edidsdl|palsdl|mptdxesdl|nomousesdl|shotsdl|testbedsdl|configsdl|namessdl|joysdl|featuressdl|drivessdl|lowmemsdl)
    DOS_BUILD=${SDL_BUILD:-$SRC/build-dos-sdl-testbed} ;;
  plug*|pageflip*) DOS_BUILD=${PLUGIN_BUILD:-$SRC/build-dos-stable} ;;
  # The local web server is only in a build made with DOS_NO_NETWORK=0 (build-dos-testbed-net)
  net) DOS_BUILD=${NET_BUILD:-$SRC/build-dos-testbed-net} ;;
esac
WORK=${DOS_TEST_WORK:-$SRC/build-dos-tests}
RUN=$WORK/run-$NAME

[ -f "$DOS_BUILD/dist/SCUMMVM.EXE" ] || { echo "no $DOS_BUILD/dist/SCUMMVM.EXE: build and make-dist first"; exit 1; }
[ -f "$DOS_BUILD/dist/CWSDPMI.EXE" ] || { echo "no $DOS_BUILD/dist/CWSDPMI.EXE: run make-dist again"; exit 1; }
[ -x "$DOSBOX" ] || { echo "no DOSBox-X at $DOSBOX"; exit 1; }

# A clean run folder holding a copy of the distribution
prepare() {
  mkdir -p "$WORK"
  if [ -d "$RUN" ]; then
    find "$RUN" -type f -delete 2>/dev/null
    # and the folders a run made (Testbed's CreateDir is skipped when testbed.dir is left)
    find "$RUN" -mindepth 1 -depth -type d -empty -delete 2>/dev/null
  fi
  mkdir -p "$RUN"
  cp -R "$DOS_BUILD/dist/." "$RUN/"
}

# A DOSBox-X configuration: [cpu]/[dosbox] settings, plus whatever sections $3 adds
write_conf() { # <file> <memsize> <extra sections>
  printf '[cpu]\ncore=normal\ncputype=pentium_mmx\ncycles=fixed 100000\n[dosbox]\nmemsize=%s\n%s' "$2" "$3" > "$1"
}

# DOSBox-X has a CWSDPMI.EXE of its own in Z:\BIN, on its default PATH, which a DJGPP program would start when it
# finds none next to itself. The tests leave Z:\BIN out, so the program runs on the dist's CWSDPMI.EXE, as on a real
# DOS machine (the nodpmi test checks that nothing else is left).
DOS_PATH='Z:\;Z:\SYSTEM'

# run_dosbox <conf> <seconds> <dosbox -c arguments...>: quiet, no sound output, bounded in time
run_dosbox() {
  CONF=$1; SECS=$2; shift 2
  SDL_AUDIODRIVER=dummy timeout "$SECS" "$DOSBOX" -fastlaunch -conf "$CONF" -c "set PATH=$DOS_PATH" "$@" > "$WORK/dosbox-$NAME.log" 2>&1
  sleep 1
}

# The log the program wrote, without the noise
program_log() {
  # (the SDL3 build writes scummvm.log; the same file on a case-insensitive disk)
  cat "$RUN"/[Ss][Cc][Uu][Mm][Mm][Vv][Mm].[Ll][Oo][Gg] 2>/dev/null | grep -v "fell behind"
}

# The Testbed engine's own log (testbed.log in the game folder, $RUN/GAME), without carriage returns
testbed_log() {
  cat "$RUN"/GAME/[Tt][Ee][Ss][Tt][Bb][Ee][Dd].[Ll][Oo][Gg] 2>/dev/null | tr -d '\r'
}

# testbed_result <test>: the result Testbed logged for one of its tests (Passed, Failed or Skipped), empty if it
# did not run
testbed_result() {
  testbed_log | awk -v test="$1" '/Executing Test: / { current = $NF } /^Result: / && current == test { print $2; exit }'
}

# A target for the Testbed engine in a non-interactive session (the tests that need no answers from a user run, and
# write testbed.log in the game folder D:\): testbed_target <target name>
testbed_target() {
  printf '[%s]\r\ngameid=testbed\r\nengineid=testbed\r\npath=D:\\\r\ninteractive-mode=false\r\n\r\n' "$1"
}

fail() {
  echo "DOSTEST $NAME FAILED: $1"
  program_log | tail -15
  [ -f "$RUN/OUT.TXT" ] && tr -d '\r' < "$RUN/OUT.TXT" | tail -15
  exit 1
}

# Cross-compile a test program for DOS into the run folder: build_dos_program <source> <output name> <libraries...>
build_dos_program() {
  SRC_FILE=$1; OUT_FILE=$2; shift 2
  dos_env || fail "no DJGPP cross-compiler (see dos-env.sh)"
  DJ=$DJGPP_HOME
  LIBDEPS=$DEPS
  PATH="$DJ/bin:$PATH" DJGPP="$DJ/i586-pc-msdosdjgpp/etc/djgpp.env" \
    "$DJ/bin/i586-pc-msdosdjgpp-g++" -O2 -march=i586 -mtune=pentium -x c++ -I"$LIBDEPS/include" "$SRC_FILE" \
    -o "$RUN/$OUT_FILE" -L"$LIBDEPS/lib" "$@" > "$WORK/compile-$NAME.log" 2>&1 \
    || { tail -20 "$WORK/compile-$NAME.log"; fail "cannot compile $(basename "$SRC_FILE") for DOS"; }
}

# The program was run through DOSRUN.EXE (build_dos_program ... dosrun.c), which says how it ended: it must have
# ended by itself with status 0, with no crash message (a plug-in unloaded while something still points into it
# crashes at exit, not before)
exited_cleanly() {
  [ -f "$RUN/OUT.TXT" ] || fail "no output from DOSRUN.EXE: the program did not end"
  STATUS=$(tr -d '\r' < "$RUN/OUT.TXT" | grep "DOSRUN: exit status" | tail -1)
  case "$STATUS" in
    *"exit status 0") ;;
    *) fail "the program did not end cleanly (${STATUS:-no exit status}) $(tr -d '\r' < "$RUN/OUT.TXT" | grep -m1 'Exiting due to signal')" ;;
  esac
}

ok() {
  echo "DOSTEST $NAME OK $1"
  [ -n "$KEEP" ] || true
  exit 0
}

prepare
CONF=$WORK/$NAME.conf

case "$NAME" in
  kbd)
    write_conf "$CONF" 64
    # keyb gr: the German layout, as a user's AUTOEXEC would load it
    run_dosbox "$CONF" 60 -c "mount c $RUN" -c "c:" -c "keyb gr" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" -c "set SCUMMVM_DOS_KBDTEST=1" \
      -c "SCUMMVM.EXE" -c "exit"
    LOG=$(program_log)
    echo "$LOG" | grep -q "KBDTEST: FAILED" && fail "a keyboard check failed"
    echo "$LOG" | grep -q "KBDTEST: OK" || fail "the keyboard self-test did not finish"
    ok "$(echo "$LOG" | grep 'KBDTEST: OK' | sed 's/.*KBDTEST: OK //')"
    ;;

  cd)
    # A music CD image (three tracks, 300 + 450 + 225 frames) mounted as drive D: through MSCDEX
    write_conf "$CONF" 64
    python3 "$TESTS_DIR/gen-test-cd.py" "$RUN" image > /dev/null || fail "cannot make the test CD image"
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "imgmount d $RUN/AUDIO.CUE -t iso" -c "c:" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" -c "set SCUMMVM_DOS_CDTEST=drive" \
      -c "SCUMMVM.EXE -d1" -c "exit"
    LOG=$(program_log)
    echo "$LOG" | grep -q "CDTEST: disc tracks 1-3 lengths 300,450,225" || fail "the table of contents of the disc was not read right"
    echo "$LOG" | grep -q "CDTEST: FAILED" && fail "a CD audio check failed"
    echo "$LOG" | grep -q "CDTEST: OK" || fail "the CD audio self-test did not finish"
    # The engines' rip-the-tracks warning saw the disc and only logged; the SB16's silent CD input was raised
    echo "$LOG" | grep -q "No extracted CD audio tracks found: playing them from the CD in the drive" \
      || fail "the missing-tracks warning did not see the CD in the drive"
    echo "$LOG" | grep -q "the sound card's CD input was silent: SB16 mixer" || fail "the silent CD input was not raised"
    ok "$(echo "$LOG" | grep 'CDTEST: OK' | sed 's/.*CDTEST: OK //; s/!$//')"
    ;;

  nocd)
    # No CD drive at all: the program says so in the log and plays the track from a file instead
    write_conf "$CONF" 64
    python3 "$TESTS_DIR/gen-test-cd.py" "$RUN" files > /dev/null || fail "cannot make the track file"
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" -c "set SCUMMVM_DOS_CDTEST=nodrive" \
      -c "SCUMMVM.EXE" -c "exit"
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS: no CD-ROM drive found" || fail "the program did not say there is no CD drive"
    echo "$LOG" | grep -q "CDTEST: FAILED" && fail "a check failed"
    echo "$LOG" | grep -q "CDTEST: OK" || fail "the self-test did not finish"
    ok "$(echo "$LOG" | grep 'CDTEST: OK' | sed 's/.*CDTEST: OK //; s/!$//')"
    ;;

  net)
    # An emulated NE2000 card (DOSBox-X's slirp user-mode network) with its packet driver loaded and
    # Watt-32 given the address slirp hands out. The launcher is clicked through to Options, the LAN
    # tab and "Run server" (SCUMMVM_DOS_CLICKS), and the web server's index page is fetched from the
    # host through the forwarded port 12345.
    printf 'my_ip = 10.0.2.15\nnetmask = 255.255.255.0\ngateway = 10.0.2.2\nnameserver = 10.0.2.3\n' > "$RUN/WATTCP.CFG"
    printf '[cpu]\ncore=normal\ncputype=pentium_mmx\ncycles=fixed 100000\n[dosbox]\nmemsize=64\n[ne2000]\nne2000=true\nnicbase=300\nnicirq=10\nbackend=slirp\n[ethernet, slirp]\nrestricted=false\ntcp_port_forwards=12345\n' > "$CONF"
    SDL_AUDIODRIVER=dummy timeout 90 "$DOSBOX" -fastlaunch -conf "$CONF" -c "set PATH=$DOS_PATH" \
      -c "mount c $RUN" -c "c:" -c 'Z:\SYSTEM\NE2000.COM 0x60 10 0x300' -c 'set WATTCP.CFG=C:\' \
      -c "set SCUMMVM_DOS_CLICKS=${NET_CLICKS:-12:937,302;20:619,153;28:239,196}" \
      -c "SCUMMVM.EXE" -c "exit" > "$WORK/dosbox-$NAME.log" 2>&1 &
    DOSBOX_PID=$!
    PAGE=
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18; do
      sleep 5
      PAGE=$(curl -s --max-time 4 http://127.0.0.1:12345/ 2>/dev/null)
      case "$PAGE" in *"local webserver index page"*) break ;; esac
      PAGE=
    done
    kill "$DOSBOX_PID" 2>/dev/null
    sleep 2
    [ -n "$PAGE" ] || fail "the web server did not answer on port 12345"
    program_log | grep -q "no TCP/IP stack" && fail "the program found no TCP/IP stack"
    ok "the web server's index page came through the emulated network card"
    ;;

  plugins)
    # The plug-in build starts: the PLUGINS folder is found, with the detection plug-in and an engine plug-in
    # for each engine of the build, and the detection plug-in is loaded for the launcher
    write_conf "$CONF" 64
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" \
      -c "DOSRUN.EXE SCUMMVM.EXE -d2 > OUT.TXT" -c "exit"
    exited_cleanly
    LOG=$(program_log)
    for f in DETECTIO.DXE SCUMM.DXE AGI.DXE SCI.DXE MOHAWK.DXE GROOVIE.DXE; do
      echo "$LOG" | grep -qi "DOSPLUGIN: found $f" || fail "$f was not found in the PLUGINS folder"
    done
    echo "$LOG" | grep -qi "DOSPLUGIN: loaded DETECTIO.DXE" || fail "the detection plug-in was not loaded for the launcher"
    echo "$LOG" | grep -q "Failed loading" && fail "a plug-in failed to load"
    ok "6 plug-ins found, the detection plug-in loaded: $(echo "$LOG" | grep -i 'DOSPLUGIN: loaded DETECTIO' | sed 's/.*loaded //; s/!$//')"
    ;;

  plugload)
    # Every engine plug-in loaded and unloaded three times, and the detection plug-in; the heap must come back
    write_conf "$CONF" 64
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" \
      -c "set SCUMMVM_DOS_PLUGINTEST=scumm,agi,sci,mohawk,groovie" \
      -c "DOSRUN.EXE SCUMMVM.EXE > OUT.TXT" -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "PLUGINTEST: FAILED" && fail "a plug-in check failed"
    echo "$LOG" | grep -q "PLUGINTEST: OK" || fail "the plug-in self-test did not finish"
    ok "$(echo "$LOG" | grep 'PLUGINTEST: OK' | sed 's/.*PLUGINTEST: OK //; s/!$//')"
    ;;

  plugall)
    # The stable plug-in build (PLUGIN_BUILD): every one of its engine plug-ins loads and unloads, each
    # found by its file name; the heap must come back to where it was
    write_conf "$CONF" 128
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 600 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_TESTEXIT=1" -c "set SCUMMVM_DOS_PLUGINTEST=all" \
      -c "DOSRUN.EXE SCUMMVM.EXE > OUT.TXT" -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "PLUGINTEST: FAILED" && fail "a plug-in check failed: $(echo "$LOG" | grep 'PLUGINTEST: FAILED' | head -3 | sed 's/.*PLUGINTEST: //' | tr '\n' ';')"
    echo "$LOG" | grep -q "PLUGINTEST: OK" || fail "the plug-in self-test did not finish"
    ok "$(echo "$LOG" | grep 'PLUGINTEST: OK' | sed 's/.*PLUGINTEST: OK //; s/!$//')"
    ;;

  plugadd)
    # Adding a game goes through the detection plug-in: --add finds a folder that holds nothing but the empty file
    # Testbed is detected by, and puts it in the configuration
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 120 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d2 --add --path=D:\ --recursive > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    INI=$(tr -d '\r' < "$RUN/SCUMMVM.INI" 2>/dev/null)
    echo "$LOG" | grep -qi "DOSPLUGIN: loaded DETECTIO.DXE" || fail "the detection plug-in was not loaded"
    echo "$INI" | grep -qi "^gameid=testbed" || fail "the folder was not added to the configuration"
    echo "$LOG" | grep -qi "DOSPLUGIN: unloaded DETECTIO.DXE" || fail "the detection plug-in was not unloaded afterwards"
    ok "Testbed added through the detection plug-in"
    ;;

  plugsmoke)
    # The engine's plug-in loads, the engine runs and draws (Testbed's Screenshots test), and the program leaves from
    # inside it (a non-interactive Testbed session ends by itself)
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d2 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -qi "DOSPLUGIN: loaded TESTBED.DXE" || fail "the Testbed plug-in was not loaded"
    echo "$LOG" | grep -qi "DOSPLUGIN: unloaded TESTBED.DXE" || fail "the Testbed plug-in was not unloaded"
    SHOTS=$(ls "$RUN" | grep -ci '^scum[0-9]*\.png$')
    [ "$SHOTS" -ge 2 ] || fail "only $SHOTS screenshots: the engine did not run"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    echo "$LOG" | grep -q "no mouse driver" && fail "a no-mouse-driver warning, although DOSBox-X has a mouse driver"
    NONBLACK=$(python3 "$TESTS_DIR/png-info.py" "$RUN"/SCUM*.PNG | awk '{ if ($4 > most) most = $4 } END { print most + 0 }')
    [ "$NONBLACK" -gt 1000 ] || fail "every screenshot is black"
    ok "Testbed ran through its plug-in, $SHOTS screenshots"
    ;;

  mpt)
    # libopenmpt on four module formats, through ScummVM's tracker stream (audio/mods/universaltracker.cpp): each
    # file in the game folder must open as a module and give sound (Testbed's TrackerModules test; OPENMPT.DXE is
    # loaded as the game starts)
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    for ext in MOD S3M XM IT; do
      python3 "$TESTS_DIR/gen-test-mod.py" "$RUN/GAME/TEST.$ext" || fail "cannot write the test module TEST.$ext"
    done
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE testbed > OUT.TXT' -c "exit"
    exited_cleanly
    RESULT=
    for ext in MOD S3M XM IT; do
      PLAYED=$(testbed_log | sed -n "s/.*Tracker modules: TEST.$ext gave \([0-9]*\) frames at [0-9]* Hz, peak \([0-9]*\).*/\1 \2/Ip" | head -1)
      [ -n "$PLAYED" ] || fail "no Testbed result for TEST.$ext"
      set -- $PLAYED
      [ "$1" -gt 0 ] && [ "$2" -gt 0 ] || fail "TEST.$ext gave no sound ($1 frames, peak $2)"
      RESULT="$RESULT $ext ($1 frames, peak $2)"
    done
    [ "$(testbed_result TrackerModules)" = Passed ] || fail "Testbed's TrackerModules test did not pass"
    program_log | grep -qi "ERROR:" && fail "the log has an error"
    ok "played:$RESULT"
    ;;

  mptdxe|mptdxesdl)
    # libopenmpt is OPENMPT.DXE next to the program: the launcher alone does not load it; a game of an engine with
    # tracker music (Testbed) does, a MOD file plays through it, and it goes when the engine's plug-in does
    [ -f "$RUN/OPENMPT.DXE" ] || fail "no OPENMPT.DXE next to SCUMMVM.EXE in dist/"
    ls "$RUN/PLUGINS" | grep -qi '^openmpt\.dxe$' && fail "OPENMPT.DXE is in PLUGINS, where it would be taken for an engine"
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    python3 "$TESTS_DIR/gen-test-mod.py" "$RUN/GAME/TEST.MOD" || fail "cannot write the test module"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE

    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_QUITAT=12" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d2 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOSPLUGIN: loaded" || fail "the launcher run did not log its plug-ins"
    echo "$LOG" | grep -q "DOSOPENMPT: loaded" && fail "the launcher alone loaded OPENMPT.DXE"
    rm -f "$RUN"/[Ss][Cc][Uu][Mm][Mm][Vv][Mm].[Ll][Oo][Gg] "$RUN/OUT.TXT"

    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d2 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOSOPENMPT: loaded OPENMPT.DXE" || fail "starting the Testbed game did not load OPENMPT.DXE"
    PLAYED=$(testbed_log | sed -n 's/.*Tracker modules: TEST.MOD gave \([0-9]*\) frames at [0-9]* Hz, peak \([0-9]*\).*/\1 \2/Ip' | head -1)
    [ -n "$PLAYED" ] || fail "no Testbed result for TEST.MOD"
    [ "$(testbed_result TrackerModules)" = Passed ] || fail "Testbed's TrackerModules test did not pass"
    set -- $PLAYED
    [ "$1" -gt 0 ] && [ "$2" -gt 0 ] || fail "the test module gave no sound ($1 frames, peak $2)"
    # The module goes after the engine's plug-in, not before
    ORDER=$(echo "$LOG" | grep -io "DOSPLUGIN: unloaded TESTBED.DXE\|DOSOPENMPT: unloaded OPENMPT.DXE" | tr 'a-z\n' 'A-Z ')
    case "$ORDER" in
      *"DOSPLUGIN: UNLOADED TESTBED.DXE DOSOPENMPT: UNLOADED OPENMPT.DXE"*) ;;
      *) fail "OPENMPT.DXE was not unloaded after the Testbed plug-in ($ORDER)" ;;
    esac
    tr -d '\r' < "$RUN/OUT.TXT" | grep -qi "found openmpt.dxe" && fail "OPENMPT.DXE was taken for a plug-in"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "OPENMPT.DXE loaded for the game only, TEST.MOD played ($1 frames, peak $2), unloaded with the engine"
    ;;

  pageflip|pageflipbanked|pageflip16)
    # The self-check (--debugflags=ggraphics) moves the cursor every frame and compares video memory with the picture
    # it should show, which is what catches a stale part of the hidden page. DOSBox-X's vesa_nolfb machine has no
    # linear framebuffer, so pageflipbanked takes the banked way
    MACHINE=
    [ "$NAME" = pageflipbanked ] && MACHINE=machine=vesa_nolfb
    write_conf "$CONF" 64 "$MACHINE"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    GUIMODE=640x480
    GUIDEPTH=8
    if [ "$NAME" = pageflip16 ]; then
      GUIMODE=800x600
      GUIDEPTH=16
    fi
    printf '[scummvm]\r\ndos_gui_mode=%s\r\ndos_gui_depth=%s\r\n' "$GUIMODE" "$GUIDEPTH" > "$RUN/SCUMMVM.INI"
    run_dosbox "$CONF" 120 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_QUITAT=25" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 --debugflags=ggraphics > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "2 display pages" || fail "the display did not use two pages"
    if [ "$NAME" = pageflipbanked ]; then
      echo "$LOG" | grep -q "VESA mode .*banked access" || fail "the VESA mode was not set with banked access"
    fi
    echo "$LOG" | grep -q "DOSGFX verify: [0-9]* frames checked" || fail "the self-check did not run"
    echo "$LOG" | grep -q "DOSGFX verify: frame" && fail "a frame on the display differs from the picture"
    echo "$LOG" | grep -qi "did not switch display pages" && fail "the card refused to switch pages"
    ok "$(echo "$LOG" | grep 'DOSGFX verify: [0-9]* frames checked' | tail -1 | sed 's/.*verify: //; s/!$//')"
    ;;

  smoke)
    # The launcher comes up and draws
    write_conf "$CONF" 64
    run_dosbox "$CONF" 60 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_SHOTS=5" -c "SCUMMVM.EXE" -c "exit"
    SHOTS=$(ls "$RUN" | grep -ci '^shot.*png$')
    [ "$SHOTS" -ge 3 ] || fail "the launcher: only $SHOTS screenshots, the program did not run"
    program_log | grep -qi "ERROR:" && fail "the log has an error"
    # A black screen would mean it drew nothing
    LAST=$(ls "$RUN"/SHOT*.PNG | tail -2 | head -1)
    NONBLACK=$(python3 "$TESTS_DIR/png-info.py" "$LAST" | awk '{ print $4 + 0 }')
    [ "$NONBLACK" -gt 1000 ] || fail "the launcher: the screen is black"
    ok "the launcher ran, $SHOTS screenshots"
    ;;

  nodpmi)
    # The negative control for the DPMI host: dist without CWSDPMI.EXE, on the tests' PATH. DJGPP's start-up code
    # says it found no DPMI host and stops before the program runs, so no log is written.
    write_conf "$CONF" 64
    rm -f "$RUN/CWSDPMI.EXE"
    run_dosbox "$CONF" 60 -c "mount c $RUN" -c "c:" -c "SCUMMVM.EXE > OUT.TXT" -c "exit"
    [ -f "$RUN/OUT.TXT" ] || fail "no output: the program was not started"
    tr -d '\r' < "$RUN/OUT.TXT" | grep -q "no DPMI" || fail "the program started without dist's CWSDPMI.EXE: another DPMI host is on the test machine"
    program_log | grep -q . && fail "the program ran and wrote its log without dist's CWSDPMI.EXE"
    ok "without dist's CWSDPMI.EXE: $(tr -d '\r' < "$RUN/OUT.TXT" | grep 'no DPMI' | head -1)"
    ;;

  sdl)
    # The SDL3 build: SDL's DOS video and audio drivers start, the launcher draws, the program is left cleanly
    write_conf "$CONF" 64
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_SHOTS=2" -c "set SCUMMVM_DOS_QUITAT=12" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q 'Using SDL Video Driver "vesa"' || fail "SDL's VESA video driver was not used"
    echo "$LOG" | grep -q 'Using SDL Audio Driver "soundblaster"' || fail "SDL's Sound Blaster audio driver was not used"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    echo "$LOG" | grep -q "no mouse driver" && fail "a no-mouse-driver warning, although DOSBox-X has a mouse driver"
    SHOTS=$(ls "$RUN" | grep -ci '^shot.*png$')
    [ "$SHOTS" -ge 3 ] || fail "only $SHOTS screenshots: the launcher did not run"
    # A blank screen compresses to almost nothing; the launcher's picture does not
    BIG=$(find "$RUN" -iname 'SHOT*.PNG' -size +8k | wc -l | tr -d ' ')
    [ "$BIG" -ge 1 ] || fail "every screenshot is blank"
    ok "the launcher ran on SDL3, $SHOTS screenshots"
    ;;

  rtlsdl)
    # The SDL3 build (SurfaceSdlGraphicsManager): a Testbed game whose target says scale_factor=1 draws 320x200 at 1x;
    # back in the launcher, base/main.cpp's setupGraphics() asks for the default factor (the game's domain is no longer
    # active) and then initSize() for 1x again. The launcher must come back at its own size, not at 2x (a video mode
    # the card may not have, with the menus cut off). Not --scale-factor=1: that is a session setting, still there
    # back in the launcher
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    printf '[scummvm]\r\ndos_gui_mode=800x600\r\n\r\n[testbed]\r\ngameid=testbed\r\nengineid=testbed\r\npath=D:\\\r\nscale_factor=1\r\n' \
      > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c "set SCUMMVM_DOS_RTL=15" -c "set SCUMMVM_DOS_QUITAT=30" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS test: returning to the launcher" || fail "the program was not sent back to the launcher"
    # "DOS: screen WxH ..." is the hardware size each video mode was set for: the launcher, the game, the launcher
    SCREENS=$(echo "$LOG" | sed -n 's/.*DOS: screen \([0-9]*x[0-9]*\) in a .*/\1/p' | tr '\n' ' ')
    set -- $SCREENS
    [ "$1" = 800x600 ] || fail "the launcher started at ${1:-no size}, not 800x600 (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "320x200" || fail "the game was not drawn at 320x200 at 1x (screens: $SCREENS)"
    LAST=$(echo "$SCREENS" | awk '{ print $NF }')
    [ "$LAST" = 800x600 ] || fail "back in the launcher the screen is $LAST, not 800x600 (screens: $SCREENS)"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "the launcher came back at 800x600 after a game at 1x (screens: $SCREENS)"
    ;;

  scalesdl)
    # The SDL3 build: scale_factor=3 for every game, and dos_mode_max hides the video modes above 800x600, as
    # a card with less video memory would. SDL's DOS driver has no renderer to shrink a picture, so a screen larger
    # than the video mode would be cut off: the 800x600 launcher stays at 1x (not 2400x1800) and the 320x200 Testbed
    # game is lowered from 3x (960x600) to 2x (640x400)
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    printf '[scummvm]\r\nscaler=normal\r\nscale_factor=3\r\ndos_mode_max=800x600\r\n\r\n[testbed]\r\ngameid=testbed\r\nengineid=testbed\r\npath=D:\\\r\n' \
      > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c "set SCUMMVM_DOS_RTL=15" -c "set SCUMMVM_DOS_QUITAT=30" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS test: returning to the launcher" || fail "the program was not sent back to the launcher"
    SCREENS=$(echo "$LOG" | sed -n 's/.*DOS: screen \([0-9]*x[0-9]*\) in a .*/\1/p' | tr '\n' ' ')
    set -- $SCREENS
    [ "$1" = 800x600 ] || fail "the launcher started at ${1:-no size}, not 800x600 at 1x (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "640x400" || fail "the game was not lowered to 640x400 (2x) (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "960x600" && fail "a 960x600 screen was set up, larger than every mode (screens: $SCREENS)"
    LAST=$(echo "$SCREENS" | awk '{ print $NF }')
    [ "$LAST" = 800x600 ] || fail "back in the launcher the screen is $LAST, not 800x600 (screens: $SCREENS)"
    echo "$LOG" | grep -q "320x200 at 3x needs a larger video mode than the card has; using 2x" ||
      fail "the log does not say the game's scale factor was lowered"
    echo "$LOG" | grep -q "DOS: only .* screen can be shown" && fail "a screen larger than its video mode was set up"
    echo "$LOG" | grep -q "DOS: no V-Sync" && fail "V-Sync (on by default) could not be switched on"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "3x on an 800x600 card: launcher at 1x, game lowered to 2x (screens: $SCREENS)"
    ;;

  fillsdl)
    # The SDL3 build: no scale_factor in the configuration, and dos_mode_max hides the video modes above 1024x768.
    # The 320x200 Testbed game is raised from the default 2x to 3x (960x600 in a 1024x768 mode), the largest factor of
    # the normal scaler that fits; 4x (1280x800) does not. The launcher stays 800x600 at 1x
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    printf '[scummvm]\r\ndos_gui_mode=800x600\r\ndos_mode_max=1024x768\r\n\r\n[testbed]\r\ngameid=testbed\r\nengineid=testbed\r\npath=D:\\\r\n' \
      > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c "set SCUMMVM_DOS_RTL=15" -c "set SCUMMVM_DOS_QUITAT=30" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS test: returning to the launcher" || fail "the program was not sent back to the launcher"
    SCREENS=$(echo "$LOG" | sed -n 's/.*DOS: screen \([0-9]*x[0-9]*\) in a .*/\1/p' | tr '\n' ' ')
    set -- $SCREENS
    [ "$1" = 800x600 ] || fail "the launcher started at ${1:-no size}, not 800x600 at 1x (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "960x600" || fail "the game was not raised to 960x600 (3x) (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "1280x800" && fail "a 1280x800 screen was set up, larger than every mode (screens: $SCREENS)"
    LAST=$(echo "$SCREENS" | awk '{ print $NF }')
    [ "$LAST" = 800x600 ] || fail "back in the launcher the screen is $LAST, not 800x600 (screens: $SCREENS)"
    echo "$LOG" | grep -q "320x200 raised from 2x to 3x to fill the screen" ||
      fail "the log does not say the game's scale factor was raised"
    echo "$LOG" | grep -q "DOS: only .* screen can be shown" && fail "a screen larger than its video mode was set up"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "no scale factor on a 1024x768 card: launcher at 800x600, game raised to 3x (screens: $SCREENS)"
    ;;

  edidsdl)
    # The SDL3 build: scale_factor=3 for every game, and SCUMMVM_DOS_EDID_SIZE pretends the monitor reports 800x600,
    # while DOSBox-X's card has modes up to 1280x1024. No video mode larger than the monitor may be used: the
    # launcher is 800x600 and the 320x200 Testbed game is lowered from 3x (960x600, which a 1024x768 mode would hold)
    # to 2x (640x400)
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    printf '[scummvm]\r\nscaler=normal\r\nscale_factor=3\r\n\r\n[testbed]\r\ngameid=testbed\r\nengineid=testbed\r\npath=D:\\\r\n' \
      > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c "set SCUMMVM_DOS_EDID_SIZE=800x600" -c "set SCUMMVM_DOS_RTL=15" -c "set SCUMMVM_DOS_QUITAT=30" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS test: returning to the launcher" || fail "the program was not sent back to the launcher"
    SCREENS=$(echo "$LOG" | sed -n 's/.*DOS: screen \([0-9]*x[0-9]*\) in a .*/\1/p' | tr '\n' ' ')
    set -- $SCREENS
    [ "$1" = 800x600 ] || fail "the launcher started at ${1:-no size}, not 800x600 (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "640x400" || fail "the game was not lowered to 640x400 (2x) (screens: $SCREENS)"
    echo "$SCREENS" | grep -q "960x600" && fail "a 960x600 screen was set up, larger than the monitor (screens: $SCREENS)"
    LAST=$(echo "$SCREENS" | awk '{ print $NF }')
    [ "$LAST" = 800x600 ] || fail "back in the launcher the screen is $LAST, not 800x600 (screens: $SCREENS)"
    MODES=$(echo "$LOG" | sed -n 's/.*DOS: video mode \([0-9]*\)x\([0-9]*\),.*/\1 \2/p')
    [ -n "$MODES" ] || fail "the log names no video mode"
    echo "$MODES" | while read -r w h; do
      [ "$w" -le 800 ] && [ "$h" -le 600 ] || { echo "DOSTEST $NAME FAILED: a ${w}x${h} video mode was set, larger than the monitor"; exit 1; }
    done || exit 1
    echo "$LOG" | grep -q "video modes larger than the monitor's 800x600 are not used" ||
      fail "the log does not say the larger modes were left out for the monitor"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "a monitor of 800x600: launcher 800x600, game lowered to 2x (screens: $SCREENS)"
    ;;

  edid)
    # The dos backend: SCUMMVM_DOS_EDID_SIZE pretends the monitor reports 640x480 and the menus are configured for
    # 800x600, which the card has: the menus must use 640x480, the VGA baseline every monitor shows
    write_conf "$CONF" 64
    printf '[scummvm]\r\ndos_gui_mode=800x600\r\n' > "$RUN/SCUMMVM.INI"
    run_dosbox "$CONF" 60 -c "mount c $RUN" -c "c:" \
      -c "set SCUMMVM_DOS_EDID_SIZE=640x480" -c "set SCUMMVM_DOS_QUITAT=10" \
      -c "SCUMMVM.EXE -d1" -c "exit"
    LOG=$(program_log)
    echo "$LOG" | grep -q "pretending the monitor reports 640x480" || fail "the pretended monitor size was not used"
    echo "$LOG" | grep -q "modes too large for the monitor (640x480).* 800x600" || fail "800x600 was not left out for the monitor"
    echo "$LOG" | grep -q "DOSGFX: menus use 640x480" || fail "the menus do not use 640x480"
    echo "$LOG" | grep -q "DOSGFX: VESA mode 640x480" || fail "no 640x480 VESA mode was set"
    echo "$LOG" | grep -q "DOSGFX: VESA mode 800x600" && fail "an 800x600 mode was set, larger than the monitor"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "a monitor of 640x480: $(echo "$LOG" | grep -m1 'DOSGFX: menus use' | sed 's/.*DOSGFX: //; s/!$//')"
    ;;

  palsdl)
    # The SDL3 build (SurfaceSdlGraphicsManager): a 320x200 screen in 256 colors filled with color 200, then a
    # palette update of colors 0-15 only, as a SCUMM game makes every frame. The screen after the palette (a
    # screenshot) must still show color 200 as it was: SDL3 gives a surface a new, all-white palette each time
    # one is made for it, so a palette made for each update turned every color outside the update white
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c "set SCUMMVM_DOS_PALTEST=1" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "PALTEST: FAILED" && fail "$(echo "$LOG" | grep -m1 'PALTEST: FAILED' | sed 's/.*PALTEST: FAILED: //')"
    echo "$LOG" | grep -q "PALTEST: OK" || fail "the palette self-test did not run"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "$(echo "$LOG" | grep 'PALTEST: OK' | sed 's/.*PALTEST: OK //')"
    ;;

  nomouse|nomousesdl)
    # DOSBox-X's own mouse driver switched off (nomouse: the own backend's Testbed build, nomousesdl: SDL3's): the
    # program says so once in the log and again on leaving (in text mode, where it can be read), and still runs and
    # ends cleanly
    write_conf "$CONF" 64
    printf '[dos]\nint33=false\n' >> "$CONF"
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE testbed > OUT.TXT' -c "exit"
    exited_cleanly
    WARNINGS=$(program_log | grep -c "WARNING: DOS: no mouse driver is loaded")
    [ "$WARNINGS" = 1 ] || fail "$WARNINGS no-mouse-driver warnings in the log, not 1"
    tr -d '\r' < "$RUN/OUT.TXT" | grep -q "^ScummVM: no mouse driver is loaded" || fail "no reminder on leaving"
    ok "no mouse driver: one warning in the log, a reminder on leaving, a clean exit"
    ;;

  shot|shotsdl)
    # Without a long file name driver, DOS cuts "scummvm-testbed-00000.png" to SCUMMVM-.PNG: every later name is
    # then taken, and the search for a free one never ends. The two screenshots Testbed's Screenshots test takes as
    # the hotkey takes them must be PNG files of the screen, each with a name of its own
    write_conf "$CONF" 64 "$(printf '[dos]\nlfn=false\n')"
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    RESULT=$(testbed_result Screenshots)
    [ -n "$RESULT" ] || fail "Testbed's Screenshots test did not run"
    [ "$RESULT" = Passed ] || fail "Testbed's Screenshots test: $RESULT"
    LOG=$(program_log)
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    SAVED=$(echo "$LOG" | grep -c "Saved screenshot 'SCUM[0-9]*\.PNG'")
    [ "$SAVED" -ge 2 ] || fail "only $SAVED screenshots saved"
    ls "$RUN" | grep -qi '^scummvm-\.png$' && fail "a screenshot was saved under the long name, cut to SCUMMVM-.PNG"
    FILES=$(ls "$RUN" | grep -ci '^scum[0-9][0-9][0-9][0-9]\.png$')
    [ "$FILES" -eq "$SAVED" ] || fail "$SAVED screenshots saved, but $FILES SCUMnnnn.PNG files"
    INFO=$(python3 "$TESTS_DIR/png-info.py" "$RUN"/SCUM[0-9]*.PNG) || fail "a screenshot is not a PNG file: $INFO"
    echo "$INFO" | awk '$2 < 320 || $3 < 200 { exit 1 }' || fail "a screenshot is smaller than the game: $INFO"
    NONBLACK=$(echo "$INFO" | awk '{ if ($4 > most) most = $4 } END { print most + 0 }')
    [ "$NONBLACK" -gt 1000 ] || fail "every screenshot is black"
    ok "$FILES screenshots without long file names: $(echo "$INFO" | awk '{ file = $1; sub(/.*\//, "", file); printf "%s %dx%d ", file, $2, $3 }')"
    ;;

  names|namessdl|nameslfn)
    # Without a long file name driver DOS cuts testbed-first.000 and testbed-other.000 both to TESTBED-.000, and
    # testbed.s100 to TESTBED.S10, the name of save 10: the save manager must keep each save apart (Testbed's
    # LongSaveNames test), and leave alone files already there under the cut names
    LONGNAMES=false
    [ "$NAME" = nameslfn ] && LONGNAMES=true
    write_conf "$CONF" 64 "$(printf '[dos]\nlfn=%s\n' "$LONGNAMES")"
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    printf 'OLD' > "$RUN/TESTBED-.000"
    printf 'TEN' > "$RUN/TESTBED.S10"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE testbed > OUT.TXT' -c "exit"
    exited_cleanly
    RESULT=$(testbed_result LongSaveNames)
    [ -n "$RESULT" ] || fail "Testbed's LongSaveNames test did not run"
    [ "$RESULT" = Passed ] || fail "Testbed's LongSaveNames test: $RESULT"
    [ "$(cat "$RUN/TESTBED-.000")" = OLD ] || fail "TESTBED-.000 was written over"
    [ "$(cat "$RUN/TESTBED.S10")" = TEN ] || fail "TESTBED.S10, save 10, was written over"
    if [ "$LONGNAMES" = false ]; then
      LONG=$(ls "$RUN" | awk -F. 'length($1) > 8 || length($2) > 3 { print }' | grep -vi '^dosbox')
      [ -z "$LONG" ] || fail "a name that does not fit 8.3 was written without long file names: $LONG"
    fi
    ok "the saves were kept apart, with$([ "$LONGNAMES" = true ] || echo out) long file names"
    ;;

  joy|joyport)
    # joy: a stick scripted by SCUMMVM_DOS_JOYTEST (centerd; button 1 pressed and let go; pushed all the way right
    # for a second and a half) on the launcher: its events arrive, the keymapper makes a left click of the button
    # and the virtual mouse moves the cursor right. joyport: DOSBox-X's own joystick, read through the game port
    write_conf "$CONF" 64 "$(printf '[joystick]\njoysticktype=2axis\n')"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    SCRIPTED=
    [ "$NAME" = joy ] && SCRIPTED=1
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" \
      ${SCRIPTED:+-c "set SCUMMVM_DOS_JOYTEST=1"} -c "set SCUMMVM_DOS_QUITAT=10" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 --joystick=0 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS: joystick found on the game port" || fail "no joystick was found on the game port"
    echo "$LOG" | grep -q "No hardware input were defined" && fail "the keymapper was given no hardware inputs"
    echo "$LOG" | grep -q "HardwareInput with ID 'JOY_" && fail "the keymapper does not know the joystick's inputs"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    if [ -z "$SCRIPTED" ]; then
      echo "$LOG" | grep -q "JOYTEST" && fail "the scripted stick was used"
      ok "DOSBox-X's joystick found on the game port, the keymapper knows its inputs"
    fi
    echo "$LOG" | grep -q "JOYTEST: axis 0 at 32767" || fail "no axis event for the stick pushed right"
    echo "$LOG" | grep -q "JOYTEST: button 1 down" || fail "no button event"
    echo "$LOG" | grep -q "JOYTEST: left button down" || fail "button 1 was not made a left click"
    echo "$LOG" | grep -q "JOYTEST: left button up" || fail "the left click was not let go"
    MOVED=$(echo "$LOG" | sed -n 's/.*JOYTEST: cursor moved right from \([0-9]*\) to \([0-9]*\).*/\1 \2/p' | tail -1)
    [ -n "$MOVED" ] && [ $(( $(echo "$MOVED" | cut -d' ' -f2) - $(echo "$MOVED" | cut -d' ' -f1) )) -ge 200 ] \
      || fail "the virtual mouse did not move the cursor right (${MOVED:-not at all})"
    ok "button 1 a left click, the stick pushed right moved the cursor from $(echo "$MOVED" | sed 's/ / to /')"
    ;;

  joysdl)
    # The SDL3 build: SDL's DOS joystick driver finds DOSBox-X's joystick on the game port and ScummVM opens it,
    # as on the other SDL platforms; the keymapper then knows the joystick's inputs
    write_conf "$CONF" 64 "$(printf '[joystick]\njoysticktype=2axis\n')"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" -c "set SCUMMVM_DOS_QUITAT=6" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "Using joystick: DOS Gameport Joystick" || fail "SDL did not open the game port joystick"
    echo "$LOG" | grep -q "HardwareInput with ID 'JOY_" && fail "the keymapper does not know the joystick's inputs"
    echo "$LOG" | grep -qi "ERROR:" && fail "the log has an error"
    ok "SDL opened the game port joystick; the keymapper knows its inputs"
    ;;

  features|featuressdl)
    # The features each backend reports (SCUMMVM_DOS_FEATURES): only what DOS can do. Neither has a system clipboard,
    # a browser to open URLs with (the unknown game dialog's "Copy to clipboard" and "Report game", links), a window
    # to iconify or a system file browser; the SDL3 build has the scalers, aspect ratio correction, V-Sync and the
    # cursor kinds of SDL's surface renderer on top. The program's own clipboard keeps text copied in it
    if [ "$NAME" = features ]; then
      EXPECTED=" CursorPalette"
      LEAVE="set SCUMMVM_DOS_TESTEXIT=1"
    else
      EXPECTED=" AspectRatioCorrection CursorPalette CursorAlpha CursorMask VSync Scalers"
      LEAVE="set SCUMMVM_DOS_QUITAT=2"
    fi
    write_conf "$CONF" 64
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" -c "set SCUMMVM_DOS_FEATURES=1" -c "$LEAVE" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    ON=$(echo "$LOG" | sed -n 's/.*FEATURES: on:\(.*\)$/\1/p' | tr -d '\r' | head -1)
    OFF=$(echo "$LOG" | sed -n 's/.*FEATURES: off:\(.*\)$/\1/p' | tr -d '\r' | head -1)
    [ -n "$OFF" ] || fail "the features were not logged"
    for feature in ClipboardSupport OpenUrl IconifyWindow SystemBrowserDialog DisplayLogFile DLC; do
      echo " $OFF " | grep -q " $feature " || fail "the backend reports $feature"
    done
    [ "$ON" = "$EXPECTED" ] || fail "the features reported are '$ON', not '$EXPECTED'"
    echo "$LOG" | grep -q "FEATURES: the program's clipboard keeps copied text" || fail "the program's clipboard does not keep copied text"
    echo "$LOG" | grep -q "FEATURES: openUrl() opens nothing" || fail "openUrl() opened a URL"
    ok "features:$ON; no system clipboard, browser or window"
    ;;

  drives|drivessdl)
    # A floppy drive with a diskette (A:, which DOS also calls B:), the hard disk C:, a CD-ROM drive D: with a disc:
    # above C:\ the file browser lists A:, C:, D: and DOSBox-X's own Z:, and nothing above them; no other letter
    mkdir -p "$RUN/FLOPPY" "$RUN/CDROM"
    : > "$RUN/FLOPPY/DISK.TXT"
    : > "$RUN/CDROM/DISC.TXT"
    write_conf "$CONF" 64
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    # The SDL3 build has no SCUMMVM_DOS_TESTEXIT: it leaves at once with SCUMMVM_DOS_QUITAT
    LEAVE="set SCUMMVM_DOS_TESTEXIT=1"
    [ "$NAME" = drivessdl ] && LEAVE="set SCUMMVM_DOS_QUITAT=1"
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "mount a $RUN/FLOPPY -t floppy" -c "mount d $RUN/CDROM -t cdrom" \
      -c "c:" -c "set SCUMMVM_DOS_DRIVETEST=1" -c "$LEAVE" -c 'DOSRUN.EXE SCUMMVM.EXE > OUT.TXT' -c "exit"
    exited_cleanly
    LINE=$(program_log | grep "DRIVETEST:" | tail -1)
    [ -n "$LINE" ] || fail "the drive self-test did not run"
    echo "$LINE" | grep -q "DRIVETEST: FAILED" && fail "$LINE"
    echo "$LINE" | grep -q "DRIVETEST: drives A: C: D: Z:; top yes;" || fail "wrong drives, or not the top: $LINE"
    tr -d '\r' < "$RUN/OUT.TXT" | grep -qi "diskette\|press any key" && fail "DOS asked for a diskette"
    ok "$(echo "$LINE" | sed 's/.*DRIVETEST: //')"
    ;;
  shake)
    # A screen shaken down by setShakePos() is shown lower, with black above it (Testbed's ShakeOffsets test, run
    # after its Screenshots test, which saves two): its screenshot, the third, has at least 16 more black rows at the
    # top than the first one
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 150 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    RESULT=$(testbed_result ShakeOffsets)
    [ -n "$RESULT" ] || fail "Testbed's ShakeOffsets test did not run"
    [ "$RESULT" = Passed ] || fail "Testbed's ShakeOffsets test: $RESULT"
    SHOTS=$(program_log | sed -n "s/.*Saved screenshot '\(SCUM[0-9]*\.PNG\)'.*/\1/p" | tr -d '\r')
    FIRST=$(echo "$SHOTS" | head -1)
    SHAKEN=$(echo "$SHOTS" | sed -n 3p)
    [ -n "$FIRST" ] && [ "$FIRST" != "$SHAKEN" ] || fail "no screenshot of the shaken screen"
    STILL=$(python3 "$TESTS_DIR/png-info.py" "$RUN/$FIRST") || fail "$FIRST is not a PNG file: $STILL"
    MOVED=$(python3 "$TESTS_DIR/png-info.py" "$RUN/$SHAKEN") || fail "$SHAKEN is not a PNG file: $MOVED"
    set -- $STILL
    STILL_ROWS=$5
    set -- $MOVED
    MOVED_ROWS=$5
    [ "$4" -gt 1000 ] || fail "the shaken screen is black"
    [ "$MOVED_ROWS" -ge $((STILL_ROWS + 16)) ] || fail "the shaken screen starts $MOVED_ROWS rows down, the still one $STILL_ROWS"
    [ "$MOVED_ROWS" -lt $(($3 / 2)) ] || fail "the shaken screen is $MOVED_ROWS rows down, more than half the screen"
    ok "the shaken screen starts $MOVED_ROWS rows down, the still one $STILL_ROWS"
    ;;

  truecolor|notruecolor|truecolor2x|truecolor24)
    # Testbed's TrueColorScreen test asks for a 320x240 RGBA8888 screen: the card's smallest 32-bit mode that holds it,
    # converted to its ARGB8888; the self-check (--debugflags=ggraphics) compares video memory with the picture.
    # notruecolor leaves the true color modes out: the screen is converted to a 16-bit mode. truecolor2x hides
    # DOSBox-X's VESA modes below 640x480: the game is doubled in 640x480
    SCALE=1
    if [ "$NAME" = truecolor2x ]; then
      SCALE=2
      write_conf "$CONF" 64 "$(printf '[video]\nallow low resolution vesa modes=false')"
    elif [ "$NAME" = truecolor24 ]; then
      # As a P200's S3 card: 24-bit modes from 640x480 up, no 32-bit ones
      SCALE=2
      write_conf "$CONF" 64 "$(printf '[video]\nallow low resolution vesa modes=false\nallow 32bpp vesa modes=false\nallow 24bpp vesa modes=true\nallow explicit 24bpp vesa modes=true')"
    else
      write_conf "$CONF" 64
    fi
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    TRUECOLOR=true
    [ "$NAME" = notruecolor ] && TRUECOLOR=false
    { printf '[scummvm]\r\ndos_truecolor=%s\r\n\r\n' "$TRUECOLOR"; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 240 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 --debugflags=ggraphics testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    RESULT=$(testbed_result TrueColorScreen)
    [ -n "$RESULT" ] || fail "Testbed's TrueColorScreen test did not run"
    echo "$LOG" | grep -q "DOSGFX verify: frame" && fail "a frame on the display differs from the picture"
    [ "$RESULT" = Passed ] || fail "Testbed's TrueColorScreen test: $RESULT"
    DEPTH=32
    [ "$NAME" = truecolor24 ] && DEPTH=24
    if [ "$NAME" = notruecolor ]; then
      DEPTH=16
      echo "$LOG" | grep -q "DOSGFX: VESA mode .*32-bit color" && fail "a 32-bit mode was set"
    fi
    MODE=$(echo "$LOG" | grep "DOSGFX: VESA mode .*$DEPTH-bit color" | tail -1 | sed 's/.*VESA mode //; s/,.*//' | tr -d '\r')
    [ -n "$MODE" ] || fail "no $DEPTH-bit VESA mode was set"
    if [ "$SCALE" = 2 ]; then
      echo "$LOG" | grep -q "DOSGFX: the 320x240 game is shown at 2x" || fail "the game was not doubled"
      [ "$MODE" = 640x480 ] || fail "the doubled game is in a $MODE mode, not 640x480"
    else
      echo "$LOG" | grep -q "game is shown at 2x" && fail "the game was doubled"
    fi
    echo "$LOG" | grep -q "DOSGFX verify: [0-9]* frames checked" || fail "the self-check did not run"
    SHOT=$(program_log | sed -n "s/.*Saved screenshot '\(SCUM[0-9]*\.PNG\)'.*/\1/p" | tr -d '\r' | tail -1)
    [ -n "$SHOT" ] || fail "no screenshot of the true color screen"
    INFO=$(python3 "$TESTS_DIR/png-info.py" "$RUN/$SHOT") || fail "$SHOT is not a PNG file: $INFO"
    set -- $INFO
    # Near the bottom of the screen: below where the self-check moves the cursor
    LEFT=$((($2 - 320 * SCALE) / 2))
    TOP=$((($3 - 240 * SCALE) / 2 + 230 * SCALE))
    for third in "50 255 0 0" "160 0 255 0" "270 0 0 255"; do
      set -- $third
      PIXEL=$(python3 "$TESTS_DIR/png-info.py" --pixel $((LEFT + $1 * SCALE)) "$TOP" "$RUN/$SHOT" | cut -d' ' -f2-)
      [ "$PIXEL" = "$2 $3 $4" ] || fail "the third at x=$1 is $PIXEL, not $2 $3 $4"
    done
    ok "a $MODE $DEPTH-bit mode, the game at ${SCALE}x, red, green and blue as drawn"
    ;;

  overlaytwice|overlaytwice8)
    # The Global Main Menu of a 320x200 game opened twice (SCUMMVM_DOS_MENU), on a card with no VESA mode below
    # 640x480 as a P200's: raised to 640x480 each time, the game's mode back in between. The second time used to hit an
    # assertion, the GUI drawing into an overlay left at the game's size. The game: Testbed's interactive
    # KeyboardEvents test, waiting for keys once its welcome and info dialogs are clicked through
    DEPTH=16
    GUIDEPTH=auto
    if [ "$NAME" = overlaytwice8 ]; then
      DEPTH=8
      GUIDEPTH=8
    fi
    write_conf "$CONF" 64 "$(printf '[video]\nallow low resolution vesa modes=false\n[dos]\nlfn=true\n')"
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    {
      printf '[Global]\r\nisSessionInteractive=true\r\n'
      for suite in GFX FS Misc Image MIDI SoundSubsystem Networking SaveGames Printing Video; do
        printf '[%s]\r\nthis=false\r\n' "$suite"
      done
      printf '[Events]\r\nthis=true\r\nMouseEvents=false\r\nStaleMousePosition=false\r\nDoubleClickTime=false\r\n'
      printf 'KeyboardEvents=true\r\nMainmenuEvent=false\r\n'
    } > "$RUN/GAME/testbed.config"
    { printf '[scummvm]\r\ndos_gui_depth=%s\r\n\r\n' "$GUIDEPTH"; testbed_target testbed | sed 's/interactive-mode=false/interactive-mode=true/'; } \
      > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 120 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" -c "set SCUMMVM_DOS_CLICKS=8:261,270;11:261,278" \
      -c "set SCUMMVM_DOS_MENU=14,17,20,23" -c "set SCUMMVM_DOS_QUITAT=27" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 testbed > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(program_log)
    echo "$LOG" | grep -q "DOS scripted click 2 at 261,278 (game 261,278)" || fail "the dialogs before the test were not clicked through"
    if [ "$DEPTH" = 16 ]; then
      RAISED="DOSGFX: VESA mode 640x480, 16-bit color"
    else
      RAISED="DOSGFX: VESA mode 640x480, linear framebuffer"
      echo "$LOG" | grep -q "DOSGFX: VESA mode .*-bit color" && fail "a high color mode was set with dos_gui_depth=8"
    fi
    # From the first opening on: raised, the game's mode, raised, the game's mode (then the test's last dialog)
    STEPS=$(echo "$LOG" | sed -n '/DOS test: opening the Global Main Menu/,$p' | grep -e "DOS test: [oc][a-z]* the" -e "DOSGFX: VGA mode 13h" -e "$RAISED" \
      | sed 's/.*DOS test: \([a-z]*\).*/\1/; s/.*DOSGFX: \([A-Z]*\).*/\1/' | tr -d '\r' | head -8 | tr '\n' ' ')
    [ "$STEPS" = "opening VESA closing VGA opening VESA closing VGA " ] || fail "the menu opened twice gave: $STEPS"
    echo "$LOG" | grep -qi "ERROR:\|Assertion" && fail "the log has an error"
    ok "the menu opened twice in 640x480 $DEPTH-bit color, mode 13h in between"
    ;;

  crash)
    # A crash in the launcher, with the Sound Blaster playing: DJGPP still prints its traceback, and DMACHECK.EXE,
    # run after it, finds the sound card's DMA channels stopped (DJGPP's own handler runs no atexit handlers)
    write_conf "$CONF" 64 "$(printf '[sblaster]\nsbtype=sb16\n')"
    mkdir -p "$RUN/GAME"
    printf '[scummvm]\r\n\r\n' > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    build_dos_program "$TESTS_DIR/dos-programs/dmacheck.c" DMACHECK.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" -c "set SCUMMVM_DOS_CRASHAT=4" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c 'DMACHECK.EXE >> OUT.TXT' -c "exit"
    [ -f "$RUN/OUT.TXT" ] || fail "no output from DOSRUN.EXE"
    OUT=$(tr -d '\r' < "$RUN/OUT.TXT")
    program_log | grep -q "DOS audio: Sound Blaster at" || fail "the Sound Blaster was not playing"
    program_log | grep -q "DOS test: crashing" || fail "the program did not crash on cue"
    echo "$OUT" | grep -q "Exiting due to signal SIGABRT" || fail "no traceback from DJGPP's handler"
    echo "$OUT" | grep -q "DMACHECK: done" || fail "DMACHECK.EXE did not run after the crash"
    RUNNING=$(echo "$OUT" | grep "DMACHECK: channel")
    [ -z "$RUNNING" ] || fail "after the crash: $RUNNING"
    ok "DJGPP's traceback printed, the sound card's DMA stopped"
    ;;

  lowmem|lowmemsdl)
    # CWSDPMI.EXE is loaded first without its swap file (-s-), which would make up for the missing RAM
    write_conf "$CONF" 20
    printf '[scummvm]\r\n\r\n' > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" -c "CWSDPMI.EXE -p -s-" -c "set SCUMMVM_DOS_QUITAT=12" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c "exit"
    [ -f "$RUN/OUT.TXT" ] || fail "no output from DOSRUN.EXE"
    OUT=$(tr -d '\r' < "$RUN/OUT.TXT")
    echo "$OUT" | grep -q "Exiting due to signal" && fail "the program crashed"
    echo "$OUT" | grep -q "DOSRUN: exit status 1$" || fail "the program did not end with status 1"
    [ "$(echo "$OUT" | grep -c "ScummVM ran out of memory")" = 1 ] || fail "not one out of memory message"
    TRIED=$(echo "$OUT" | sed -n 's/^It tried to allocate \([0-9]*\) KB more, .*/\1/p')
    [ "${TRIED:-0}" -gt 0 ] || fail "the message does not say how much was asked for"
    INSTALLED=$(echo "$OUT" | sed -n 's/^This system has \([0-9]*\) KB of RAM.*/\1/p')
    [ "${INSTALLED:-0}" -gt 16384 ] && [ "$INSTALLED" -le 20480 ] || fail "the message says ${INSTALLED:-no} KB of RAM, not about 20 MB"
    program_log | grep -q "ScummVM ran out of memory" || fail "the message is not in the log"
    ok "it tried to allocate $TRIED KB on a system with $INSTALLED KB"
    ;;

  sbsilence)
    # DMACHECK.EXE start leaves the card playing in auto-init DMA, as a crashed program does; SCUMMVM.EXE --version,
    # which ends before the backend sets up sound, must still have masked the channel
    write_conf "$CONF" 64 "$(printf '[sblaster]\nsbtype=sb16\n')"
    printf '[scummvm]\r\n\r\n' > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dmacheck.c" DMACHECK.EXE
    run_dosbox "$CONF" 60 -c "mount c $RUN" -c "c:" -c 'DMACHECK.EXE start > OUT.TXT' \
      -c 'SCUMMVM.EXE --version > VERSION.TXT' -c 'DMACHECK.EXE > AFTER.TXT' -c "exit"
    [ -f "$RUN/AFTER.TXT" ] || fail "DMACHECK.EXE did not run after SCUMMVM.EXE"
    BEFORE=$(tr -d '\r' < "$RUN/OUT.TXT")
    echo "$BEFORE" | grep -q "DMACHECK: channel 5 running" || fail "DMACHECK.EXE start did not leave the card playing: $BEFORE"
    # DOSBox-X's Sound Blaster stops for an interrupt nobody acknowledges (a real one plays on): the channel's mask
    # tells whether the program stopped it
    echo "$BEFORE" | grep -q "DMACHECK: channel 5 unmasked" || fail "DOSBox-X does not report the DMA mask: $BEFORE"
    grep -qi "scummvm" "$RUN/VERSION.TXT" || fail "SCUMMVM.EXE --version did not run"
    AFTER=$(tr -d '\r' < "$RUN/AFTER.TXT")
    echo "$AFTER" | grep -q "DMACHECK: done" || fail "DMACHECK.EXE did not finish"
    echo "$AFTER" | grep -q "DMACHECK: channel" && fail "the card still plays after SCUMMVM.EXE started: $AFTER"
    ok "the card left playing was stopped as the program started"
    ;;

  audiolag)
    # The card plays from the start. The silence it plays while the program starts (over 4 s here) does not count as
    # falling behind; shorter stalls do, such as the launcher's mode change as it leaves (~0.8 s). The times it fell
    # behind, if any, are totaled once as it leaves, no fewer times and ms than the warnings say (the first five)
    write_conf "$CONF" 64 "$(printf '[sblaster]\nsbtype=sb16\n')"
    printf '[scummvm]\r\n\r\n' > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 90 -c "mount c $RUN" -c "c:" -c "set SCUMMVM_DOS_QUITAT=5" \
      -c 'DOSRUN.EXE SCUMMVM.EXE -d1 > OUT.TXT' -c "exit"
    exited_cleanly
    LOG=$(cat "$RUN"/[Ss][Cc][Uu][Mm][Mm][Vv][Mm].[Ll][Oo][Gg] 2>/dev/null | tr -d '\r')
    echo "$LOG" | grep -q "DOS audio: Sound Blaster at" || fail "the Sound Blaster was not playing"
    echo "$LOG" | grep -q "DOS test: quitting" || fail "the program did not quit on cue"
    BEHIND=$(echo "$LOG" | sed -n 's/.*fell behind the sound card by about \([0-9]*\) ms.*/\1/p')
    for behindMs in $BEHIND; do
      [ "$behindMs" -lt 2000 ] || fail "the start counted as falling behind the card ($behindMs ms)"
    done
    WARNED=$(echo "$BEHIND" | grep -c .)
    WARNED_MS=$(echo "$BEHIND" | awk '{ sum += $1 } END { print sum + 0 }')
    TOTAL=$(echo "$LOG" | sed -n '/DOS test: quitting/,$p' | grep "in all, about")
    if [ "$WARNED" -eq 0 ]; then
      [ -z "$TOTAL" ] || fail "a total without warnings: $TOTAL"
      ok "the start did not count; the launcher kept up, so no total"
    fi
    [ "$(echo "$LOG" | grep -c "in all, about")" -eq 1 ] && [ -n "$TOTAL" ] || fail "$WARNED warnings, but not one total as it left"
    TIMES=$(echo "$TOTAL" | sed 's/.*sound card \([0-9]*\) time.*/\1/')
    TOTAL_MS=$(echo "$TOTAL" | sed 's/.*about \([0-9]*\) ms.*/\1/')
    EXPECTED=$TIMES
    [ "$TIMES" -le 5 ] || EXPECTED=5
    [ "$WARNED" -eq "$EXPECTED" ] || fail "$WARNED warnings for a total of $TIMES times"
    [ "$TOTAL_MS" -ge "$WARNED_MS" ] || fail "a total of $TOTAL_MS ms, less than the warnings' $WARNED_MS ms"
    ok "the start did not count; the total as it left ($TIMES, $TOTAL_MS ms) matches the warnings"
    ;;

  testbed|testbedsdl)
    # Testbed's non-interactive tests of the file system, timekeeping, timers, mutexes and savegames all pass. The
    # ReadingFile test reads "It works!" from a file in each of TEST1 to TEST5, by names in any case
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    for folder in TEST1 TEST2 TEST3 TEST4; do
      mkdir -p "$RUN/GAME/$folder"
      printf 'It works!\r\n' > "$RUN/GAME/$folder/FILE.TXT"
    done
    mkdir -p "$RUN/GAME/TEST5"
    printf 'It works!\r\n' > "$RUN/GAME/TEST5/FILE"
    { printf '[scummvm]\r\n\r\n'; testbed_target testbed; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    run_dosbox "$CONF" 240 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" \
      -c 'DOSRUN.EXE SCUMMVM.EXE testbed > OUT.TXT' -c "exit"
    exited_cleanly
    PASSED=0
    for test in ReadingFile WritingFile CreateDir Datetime Timers Mutexes OpeningSaveFile RemovingSaveFile \
        RenamingSaveFile ListingSaveFile VerifyErrorMessages LongSaveNames; do
      RESULT=$(testbed_result "$test")
      [ -n "$RESULT" ] || fail "Testbed's $test test did not run"
      [ "$RESULT" = Passed ] || fail "Testbed's $test test: $RESULT"
      PASSED=$((PASSED + 1))
    done
    program_log | grep -qi "ERROR:" && fail "the log has an error"
    ok "$PASSED Testbed tests passed"
    ;;

  config|configsdl)
    # The configuration survives restarts: started twice from the launcher and left, the program keeps a setting and
    # a game of the file it was given, writes the file it read (SCUMMVM.INI in the current folder) and nothing else
    write_conf "$CONF" 64
    mkdir -p "$RUN/GAME"
    : > "$RUN/GAME/TESTBED"
    { printf '[scummvm]\r\nmusic_volume=77\r\n\r\n'; testbed_target keepme; } > "$RUN/SCUMMVM.INI"
    build_dos_program "$TESTS_DIR/dos-programs/dosrun.c" DOSRUN.EXE
    for run in 1 2; do
      rm -f "$RUN/OUT.TXT"
      run_dosbox "$CONF" 90 -c "mount c $RUN" -c "mount d $RUN/GAME" -c "c:" -c "set SCUMMVM_DOS_QUITAT=3" \
        -c 'DOSRUN.EXE SCUMMVM.EXE > OUT.TXT' -c "exit"
      exited_cleanly
      INI=$(tr -d '\r' < "$RUN/SCUMMVM.INI")
      echo "$INI" | grep -q "^versioninfo=" || fail "run $run did not write SCUMMVM.INI"
      echo "$INI" | grep -q "^music_volume=77$" || fail "run $run lost the setting music_volume=77"
      echo "$INI" | grep -q "^\[keepme\]$" || fail "run $run lost the game keepme"
    done
    OTHER=$(find "$RUN" -iname '*.ini' ! -iname 'scummvm.ini')
    [ -z "$OTHER" ] || fail "a configuration file elsewhere: $OTHER"
    ok "the setting and the game kept over two runs, in SCUMMVM.INI"
    ;;

  *)
    echo "unknown DOS test '$NAME'"
    exit 2
    ;;
esac
