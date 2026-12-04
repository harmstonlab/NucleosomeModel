// Functions that copy what the Perl scripts of the original pipeline do with strings
// and numbers. The output has to match the original byte for byte, so these follow
// the Perl code exactly, odd corners included.

#ifndef PERL_COMPAT_H
#define PERL_COMPAT_H

#include <map>
#include <string>
#include <vector>

// The argument hash made by load_args() in lib/load_args.pl.
using PerlArgs = std::map<std::string, std::string>;

// load_args() from lib/load_args.pl.
PerlArgs load_args(const std::vector<std::string>& argv);

// get_arg() from lib/load_args.pl: the value, or def if it is missing or empty.
std::string get_arg(const PerlArgs& args, const std::string& name, const std::string& def);

// Perl's \s for a single byte.
inline bool perl_space(unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

// True if s has a byte that isn't \s (Perl's /\S/).
bool has_non_space(const std::string& s);

// The number Perl makes of a string: leading white space is skipped and anything
// after the number is ignored, so "12abc" is 12 and "abc" is 0.
double perl_num(const std::string& s);

// True if s is a plain decimal number with nothing else in it, apart from white
// space at either end. The value is put in value.
bool plain_number(const std::string& s, double& value);

// The string Perl makes of a number.
std::string perl_str(double x);

// printf("%.<precision>g", x).
std::string fmt_g(double x, int precision);

// format_number() from lib/format_number.pl.
std::string format_number(const std::string& number, int sig_digits);

// Perl's uc() on a byte string: only a-z change.
std::string perl_uc(std::string s);

// Perl's split(/\t/, $s): trailing empty fields are dropped.
std::vector<std::string> split_tab(const std::string& s);

// Perl's split(/\t/, $s, $limit) with a positive limit: trailing empty fields are kept.
std::vector<std::string> split_tab_limit(const std::string& s, size_t limit);

// Element i of a split result, or "" (Perl's undef) if there isn't one.
const std::string& field(const std::vector<std::string>& fields, size_t i);

// Splits text into lines the way Perl's <FILE> reads them. Each line keeps its "\n",
// except perhaps the last one.
std::vector<std::string> perl_lines(const std::string& text);

// Perl's chop: removes the last character, if there is one.
std::string chop(std::string s);

// removeIllegalXMLChars() from nucleosome_prediction.pl.
std::string remove_illegal_xml_chars(const std::string& s);

#endif
