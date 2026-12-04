#include "sort_lines.h"

#include <algorithm>
#include <climits>
#include <clocale>
#include <cstring>
#include <ctype.h>
#include <map>

namespace {

inline int uc(char c) { return static_cast<unsigned char>(c); }
inline bool is_digit(int c) { return c >= '0' && c <= '9'; }

int trailing_nonzero(const char* p)
{
   while (*p == '0') ++p;
   return is_digit(uc(*p)) ? 1 : 0;
}

// fraccompare() from gnulib's strnumcmp-in.h.
int fraccompare(const char* a, const char* b, int dp)
{
   if (uc(*a) == dp && uc(*b) == dp) {
      while (*++a == *++b)
         if (!is_digit(uc(*a))) return 0;
      if (is_digit(uc(*a)) && is_digit(uc(*b))) return uc(*a) - uc(*b);
      if (is_digit(uc(*a))) return trailing_nonzero(a);
      if (is_digit(uc(*b))) return -trailing_nonzero(b);
      return 0;
   }
   if (uc(*a++) == dp) return trailing_nonzero(a);
   if (uc(*b++) == dp) return -trailing_nonzero(b);
   return 0;
}

// numcompare() from gnulib's strnumcmp-in.h: compares two numbers written as text.
int strnumcmp(const char* a, const char* b, int dp, int ts)
{
   int ta = uc(*a), tb = uc(*b);
   size_t log_a, log_b;
   int tmp;

   if (ta == '-') {
      do ta = uc(*++a); while (ta == '0' || ta == ts);
      if (tb != '-') {
         if (ta == dp)
            do ta = uc(*++a); while (ta == '0');
         if (is_digit(ta)) return -1;
         while (tb == '0' || tb == ts) tb = uc(*++b);
         if (tb == dp)
            do tb = uc(*++b); while (tb == '0');
         return -static_cast<int>(is_digit(tb));
      }
      do tb = uc(*++b); while (tb == '0' || tb == ts);
      while (ta == tb && is_digit(ta)) {
         do ta = uc(*++a); while (ta == ts);
         do tb = uc(*++b); while (tb == ts);
      }
      if ((ta == dp && !is_digit(tb)) || (tb == dp && !is_digit(ta))) return fraccompare(b, a, dp);
      tmp = tb - ta;
      for (log_a = 0; is_digit(ta); ++log_a)
         do ta = uc(*++a); while (ta == ts);
      for (log_b = 0; is_digit(tb); ++log_b)
         do tb = uc(*++b); while (tb == ts);
      if (log_a != log_b) return log_a < log_b ? 1 : -1;
      if (!log_a) return 0;
      return tmp;
   }
   if (tb == '-') {
      do tb = uc(*++b); while (tb == '0' || tb == ts);
      if (tb == dp)
         do tb = uc(*++b); while (tb == '0');
      if (is_digit(tb)) return 1;
      while (ta == '0' || ta == ts) ta = uc(*++a);
      if (ta == dp)
         do ta = uc(*++a); while (ta == '0');
      return is_digit(ta) ? 1 : 0;
   }
   while (ta == '0' || ta == ts) ta = uc(*++a);
   while (tb == '0' || tb == ts) tb = uc(*++b);
   while (ta == tb && is_digit(ta)) {
      do ta = uc(*++a); while (ta == ts);
      do tb = uc(*++b); while (tb == ts);
   }
   if ((ta == dp && !is_digit(tb)) || (tb == dp && !is_digit(ta))) return fraccompare(a, b, dp);
   tmp = ta - tb;
   for (log_a = 0; is_digit(ta); ++log_a)
      do ta = uc(*++a); while (ta == ts);
   for (log_b = 0; is_digit(tb); ++log_b)
      do tb = uc(*++b); while (tb == ts);
   if (log_a != log_b) return log_a < log_b ? -1 : 1;
   if (!log_a) return 0;
   return tmp;
}

// memcoll0() from gnulib: strcoll that also copes with NUL bytes.
int collate(const std::string& a, const std::string& b, bool hard)
{
   if (!hard) {
      int d = std::memcmp(a.data(), b.data(), std::min(a.size(), b.size()));
      if (d) return d;
      return a.size() < b.size() ? -1 : a.size() != b.size();
   }
   if (a == b) return 0;
   const char* s1 = a.c_str();
   const char* s2 = b.c_str();
   size_t size1 = a.size() + 1, size2 = b.size() + 1;
   while (true) {
      int d = strcoll(s1, s2);
      if (d) return d;
      size_t l1 = std::strlen(s1) + 1, l2 = std::strlen(s2) + 1;
      s1 += l1;
      s2 += l2;
      size1 -= l1;
      size2 -= l2;
      if (size1 == 0) return -(size2 != 0);
      if (size2 == 0) return 1;
   }
}

// A key without options: an empty key sorts first, then collation.
int compare_text(const std::string& a, const std::string& b, bool hard)
{
   if (a.empty()) return -(!b.empty());
   if (b.empty()) return 1;
   return collate(a, b, hard);
}

struct Line {
   size_t index;       // position in the input
   const std::string* text;
   int rank1;          // order of the first key among all first keys
   std::string key2;   // the second key, from its leading blanks on
   bool key2_is_int;   // the second key is blanks and up to 18 digits
   long long key2_int;
};

}  // namespace

LineSorter::LineSorter()
{
   for (int c = 0; c < 256; ++c) blank_[c] = isblank(c) || c == '\n';

   const char* collate = setlocale(LC_COLLATE, nullptr);
   hard_collate_ = !(collate == nullptr || std::strcmp(collate, "C") == 0 || std::strcmp(collate, "POSIX") == 0);

   // sort(1) takes these from the LC_NUMERIC locale. This program keeps LC_NUMERIC
   // as "C" so that its numbers are always printed with ".", so the setting is
   // switched only for long enough to read it.
   const char* current = setlocale(LC_NUMERIC, nullptr);
   std::string saved = current ? current : "C";
   setlocale(LC_NUMERIC, "");
   const struct lconv* lc = localeconv();
   decimal_point_ = static_cast<unsigned char>(lc->decimal_point[0]);
   if (!decimal_point_ || lc->decimal_point[1]) decimal_point_ = '.';
   thousands_sep_ = static_cast<unsigned char>(lc->thousands_sep[0]);
   if (!thousands_sep_ || lc->thousands_sep[1]) thousands_sep_ = CHAR_MAX + 1;
   setlocale(LC_NUMERIC, saved.c_str());
}

size_t LineSorter::field_end(const std::string& s, size_t pos) const
{
   while (pos < s.size() && is_blank(s[pos])) ++pos;
   while (pos < s.size() && !is_blank(s[pos])) ++pos;
   return pos;
}

int LineSorter::compare_key1(const std::string& a, const std::string& b) const
{
   return compare_text(a, b, hard_collate_);
}

void LineSorter::sort(std::vector<std::string>& lines) const
{
   // The first key is field 1. Give each distinct key a rank, so that strcoll is
   // needed only once per pair of distinct keys.
   std::vector<Line> keyed(lines.size());
   std::map<std::string, int> rank_of;
   for (size_t i = 0; i < lines.size(); ++i) {
      const std::string& s = lines[i];
      size_t end1 = field_end(s, 0);
      size_t end2 = field_end(s, end1);
      keyed[i].index = i;
      keyed[i].text = &s;
      rank_of.emplace(s.substr(0, end1), 0);
      keyed[i].key2 = s.substr(end1, end2 - end1);
   }
   std::vector<std::string> keys1;
   for (auto& kv : rank_of) keys1.push_back(kv.first);
   std::stable_sort(keys1.begin(), keys1.end(), [&](const std::string& a, const std::string& b) {
      return compare_text(a, b, hard_collate_) < 0;
   });
   int rank = 0;
   for (size_t i = 0; i < keys1.size(); ++i) {
      if (i > 0 && compare_text(keys1[i - 1], keys1[i], hard_collate_) != 0) ++rank;
      rank_of[keys1[i]] = rank;
   }

   for (size_t i = 0; i < lines.size(); ++i) {
      Line& l = keyed[i];
      const std::string& s = lines[i];
      l.rank1 = rank_of[s.substr(0, field_end(s, 0))];
      size_t p = 0;
      while (p < l.key2.size() && is_blank(l.key2[p])) ++p;
      size_t digits = l.key2.size() - p;
      l.key2_is_int = digits > 0 && digits <= 18 &&
                      std::all_of(l.key2.begin() + p, l.key2.end(), [](char c) { return is_digit(uc(c)); });
      l.key2_int = l.key2_is_int ? std::stoll(l.key2.substr(p)) : 0;
   }

   auto compare = [&](const Line& a, const Line& b) {
      if (a.rank1 != b.rank1) return a.rank1 < b.rank1 ? -1 : 1;
      int d;
      if (a.key2_is_int && b.key2_is_int) {
         d = a.key2_int < b.key2_int ? -1 : a.key2_int != b.key2_int;
      } else {
         const char* ka = a.key2.c_str();
         const char* kb = b.key2.c_str();
         while (is_blank(*ka) && *ka) ++ka;
         while (is_blank(*kb) && *kb) ++kb;
         d = strnumcmp(ka, kb, decimal_point_, thousands_sep_);
      }
      if (d) return d;
      // Last resort: the whole lines.
      const std::string& ta = *a.text;
      const std::string& tb = *b.text;
      if (ta.empty()) return -(!tb.empty());
      if (tb.empty()) return 1;
      return collate(ta, tb, hard_collate_);
   };
   std::stable_sort(keyed.begin(), keyed.end(), [&](const Line& a, const Line& b) { return compare(a, b) < 0; });

   std::vector<std::string> sorted;
   sorted.reserve(lines.size());
   for (const Line& l : keyed) sorted.push_back(std::move(lines[l.index]));
   lines.swap(sorted);
}
