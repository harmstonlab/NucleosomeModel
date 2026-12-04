#include "pipeline.h"

#include <algorithm>
#include <numeric>
#include <unordered_map>

#include "perl_compat.h"
#include "predict.h"

namespace {

// modify_column.pl -c 2 -p 3 on one value: the value as a Perl number, then
// format_number(..., 3). An empty value is left alone.
std::string modify_value(const std::string& v)
{
   if (v.empty()) return v;
   return format_number(perl_str(perl_num(v)), 3);
}

// cut.pl copies lines that start with "#" (after white space) as they are. A line
// of map_learn_static's output starts with the sequence name, then a tab and a
// number, so this only depends on the name.
bool is_comment_line(const std::string& name)
{
   size_t i = 0;
   while (i < name.size() && perl_space(name[i])) ++i;
   return i < name.size() && name[i] == '#';
}

// The raw binding lines of one sequence after cut -f 2,4,5: "NAME<tab>END<tab>SCORE",
// with the score as map_learn_static prints it (%.3g).
template <typename Sink>
void sequence_raw_lines(const NucleosomeModel& model, const Record& rec, const RunSettings& settings, Sink&& sink)
{
   std::vector<uint8_t> s = encode(rec.seq);
   std::vector<double> window = window_log_probs(model, s);
   const size_t last = model.length() - 1;
   std::string line;
   for (size_t p = 0; p < window.size(); ++p) {
      line = rec.name;
      line += '\t';
      line += std::to_string(p + last);
      line += '\t';
      line += fmt_g(raw_binding(model, s, p, window[p], settings.temperature), 3);
      sink(line);
   }
}

}  // namespace

RunPlan plan_run(const std::vector<Record>& seqs, bool raw, size_t model_length)
{
   RunPlan plan;
   plan.num_run = seqs.size();
   plan.empty_sequence = seqs.size();
   for (size_t i = 0; i < seqs.size(); ++i) {
      if (seqs[i].seq.empty()) {
         plan.empty_sequence = i;
         break;
      }
   }
   for (size_t i = 0; i < seqs.size(); ++i) {
      const Record& r = seqs[i];
      if (!r.name.empty()) continue;
      // Occupancy has a line for every base, raw binding one for every window.
      if (!raw) {
         plan.num_run = i;
         break;
      }
      if (r.seq.size() >= model_length) {
         plan.num_run = i;
         plan.partial_line = true;
         break;
      }
   }
   return plan;
}

void occupancy_lines(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
                     const RunSettings& settings, const LineSink& sink)
{
   const long last = model.length() - 1;
   // The values repeat a lot, so modify_value() is worked out once for each.
   std::unordered_map<std::string, std::string> modified;
   std::string line;
   for (size_t r = 0; r < plan.num_run; ++r) {
      const Record& rec = seqs[r];
      std::vector<uint8_t> s = encode(rec.seq);
      std::vector<double> prob =
         start_probabilities(model, s, window_log_probs(model, s), settings.temperature, settings.concentration);
      const bool comment = is_comment_line(rec.name);
      for (long i = 0; i < static_cast<long>(prob.size()); ++i) {
         // map_learn_static prints "NAME START END Nucleosome P SCALING". cut.pl keeps
         // columns 1, 2 and 5, and modify_column.pl reformats the third column.
         std::string p = fmt_g(prob[i], 3);
         line = rec.name;
         line += '\t';
         line += std::to_string(i);
         line += '\t';
         if (!comment) {
            auto it = modified.find(p);
            if (it == modified.end()) it = modified.emplace(p, modify_value(p)).first;
            line += it->second;
         } else {
            line += modify_value(std::to_string(i + last));
            line += "\tNucleosome\t";
            line += p;
            line += '\t';
            line += settings.scale_label;
         }
         sink(line);
      }
   }
}

void raw_lines(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
               const RunSettings& settings, const LineSorter& sorter, const LineSink& sink)
{
   // map_learn_static stopped after printing "Nucleosome<tab>". cut makes that an
   // empty line, and sort puts it first.
   if (plan.partial_line) sink("");

   // The sequences with output. sort's first key is the name up to its first blank.
   // If the name has no blank, the second key is the position, so the lines of one
   // sequence are already in order.
   struct Run {
      size_t rec;
      std::string key1;
      bool key2_is_position;
   };
   const size_t width = model.length();
   std::vector<Run> runs;
   bool simple = true;
   for (size_t r = 0; r < plan.num_run; ++r) {
      const Record& rec = seqs[r];
      if (rec.seq.size() < width) continue;
      std::string head = rec.name + "\t";
      size_t end1 = sorter.field_end(head, 0);
      // A name of blanks only would make the position part of the first key.
      if (end1 == head.size()) simple = false;
      size_t p = end1;
      while (p < head.size() && sorter.is_blank(head[p])) ++p;
      runs.push_back({r, head.substr(0, end1), p == head.size()});
   }

   auto sort_and_send = [&](const std::vector<size_t>& recs) {
      std::vector<std::string> lines;
      for (size_t r : recs)
         sequence_raw_lines(model, seqs[r], settings, [&](const std::string& l) { lines.push_back(l); });
      sorter.sort(lines);
      for (const std::string& l : lines) sink(l);
   };

   if (!simple) {
      std::vector<size_t> recs;
      for (const Run& run : runs) recs.push_back(run.rec);
      sort_and_send(recs);
      return;
   }

   // Sort the sequences by first key. Then each group of sequences with the same
   // first key is sorted on its own.
   std::vector<size_t> order(runs.size());
   std::iota(order.begin(), order.end(), 0);
   std::stable_sort(order.begin(), order.end(),
                    [&](size_t a, size_t b) { return sorter.compare_key1(runs[a].key1, runs[b].key1) < 0; });
   for (size_t g = 0; g < order.size();) {
      size_t h = g + 1;
      while (h < order.size() && sorter.compare_key1(runs[order[g]].key1, runs[order[h]].key1) == 0) ++h;
      if (h - g == 1 && runs[order[g]].key2_is_position) {
         sequence_raw_lines(model, seqs[runs[order[g]].rec], settings, sink);
      } else {
         std::vector<size_t> recs;
         for (size_t k = g; k < h; ++k) recs.push_back(runs[order[k]].rec);
         sort_and_send(recs);
      }
      g = h;
   }
}

void write_model_output(const NucleosomeModel& model, const std::vector<Record>& seqs, const RunPlan& plan,
                        const RunSettings& settings, int precision, FILE* out)
{
   const long last = model.length() - 1;
   std::string text;
   auto flush = [&](bool force) {
      if (force || text.size() > (1 << 20)) {
         std::fwrite(text.data(), 1, text.size(), out);
         text.clear();
      }
   };
   if (!settings.raw) text += "Sequence\tStart\tEnd\tMatrix\tOccupancy\tScaling\n";
   for (size_t r = 0; r < plan.num_run; ++r) {
      const Record& rec = seqs[r];
      std::vector<uint8_t> s = encode(rec.seq);
      std::vector<double> window = window_log_probs(model, s);
      if (settings.raw) {
         for (size_t p = 0; p < window.size(); ++p) {
            double score = raw_binding(model, s, p, window[p], settings.temperature);
            text += "Nucleosome\t" + rec.name + "\t" + std::to_string(p) + "\t" + std::to_string(p + last) + "\t" +
                    fmt_g(score, precision) + "\t0\n";
            flush(false);
         }
      } else {
         std::vector<double> prob =
            start_probabilities(model, s, std::move(window), settings.temperature, settings.concentration);
         for (long i = 0; i < static_cast<long>(prob.size()); ++i) {
            text += rec.name + "\t" + std::to_string(i) + "\t" + std::to_string(i + last) + "\tNucleosome\t" +
                    fmt_g(prob[i], precision) + "\t" + settings.scale_label + "\n";
            flush(false);
         }
      }
   }
   if (plan.partial_line) text += "Nucleosome\t";
   flush(true);
}
