// Writing the gxp (Genomica) file. The original made it from temporary files with
// several helper scripts. Here the same text is made in memory and put through the
// same steps.

#ifndef GXP_H
#define GXP_H

#include <string>
#include <vector>

#include "fasta.h"

// The text of <prefix>.chr: one line per sequence. Returns false and sets err if a
// sequence is shorter than min_length.
bool make_chr(const std::vector<Record>& seqs, size_t min_length, std::string& chr, std::string& err);

// Track names: "<title>: <legend>". Coverage (p>0.2), P. Start, Avg. Occupancy and
// Raw Binding (log ratio).
extern const char* const kLegend[4];

struct GxpParts {
   std::string title;
   bool raw = false;
   std::string chr;          // <prefix>.chr
   std::string data_tab;     // tmp_<pid>_1.tab (P start) or tmp_<pid>_3.tab (raw binding)
   std::string avg_tab;      // tmp_<pid>_2.tab (average occupancy)
   std::string start_txt;    // <prefix>_start.txt (P start >= 0.2)
   std::string raw_min;      // smallest and largest raw binding, as printed
   std::string raw_max;
};

// The whole gxp file.
std::string make_gxp(const GxpParts& parts);

// lib/tab2feature_gxt.pl run on input with the arguments argv (its @ARGV).
std::string tab2feature(const std::string& input, const std::vector<std::string>& argv);

#endif
