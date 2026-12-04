// Sorting like the "sort -k 1,1 -k 2,2n" that the original pipeline uses for raw
// binding output.

#ifndef SORT_LINES_H
#define SORT_LINES_H

#include <string>
#include <vector>

// Sorts lines (without their "\n") the way GNU sort -k 1,1 -k 2,2n does in the
// current locale. Fields are separated by blanks (spaces and tabs), not by tabs, so
// for a sequence name with a space in it the second key is the second word of the
// name. Lines with equal keys are compared as whole strings. Call
// setlocale(LC_COLLATE, "") and setlocale(LC_CTYPE, "") first, as sort(1) does.
class LineSorter {
public:
   LineSorter();

   bool is_blank(char c) const { return blank_[static_cast<unsigned char>(c)]; }

   // Where the field that starts at pos ends: after its leading blanks and then
   // its other characters.
   size_t field_end(const std::string& s, size_t pos) const;

   // Compares two first keys the way sort does: <0, 0 or >0.
   int compare_key1(const std::string& a, const std::string& b) const;

   // Sorts lines. Lines that compare equal keep their order.
   void sort(std::vector<std::string>& lines) const;

private:
   bool blank_[256];
   bool hard_collate_;   // false in the C and POSIX locales
   int decimal_point_;
   int thousands_sep_;
};

#endif
