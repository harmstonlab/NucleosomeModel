#!/usr/bin/env bash
#
# Makes a private copy of the original Perl pipeline in tests/work/orig, set up the way
# "make install" would do it, so the tests can run it without changing the checkout.
#
# Usage: tests/setup_reference.sh [ORIG_DIR]
#
# ORIG_DIR is the original NucleosomeModel checkout (default: the directory above
# C_translation). It needs nucleosome_prediction.pl, lib/, bin/map_learn_static, models/ and
# templates/. Set PERL to choose the perl that runs the scripts (default /usr/bin/perl, or the
# first perl in PATH if there isn't one).

set -euo pipefail

die() { echo "setup_reference.sh: error: $*" >&2; exit 1; }

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ORIG_DIR=${1:-${ORIG_DIR:-$HERE/../..}}
[ -d "$ORIG_DIR" ] || die "can't find the original checkout '$ORIG_DIR'"
ORIG_DIR=$(cd "$ORIG_DIR" && pwd)
DEST=$HERE/work/orig

if [ -z "${PERL:-}" ]; then
   if [ -x /usr/bin/perl ]; then PERL=/usr/bin/perl; else PERL=$(command -v perl) || die "no perl found"; fi
fi

for f in nucleosome_prediction.pl lib/load_args.pl lib/gxw2stats.pl bin/map_learn_static \
         models/nucleosome_model_1208.gxw models/uniform.gxw templates/runs_weight_matrices_stats.map; do
   [ -f "$ORIG_DIR/$f" ] || die "$ORIG_DIR/$f is missing"
done

# The scripts put paths into shell commands without quoting them.
[[ "$DEST" =~ ^[A-Za-z0-9_./+-]+$ ]] || die "the path '$DEST' has characters the scripts can't handle"
[[ "$PERL" =~ ^[A-Za-z0-9_./+-]+$ ]] || die "the perl path '$PERL' has characters the scripts can't handle"

# "make install" replaces EXE_BASE_DIR in the scripts. If it has been run in ORIG_DIR, the
# scripts contain a path instead, so find out which string to replace.
BASE=$(sed -n 's|^require "\(.*\)/lib/load_args.pl";.*|\1|p' "$ORIG_DIR/nucleosome_prediction.pl" | head -n 1)
[ -n "$BASE" ] || die "can't find the install path in $ORIG_DIR/nucleosome_prediction.pl"

rm -rf "$DEST"
mkdir -p "$DEST/lib" "$DEST/bin"

for src in "$ORIG_DIR/nucleosome_prediction.pl" "$ORIG_DIR"/lib/*.pl; do
   rel=${src#"$ORIG_DIR"/}
   BASE="$BASE" DEST="$DEST" SHEBANG="#!$PERL" "$PERL" -pe '
      s/\Q$ENV{BASE}\E/$ENV{DEST}/g;
      s/\A#![^\n]*perl[^\n]*/$ENV{SHEBANG}/ if $. == 1;
   ' "$src" > "$DEST/$rel"
   chmod 755 "$DEST/$rel"
done

for src in "$ORIG_DIR"/lib/*.so*; do
   ln -s "$src" "$DEST/lib/"
done
ln -s "$ORIG_DIR/models" "$DEST/models"
ln -s "$ORIG_DIR/templates" "$DEST/templates"

# map_learn_static isn't executable in a fresh checkout, so use an executable copy.
cp "$ORIG_DIR/bin/map_learn_static" "$DEST/bin/map_learn_static"
chmod 755 "$DEST/bin/map_learn_static"

echo "$PERL" > "$DEST/PERL"
echo "Reference copy of $ORIG_DIR made in $DEST (perl: $PERL)"
