#include "perl_compat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// Length of the decimal number at s[i], or 0 if there is none. An exponent is
// only part of the number if digits follow it.
size_t number_length(const std::string& s, size_t i)
{
   size_t n = s.size();
   size_t start = i;
   if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
   size_t digits = 0;
   while (i < n && is_digit(s[i])) { ++i; ++digits; }
   if (i < n && s[i] == '.') {
      size_t j = i + 1;
      size_t frac = 0;
      while (j < n && is_digit(s[j])) { ++j; ++frac; }
      if (digits + frac > 0) {
         i = j;
         digits += frac;
      }
   }
   if (digits == 0) return 0;
   if (i < n && (s[i] == 'e' || s[i] == 'E')) {
      size_t j = i + 1;
      if (j < n && (s[j] == '+' || s[j] == '-')) ++j;
      if (j < n && is_digit(s[j])) {
         while (j < n && is_digit(s[j])) ++j;
         i = j;
      }
   }
   return i - start;
}

bool starts_with_nocase(const std::string& s, size_t i, const char* word)
{
   for (; *word; ++word, ++i) {
      if (i >= s.size()) return false;
      char c = s[i];
      if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
      if (c != *word) return false;
   }
   return true;
}

// substr($s, 0, $len) in Perl.
std::string perl_substr0(const std::string& s, long len)
{
   long size = static_cast<long>(s.size());
   if (len >= 0) return s.substr(0, static_cast<size_t>(std::min(len, size)));
   long keep = size + len;
   return keep > 0 ? s.substr(0, static_cast<size_t>(keep)) : std::string();
}

}  // namespace

PerlArgs load_args(const std::vector<std::string>& argv)
{
   PerlArgs result;
   for (size_t i = 0; i < argv.size(); ++i) {
      const std::string& arg = argv[i];

      // if ($arg =~ /-([^\s]+)/): the first "-" that has a non-space after it.
      size_t start = std::string::npos;
      for (size_t k = 0; k + 1 < arg.size(); ++k) {
         if (arg[k] == '-' && !perl_space(arg[k + 1])) {
            start = k + 1;
            break;
         }
      }
      if (start == std::string::npos) continue;
      size_t end = start;
      while (end < arg.size() && !perl_space(arg[end])) ++end;
      std::string name = arg.substr(start, end - start);

      // A next argument that starts with "-" and a non-space makes this one a flag.
      std::string next = i + 1 < argv.size() ? argv[i + 1] : std::string();
      bool next_is_flag = next.size() >= 2 && next[0] == '-' && !perl_space(next[1]);
      if (next_is_flag || next.empty()) {
         result[name] = "1";
      } else {
         std::string value;
         for (char c : next)
            if (c != '\'' && c != '"') value += c;
         result[name] = value;
         ++i;
      }
   }
   return result;
}

std::string get_arg(const PerlArgs& args, const std::string& name, const std::string& def)
{
   auto it = args.find(name);
   if (it != args.end() && !it->second.empty()) return it->second;
   return def;
}

bool has_non_space(const std::string& s)
{
   for (unsigned char c : s)
      if (!perl_space(c)) return true;
   return false;
}

double perl_num(const std::string& s)
{
   size_t i = 0;
   while (i < s.size() && perl_space(s[i])) ++i;
   size_t len = number_length(s, i);
   if (len > 0) return std::strtod(s.substr(i, len).c_str(), nullptr);

   // Perl also knows Inf and NaN.
   bool negative = false;
   size_t j = i;
   if (j < s.size() && (s[j] == '+' || s[j] == '-')) {
      negative = s[j] == '-';
      ++j;
   }
   if (starts_with_nocase(s, j, "inf")) return negative ? -HUGE_VAL : HUGE_VAL;
   if (starts_with_nocase(s, j, "nan")) return std::nan("");
   return 0.0;
}

bool plain_number(const std::string& s, double& value)
{
   size_t b = 0, e = s.size();
   while (b < e && perl_space(s[b])) ++b;
   while (e > b && perl_space(s[e - 1])) --e;
   if (b == e || number_length(s, b) != e - b) return false;
   value = std::strtod(s.substr(b, e - b).c_str(), nullptr);
   return true;
}

std::string perl_str(double x)
{
   if (std::isnan(x)) return "NaN";
   if (std::isinf(x)) return x < 0 ? "-Inf" : "Inf";
   if (x == 0) return "0";   // Perl prints -0.0 as "0"
   return fmt_g(x, 15);
}

std::string fmt_g(double x, int precision)
{
   char buf[64];
   std::snprintf(buf, sizeof buf, "%.*g", precision, x);
   return buf;
}

std::string format_number(const std::string& number, int sig_digits)
{
   // my @num = split(/\./, $number);
   std::vector<std::string> num;
   for (size_t pos = 0;;) {
      size_t dot = number.find('.', pos);
      if (dot == std::string::npos) {
         num.push_back(number.substr(pos));
         break;
      }
      num.push_back(number.substr(pos, dot - pos));
      pos = dot + 1;
   }
   while (!num.empty() && num.back().empty()) num.pop_back();
   std::string num0 = num.size() > 0 ? num[0] : "";
   std::string num1 = num.size() > 1 ? num[1] : "";

   // Perl keeps $1 from the last match that succeeded, so it is tracked here.
   bool have_capture = false;
   std::string capture;

   // if ($num[1] =~ /(.*)e(.*)/) { $num[1] = $1; $suffix = "e$2"; }
   // "." doesn't match a newline, so the match is within one line of $num[1].
   std::string suffix;
   for (size_t line = 0; line <= num1.size();) {
      size_t line_end = num1.find('\n', line);
      if (line_end == std::string::npos) line_end = num1.size();
      size_t e = std::string::npos;
      for (size_t k = line; k < line_end; ++k)
         if (num1[k] == 'e') e = k;
      if (e != std::string::npos) {
         capture = num1.substr(line, e - line);
         suffix = "e" + num1.substr(e + 1, line_end - e - 1);
         num1 = capture;
         have_capture = true;
         break;
      }
      line = line_end + 1;
   }

   std::string decimal;
   if (perl_num(num0) == 0) {
      long lsb_len = static_cast<long>(num1.size());
      // $num[1] =~ /([1-9].*)/;
      size_t p = num1.find_first_of("123456789");
      if (p != std::string::npos) {
         size_t line_end = num1.find('\n', p);
         if (line_end == std::string::npos) line_end = num1.size();
         capture = num1.substr(p, line_end - p);
         have_capture = true;
      }
      long significant_len = have_capture ? static_cast<long>(capture.size()) : 0;
      decimal = perl_substr0(num1, lsb_len - significant_len + sig_digits);
   } else {
      decimal = perl_substr0(num1, sig_digits);
   }

   if (!decimal.empty() || !suffix.empty()) return num0 + "." + decimal + suffix;
   return num0;
}

std::string perl_uc(std::string s)
{
   for (char& c : s)
      if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
   return s;
}

std::vector<std::string> split_tab(const std::string& s)
{
   std::vector<std::string> fields;
   for (size_t pos = 0;;) {
      size_t tab = s.find('\t', pos);
      if (tab == std::string::npos) {
         fields.push_back(s.substr(pos));
         break;
      }
      fields.push_back(s.substr(pos, tab - pos));
      pos = tab + 1;
   }
   while (!fields.empty() && fields.back().empty()) fields.pop_back();
   return fields;
}

std::vector<std::string> split_tab_limit(const std::string& s, size_t limit)
{
   std::vector<std::string> fields;
   if (s.empty()) return fields;
   size_t pos = 0;
   while (fields.size() + 1 < limit) {
      size_t tab = s.find('\t', pos);
      if (tab == std::string::npos) break;
      fields.push_back(s.substr(pos, tab - pos));
      pos = tab + 1;
   }
   fields.push_back(s.substr(pos));
   return fields;
}

const std::string& field(const std::vector<std::string>& fields, size_t i)
{
   static const std::string empty;
   return i < fields.size() ? fields[i] : empty;
}

std::vector<std::string> perl_lines(const std::string& text)
{
   std::vector<std::string> lines;
   size_t pos = 0;
   while (pos < text.size()) {
      size_t nl = text.find('\n', pos);
      size_t end = nl == std::string::npos ? text.size() : nl + 1;
      lines.push_back(text.substr(pos, end - pos));
      pos = end;
   }
   return lines;
}

std::string chop(std::string s)
{
   if (!s.empty()) s.pop_back();
   return s;
}

std::string remove_illegal_xml_chars(const std::string& s)
{
   std::string kept;
   for (unsigned char c : s)
      if ((c >= 32 && c <= 126) || c == '\n' || c == '\t') kept += static_cast<char>(c);

   std::string res;
   for (char c : kept) {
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
