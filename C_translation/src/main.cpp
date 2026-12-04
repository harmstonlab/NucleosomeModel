// nucleosome_prediction: a C++ version of nucleosome_prediction.pl. It gives the same
// output as the Perl script, but doesn't need map_learn_static, the helper scripts
// in lib/ or the model files. The models are built into the program.

#include <clocale>
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

#include "fasta.h"
#include "gxp.h"
#include "model.h"
#include "perl_compat.h"
#include "pipeline.h"
#include "sort_lines.h"

namespace {

const size_t kNucleoLen = 147;

// The text after __DATA__ in nucleosome_prediction.pl.
const char kHelp[] =
   "\n"
   "kaplan08_nucleosome_prediction.pl \n"
   "\n"
   "   Takes a gxw file and a sequence fasta file and finds\n"
   "   all positions of the matrices above the background\n"
   "\n"
   "   -raw_binding: Output the raw nucleosome binding log-ratio per basepair instead of the default average "
   "occupancy probabilities.\n"
   "\n"
   "   -t <str>:    Title.\n"
   "   -s <str>:    Sequence file (fasta format).\n"
   "\n"
   "   -c <num>:    Nucleosomes concentration (default: 0.1).\n"
   "   -temp <num>: (Inverse) Temperature scaling (default: 1).\n"
   "\n"
   "   -p <str>:    Prefix of output files to use (default: the process id).\n"
   "   -tab:        Produce a tab delimited output file (otherwise, print output to STDOUT).\n"
   "   -gxp:        Produce a gxp (Genomica project file) output file.\n"
   "\n"
   "\n"
   "\n"
   "\n";

int fail(const std::string& message)
{
   std::fwrite(message.data(), 1, message.size(), stderr);
   return 1;
}

// The file name that Perl's two-argument open() uses: white space at the start is
// dropped.
std::string open_name(const std::string& path)
{
   size_t i = 0;
   while (i < path.size() && perl_space(path[i])) ++i;
   return path.substr(i);
}

// The value that gxw2stats.pl gets for -temp or -rsf. The original puts the value
// into a shell command without quotes, so the shell splits it into words, and
// gxw2stats.pl reads the first word with load_args.pl. If there is no word, or the
// word looks like an option ("-0"), load_args.pl takes -temp or -rsf as a flag and
// sets it to "1".
std::string inner_value(const std::string& value)
{
   auto ifs = [](char c) { return c == ' ' || c == '\t' || c == '\n'; };
   size_t b = 0;
   while (b < value.size() && ifs(value[b])) ++b;
   size_t e = b;
   while (e < value.size() && !ifs(value[e])) ++e;
   std::string word = value.substr(b, e - b);
   if (word.empty() || (word.size() >= 2 && word[0] == '-' && !perl_space(word[1]))) return "1";
   return word;
}

// Writes to a file in large blocks.
class Writer {
public:
   explicit Writer(FILE* file) : file_(file) {}
   void add(const std::string& s)
   {
      buf_ += s;
      if (buf_.size() >= (1 << 20)) flush();
   }
   void add(char c) { buf_ += c; }
   void flush()
   {
      if (!buf_.empty() && std::fwrite(buf_.data(), 1, buf_.size(), file_) != buf_.size()) failed_ = true;
      buf_.clear();
   }
   bool failed() const { return failed_; }

private:
   FILE* file_;
   std::string buf_;
   bool failed_ = false;
};

// The main loop of nucleosome_prediction.pl, which reads its temporary output file
// line by line. It writes the output table and keeps what the gxp file needs.
class MainLoop {
public:
   MainLoop(const std::string& title, bool raw, bool gxp, Writer& out) : title_(title), raw_(raw), gxp_(gxp), out_(out)
   {
   }

   // One line of the temporary file, without its "\n".
   void line(const std::string& text)
   {
      // @r = split(/\t/): only the first three fields are used. A missing field is
      // undef in Perl, which acts as "".
      std::string r[3];
      size_t pos = 0;
      for (int i = 0; i < 3 && pos <= text.size(); ++i) {
         size_t tab = text.find('\t', pos);
         if (tab == std::string::npos) tab = text.size();
         r[i] = text.substr(pos, tab - pos);
         pos = tab + 1;
      }

      const Value& v = value(r[2]);
      starts_.push_back(v.number);
      sum_ += v.number;
      if (starts_.size() > kNucleoLen) {
         sum_ -= starts_.front();
         starts_.pop_front();
      }

      // Kept for the gxp file. Perl compares these as numbers.
      if (v.data_number > raw_max_number_) {
         raw_max = v.data;
         raw_max_number_ = v.data_number;
      }
      if (v.data_number < raw_min_number_) {
         raw_min = v.data;
         raw_min_number_ = v.data_number;
      }

      std::string row = r[0] + "\t" + r[1] + "\t" + v.data;
      std::string avg;
      if (!raw_) {
         avg = format_number(perl_str(sum_), 3);
         row += "\t" + avg;
      }
      out_.add(row);
      out_.add('\n');

      if (gxp_) {
         std::string where = r[0] + "\t" + std::to_string(k_) + "\t" + r[1] + "\t" + perl_str(perl_num(r[1]) + 1) +
                             "\t" + title_ + ": ";
         if (raw_) {
            data_tab += where + kLegend[3] + "\t" + v.data + "\n";
         } else {
            data_tab += where + kLegend[1] + "\t" + v.data + "\n";
            avg_tab += where + kLegend[2] + "\t" + avg + "\n";
            if (v.number >= 0.2) {
               start_txt += r[0] + "\t" + r[1] + "\t" + perl_str(perl_num(r[1]) + kNucleoLen - 1) + "\t" + title_ +
                            ": " + kLegend[0] + "\t1\n";
            }
         }
      }
      ++k_;
   }

   // Smallest and largest value, as the Perl script prints them. They start as the
   // numbers 1000 and -1000.
   std::string raw_min = "1000";
   std::string raw_max = "-1000";
   // The temporary files for the gxp tracks.
   std::string data_tab;
   std::string avg_tab;
   std::string start_txt;

private:
   struct Value {
      double number;        // $r[2] as a number
      std::string data;     // format_number($r[2], 3)
      double data_number;   // $data as a number
   };

   // The values repeat a lot, so each is worked out once.
   const Value& value(const std::string& text)
   {
      auto it = values_.find(text);
      if (it == values_.end()) {
         Value v;
         v.number = perl_num(text);
         v.data = format_number(text, 3);
         v.data_number = perl_num(v.data);
         if (values_.size() > 1000000) values_.clear();
         it = values_.emplace(text, v).first;
      }
      return it->second;
   }

   std::string title_;
   bool raw_;
   bool gxp_;
   Writer& out_;
   std::deque<double> starts_;
   double sum_ = 0;
   long k_ = 0;
   double raw_min_number_ = 1000;
   double raw_max_number_ = -1000;
   std::unordered_map<std::string, Value> values_;
};

bool write_file(const std::string& path, const std::string& text)
{
   FILE* f = std::fopen(path.c_str(), "w");
   if (!f) return false;
   bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
   if (std::fclose(f) != 0) ok = false;
   return ok;
}

}  // namespace

int main(int argc, char** argv)
{
   std::vector<std::string> arguments(argv + 1, argv + argc);
   if (!arguments.empty() && arguments[0] == "--help") {
      std::fwrite(kHelp, 1, sizeof kHelp - 1, stdout);
      return 0;
   }

   // The raw binding output is sorted like sort(1) sorts in the user's locale.
   // LC_NUMERIC stays "C", so numbers are always read and printed with ".".
   std::setlocale(LC_COLLATE, "");
   std::setlocale(LC_CTYPE, "");

   PerlArgs args = load_args(arguments);
   const std::string title = get_arg(args, "t", "");
   const std::string sequence_file = get_arg(args, "s", "");
   const std::string concentration_arg = get_arg(args, "c", "0.1");
   const std::string temperature_arg = get_arg(args, "temp", "1");
   const bool tab = perl_num(get_arg(args, "tab", "")) == 1;
   const bool gxp = perl_num(get_arg(args, "gxp", "")) == 1;
   const std::string prefix = get_arg(args, "p", std::to_string(getpid()));
   const bool raw = perl_num(get_arg(args, "raw_binding", "0")) == 1;
   // Not in the original: print the model output with this many significant digits
   // and stop. Used to check the numbers.
   const std::string debug_precision = get_arg(args, "debug_precision", "");

   struct stat st;
   if (title.empty()) return fail("Error: No title was given.\n");
   if (stat(sequence_file.c_str(), &st) != 0) return fail("Error: Fasta file " + sequence_file + " not found.\n");
   if (perl_num(concentration_arg) < 0) return fail("Error: Nucleosomes concentration can not be negative.\n");
   if (perl_num(temperature_arg) < 0) return fail("Error: Temperature can not be negative.\n");

   std::vector<Record> records;
   if (!read_fasta(sequence_file, records)) return fail("Error: Could not read fasta file " + sequence_file + ".\n");
   if (has_illegal_chars(records))
      return fail("\nERROR: Illegeal characters found in the input sequence, expecting only A/C/G/T.\n");

   // With these values the original never finishes, so they are refused here.
   double concentration = 0, temperature = 0;
   const std::string concentration_value = inner_value(concentration_arg);
   const std::string temperature_value = inner_value(temperature_arg);
   if (!plain_number(concentration_value, concentration) || !(concentration > 0) || !std::isfinite(concentration))
      return fail("Error: Nucleosomes concentration must be a number greater than 0.\n");
   if (!plain_number(temperature_value, temperature) || !std::isfinite(temperature))
      return fail("Error: Temperature must be a number.\n");

   NucleosomeModel model;
   std::string err;
   if (!load_model(model, err)) return fail(err);

   RunSettings settings;
   settings.raw = raw;
   settings.temperature = temperature;
   settings.concentration = concentration;
   settings.scale_label = format_number(concentration_value, 3);

   const std::vector<Record> seqs = to_sequences(records);
   const RunPlan plan = plan_run(seqs, raw, model.length());

   if (!debug_precision.empty()) {
      double digits = 0;
      if (!plain_number(debug_precision, digits) || digits < 1 || digits > 40 || digits != std::floor(digits))
         return fail("Error: -debug_precision must be a whole number from 1 to 40.\n");
      if (plan.empty_sequence < seqs.size())
         return fail("Error: Sequence number " + std::to_string(plan.empty_sequence + 1) + " in " + sequence_file +
                     " has no bases. Check the file for tab characters.\n");
      write_model_output(model, seqs, plan, settings, static_cast<int>(digits), stdout);
      return 0;
   }

   std::fputs("Calculating predictions...\n", stderr);

   // map_learn_static hangs if a sequence has no bases, wherever it is in the file.
   if (plan.empty_sequence < seqs.size())
      return fail("Error: Sequence number " + std::to_string(plan.empty_sequence + 1) + " in " + sequence_file +
                  " has no bases. Check the file for tab characters.\n");

   // The original stops with an error if its temporary output file is empty.
   bool any_output = plan.num_run > 0;
   if (raw) {
      any_output = plan.partial_line;
      for (size_t i = 0; i < plan.num_run; ++i)
         if (seqs[i].seq.size() >= kNucleoLen) any_output = true;
   }
   if (!any_output) {
      if (seqs.empty()) return fail("Error: No sequences found in " + sequence_file + ".\n");
      if (!raw) return fail("Error: The first sequence in " + sequence_file + " has no name.\n");
      return fail("Error: All sequences in " + sequence_file + " are shorter than " + std::to_string(kNucleoLen) +
                  " bp.\n");
   }

   FILE* out_file = stdout;
   std::string tab_path;
   if (tab) {
      tab_path = open_name(prefix + ".tab");
      out_file = std::fopen(tab_path.c_str(), "w");
      if (!out_file) return fail("Error: Could not write to " + tab_path + ".\n");
   }
   Writer out(out_file);
   out.add(raw ? "Sequence\tPosition\tRaw Binding (log ratio)\n" : "Sequence\tPosition\tP start\tP occupied\n");

   MainLoop loop(title, raw, gxp, out);
   const LineSink sink = [&](const std::string& line) { loop.line(line); };
   if (raw) {
      LineSorter sorter;
      raw_lines(model, seqs, plan, settings, sorter, sink);
   } else {
      occupancy_lines(model, seqs, plan, settings, sink);
   }
   out.flush();
   bool write_ok = !out.failed();
   if (tab) {
      if (std::fclose(out_file) != 0) write_ok = false;
   } else if (std::fflush(stdout) != 0) {
      write_ok = false;
   }
   if (!write_ok) return fail(tab ? "Error: Could not write to " + tab_path + ".\n" : "Error: Could not write the output.\n");

   std::fputs("Done.\n", stderr);

   if (gxp) {
      std::fputs("Creating gxp file...\n", stderr);

      GxpParts parts;
      if (!make_chr(seqs, kNucleoLen, parts.chr, err)) return fail(err);
      parts.title = title;
      parts.raw = raw;
      parts.data_tab = std::move(loop.data_tab);
      parts.avg_tab = std::move(loop.avg_tab);
      parts.start_txt = std::move(loop.start_txt);
      parts.raw_min = loop.raw_min;
      parts.raw_max = loop.raw_max;

      const std::string gxp_path = open_name(prefix + ".gxp");
      if (!write_file(gxp_path, make_gxp(parts))) return fail("Error: Could not write to " + gxp_path + ".\n");

      std::fputs("Done.\n", stderr);
   }
   return 0;
}
