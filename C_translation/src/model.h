// The nucleosome model, read from copies of models/nucleosome_model_1208.gxw and
// models/uniform.gxw that are built into the program.

#ifndef MODEL_H
#define MODEL_H

#include <array>
#include <string>
#include <vector>

// A Markov weight matrix. rows[k][context] holds the weights of A, C, G and T after
// k previous bases. The context is a base-4 number with the oldest base as its
// most significant digit, as in the Parents attribute of the .gxw file.
struct MarkovMatrix {
   std::string name;
   int order = 0;
   std::vector<std::vector<std::array<double, 4>>> rows;

   // The logs of the weights, made by load_model(). forward[k][code] is for a base
   // after k others: code has the k + 1 bases as base-4 digits, the oldest first.
   // reverse[k][code] is the same on the reverse strand: code has the forward strand
   // bases as digits, from the farthest one down to the base itself, and the entry
   // is the log weight of their complements.
   std::vector<std::vector<double>> forward;
   std::vector<std::vector<double>> reverse;
};

struct NucleosomeModel {
   // NucleosomeBackground: the background that the composite model divides by.
   MarkovMatrix background;
   // Nuc74 ... Nuc147: chain[0] is the dyad, chain[k] is k bp away from it on
   // either side.
   std::vector<MarkovMatrix> chain;
   // Weights of the uniform model that the raw binding is compared with.
   std::array<double, 4> uniform;
   std::array<double, 4> log_uniform;

   int length() const { return 2 * static_cast<int>(chain.size()) - 1; }
};

// Reads the built-in models. Returns false and sets err if they can't be used.
bool load_model(NucleosomeModel& model, std::string& err);

#endif
