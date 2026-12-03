#!/bin/sh
# Cross-configure ScummVM for 32-bit MS-DOS (DJGPP), out of tree. The one profile, stable, is every
# finished engine a DOS machine can run (engines.conf). Engines are DXE plug-ins by default (README.md).
#
# Usage:  configure-dos.sh stable [build-folder]
#
#   backends/platform/dos/configure-dos.sh stable
#   make -C build-dos-stable -j8
#
# The build uses the port's own backend unless DOS_BACKEND=sdl: SDL3's DOS support is still pre-alpha, so the
# SDL3 build is optional. The default build folder is build-dos-stable in the source folder (build-dos-stable-sdl
# with DOS_BACKEND=sdl; -static is added for DOS_STATIC=1).
# ENGINES_ONLY and EXTRA_ENGINES need a folder of their own.
#
# Environment:
#   EXTRA_ENGINES=...     engines to add, e.g. "testbed"
#   ENGINES_ONLY=...      only these engines, e.g. "scumm" (sub-engines by name: scumm_7_8, he)
#   DOS_NO_NETWORK=0      add the local web server (Watt-32). Off by default (DOS_NO_NETWORK=1): Watt-32's
#                         license is not yet confirmed GPLv3-compatible, so builds with it are for local use only
#   DOS_NO_TRANSLATION=1  leave out the translated user interface
#   DOS_BACKEND=dos|sdl   the port's own VGA/VESA, keyboard, mouse and Sound Blaster code (the default), or
#                         SDL3's DOS driver for video, input and PCM (optional, pre-alpha; needs deps/build-sdl3.sh)
#   DOS_STATIC=1          engines inside the program instead of plug-ins
#   DOS_NO_OPENMPT=1      leave out tracker music (libopenmpt)
#   DOS_MT32EMU=1         add the software MT-32 synthesizer (Pentium II or faster)
#   DJGPP_HOME, DEPS      the cross compiler and the cross-built libraries (see dos-env.sh)

PROFILE=$1
DOS_BACKEND=${DOS_BACKEND:-dos}
case "$PROFILE" in
  stable) ;;
  *) echo "usage: configure-dos.sh stable [build-folder]" >&2; exit 2 ;;
esac

DOS_DIR=$(cd "$(dirname "$0")" && pwd)
. "$DOS_DIR/dos-env.sh"
. "$DOS_DIR/engines.conf"

BUILD=$2
if [ -z "$BUILD" ]; then
  if [ -n "$ENGINES_ONLY$EXTRA_ENGINES" ]; then
    echo "error: ENGINES_ONLY and EXTRA_ENGINES change what the $PROFILE profile builds, so the build needs a folder of its own." >&2
    echo "Give the build folder as the second argument, e.g. configure-dos.sh $PROFILE $SRC/build-dos-myengines" >&2
    exit 2
  fi
  BUILD=$SRC/build-dos-$PROFILE${DOS_STATIC:+-static}
  [ "$DOS_BACKEND" = sdl ] && BUILD=$BUILD-sdl
fi

dos_env || exit 1
dos_check_libs || exit 1

case "$DOS_BACKEND" in
  dos) BACKEND_OPTION= ;;   # configure chooses the port's own backend for DJGPP
  sdl)
    [ -f "$DEPS/lib/libSDL3.a" ] && [ -f "$DEPS/lib/pkgconfig/sdl3.pc" ] || {
      echo "error: DOS_BACKEND=sdl needs SDL3 built for DJGPP in $DEPS (sh $DOS_DIR/deps/build-sdl3.sh)." >&2
      exit 1
    }
    # configure leaves out OpenGL and the Dear ImGui debugger for DOS
    BACKEND_OPTION="--backend=sdl"
    ;;
  *) echo "error: DOS_BACKEND is dos or sdl" >&2; exit 2 ;;
esac
echo "Backend: ${BACKEND_OPTION:---backend=dos}"

mkdir -p "$BUILD" && BUILD=$(cd "$BUILD" && pwd) || exit 1
cd "$BUILD" || exit 1
CONFIGURE=$SRC/configure
echo "Build folder: $BUILD"

# configure asks pkg-config about some libraries (FreeType); left alone it would
# answer with the Mac's own. Point it at the DOS libraries and nothing else.
PKG_CONFIG_LIBDIR="$DEPS/lib/pkgconfig"
PKG_CONFIG_PATH=
export PKG_CONFIG_LIBDIR PKG_CONFIG_PATH

case "$PROFILE" in
  stable) ENGINES="$DOS_ENGINES" ;;
esac
ENGINES="$ENGINES $EXTRA_ENGINES"
# A list of your own replaces the profile's: only these engines are built
if [ -n "$ENGINES_ONLY" ]; then
  ENGINES="$ENGINES_ONLY"
fi
ENGINE_LIST=$(echo $ENGINES | tr ' ' ',')

# optlib <configure name> <file name pattern in $DEPS/lib>
# Use the library if it has been built for DJGPP, otherwise switch it off.
optlib() {
  if ls "$DEPS"/lib/$2 > /dev/null 2>&1; then
    echo "--with-$1-prefix=$DEPS"
  else
    echo "--disable-$1"
  fi
}

echo "Profile: $PROFILE, engines: $(echo $ENGINES | wc -w)"

# Engines and the detection tables as DXE plug-ins, unless DOS_STATIC=1 (README.md)
if [ -n "$DOS_STATIC" ]; then
  PLUGIN_OPTIONS=
else
  PLUGIN_OPTIONS="--enable-plugins --default-dynamic --enable-detection-dynamic"
fi
echo "Plug-ins: ${PLUGIN_OPTIONS:-none (DOS_STATIC: the engines are in the program)}"

OPTIONAL_LIBS="$(optlib zlib 'libz.a') $(optlib png 'libpng*.a') $(optlib jpeg 'libjpeg*.a') \
$(optlib gif 'libgif*.a') $(optlib freetype2 'libfreetype*.a') $(optlib mpeg2 'libmpeg2*.a') \
$(optlib theoradec 'libtheoradec*.a') \
$(optlib a52 'liba52.a') $(optlib faad 'libfaad.a') $(optlib mpcdec 'libmpcdec.a') \
$(optlib fribidi 'libfribidi.a')"
echo "Libraries: $OPTIONAL_LIBS"

# Tracker music (MOD, S3M, XM, IT...) through libopenmpt, unless DOS_NO_OPENMPT=1
if [ -z "$DOS_NO_OPENMPT" ] && [ -f "$DEPS/lib/libopenmpt.a" ] && [ -f "$DEPS/lib/pkgconfig/libopenmpt.pc" ]; then
  TRACKER=--enable-openmpt
else
  TRACKER=--disable-openmpt
fi
echo "Tracker music: $TRACKER"

# The local web server over Watt-32, only with DOS_NO_NETWORK=0. Watt-32's license is not yet confirmed
# GPLv3-compatible, so a build with it is for local use, not to be distributed.
DOS_NO_NETWORK=${DOS_NO_NETWORK:-1}
if [ "$DOS_NO_NETWORK" = 0 ]; then
  [ -f "$DEPS/watt32/lib/libwatt.a" ] || {
    echo "error: DOS_NO_NETWORK=0 needs Watt-32 built for DJGPP in $DEPS/watt32 (sh $DOS_DIR/deps/build-extra-libs.sh watt32)." >&2
    exit 1
  }
  NETWORK="--with-sdlnet-prefix=$DEPS/watt32"
  echo "warning: networking is on. Watt-32's license is not yet confirmed GPLv3-compatible: do not distribute this build." >&2
else
  NETWORK=--disable-sdlnet
fi
echo "Network: $NETWORK"

# The user interface in the language of the CONFIG.SYS country (translations.dat
# next to the program). DOS_NO_TRANSLATION=1 leaves it out.
TRANSLATION=
[ -n "$DOS_NO_TRANSLATION" ] && TRANSLATION=--disable-translation

# The software MT-32 synthesizer needs a Pentium II or faster: configure leaves it out unless DOS_MT32EMU=1
MT32EMU=
[ -n "$DOS_MT32EMU" ] && MT32EMU=--enable-mt32emu

# The rest of what a DOS machine cannot use is left out by configure itself (its msdosdjgpp case)

exec "$CONFIGURE" \
  --host=i586-pc-msdosdjgpp $BACKEND_OPTION \
  --disable-all-engines --enable-engine="$ENGINE_LIST" \
  --enable-release --disable-debug \
  $PLUGIN_OPTIONS \
  $OPTIONAL_LIBS \
  --enable-tremor --enable-ogg --enable-flac --enable-mad \
  --with-ogg-prefix=$DEPS --with-tremor-prefix=$DEPS --with-flac-prefix=$DEPS --with-mad-prefix=$DEPS \
  $TRACKER $NETWORK $TRANSLATION $MT32EMU
