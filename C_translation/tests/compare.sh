#!/usr/bin/env bash
#
# Runs the cases in tests/cases.txt with the original Perl version and with the C++
# version, and compares stdout, stderr, the exit codes and the files they write.
#
# Usage: tests/compare.sh [PATTERN]
#
#   PATTERN   only run the cases whose names match this regular expression (grep -E)
#
# PROG is the C++ program to test (default: the one the Makefile builds).
# ORIG_DIR is the original checkout (default: the directory above C_translation).
# A copy of it is set up in tests/work/orig first (see setup_reference.sh). All
# output goes in tests/work/runs. If every case passes and no PATTERN was given,
# tests/expected.sha256 is written from the original's output, for make check.

set -uo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
WORK=$HERE/work
RUNS=$WORK/runs
PROG=${PROG:-$(make -s --no-print-directory -C "$ROOT" print-program)}
ORIG_DIR=${ORIG_DIR:-$ROOT/..}
PATTERN=${1:-}
TIMEOUT=${TIMEOUT:-1800}

die() { echo "compare.sh: error: $*" >&2; exit 1; }

[ -x "$PROG" ] || die "$PROG is missing. Run make first."
"$HERE/setup_reference.sh" "$ORIG_DIR" > /dev/null || die "could not set up the original in tests/work/orig"
PERL=$(cat "$WORK/orig/PERL")
"$HERE/make_fastas.sh" || die "could not make the test FASTA files"
. "$HERE/common.sh"

# run_perl DIR ARGS...
run_perl() { local dir=$1; shift; run_case "$dir" "$PERL" "$WORK/orig/nucleosome_prediction.pl" "$@"; }
# run_cpp DIR ARGS...
run_cpp() { local dir=$1; shift; run_case "$dir" "$PROG" "$@"; }

# same_output DIR1 DIR2 KIND: prints what differs between two runs
same_output() {
   local a=$1 b=$2 kind=$3 ok=0
   cmp -s "$a/exit" "$b/exit" || { echo "      exit code: $(cat "$a/exit") (original), $(cat "$b/exit") (C++)"; ok=1; }
   cmp -s "$a/stdout" "$b/stdout" || { echo "      stdout differs"; ok=1; }
   if [ "$kind" != stderr ]; then
      cmp -s "$a/stderr" "$b/stderr" || { echo "      stderr differs"; ok=1; }
   fi
   local d
   d=$(diff -r "$a/run" "$b/run" 2>&1 | grep -E '^(Only in|Binary files|diff )' | sed 's/^/      /')
   [ -z "$d" ] || { echo "$d"; ok=1; }
   return $ok
}

rm -rf "$RUNS"
mkdir -p "$RUNS"
pass=0
fail=0
failed=()
while read -r name kind args; do
   [[ -z "$name" || "$name" == \#* ]] && continue
   [ -n "$PATTERN" ] && ! grep -Eq -- "$PATTERN" <<<"$name" && continue
   case_args "$args" || die "bad arguments in case $name"

   case $kind in
      same|stderr) export LC_ALL=C ;;
      locale) restore_locale ;;
      cpp_only) export LC_ALL=C ;;
      *) die "unknown kind '$kind' in case $name" ;;
   esac

   dir=$RUNS/$name
   if [ "$kind" = cpp_only ]; then
      run_cpp "$dir/cpp" "${ARGS[@]}"
      if why=$(check_error "$dir/cpp"); then
         echo "PASS $name (error as expected: $(tail -n 1 "$dir/cpp/stderr"))"
         pass=$((pass + 1))
      else
         echo "FAIL $name: $why"
         fail=$((fail + 1))
         failed+=("$name")
      fi
      continue
   fi

   run_perl "$dir/orig" "${ARGS[@]}"
   run_cpp "$dir/cpp" "${ARGS[@]}"
   times="original $(cat "$dir/orig/time") s, C++ $(cat "$dir/cpp/time") s"
   if [ "$(cat "$dir/orig/exit")" = 124 ]; then
      echo "FAIL $name: the original took more than $TIMEOUT s"
      fail=$((fail + 1))
      failed+=("$name")
   elif diffs=$(same_output "$dir/orig" "$dir/cpp" "$kind"); then
      echo "PASS $name ($times)"
      pass=$((pass + 1))
   else
      echo "FAIL $name ($times)"
      echo "$diffs"
      fail=$((fail + 1))
      failed+=("$name")
   fi
done < "$HERE/cases.txt"
restore_locale

echo
echo "$pass passed, $fail failed"
if [ $fail -gt 0 ]; then
   echo "Failed: ${failed[*]}"
   echo "The outputs are in $RUNS/<case>/orig and $RUNS/<case>/cpp."
   exit 1
fi

if [ -z "$PATTERN" ]; then
   # Checksums of the original's output for make check. The locale cases are
   # left out.
   while read -r name kind args; do
      [[ -z "$name" || "$name" == \#* ]] && continue
      case $kind in same|stderr) checksums "$RUNS/$name/orig" "$name" "$kind" ;; esac
   done < "$HERE/cases.txt" > "$HERE/expected.sha256"
   echo "Wrote tests/expected.sha256"
fi
