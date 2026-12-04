## C translation of nucleosome_prediction.pl

This is a translation of `nucleosome_prediction.pl` into C++. It takes the same options and gives the same output, byte for byte: the same `.tab` and `.gxp` files, the same text on stdout and stderr and the same exit codes (apart from the differences listed below).

It doesn't need `map_learn_static`, the libraries in `lib/`, the Perl scripts or the model files. The two models (`nucleosome_model_1208.gxw` and `uniform.gxw`) are built into the program. It is also much faster. On 15,529 sequences of 5,050 bp or more (79 million bases), the Perl version took about 80 minutes and the C translation about 1 minute 45 seconds, using about 160 MB of memory. On the 20 random sequences of about 5 kb in the tests (`regions.fa`), it takes 0.4 s where the Perl version takes 8 s.

### Building

Run `make` in this directory. This builds `dist/nucleosome_prediction-c-<version>-<os>-<cpu>`, for example `dist/nucleosome_prediction-c-1.0.0-el10-x86_64` on Rocky Linux 10. The name follows the one `make standalone` gives the packaged Perl version (`dist/nucleosome_prediction-perl-1.0.0-el10-x86_64` in the directory above), with `c` for the C translation:

- The version number comes from `../VERSION`. If you build outside the repo, give it with `make VERSION=1.0.0`.
- The OS part is `el10` for RHEL, Rocky and AlmaLinux 10. On other distributions it is their name and version, e.g. `ubuntu24.04`. `os_tag.sh` works it out.
- The CPU part comes from `uname -m`.

It needs `g++` with C++17 (set `CXX` to use another compiler). It was built and tested on Rocky Linux 10.2 (x86_64, glibc 2.39) with GCC 14.2 and with GCC 14.3. Both gave the same output.

If the compiler has a static libstdc++ (`libstdc++.a`), libstdc++ and libgcc are linked into the program, so it only needs the C library. You can then copy the program to another Linux system with the same or a newer glibc. Built on Rocky Linux 10, it needs glibc 2.38 or newer. The system GCC on Rocky Linux only has `libstdc++.a` if the `libstdc++-static` package is installed. Without it, the program needs `libstdc++.so.6` from the same or a newer GCC when it runs. As it doesn't use `map_learn_static`, it can also be built on other types of CPU (e.g. ARM).

`make clean` removes `build/` and `dist/`.

You can also run these from the directory above, which has the Perl version: `make C` there runs `make` here, and `make C-check`, `make C-compare` and `make C-clean` run `make check`, `make compare` and `make clean`. `make both` there builds the packaged Perl version and the C translation.

### Usage

The options are the same as for `nucleosome_prediction.pl`, for example:

`dist/nucleosome_prediction-c-1.0.0-el10-x86_64 -t title -s input.fa -c 0.03 -temp 1 -tab -p out`

`--help` prints the same help text as the Perl script.

### Running the tests

`make check` runs the C translation on the test cases and compares what it writes with checksums of what the Perl version wrote (`tests/expected.sha256`). So it checks the output without needing the Perl version. It takes a few seconds.

`make compare` runs both the Perl version and the C translation on every test case and compares what they write. If they all match, it writes `tests/expected.sha256` again. It takes about 6 minutes, nearly all of it in the Perl version. It needs the original checkout. Set `ORIG_DIR` if it isn't the directory above this one:

`make compare ORIG_DIR=/path/to/NucleosomeModel`

To run only some of the cases, give a regular expression for their names, for example `tests/compare.sh raw` or `ORIG_DIR=/path/to/NucleosomeModel tests/compare.sh '^occ_c'`. This doesn't write `tests/expected.sha256`.

`ORIG_DIR` must have `nucleosome_prediction.pl`, `lib/` (with the Perl scripts and the `.so` files, including `libstdc++.so.5`), `bin/map_learn_static`, `models/` and `templates/`. `make install` doesn't need to have been run there. The tests make a private copy in `tests/work/orig`, set up the way `make install` would do it, and don't change anything in `ORIG_DIR`. They run the Perl scripts with `/usr/bin/perl` (set `PERL` to use another one). The copy is made again each time, so to use a different checkout just change `ORIG_DIR`.

Everything the tests write goes in `tests/work`, which git ignores:

- `tests/work/fastas`: the test FASTA files, made by `tests/make_fastas.sh` (see below).
- `tests/work/runs/<case>/orig` and `tests/work/runs/<case>/cpp`: the output of each case from `make compare`, from the Perl version and from the C translation.
- `tests/work/check/<case>`: the output of each case from `make check`.

### What the tests check

A test case is one run of the program: a FASTA file and a set of options. There are 113 cases, listed in `tests/cases.txt`, one per line: a name, a kind and the options.

`make compare` runs each case twice, each time in a new empty directory: once with the Perl version and once with the C translation. Then it compares:

- the exit codes,
- everything written to stdout and to stderr,
- every file written, and their names (the `.tab` and `.gxp` files).

These must be the same, byte for byte. What is compared depends a little on the kind of case:

- `same` (95 cases): everything must be the same.
- `stderr` (5 cases): everything but stderr must be the same. These are errors that the C translation words differently (see "Differences from the original").
- `locale` (3 cases): like `same`, but run in your own locale. All the other cases run with `LC_ALL=C`. Raw binding output is sorted, and the order can depend on the locale, so these cases are left out of `make check`.
- `cpp_only` (10 cases): input that makes the Perl version run forever or write garbage, so only the C translation is run. It must stop with exit code 1 and a last line on stderr that starts with "Error:", and it must not write anything else.

`make check` only runs the C translation. For the `same` and `stderr` cases it compares SHA-256 checksums of what it writes with checksums of what the Perl version wrote. `make compare` saved those in `tests/expected.sha256` the last time all the cases matched. The `cpp_only` cases are checked in the same way as in `make compare`.

The cases come in these groups:

| Group | Cases | What they check |
|---|---|---|
| Help | 1 | `--help` prints the same text. |
| Occupancy on `input.fa` | 25 | Output to stdout and to `.tab` and `.gxp` files, including the default file names (the process ID). `-c` from 0.001 to 1,000,000, also written as `1e-3` and `1e6`. `-temp` from 0 to 5. Some mixes of the two. The options of the README example, and the options that made the example files in the repo (`occ_output.tab` and `occ_output.gxp`). |
| Raw binding on `input.fa` | 9 | The same for `-raw_binding`, with several values of `-c` and `-temp`, and the options that made `raw_output.tab` and `raw_output.gxp`. |
| Titles, prefixes and options | 18 | Titles with spaces, `&`, `<`, `>`, quotes, a tab or a new line, and an empty title. Option values that start with `-`, have spaces or quotes in them, or aren't 1 (`-tab yes`, `-tab 1.0`). A `-p` prefix with a space or a directory in it. |
| Errors | 10 | No title, no sequence file, a file that doesn't exist or is a directory, a negative `-c` or `-temp`, an `N` in a sequence, Windows line ends, an empty file and a file with headers but no sequences. |
| FASTA edge cases | 31 | Occupancy and raw binding on the edge case files listed below. |
| Random sequences | 6 | Occupancy and raw binding on `long.fa` and `regions.fa`. One case uses `-c 10 -temp 2`, which puts many nucleosomes into the coverage track of the gxp file. |
| Locale | 3 | Raw binding on `names.fa`, `dup.fa` and `long.fa` in your own locale. |
| Input the Perl version can't handle | 10 | `-c 0`, `-c abc`, `-c 1e-400`, `-c 1e400`, `-temp abc`, sequences with no bases, and an output file that can't be written. |

The FASTA files are made by `tests/make_fastas.sh` each time the tests run:

| File | What is in it |
|---|---|
| `input.fa` | The example from the original repo (a copy is in `tests/`): one sequence of 1,001 bp. |
| `multi.fa` | Three sequences, not in alphabetical order, wrapped at different widths, in lower and mixed case. |
| `blank.fa` | Blank lines, lines of white space, and spaces around `>` and in sequence lines. |
| `short.fa`, `allshort.fa` | Sequences shorter than a nucleosome (147 bp) between longer ones, one of exactly 147 bp, and a file with only short ones. |
| `illegal_n.fa`, `crlf.fa` | An `N`, and Windows line ends. Both give an error. |
| `crlf_names.fa` | Windows line ends on the header lines only, so the names end with a carriage return. |
| `empty.fa`, `headers.fa` | No sequences: an empty file, and one with header lines only. |
| `names.fa` | Names with spaces, numbers that sort differently as text, `;`, quotes, `&`, `<`, `>`, non-ASCII letters and a second `>`. |
| `hash.fa` | Names that start with `#`. |
| `dup.fa` | The same name twice, and once more in upper case. |
| `noname.fa`, `noname_last.fa`, `noname_mid.fa` | Sequences without a name: with no header line, at the end of the file and in the middle. |
| `tabname.fa`, `tabname_long.fa`, `tabseq.fa` | Tabs in header lines and in a sequence line. |
| `emptyseq.fa`, `emptyseq_late.fa` | A sequence with no bases (a sequence line that starts with a tab), on its own and after a sequence without a name. |
| `long.fa` | A random sequence of 30 kb with spaces in its name, and one of 5 kb. |
| `regions.fa` | 20 random sequences of 5,050 to 5,549 bp, made to look a little like genomic DNA. Each has its own GC content, and they have poly(A) and poly(T) runs, stretches with a 10 bp pattern that nucleosomes favour, and lower case stretches. Raw binding output sorts their names as text, so `REGION_10` comes before `REGION_2`. |

All the other files are made from pieces of `input.fa`. The random sequences come from a fixed seed, so the files are the same every time. The tests use no other data.

Two more checks were done by hand. They aren't part of the tests:

- `-debug_precision N` is an extra option that prints the output of the model itself, before any of the Perl steps, with N significant digits. This is the same as the output of the original's `lib/gxw2stats.pl` with `-precision N`. It matched at 17 digits (the full precision of a double) for `input.fa` and for a 30 kb sequence, with several values of `-c` and `-temp`.
- On the 15,529 sequences mentioned at the top, the output for occupancy and for raw binding, with the default options, was the same as the Perl version's. That data isn't part of the repo.

### How it works

`src/predict.cpp` does what `map_learn_static` did. The nucleosome model is a chain of Markov matrices, one for each position from the dyad out to the ends of the 147 bp nucleosome. Each window of 147 bp gets the log ratio of the nucleosome model to its own background model. The raw binding is that score minus the log probability of the window under the uniform model, times the temperature. For occupancy, a forward-backward pass over two states (a nucleosome starting here, or a free base pair) gives the probability that a nucleosome starts at each position. The concentration is the weight of the nucleosome state.

These calculations were worked out from `map_learn_static` itself. It isn't stripped, so the names of its functions can be seen, and the results were checked against its output. The program does the same double precision operations in the same order, so the results are the same to the last bit. The Makefile turns off compiler changes that would alter them (fused multiply-add, fast-math). Both programs use `log()` and `exp()` from the system's C library, so the numbers match when both run on the same system. A different C library could change the last bit of a value, which would very rarely change a printed digit.

`src/pipeline.cpp` and `src/main.cpp` then do what the Perl scripts did with that output (`cut.pl`, `modify_column.pl`, `sort`, `format_number`, the main loop of `nucleosome_prediction.pl`), and `src/gxp.cpp` makes the gxp file (`tab2feature_gxt.pl`, `body.pl`, `lin.pl`, `cut.pl`). `src/perl_compat.cpp` copies how Perl turns strings into numbers and back, and how `load_args.pl` reads options.

The whole FASTA file is read into memory first, as the original checks all of it before it starts. After that the output is written as it is made, so it is never all in memory at once. The exceptions are the gxp file, which is made in memory, and raw binding output for sequences whose names have a space in them or appear more than once, which is sorted in memory one group of names at a time.

### Differences from the original

These are on purpose. They only affect input that the original can't handle.

- `-c 0`, a `-c` value that isn't a number, or one so small or large that it is 0 or infinite as a double: the original never finishes (`gxw2stats.pl` loops forever and fills the disk). The C translation stops with an error.
- `-c` and `-temp` must be numbers. The original reads `-c 0.1abc` as 0.1, and with `-temp abc` it writes lines of the model file into the output. The C translation stops with an error for both.
- A sequence with no bases, which you get when a sequence line starts with a tab: `map_learn_static` hangs, wherever the sequence is in the file. The C translation stops with an error.
- If an output file can't be written (for example `-p nodir/out` where `nodir` doesn't exist), the original carries on without it. The C translation stops with an error.
- When there is no output, the original says "Error: No output from map_learn_static. Either the file has no sequences in it, or map_learn_static failed to run." The C translation says why instead: there are no sequences, the first sequence has no name (occupancy), or all sequences are shorter than 147 bp (raw binding).
- If the sequence file is a directory or can't be read, the error message is different.
- The original puts the sequence file name and the `-p` prefix into shell commands without quotes, so names with spaces or characters like `;`, `*` or `$` break it. The C translation handles them.
- The C translation makes no temporary files. The original writes several in the current directory (or in `NUCPRED_WORK_DIR`), including `<prefix>.chr` and `<prefix>_start.txt`, and deletes them at the end. It also deletes any `map.log` there. After an error it leaves some of them behind.

### Odd behaviour that is kept

The output depends on these, so the C translation does the same.

- Sequence names are changed to upper case.
- The FASTA file is read like `lib/fasta2stab.pl` does it. Lines with only white space are skipped. A header line can start with spaces, and spaces after the `>` are dropped. Spaces are removed from sequence lines, but other characters are kept, so a file with Windows line ends gives the "Illegeal characters" error (the spelling is the original's). A sequence without a name is dropped, unless it is the last one in the file.
- A tab in a header or a sequence line splits the sequence. Of `name<tab>sequence`, the text before the first tab is the name and the text up to the next tab is the sequence.
- "P occupied" is the sum of the "P start" values (as printed) on the last 147 lines. This isn't reset at the start of a new sequence. It is cut to 3 significant digits, not rounded.
- Sort order: raw binding output is sorted with `sort -k 1,1 -k 2,2n`, in your locale. `sort` splits lines at blanks, not tabs, so the first key is the first word of the name. The second key is the position if the name is one word, but the second word of the name if it has more. So the lines of a sequence called `chr 2` are sorted as text, not by position (1000 comes before 146).
- Sequences without a name (e.g. a header line that is just `>`, at the end of the file). For occupancy, the output stops at that sequence without an error, and the sequences after it are missing. For raw binding, if the sequence is at least 147 bp long, the output stops there too and gets an empty first row (two tabs). If it is shorter, it is just skipped.
- A name that starts with `#`: `cut.pl` copies such lines whole, so for that sequence the "P start" column shows the end position of the nucleosome instead, and "P occupied" adds those up.
- With `-gxp`, a sequence shorter than 147 bp gives an error, but only after the table has been written.
- In the gxp file, the coverage track leaves out the first nucleosome with P start of 0.2 or more. If the largest raw binding value is negative, the track's maximum is set to 1.
- Options are read by `lib/load_args.pl`. A value that starts with `-` is taken as the next option, so `-c -1` sets c to 1. Quotes are removed from values. `-t ''` gives the title "1". Option values are compared as numbers, so `-tab 1.0` works and `-tab yes` is ignored.
- The original passes `-c` and `-temp` to `gxw2stats.pl` through the shell without quotes, and `gxw2stats.pl` reads them with `load_args.pl` again. So only the first word of the value counts (`-c '0.5 7'` is 0.5), and a value like `-0` becomes 1.

### Files

- `src/main.cpp`: options, checks and the main loop that writes the table.
- `src/predict.cpp`: the model calculations.
- `src/model.cpp`: reads the built-in models.
- `src/fasta.cpp`: reads the FASTA file.
- `src/pipeline.cpp`: the steps between the model and the main loop.
- `src/sort_lines.cpp`: sorts lines the way GNU `sort` does.
- `src/gxp.cpp`: makes the gxp file.
- `src/perl_compat.cpp`: Perl's handling of numbers, strings and options.
- `models/`: copies of the two model files from `../models`. `make` puts them into `build/models_data.h`.
- `os_tag.sh`: prints the OS part of the program's name.
- `tests/cases.txt`: the test cases.
- `tests/make_fastas.sh`: makes the test FASTA files.
- `tests/compare.sh`, `tests/check.sh`: run the tests (`make compare` and `make check`). `tests/common.sh` has the parts they share.
- `tests/setup_reference.sh`: makes the private copy of the original in `tests/work/orig`.
- `tests/expected.sha256`: the checksums for `make check`.
- `tests/input.fa`: a copy of `../input.fa`.
