// Reading the FASTA file the way the original pipeline does it.

#ifndef FASTA_H
#define FASTA_H

#include <string>
#include <vector>

struct Record {
   std::string name;
   std::string seq;
};

// Reads a FASTA file like lib/fasta2stab.pl. Returns false if the file can't be read.
//
//  - Lines with only white space are skipped.
//  - A header line may start with spaces. The spaces after ">" are removed too.
//  - Spaces are removed from sequence lines, but other characters (tabs, "\r") stay.
//  - The sequence is upper-cased, the name isn't (yet).
//  - A record with an empty name or no sequence is dropped, except that the last
//    record is kept if it has a sequence, even with no name.
bool read_fasta(const std::string& path, std::vector<Record>& records);

// The check in nucleosome_prediction.pl, which looks at the text between the first
// and second tab of each "name<tab>sequence" line. True if it has anything but A, C,
// G and T.
bool has_illegal_chars(const std::vector<Record>& records);

// The records of the temporary FASTA file that the original gives to map_learn_static
// (fasta2stab.pl | stab2fasta.pl | to_upper_case.pl): the "name<tab>sequence" line is
// split at its tabs, the first field becoming the name and the second the sequence,
// and both are upper-cased.
std::vector<Record> to_sequences(const std::vector<Record>& records);

#endif
