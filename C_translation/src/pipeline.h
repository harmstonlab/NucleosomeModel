// What the original did between reading the FASTA file and its main loop:
// map_learn_static and the commands it piped the output through. The result is the
// text of its temporary output file, made one line at a time.

#ifndef PIPELINE_H
#define PIPELINE_H

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "fasta.h"
#include "model.h"
#include "sort_lines.h"

struct RunSettings {
   bool raw = false;
   double temperature = 1.0;
   double concentration = 0.1;
   // The Scaling column of map_learn_static's output: format_number(c, 3).
   std::string scale_label;
};

// How far the output of map_learn_static gets.
struct RunPlan {
   // There is output for sequences 0 to num_run - 1.
   size_t num_run = 0;
   // Raw binding only: the output stops in the middle of a line, at sequence
   // num_run, which has no name.
   bool partial_line = false;
   // The first sequence with no bases, or seqs.size() if there is none.
   // map_learn_static never finishes if there is one, wherever it is.
   size_t empty_sequence = 0;
};

// map_learn_static writes nothing more once it gets to a line with a sequence that
// has no name, though it goes on working to the end. For occupancy that is the
// first sequence without a name. For raw binding it is the first one that is at
// least as long as the model, as a shorter one has no lines.
RunPlan plan_run(const std::vector<Record>& seqs, bool raw, size_t model_length);

// Called with each line of the temporary output file, without its "\n".
using LineSink = std::function<void(const std::string&)>;

// Occupancy: map_learn_static | body.pl 2 -1 | cut.pl -f 1,2,5 | modify_column.pl -c 2 -p 3
void occupancy_lines(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
                     const RunSettings& settings, const LineSink& sink);

// Raw binding: map_learn_static | cut -f 2,4,5 | sort -k 1,1 -k 2,2n
// Only lines that can't be told apart by sequence name and position are sorted in
// memory, so the whole output is never held at once.
void raw_lines(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
               const RunSettings& settings, const LineSorter& sorter, const LineSink& sink);

// map_learn_static's own output with the given number of significant digits, as
// gxw2stats.pl -precision prints it. For checking the numbers against it.
void write_model_output(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
                        const RunSettings& settings, int precision, FILE* out);

#endif
