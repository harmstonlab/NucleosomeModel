#include "gxp.h"

#include <map>

#include "perl_compat.h"

namespace {

const char kGxpHeader[] =
   "<?xml version=\"1.0\" encoding=\"iso-8859-1\"?>\n<GeneXPress>\n\n<TSCRawData>\nUID\tNAME\tGWEIGHT\tE1\nG2\tG2\t1\t1\n</TSCRawData>\n\n<GeneXPressAttributes>\n<Attributes Id=\"0\">\n<Attribute Name=\"g_module\" Id=\"0\" Value=\"1 2\">\n</Attribute>\n</Attributes>\n</GeneXPressAttributes>\n\n<GeneXPressObjects>\n<Objects Type=\"Genes\" URLPrefix=\"genome-www4.stanford.edu/cgi-bin/SGD/locus.pl?locus=\">\n<Gene Id=\"0\" ORF=\"G2\" Desc=\"G2\">\n<Attributes AttributesGroupId=\"0\" Type=\"Full\" Value=\"1\">\n</Attributes>\n</Gene>\n</Objects>\n<Objects Type=\"Experiments\">\n<Experiment Id=\"0\" name=\"E1\">\n</Experiment>\n</Objects>\n</GeneXPressObjects>\n<TSCHierarchyClusterData NumClusters=\"1\">\n<Root ClusterNum=\"0\" NumChildren=\"0\">\n</Root>\n</TSCHierarchyClusterData>\n";

const char* const kTrackColors[] = {"43,69,255,1", "0,0,0,1", "51,153,255,1", "51,153,255,1"};
const char* const kTrackStyles[] = {"Filled oval", "Filled box", "Filled box", "Filled box"};

// tab2feature_gxt.pl reads these as its first argument. The name doesn't matter, as
// long as it doesn't start with "-".
const char* const kDataFile[] = {"", "./tmp_0_1.tab", "./tmp_0_2.tab", "./tmp_0_3.tab"};

// body.pl 2 -1: everything from the second line on.
std::string from_second_line(const std::string& text)
{
   std::vector<std::string> lines = perl_lines(text);
   std::string out;
   for (size_t i = 1; i < lines.size(); ++i) out += lines[i];
   return out;
}

// lin.pl: puts the line number (from 1) and a tab in front of each line.
std::string number_lines(const std::string& text)
{
   std::string out;
   long i = 1;
   for (const std::string& line : perl_lines(text)) out += std::to_string(i++) + "\t" + chop(line) + "\n";
   return out;
}

bool starts_with_hash(const std::string& s)
{
   size_t i = 0;
   while (i < s.size() && perl_space(s[i])) ++i;
   return i < s.size() && s[i] == '#';
}

// Perl's split(/\t/, $s, -1): all the fields, empty ones at the end too.
std::vector<std::string> split_tab_all(const std::string& s)
{
   std::vector<std::string> fields;
   if (s.empty()) return fields;
   for (size_t pos = 0;;) {
      size_t tab = s.find('\t', pos);
      if (tab == std::string::npos) {
         fields.push_back(s.substr(pos));
         break;
      }
      fields.push_back(s.substr(pos, tab - pos));
      pos = tab + 1;
   }
   return fields;
}

// cut.pl -f 2,1,3-: swaps the first two columns. Lines that are blank or start
// with "#" are left as they are.
std::string cut_2_1_rest(const std::string& text)
{
   std::string out;
   size_t max_cols = 0;
   std::vector<size_t> cols;
   for (const std::string& line : perl_lines(text)) {
      size_t num_cols = split_tab(line).size();
      if (num_cols > max_cols) {
         max_cols = num_cols;
         cols = {1, 0};
         for (size_t c = 3; c <= max_cols; ++c) cols.push_back(c - 1);
      }
      if (has_non_space(line) && !starts_with_hash(line)) {
         std::vector<std::string> all = split_tab_all(line);
         if (!all.empty() && !all.back().empty() && all.back().back() == '\n') all.back().pop_back();
         std::string result;
         bool first = true;
         for (size_t i : cols) {
            if (i >= all.size()) continue;
            if (!first) result += "\t";
            result += all[i];
            first = false;
         }
         out += result + "\n";
      } else {
         out += line;
      }
   }
   return out;
}

std::string escape_xml(const std::string& s)
{
   std::string res;
   for (char c : s) {
      switch (c) {
      case '&': res += "&amp;"; break;
      case '"': res += "&quot;"; break;
      case '\'': res += "&apos;"; break;
      case '<': res += "&lt;"; break;
      case '>': res += "&gt;"; break;
      default: res += c;
      }
   }
   return res;
}

}  // namespace

const char* const kLegend[4] = {"Coverage (p>0.2)", "P. Start", "Avg. Occupancy", "Raw Binding (log ratio)"};

bool make_chr(const std::vector<Record>& seqs, size_t min_length, std::string& chr, std::string& err)
{
   chr.clear();
   long n_line = 1;
   for (const Record& r : seqs) {
      if (r.seq.size() < min_length) {
         err = "Error: One of the sequences is too short (" + std::to_string(r.seq.size()) +
               "bp). Minimum length is " + std::to_string(min_length) + " bp.\n";
         return false;
      }
      chr += r.name + "\t" + std::to_string(n_line) + "\t0\t" + std::to_string(r.seq.size()) + "\tRegion\t1\n";
      ++n_line;
   }
   return true;
}

std::string tab2feature(const std::string& input, const std::vector<std::string>& argv)
{
   PerlArgs args = load_args(argv);
   std::string name = get_arg(args, "n", "Gene names");
   std::string desc = get_arg(args, "d", "");
   std::string org = get_arg(args, "o", "");
   std::string genome_ver = get_arg(args, "gv", "NA");
   std::string positive_color = get_arg(args, "c", "");
   std::string negative_color = get_arg(args, "mc", "");
   std::string zero_value = get_arg(args, "zeroc", "");
   std::string min_value = get_arg(args, "minc", "-10");
   std::string max_value = get_arg(args, "maxc", "");
   std::string display_mode = get_arg(args, "m", "By Types");
   std::string location_display_mode = get_arg(args, "l", "Color gradient");
   std::string location_height = get_arg(args, "lh", "10");
   bool fixed_order = perl_num(get_arg(args, "fixed_order", "0")) == 1;
   bool track_info = perl_num(get_arg(args, "dt", "0")) == 1;
   bool add_feature_name = perl_num(get_arg(args, "af", "0")) == 1;
   bool add_counter = perl_num(get_arg(args, "ai", "")) == 1;
   bool feature_vector = perl_num(get_arg(args, "v", "0")) == 1;
   std::string chr_starts = get_arg(args, "chr_starts", "");
   std::string chr_ends = get_arg(args, "chr_ends", "");
   std::string footer_pixels = get_arg(args, "fp", "5");

   if (!chr_starts.empty()) chr_starts = "ChromosomesStarts=\"" + chr_starts + "\"";
   if (!chr_ends.empty()) chr_ends = "ChromosomesEnds=\"" + chr_ends + "\"";
   std::string type = feature_vector ? "ChromosomeFeatureVectorTrack" : "ChromosomeFeatureTrack";
   if (!desc.empty()) {
      desc = escape_xml(desc);
      for (char& c : desc)
         if (c == '\t') c = ' ';
   }

   std::string out = "<GeneXPressChromosomeTrack Type=\"" + type + "\" Name=\"" + name + "\" Organism=\"" + org +
                     "\" GenomeVersion=\"" + genome_ver + "\" Description=\"" + desc + "\" DisplayMode=\"" +
                     display_mode + "\" LocationDisplayMode=\"" + location_display_mode + "\" LocationHeight=\"" +
                     location_height + "\" FooterPixels=\"" + footer_pixels + "\" " + chr_starts + " " + chr_ends;
   if (fixed_order) out += "DisplayByTypesOrder=\"true\" ";
   if (track_info) out += "DisplayTrackInfo=\"true\" ";

   // The fifth column is the feature type. Types are numbered in the order they appear.
   std::vector<std::string> features;
   std::map<std::string, size_t> type_id;
   std::vector<std::string> types;
   for (const std::string& line : perl_lines(input)) {
      std::string feature = chop(line);
      const std::string t = field(split_tab(feature), 4);
      if (!type_id.count(t)) {
         type_id[t] = types.size();
         types.push_back(t);
      }
      features.push_back(feature);
   }

   out += "NumLocations=\"" + std::to_string(features.size()) + "\" FeatureTypes=\"";
   for (size_t i = 0; i < types.size(); ++i) {
      if (i > 0) out += ";";
      out += types[i];
   }
   out += "\" ";

   // The palette is used when no colour is given. (The -cs option isn't
   // implemented, as nucleosome_prediction.pl never uses it.)
   static const char* const palette[18] = {
      "255,0,0,1",     "0,0,255,1",     "255,128,128,1", "128,0,64,1",    "128,255,128,1", "50,1,131,1",
      "0,0,0,1",       "0,128,255,1",   "255,128,192,1", "128,128,192,1", "255,128,64,1",  "255,255,128,1",
      "128,0,255,1",   "128,128,0,1",   "0,89,45,1",     "0,255,128,1",   "0,255,0,1",     "128,255,255,1"};
   for (size_t i = 0; i < types.size(); ++i) {
      std::string n = std::to_string(i);
      std::string pos = positive_color;
      if (pos.empty()) pos = get_arg(args, "c" + n, "");
      if (pos.empty()) pos = palette[i % 18];
      std::string neg = negative_color;
      if (neg.empty()) neg = get_arg(args, "mc" + n, "");
      if (neg.empty()) neg = "0,255,0,1";
      out += "ColorGradientMaxPositiveColor_" + n + "=\"" + pos + "\" ";
      out += "ColorGradientMinNegativeColor_" + n + "=\"" + neg + "\" ";

      std::string v = get_arg(args, "zeroc" + n, "");
      if (!v.empty()) out += "ColorGradientZeroValue_" + n + "=\"" + v + "\" ";
      else if (!zero_value.empty()) out += "ColorGradientZeroValue_" + n + "=\"" + zero_value + "\" ";

      v = get_arg(args, "minc" + n, "");
      if (!v.empty()) out += "ColorGradientMinNegativeValue_" + n + "=\"" + v + "\" ";
      else if (!min_value.empty()) out += "ColorGradientMinNegativeValue_" + n + "=\"" + min_value + "\" ";

      v = get_arg(args, "maxc" + n, "");
      if (!v.empty()) out += "ColorGradientMaxPositiveValue_" + n + "=\"" + v + "\" ";
      else if (!max_value.empty()) out += "ColorGradientMaxPositiveValue_" + n + "=\"" + max_value + "\" ";
   }
   out += ">\n";

   long counter = 1;
   for (const std::string& feature : features) {
      std::vector<std::string> row = split_tab_limit(feature, 6);
      std::string id = std::to_string(type_id[field(row, 4)]);
      std::string col1 = field(row, 1);
      if (add_feature_name) col1 += " (" + id + ")";
      if (add_counter) col1 += " (ID" + std::to_string(counter++) + ")";
      out += field(row, 0) + "\t" + col1 + "\t" + field(row, 2) + "\t" + field(row, 3) + "\t" + id + "\t" +
             field(row, 5) + "\n";
   }
   out += "</GeneXPressChromosomeTrack>\n";
   return out;
}

std::string make_gxp(const GxpParts& parts)
{
   std::string gxp = kGxpHeader;
   gxp += tab2feature(parts.chr, {"-n", "Sequences"});

   if (parts.raw) {
      std::string track_name = remove_illegal_xml_chars(parts.title + ": " + kLegend[3]);
      gxp += tab2feature(parts.data_tab, {kDataFile[3], "-n", track_name, "-c", kTrackColors[3], "-lh", "50", "-minc",
                                          "\"" + parts.raw_min + "\"", "-maxc", parts.raw_max, "-zeroc", "0", "-l",
                                          kTrackStyles[3]});
   } else {
      for (int j = 2; j >= 0; --j) {
         std::string track_name = remove_illegal_xml_chars(parts.title + ": " + kLegend[j]);
         if (j == 0) {
            std::string input = cut_2_1_rest(number_lines(from_second_line(parts.start_txt)));
            gxp += tab2feature(input, {"-n", track_name, "-c", kTrackColors[j], "-minc", "0", "-maxc", "1", "-lh",
                                       "30", "-l", kTrackStyles[j]});
         } else {
            gxp += tab2feature(j == 1 ? parts.data_tab : parts.avg_tab,
                               {kDataFile[j], "-n", track_name, "-c", kTrackColors[j], "-lh", "50", "-minc", "0",
                                "-maxc", "1", "-l", kTrackStyles[j]});
         }
      }
   }

   gxp += "<GeneXPressTable Type=\"ChromosomeTrack\" Name=\"Sequences Track\" TrackNames=\"Sequences\">\n"
          "</GeneXPressTable>\n";

   std::string track_name;
   if (parts.raw) {
      track_name = remove_illegal_xml_chars(parts.title + ": " + kLegend[3]);
      gxp += "<ChromosomeDisplay ChromosomeTracks=\"" + track_name +
             "\" DisplayLeadingTrackLocationNames=\"true\" MaxChromosomePixelWidth=\"800\" "
             "ChromosomeFont=\"SansSerif.bold,1,10\" BackgroundColor=\"255,255,255,255\" "
             "UserSelectedRegionBorderColor=\"255,0,0,255\" LeftBorderWidth=\"300\" "
             "UserSelectedRegionBorderSize=\"2\" HorizontalPaddingColor=\"192,192,192,255\" "
             "HorizontalPaddingWidth=\"0\" VerticalPaddingColor=\"192,192,192,255\" VerticalPaddingWidth=\"0\" "
             "LeadingTrackLocationNamesHeight=\"200\" LeadingTrackLocationWidth=\"10\" "
             "LocationNamesDisplay=\"Description\">\n</ChromosomeDisplay>\n";
   } else {
      track_name = remove_illegal_xml_chars(parts.title + ": " + kLegend[0]);
   }
   gxp += "<GeneXPressTable Type=\"ChromosomeTrack\" Name=\"" + track_name + " Track\" TrackNames=\"" + track_name +
          "\">\n</GeneXPressTable>\n<TableDisplay TableDataModel=\"" + track_name + " Track\">\n</TableDisplay>\n";
   gxp += "\n\n<TableDisplay TableDataModel=\"Sequences Track\">\n</TableDisplay>\n<GeneXPressClusterLists>\n"
          "</GeneXPressClusterLists>\n</GeneXPress>\n";
   return gxp;
}
