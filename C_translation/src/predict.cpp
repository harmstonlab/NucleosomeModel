#include "predict.h"

#include <algorithm>
#include <cfloat>
#include <math.h>

namespace {

// map_learn_static uses -DBL_MAX for log(0).
const double kLogZero = -DBL_MAX;

// MathUtils::AddLog: log(exp(a) + exp(b)).
inline double add_log(double a, double b)
{
   if (a == kLogZero) return b;
   if (b == kLogZero) return a;
   double hi, lo;
   if (a >= b) {
      hi = a;
      lo = b;
   } else {
      hi = b;
      lo = a;
   }
   return ::log(::exp(lo - hi) + 1.0) + hi;
}

}  // namespace

std::vector<uint8_t> encode(const std::string& seq)
{
   std::vector<uint8_t> s(seq.size());
   for (size_t i = 0; i < seq.size(); ++i) {
      switch (seq[i]) {
      case 'A': s[i] = 0; break;
      case 'C': s[i] = 1; break;
      case 'G': s[i] = 2; break;
      default: s[i] = 3; break;
      }
   }
   return s;
}

std::vector<double> window_log_probs(const NucleosomeModel& model, const std::vector<uint8_t>& seq)
{
   const long len = static_cast<long>(seq.size());
   const long width = model.length();
   const long half = static_cast<long>(model.chain.size()) - 1;
   std::vector<double> out;
   if (len < width) return out;
   out.resize(len - width + 1);

   const uint8_t* s = seq.data();
   const MarkovMatrix& bg = model.background;
   const double log_quarter = ::log(1.0 / 4);

   // The chain matrices are order 1 (the dyad order 0), and the sequence is long
   // enough that their context is never cut short. The background's context doesn't
   // go past the dyad.
   const double* dyad = model.chain[0].forward[0].data();
   std::vector<const double*> chain_forward(half + 1), chain_reverse(half + 1);
   for (long k = 1; k <= half; ++k) {
      chain_forward[k] = model.chain[k].forward[1].data();
      chain_reverse[k] = model.chain[k].reverse[1].data();
   }

   // The terms are added in the same order as in map_learn_static
   // (NucleosomeWeightMatrix_cl::ComputeLogProbability), so the sum is the same to
   // the last bit.
   for (long p = 0; p + width <= len; ++p) {
      const long c = p + half;   // the dyad
      double v = 0.0;
      v += dyad[s[c]];
      for (long k = 1; k <= half; ++k) {
         v += chain_forward[k][s[c + k - 1] * 4 + s[c + k]];
         v += chain_reverse[k][s[c - k + 1] * 4 + s[c - k]];
      }
      v -= bg.forward[0][s[c]];
      v += log_quarter;
      for (long j = 1; j <= half; ++j) {
         const long n = std::min<long>(bg.order, j);
         size_t code = 0;
         for (long i = c + j - n; i <= c + j; ++i) code = code * 4 + s[i];
         v -= bg.forward[n][code];
         code = 0;
         for (long i = c - j + n; i >= c - j; --i) code = code * 4 + s[i];
         v -= bg.reverse[n][code];
         v += log_quarter;
         v += log_quarter;
      }
      out[p] = v;
   }
   return out;
}

double raw_binding(const NucleosomeModel& model, const std::vector<uint8_t>& seq, size_t p,
                   double window_log_prob, double temperature)
{
   // With the uniform model every weight is 0.25, so the product is exact whatever
   // the order of the multiplications.
   double prob = 1.0;
   for (size_t i = p; i < p + model.length(); ++i) prob *= model.uniform[seq[i]];
   double score = window_log_prob - ::log(prob);
   if (temperature != 1.0) score *= temperature;
   return score;
}

std::vector<double> start_probabilities(const NucleosomeModel& model, const std::vector<uint8_t>& seq,
                                        std::vector<double>&& window_log_probs, double temperature,
                                        double concentration)
{
   const long len = static_cast<long>(seq.size());
   const long width = model.length();
   const uint8_t* s = seq.data();

   // Log weight of each state at each position, as in SequenceGHMMInst_cl: the
   // log probability times the temperature, plus the log of the scaling factor
   // (the concentration for nucleosomes, 1 for a free base pair).
   std::vector<double> nuc = std::move(window_log_probs);
   if (temperature != 1.0)
      for (double& v : nuc) v *= temperature;
   double free_bp[4];
   for (int b = 0; b < 4; ++b) {
      free_bp[b] = model.log_uniform[b];
      if (temperature != 1.0) free_bp[b] *= temperature;
   }
   const double log_scale_nuc = ::log(concentration);
   const double log_scale_free = ::log(1.0);

   // Forward pass: fwd[i] sums the ways of covering the first i bases.
   std::vector<double> fwd(len, kLogZero);
   if (len > 0) fwd[0] = 0.0;
   for (long i = 0; i < len; ++i) {
      long j = i - width;
      if (j >= 0) fwd[i] = add_log((nuc[j] + log_scale_nuc) + fwd[j], fwd[i]);
      j = i - 1;
      if (j >= 0) fwd[i] = add_log((free_bp[s[j]] + log_scale_free) + fwd[j], fwd[i]);
   }

   // Backward pass: back[i] sums the ways of covering bases i to the end. Only the
   // last width + 1 values are needed, so they are kept in a ring. The log weight of
   // a nucleosome starting at i is kept in nuc[i], which isn't needed after that.
   std::vector<double> ring(width + 1, kLogZero);
   auto back = [&](long i) -> double& { return ring[i % (width + 1)]; };
   back(len) = 0.0;
   for (long i = len - 1; i >= 0; --i) {
      double b = kLogZero;
      if (i + width <= len) {
         double x = (nuc[i] + log_scale_nuc) + back(i + width);
         nuc[i] = x + fwd[i];
         b = add_log(x, b);
      }
      double x = (free_bp[s[i]] + log_scale_free) + back(i + 1);
      b = add_log(x, b);
      back(i) = b;
   }
   const double total = len > 0 ? back(0) : 0.0;

   // P(start) = exp(log weight - total), kept between 0 and 1 like
   // SequenceGHMM_cl::ComputeAverageOccupancy does.
   std::vector<double>& prob = fwd;
   for (long i = 0; i < len; ++i) {
      double v = ::exp((i + width <= len ? nuc[i] : kLogZero) - total);
      prob[i] = v > 1.0 ? 1.0 : (v > 0.0 ? v : 0.0);
   }
   return fwd;
}
