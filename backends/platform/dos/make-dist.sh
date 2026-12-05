#!/bin/sh
# Assemble the folder to copy onto the DOS machine from a finished build folder.
#
# Usage: make-dist.sh <build folder> <output folder>
#
#   SCUMMVM.EXE, CWSDPMI.EXE   the program and its DPMI host (CWSDPMI r7)
#   PLUGINS/                   the engine plug-ins (plug-in builds)
#   OPENMPT.DXE                tracker music, loaded by the program when a game needs it (plug-in builds)
#   SCUMMREM.ZIP, GUI-ICON.DAT the themes (also SCUMMCLA.ZIP, SCUMMMOD.ZIP) and the icons
#   SCUMMVM.ICO, SCUMMVM.PIF   the icon and the Windows 9x program settings
#   DOSBOX.CONF                settings to run the folder in DOSBox-X
#   DATA/                      engine data and TRANSLAT.DAT, under 8.3 names
#   COPYING.TXT, LICENSES/     the licenses
#   README.TXT                 the port's readme, as DOS text (DIST_FILES_PLATFORM)
#   DOC/                       ScummVM's documents and the licenses of the code in it, as DOS text (DIST_FILES_DOCS)
#
# fonts-cjk.dat (36 MB, Chinese, Japanese and Korean) is left out.
#
# The output folder is erased first: it is generated, and nothing in it is kept. Only the plug-ins this configuration
# enables are copied (config.mk), not every .dxe an earlier configuration left in the build folder.
set -e

BUILD=$1
OUT=$2
if [ -z "$BUILD" ] || [ -z "$OUT" ] || [ ! -f "$BUILD/scummvm.exe" ] || [ ! -f "$BUILD/config.mk" ]; then
  echo "usage: make-dist.sh <build folder with scummvm.exe> <output folder>" >&2
  exit 2
fi

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$HERE/../../.." && pwd)

# Is the configuration variable $1 set in the build?
defined() {
  grep -q "^$1 *[:+]*= " "$BUILD/config.mk"
}

# The 8.3 name DOS gives a file: 8 characters of the name, a dot, 3 of the extension
short() {
  echo "$1" | awk '{
    n = index($0, ".");
    if (n == 0) { base = $0; ext = "" } else { base = substr($0, 1, n - 1); ext = substr($0, n + 1); sub(/\..*/, "", ext) }
    out = toupper(substr(base, 1, 8));
    if (ext != "") out = out "." toupper(substr(ext, 1, 3));
    print out
  }'
}

# The program is stripped of its symbol and debug tables (about 4 MB, read by no one on the DOS machine). The build
# folder keeps the unstripped scummvm.exe for debugging. The strip tool is the one configure chose (STRIP in config.mk).
STRIP=$(sed -n 's/^STRIP *:= *//p' "$BUILD/config.mk" | head -1)
if [ -z "$STRIP" ] || ! command -v "$STRIP" > /dev/null 2>&1; then
  echo "make-dist: no strip tool ($STRIP) on PATH; put the DJGPP bin folder on PATH" >&2
  exit 1
fi

# The plug-ins this configuration builds: the engines it marks DYNAMIC_PLUGIN in config.mk, each cut to 8 characters
# as the build names it (PLUGIN_NAME), and the detection tables. Checked before anything is erased.
EXPECTED_PLUGINS=
OPENMPT_DXE=
if defined DYNAMIC_MODULES; then
  DETECTION=$(grep -o 'PLUGIN_DETECTION_NAME=\\"[a-z0-9_]*' "$BUILD/config.mk" | head -1 | sed 's/.*=\\"//')
  [ -n "$DETECTION" ] || { echo "make-dist: no PLUGIN_DETECTION_NAME in $BUILD/config.mk" >&2; exit 1; }
  EXPECTED_PLUGINS="$DETECTION $(grep ' = DYNAMIC_PLUGIN$' "$BUILD/config.mk" | sed 's/^ENABLE_\([A-Za-z0-9_]*\) = .*/\1/' | tr 'A-Z' 'a-z' | cut -c1-8 | tr '\n' ' ')"
  for id in $EXPECTED_PLUGINS; do
    [ -f "$BUILD/plugins/$id.dxe" ] || { echo "make-dist: $id.dxe is enabled in $BUILD but was not built (run make -C $BUILD)" >&2; exit 1; }
  done
  # libopenmpt is a module of its own in a plug-in build (dos.mk)
  if grep -q -- "-lopenmpt" "$BUILD/config.mk"; then
    OPENMPT_DXE=$BUILD/backends/platform/dos/openmpt.dxe
    [ -f "$OPENMPT_DXE" ] || { echo "make-dist: $OPENMPT_DXE was not built (run make -C $BUILD)" >&2; exit 1; }
  fi
fi

# The output folder is erased before it is filled. It must be a folder of its own: never the root, a home folder, the
# current folder, the source tree or the build folder, nor a folder that holds any of them.
if [ -d "$OUT" ]; then
  OUT_ABS=$(cd "$OUT" && pwd)
  BUILD_ABS=$(cd "$BUILD" && pwd)
  refuse() { echo "make-dist: not erasing $OUT_ABS: $1" >&2; exit 2; }
  [ "$OUT_ABS" != / ] || refuse "it is the root"
  [ "$OUT_ABS" != "${HOME:-/nonexistent}" ] || refuse "it is a home folder"
  [ "$OUT_ABS" != "$PWD" ] || refuse "it is the current folder"
  [ "$OUT_ABS" != "$SRC" ] || refuse "it is the source tree"
  [ "$OUT_ABS" != "$BUILD_ABS" ] || refuse "it is the build folder"
  case "$PWD/" in "$OUT_ABS"/*) refuse "it holds the current folder" ;; esac
  case "$SRC/" in "$OUT_ABS"/*) refuse "it holds the source tree" ;; esac
  case "$BUILD_ABS/" in "$OUT_ABS"/*) refuse "it holds the build folder" ;; esac
  case "$OUT_ABS/" in
    "$SRC"/build-*/*) ;;
    "$SRC"/*) refuse "it is inside the source tree, outside a build folder" ;;
  esac
  rm -rf "$OUT"
fi

mkdir -p "$OUT/DATA"
LIST=$(mktemp "${TMPDIR:-/tmp}/dosdist.XXXXXX")
trap 'rm -f "$LIST"' EXIT

# put <source file> <folder under the output> <8.3 name>
put() {
  if echo "$2/$3" | grep -qxFf "$LIST" 2>/dev/null; then
    echo "make-dist: two files would both be called $2/$3: $1" >&2
    exit 1
  fi
  echo "$2/$3" >> "$LIST"
  cp "$1" "$OUT/$2/$3"
}

# put_text <source file> <folder under the output> <8.3 name>: the same, with DOS line ends (CR LF)
put_text() {
  put "$1" "$2" "$3"
  awk '{ sub(/\r$/, ""); printf "%s\r\n", $0 }' "$1" > "$OUT/$2/$3"
}

# The 8.3 name of a document: a text or Markdown file, or one with no extension, ends in .TXT (README.md: README.TXT,
# COPYRIGHT: COPYRIGH.TXT); a license named by its extension keeps it (COPYING.LGPL: COPYING.LGP)
doc_name() {
  case "$1" in
    *.md|*.txt) short "${1%.*}.txt" ;;
    *.*) short "$1" ;;
    *) short "$1.txt" ;;
  esac
}

"$STRIP" --strip-all -o "$OUT/SCUMMVM.EXE" "$BUILD/scummvm.exe"
echo "./SCUMMVM.EXE" >> "$LIST"

# A plug-in build (the default; DOS_STATIC=1 makes the other kind): the engines and the detection tables are DXE modules in PLUGINS, loaded one at
# a time. Their names were cut to 8 characters by the build (PLUGIN_NAME in Makefile.common).
if defined DYNAMIC_MODULES; then
  mkdir -p "$OUT/PLUGINS"
  for id in $EXPECTED_PLUGINS; do
    put "$BUILD/plugins/$id.dxe" PLUGINS "$(short "$id.dxe")"
  done
  for dxe in "$BUILD"/plugins/*.dxe; do
    id=$(basename "$dxe" .dxe)
    case " $EXPECTED_PLUGINS " in
      *" $id "*) ;;
      *) echo "make-dist: not copying $(basename "$dxe"): not enabled in this build" ;;
    esac
  done
  # Next to the program, not in PLUGINS: it is not an engine plug-in
  if [ -n "$OPENMPT_DXE" ]; then
    cp "$OPENMPT_DXE" "$OUT/OPENMPT.DXE"
    echo "./OPENMPT.DXE" >> "$LIST"
  fi
fi

# Themes and icons keep the names the program already looks for
cp "$SRC/gui/themes/scummremastered.zip" "$OUT/SCUMMREM.ZIP"
cp "$SRC/gui/themes/scummclassic.zip" "$OUT/SCUMMCLA.ZIP"
cp "$SRC/gui/themes/scummmodern.zip" "$OUT/SCUMMMOD.ZIP"
# GUI-ICON.DAT is the 8.3 name of gui-icons.dat, under which the program finds it
cp "$SRC/gui/themes/gui-icons.dat" "$OUT/GUI-ICON.DAT"
# The program's icon, for a shortcut to it on Windows 9x
cp "$SRC/icons/scummvm.ico" "$OUT/SCUMMVM.ICO"
# Windows 9x settings, used whenever SCUMMVM.EXE in this folder starts: full-screen, the icon (relative paths)
cp "$HERE/scummvm.pif" "$OUT/SCUMMVM.PIF"
# Settings to run the folder in DOSBox-X
put_text "$HERE/dosbox.conf" . DOSBOX.CONF

if defined USE_TRANSLATION; then
  put "$SRC/gui/themes/translations.dat" DATA "$(short translations.dat)"
fi

# The pages the local web server (the launcher's LAN tab) serves
if defined USE_SDL_NET; then
  put "$SRC/dists/networking/wwwroot.zip" DATA "$(short wwwroot.zip)"
fi

# The engine data files, from the same lists the normal "make install" uses:
# "ifdef ENABLE_KYRA" before a line means that engine has to be in the build
for mk in engine_data_core.mk engine_data.mk; do
  awk '/^ifdef /{ cond = $2; next } /^endif/{ cond = ""; next } /DIST_FILES_LIST[ ]*\+=/{ print (cond == "" ? "-" : cond), $3 }' \
    "$SRC/dists/engine-data/$mk" | while read -r cond path; do
    if [ "$cond" != "-" ] && ! defined "$cond"; then
      continue
    fi
    put "$SRC/$path" DATA "$(short "$(basename "$path")")"
  done
done

# ScummVM's documents and the licenses of the code it includes, the files other ports' dist targets ship
# (DIST_FILES_DOCS), listed by the build's makefile (dosdist-docs in dos.mk)
DOCS=$(${MAKE:-make} -s --no-print-directory -C "$BUILD" dosdist-docs) || {
  echo "make-dist: cannot list the documents (make -C $BUILD dosdist-docs)" >&2
  exit 1
}
[ -n "$DOCS" ] || { echo "make-dist: $BUILD lists no documents" >&2; exit 1; }
mkdir -p "$OUT/DOC"
for doc in $DOCS; do
  put_text "$doc" DOC "$(doc_name "$(basename "$doc")")"
done

# The port's readme (DIST_FILES_PLATFORM, dosdist-platform in dos.mk), next to the program
PLATFORM_DOCS=$(${MAKE:-make} -s --no-print-directory -C "$BUILD" dosdist-platform) || {
  echo "make-dist: cannot list the port's documents (make -C $BUILD dosdist-platform)" >&2
  exit 1
}
for doc in $PLATFORM_DOCS; do
  put_text "$doc" . "$(doc_name "$(basename "$doc")")"
done

# The license of ScummVM and of the libraries linked into the program (the folder deps/collect-licenses.sh makes)
cp "$SRC/COPYING" "$OUT/COPYING.TXT"
DEPS_LICENSES=${DEPS:-$SRC/build-dos-deps/prefix}/licenses
if [ -d "$DEPS_LICENSES" ]; then
  mkdir -p "$OUT/LICENSES"
  cp -R "$DEPS_LICENSES/." "$OUT/LICENSES/"
  # Watt-32 is only linked in with the local web server (DOS_NO_NETWORK=0): otherwise leave its entry and terms out
  if ! defined USE_SDL_NET; then
    rm -rf "$OUT/LICENSES/Watt_32_master"
    awk '/^Watt-32/ { skip = 1; blank = 0; next } skip && /^  / { next } { skip = 0 }
         /^$/ { blank++; next } { for (; blank > 0; blank--) print ""; print }' "$OUT/LICENSES/INDEX.TXT" > "$OUT/LICENSES/INDEX.NEW"
    mv "$OUT/LICENSES/INDEX.NEW" "$OUT/LICENSES/INDEX.TXT"
  fi
else
  echo "make-dist: warning: no $DEPS_LICENSES (run deps/collect-licenses.sh); the libraries' licenses are not in the distribution" >&2
fi

# The DPMI host, unmodified from the pinned package (deps/fetch-sources.sh). Its terms require the notice in
# LICENSES/INDEX.TXT, so it is not shipped without that.
CWSDPMI=${DEPS_ROOT:-$SRC/build-dos-deps}/src/cwsdpmi/bin/CWSDPMI.EXE
[ -f "$CWSDPMI" ] || DEPS_ROOT=${DEPS_ROOT:-$SRC/build-dos-deps} sh "$HERE/deps/fetch-sources.sh" > /dev/null
if [ ! -f "$CWSDPMI" ]; then
  echo "make-dist: no $CWSDPMI (run deps/fetch-sources.sh)" >&2
  exit 1
fi
if ! grep -q "right to receive the source code" "$OUT/LICENSES/INDEX.TXT" 2>/dev/null || [ ! -f "$OUT/LICENSES/cwsdpmi/cwsdpmi.doc" ]; then
  echo "make-dist: CWSDPMI's license and notice are not in $OUT/LICENSES (run deps/collect-licenses.sh)" >&2
  exit 1
fi
cp "$CWSDPMI" "$OUT/CWSDPMI.EXE"

echo "Assembled in $OUT:"
(cd "$OUT" && ls -l SCUMMVM.EXE | awk '{ printf "  %-14s %8.1f MB\n", "SCUMMVM.EXE", $5 / 1048576 }')
echo "  $(ls "$OUT/DATA" | wc -l | tr -d ' ') files in DATA, $(du -sk "$OUT/DATA" | awk '{ printf "%.1f", $1 / 1024 }') MB"
echo "  $(du -sk "$OUT" | awk '{ printf "%.1f", $1 / 1024 }') MB in all"
