#!/bin/sh
# Check that the notes describe what the port does now: the developer notes (README.md) cover the keyboard layouts,
# tracker music, CD audio and the plug-ins, the user readme ships, the tests README lists every runtime test and every
# unit suite there is, and the library notes cover libopenmpt.
# Prints "DOCS OK".
. "$(dirname "$0")/common.sh"

DOSDIR=$SRC/backends/platform/dos
NOTES=$DOSDIR/README.md
USER_README=$DOSDIR/readme.txt
README=$DOSDIR/tests/README.md
LIBS=$DOSDIR/deps/README.md
FAILED=0

fail() {
  echo "DOCS FAILED: $1"
  FAILED=1
}

has() { # <file> <text>
  grep -q -F -- "$2" "$1" || fail "$(basename "$1") lacks: $2"
}

[ -f "$NOTES" ] || fail "no README.md"
[ -f "$README" ] || fail "no tests/README.md"
[ -f "$LIBS" ] || fail "no $LIBS"
[ -f "$USER_README" ] || fail "no readme.txt"
[ -f "$USER_README.in" ] || fail "no readme.txt.in"

# What the notes say now
for text in "KEYB" "libopenmpt 0.8.9" "MSCDEX" "tests/README.md" "universaltracker.cpp" "OPENMPT.DXE" \
    "check-openmpt-dxe.sh" "DOS_STATIC=1" "dxe-link.sh" "dxe-exports.sh" "isAllDetectionLoaded" "PLUGIN_NAME_MAX" \
    "check-plugin-ram.sh" "110 MB" "32 MB" "SCUMMVM_DOS_PLUGINTEST" "Rebuilding after a change" "FORCE_CONFIGURE"; do
  has "$NOTES" "$text"
done
[ -z "$LIBS" ] || has "$LIBS" "libopenmpt"
[ -z "$LIBS" ] || has "$LIBS" "libopenmpt.pc"
has "$DOSDIR/configure-dos.sh" "DOS_NO_OPENMPT"
has "$DOSDIR/configure-dos.sh" "DOS_STATIC"

# Networking (Watt-32) is opt-in until its license is confirmed GPLv3-compatible, and the notes say how to turn it on
has "$DOSDIR/configure-dos.sh" 'DOS_NO_NETWORK=${DOS_NO_NETWORK:-1}'
has "$NOTES" "DOS_NO_NETWORK=0"
has "$SRC/doc/docportal/other_platforms/dos.rst" "DOS_NO_NETWORK=0"
# Watt-32's terms are shipped only with it, and say they are not settled; CWSDPMI's source is named in the readme
has "$DOSDIR/deps/collect-licenses.sh" "issues/70"
has "$DOSDIR/make-dist.sh" "Watt_32_master"
has "$USER_README" "sandmann.dotster.com/cwsdpmi"

# The user readme is shipped, and is the template with the version filled in
has "$DOSDIR/dos.mk" "DIST_FILES_PLATFORM"
grep -q "backends/platform/dos/readme.txt" "$SRC/devtools/update-version.pl" || fail "devtools/update-version.pl does not list readme.txt"
[ "$(sed 1d "$USER_README.in")" = "$(sed 1d "$USER_README")" ] || fail "readme.txt is not readme.txt.in (run devtools/update-version.pl)"

# The README lists every runtime test case of run-dos-test.sh and every unit suite
for name in $(sed -n 's/^  \([a-z]*\))$/\1/p' "$DOSDIR/tests/run-dos-test.sh"); do
  grep -q -F -- "| \`$name\` |" "$README" || fail "tests/README.md does not list the runtime test '$name'"
done
for suite in $(sed -n 's/^class \(Dos[A-Za-z]*TestSuite\).*/\1/p' "$SRC"/test/backends/dos/*.h); do
  grep -q -F -- "$suite" "$README" || fail "tests/README.md does not list the suite $suite"
done

# Every "run-dos-test.sh <name>" the notes name is a test run-dos-test.sh has
CASES=" $(sed -n 's/^  \([a-z0-9|]*\))$/\1/p' "$DOSDIR/tests/run-dos-test.sh" | tr '|\n' '  ') "
for name in $(cat "$NOTES" "$README" | grep -o 'run-dos-test\.sh [a-z0-9]*' | sed 's/.* //' | sort -u); do
  case "$CASES" in
    *" $name "*) ;;
    *) fail "the notes name a runtime test that does not exist: run-dos-test.sh $name" ;;
  esac
done

# Every script in tests/ is mentioned somewhere in its README
for script in "$DOSDIR"/tests/*.sh; do
  base=$(basename "$script")
  [ "$base" = common.sh ] && continue
  grep -q -F -- "$base" "$README" || fail "tests/README.md does not mention $base"
done

[ "$FAILED" -eq 0 ] && echo "DOCS OK"
[ "$FAILED" -eq 0 ]
