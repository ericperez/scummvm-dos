#!/bin/sh
# Gather the licence texts of the linked libraries and of CWSDPMI into build-dos-deps/prefix/licenses
# (make-dist.sh copies it to LICENSES), with an index of each package's licence and source.
#
# Usage: collect-licenses.sh
set -e

DEPS_DIR=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$DEPS_DIR/../../../.." && pwd)
L=${DEPS_ROOT:-$SRC/build-dos-deps}
OUT=$L/prefix/licenses
rm -rf "$OUT"
mkdir -p "$OUT"
INDEX=$OUT/INDEX.TXT
{
  echo "Libraries linked into this ScummVM build, and CWSDPMI.EXE shipped with it, their licences and where they come from."
  echo "The licence texts are in the folders next to this file. ScummVM itself is GPL-3.0-or-later (COPYING)."
  echo "For the GPL-licensed libraries the corresponding source is the package named below."
  echo
} > "$INDEX"

grep -v '^[[:space:]]*#' "$DEPS_DIR/sources.conf" | grep . | while read -r name licence file sum url; do
  [ -d "$L/src/$name" ] || { echo "error: $L/src/$name is missing; run fetch-sources.sh" >&2; exit 1; }
  dest=$OUT/$(echo "$name" | tr -c 'A-Za-z0-9\n' '_')
  mkdir -p "$dest"
  found=0
  for f in "$L/src/$name"/COPYING* "$L/src/$name"/LICENSE* "$L/src/$name"/LICENCE* "$L/src/$name"/COPYRIGHT* \
           "$L/src/$name"/docs/LICENSE* "$L/src/$name"/docs/FTL* "$L/src/$name"/docs/GPLv2* \
           "$L/src/$name"/inc/copying.* "$L/src/$name"/bin/cwsdpmi.doc; do
    [ -f "$f" ] && cp "$f" "$dest/" && found=1
  done
  if [ $found = 0 ] && [ "$name" = jpeg ] && [ -f "$L/src/$name/README" ]; then
    cp "$L/src/$name/README" "$dest/README"; found=1   # the IJG terms are in its README
  fi
  [ $found = 1 ] || echo "warning: no licence file found for $name" >&2
  printf '%-26s %-20s %s\n' "$name" "$licence" "$url" >> "$INDEX"
done

# notice_block <file> <text>: the comment block of <file> that holds <text> (a copyright notice), as it stands
notice_block() {
  awk -v text="$2" '{ lines[NR] = $0 } !found && index($0, text) { found = NR }
    END {
      if (!found) exit 1
      first = found; while (first > 1 && lines[first] !~ /\/\*/) first--
      last = found; while (last < NR && lines[last] !~ /\*\//) last++
      for (line = first; line <= last; line++) print lines[line]
    }' "$1"
}

# Watt-32 has no license file of its own: its terms are in the files. Ship the WATTCP terms (copyrigh.h, for the files
# that include it) and the other notices of the files linked into the program, and say what is not settled. make-dist.sh
# leaves all of it out of a build without the local web server (DOS_NO_NETWORK=1, the default).
if grep -q '^Watt-32-master ' "$DEPS_DIR/sources.conf"; then
  WATT_SRC=$L/src/Watt-32-master/src
  WATT_OUT=$OUT/Watt_32_master
  cp "$WATT_SRC/copyrigh.h" "$WATT_OUT/copyrigh.h"
  {
    echo "Notices in the Watt-32 source files linked into ScummVM (one file of each kind; the files themselves are the"
    echo "pinned Watt-32 commit named in ../INDEX.TXT). Files that include copyrigh.h are under the WATTCP terms in copyrigh.h."
    for spec in "accept.c:Gisle Vanem" "get_ai.c:WIDE Project" "presaddr.c:Internet Software Consortium" \
                "misc_str.c:Daniel Stenberg" "tftp.c:Gero Kuhlmann" "misc.c:Free Software Foundation" \
                "ip4_frag.c:Quentin Smart" "netaddr.c:Regents of the University of California"; do
      echo
      echo "--- src/${spec%%:*}"
      notice_block "$WATT_SRC/${spec%%:*}" "${spec#*:}" || { echo "error: no notice in src/${spec%%:*}" >&2; exit 1; }
    done
  } > "$WATT_OUT/NOTICES.TXT"
  {
    echo
    echo "Watt-32 (the TCP/IP stack of the local web server) is only in builds made with DOS_NO_NETWORK=0. Its terms:"
    echo "  Gisle Vanem's 4-clause BSD notice (with an advertising clause) on most of its files, Erick Engelke's WATTCP"
    echo "  terms (copyrigh.h) on the original WATTCP files, and the notices in Watt_32_master/NOTICES.TXT. Its license is"
    echo "  not confirmed to be GPLv3-compatible (https://github.com/gvanem/Watt-32/issues/70), so a ScummVM build that"
    echo "  includes it must not be redistributed."
  } >> "$INDEX"
fi

# CWSDPMI's terms (cwsdpmi.doc) ask for this notice when it is redistributed without its source
if grep -q '^cwsdpmi ' "$DEPS_DIR/sources.conf"; then
  {
    echo
    echo "CWSDPMI.EXE is Copyright (C) 1995-2010 Charles W Sandmann, shipped unmodified (terms in cwsdpmi/cwsdpmi.doc)."
    echo "You have the right to receive the source code and binary updates for CWSDPMI, from"
    echo "https://sandmann.dotster.com/cwsdpmi/ (source: csdpmi7s.zip)."
  } >> "$INDEX"
fi
echo "Licences are in $OUT"
