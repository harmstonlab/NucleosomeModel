#include "fasta.h"

#include <fstream>
#include <iterator>
#include <sys/stat.h>

#include "perl_compat.h"

bool read_fasta(const std::string& path, std::vector<Record>& records)
{
   struct stat st;
   if (stat(path.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) return false;
   std::ifstream in(path, std::ios::binary);
   if (!in) return false;
   std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
   if (in.bad()) return false;

   std::string name, seq;
   size_t pos = 0;
   while (pos < text.size()) {
      size_t nl = text.find('\n', pos);
      size_t end = nl == std::string::npos ? text.size() : nl;
      std::string line = text.substr(pos, end - pos);
      pos = end + 1;

      if (!has_non_space(line)) continue;

      size_t i = 0;
      while (i < line.size() && line[i] == ' ') ++i;
      if (i < line.size() && line[i] == '>') {
         size_t j = i + 1;
         while (j < line.size() && line[j] == ' ') ++j;
         if (!name.empty() && !seq.empty()) records.push_back({name, perl_uc(seq)});
         name = line.substr(j);
         seq.clear();
      } else {
         for (char c : line)
            if (c != ' ') seq += c;
      }
   }
   if (!seq.empty()) records.push_back({name, perl_uc(seq)});
   return true;
}

bool has_illegal_chars(const std::vector<Record>& records)
{
   for (const Record& r : records) {
      // cut -f 2 of "name<tab>seq"
      std::string line = r.name + "\t" + r.seq;
      size_t b = line.find('\t') + 1;
      size_t e = line.find('\t', b);
      if (e == std::string::npos) e = line.size();
      for (size_t k = b; k < e; ++k) {
         char c = line[k];
         if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
         if (c != 'A' && c != 'C' && c != 'G' && c != 'T') return true;
      }
   }
   return false;
}

std::vector<Record> to_sequences(const std::vector<Record>& records)
{
   std::vector<Record> out;
   for (const Record& r : records) {
      std::string line = r.name + "\t" + r.seq;
      if (!has_non_space(line)) continue;
      std::vector<std::string> f = split_tab(line);
      out.push_back({perl_uc(field(f, 0)), perl_uc(field(f, 1))});
   }
   return out;
}
