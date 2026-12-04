#!/usr/bin/env bash
#
# Makes the FASTA files for the tests in tests/work/fastas. They are made from
# tests/input.fa (the example file from the original repo), except long.fa and
# regions.fa, which are random sequences. The random sequences come from a fixed
# seed, so the files are the same every time and on every system.

set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OUT=$HERE/work/fastas

mkdir -p "$OUT"
cd "$OUT"

# The sequence of input.fa on one line.
SEQ=$(grep -v '^>' "$HERE/input.fa" | tr -d '\n')

# part START LENGTH: a piece of SEQ, START counted from 0
part() { printf '%s' "${SEQ:$1:$2}"; }

# random SEED LENGTH: random bases from a Park-Miller generator
random() {
   awk -v x="$1" -v n="$2" 'BEGIN {
      for (i = 0; i < n; i++) { x = (x * 16807) % 2147483647; printf "%s", substr("ACGT", x % 4 + 1, 1) }
   }'
}

# regions SEED COUNT: COUNT random sequences of 5,050 to 5,549 bp called region_1,
# region_2 and so on, in lines of 60 bases. They are made to look a little like
# genomic DNA. Each has its own GC content (30 to 55%), and they have poly(A) and
# poly(T) runs, stretches with A or T at two places and G or C at two others in
# every 10 bp (which nucleosomes favour), and lower case stretches (like
# soft-masked repeats).
regions() {
   awk -v x="$1" -v count="$2" '
      function rnd(n) { x = (x * 16807) % 2147483647; return x % n }
      # One base, G or C with a chance of gc percent
      function base(gc) {
         if (rnd(100) < gc) return substr("GC", rnd(2) + 1, 1)
         return substr("AT", rnd(2) + 1, 1)
      }
      function put(b) { c[++len] = b }
      BEGIN {
         for (r = 1; r <= count; r++) {
            want = 5050 + rnd(500)
            gc = 30 + 5 * (r % 6)
            len = 0
            while (len < want) {
               k = rnd(1000)
               if (k < 3) {
                  # A poly(A) or poly(T) run of 8 to 25 bases
                  b = rnd(2) ? "A" : "T"
                  n = 8 + rnd(18)
                  for (i = 0; i < n; i++) put(b)
               } else if (k < 4) {
                  # 100 to 199 bases with a 10 bp period
                  n = 100 + rnd(100)
                  for (i = 0; i < n; i++) {
                     p = i % 10
                     if (p < 2) put(base(0))
                     else if (p == 5 || p == 6) put(base(100))
                     else put(base(gc))
                  }
               } else {
                  put(base(gc))
               }
            }
            len = want
            # Two or three lower case stretches of 100 to 399 bases
            m = 2 + rnd(2)
            for (j = 0; j < m; j++) {
               a = rnd(len - 400)
               n = 100 + rnd(300)
               for (i = a + 1; i <= a + n; i++) c[i] = tolower(c[i])
            }
            print ">region_" r
            line = ""
            for (i = 1; i <= len; i++) {
               line = line c[i]
               if (i % 60 == 0 || i == len) { print line; line = "" }
            }
         }
      }'
}

cp "$HERE/input.fa" input.fa

# Several sequences, not in alphabetical order, wrapped at different widths, in
# lower and mixed case.
{
   echo ">seq_b"; part 0 400 | fold -w 60; echo
   echo ">Seq_A"; part 300 500 | tr ACGT acgt | fold -w 70; echo
   echo ">seq_c"; part 100 900 | tr AC ac | fold -w 80; echo
} > multi.fa

# Blank lines, lines of white space, spaces around ">" and in sequence lines.
{
   echo
   echo "   >  spaced name  "
   part 0 200 | sed 's/.\{10\}/& /g'; echo
   echo
   echo "      "
   printf '\t\n'
   part 200 300; echo
   echo "> second"
   part 500 300; echo
} > blank.fa

# Sequences shorter than a nucleosome (147 bp) between longer ones.
{
   echo ">long1"; part 0 400; echo
   echo ">short"; part 400 100; echo
   echo ">exact147"; part 500 147; echo
   echo ">len146"; part 650 146; echo
   echo ">long2"; part 700 300; echo
} > short.fa
{
   echo ">a"; part 0 100; echo
   echo ">b"; part 100 146; echo
} > allshort.fa

# Characters other than A, C, G and T.
{ echo ">n"; part 0 100; printf 'N'; part 100 200; echo; } > illegal_n.fa
{ printf '>crlf\r\n'; part 0 300 | fold -w 60 | sed 's/$/\r/'; } > crlf.fa

# Windows line ends only on the header lines: the names end with "\r".
{ printf '>crlf_name\r\n'; part 0 300; echo; printf '>second\r\n'; part 300 300; echo; } > crlf_names.fa

# No sequences.
: > empty.fa
printf '>a\n>b\n' > headers.fa

# Names with spaces and other characters. In raw binding mode sort uses the first
# word of the name as its first key and the second word as its second key.
{
   echo ">chr 10 x"; part 0 300; echo
   echo ">chr"; part 100 400; echo
   echo ">chr 2"; part 200 250; echo
   echo ">chr 200 mid"; part 300 200; echo
   echo ">chr 1 b"; part 400 200; echo
   echo ">TRAIL  "; part 500 200; echo
   echo ">semi;colon \"q\" it's &amp <lt>"; part 600 200; echo
   printf '>\303\274n\303\257\n'; part 700 200; echo
   echo ">>double"; part 800 200; echo
} > names.fa

# Names that start with "#", which cut.pl copies whole.
{
   echo ">#hash name"; part 0 300; echo
   echo ">plain"; part 300 300; echo
   printf '>\v#vt\n'; part 600 200; echo
} > hash.fa

# The same name more than once ("dup" and "DUP" are the same after upper-casing).
{
   echo ">dup"; part 0 300; echo
   echo ">other"; part 300 200; echo
   echo ">dup"; part 500 250; echo
   echo ">DUP"; part 750 200; echo
} > dup.fa

# Sequences without a name.
{ part 0 300; echo; } > noname.fa
{ echo ">first"; part 0 300; echo; echo ">"; part 300 300; echo; } > noname_last.fa
{ echo ">first"; part 0 300; echo; echo ">"; part 300 300; echo; echo ">third"; part 600 300; echo; } > noname_mid.fa

# A tab in the name splits it, so the sequence is the text after the tab.
{
   echo ">first"; part 0 300; echo
   printf '>\tACGT\n'; part 300 300; echo
   echo ">third"; part 600 300; echo
} > tabname.fa
{
   echo ">first"; part 0 300; echo
   printf '>\t'; part 300 200; echo; part 500 100; echo
   echo ">third"; part 600 300; echo
} > tabname_long.fa

# A tab in a sequence line: the sequence ends there.
{ echo ">x"; part 0 200; printf '\t'; part 200 100; echo; echo ">y"; part 300 300; echo; } > tabseq.fa

# A sequence line that starts with a tab leaves the sequence empty. map_learn_static
# hangs on it, wherever it is in the file. In emptyseq_late.fa it comes after a
# sequence without a name, where the output stops, and it still hangs.
{ echo ">x"; printf '\t'; part 0 200; echo; } > emptyseq.fa
{
   echo ">first"; part 0 300; echo
   printf '>\tACGT\n'; part 300 200; echo
   echo ">x"; printf '\t'; part 500 200; echo
} > emptyseq_late.fa

# A long sequence with spaces in its name.
{
   echo ">chr 2 long one"; random 12345 30000 | fold -w 60; echo
   echo ">chr2"; random 777 5000 | fold -w 60; echo
} > long.fa

# 20 random sequences of about 5 kb. In raw binding mode they are sorted by name
# as text, so REGION_10 to REGION_19 come before REGION_2.
regions 20250 20 > regions.fa
