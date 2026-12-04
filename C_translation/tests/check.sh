#!/usr/bin/env bash
#
# Runs the C++ version on the cases in tests/cases.txt and compares what it writes
# with tests/expected.sha256. compare.sh made that file from the output of the
# original Perl version, so this checks the C++ version against the original
# without needing the original or map_learn_static.
#
# Usage: tests/check.sh
#
# PROG is the program to test (default: the one the Makefile builds). The locale
# cases are skipped (see cases.txt). Output goes in tests/work/check.

set -uo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
WORK=$HERE/work
RUNS=$WORK/check
PROG=${PROG:-$(make -s --no-print-directory -C "$ROOT" print-program)}
EXPECTED=$HERE/expected.sha256

die() { echo "check.sh: error: $*" >&2; exit 1; }

[ -x "$PROG" ] || die "$PROG is missing. Run make first."
[ -f "$EXPECTED" ] || die "$EXPECTED is missing. Make it with tests/compare.sh."
"$HERE/make_fastas.sh" || die "could not make the test FASTA files"
. "$HERE/common.sh"
# expected.sha256 was made with LC_ALL=C.
export LC_ALL=C

rm -rf "$RUNS"
mkdir -p "$RUNS"
pass=0
fail=0
failed=()
while read -r name kind args; do
   [[ -z "$name" || "$name" == \#* ]] && continue
   case_args "$args" || die "bad arguments in case $name"
   dir=$RUNS/$name
   case $kind in
      same|stderr)
         run_case "$dir" "$PROG" "${ARGS[@]}"
         expected=$(grep -F "  $name/" "$EXPECTED")
         [ -n "$expected" ] || die "no checksums for case $name in $EXPECTED"
         if [ "$(checksums "$dir" "$name" "$kind")" = "$expected" ]; then
            pass=$((pass + 1))
         else
            echo "FAIL $name:"
            diff <(echo "$expected") <(checksums "$dir" "$name" "$kind") | sed -n 's/^> [0-9a-f]*  /   differs: /p'
            fail=$((fail + 1))
            failed+=("$name")
         fi
         ;;
      cpp_only)
         run_case "$dir" "$PROG" "${ARGS[@]}"
         if why=$(check_error "$dir"); then
            pass=$((pass + 1))
         else
            echo "FAIL $name: $why"
            fail=$((fail + 1))
            failed+=("$name")
         fi
         ;;
      locale) ;;
      *) die "unknown kind '$kind' in case $name" ;;
   esac
done < "$HERE/cases.txt"

echo "$pass passed, $fail failed"
if [ $fail -gt 0 ]; then
   echo "Failed: ${failed[*]}"
   echo "The outputs are in $RUNS/<case>."
   exit 1
fi
