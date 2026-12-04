# Functions used by compare.sh and check.sh. Source it; don't run it.

FA=$HERE/work/fastas
TIMEOUT=${TIMEOUT:-1800}

# The caller's locale, so that it can be put back after a case run with LC_ALL=C.
SAVED_LC_ALL_SET=${LC_ALL+x}
SAVED_LC_ALL=${LC_ALL-}
restore_locale() {
   if [ -n "$SAVED_LC_ALL_SET" ]; then export LC_ALL=$SAVED_LC_ALL; else unset LC_ALL; fi
}

# case_args TEXT: puts the arguments of a case into the array ARGS
case_args() {
   ARGS=()
   eval "ARGS=($1)"
}

# run_case DIR COMMAND...: runs a command in DIR/run, which is empty apart from an
# empty directory "sub". Writes DIR/stdout, DIR/stderr, DIR/exit and DIR/time.
# Temporary files of the original go in DIR/tmp.
run_case() {
   local dir=$1
   shift
   rm -rf "$dir"
   mkdir -p "$dir/run/sub" "$dir/tmp"
   local start end
   start=$(date +%s.%N)
   ( cd "$dir/run" && NUCPRED_WORK_DIR="$dir/tmp" timeout "$TIMEOUT" "$@" > "$dir/stdout" 2> "$dir/stderr" )
   echo $? > "$dir/exit"
   end=$(date +%s.%N)
   awk -v a="$start" -v b="$end" 'BEGIN { printf "%.2f\n", b - a }' > "$dir/time"

   # Without -p the files are named after the process id.
   local f
   for f in "$dir"/run/*; do
      if [[ "$(basename "$f")" =~ ^[0-9]+\.(tab|gxp)$ ]]; then
         mv "$f" "$dir/run/PID.${BASH_REMATCH[1]}"
      fi
   done
   # The original leaves these behind when it stops with an error. The C++ version
   # doesn't make them.
   find "$dir/run" \( -name '*.chr' -o -name '*_start.txt' \) -delete
}

# check_error DIR: true if the run in DIR stopped with an error and wrote nothing
check_error() {
   local dir=$1
   [ "$(cat "$dir/exit")" = 1 ] || { echo "exit code $(cat "$dir/exit"), not 1"; return 1; }
   tail -n 1 "$dir/stderr" | grep -q '^Error: ' || { echo "no error message"; return 1; }
   [ ! -s "$dir/stdout" ] || { echo "it wrote to stdout"; return 1; }
   [ -z "$(find "$dir/run" -type f)" ] || { echo "it wrote files"; return 1; }
}

# checksums DIR NAME KIND: SHA-256 checksums of what the run in DIR wrote, with the
# file names starting NAME/. stderr is left out for KIND "stderr".
checksums() {
   local dir=$1 name=$2 kind=$3
   (
      cd "$dir" || exit 1
      sha256sum stdout exit
      [ "$kind" = stderr ] || sha256sum stderr
      find run -type f -print0 | LC_ALL=C sort -z | xargs -0 -r sha256sum
   ) | sed "s|^\([0-9a-f]*\)  |\1  $name/|"
}
