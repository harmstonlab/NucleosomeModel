// The model calculations that map_learn_static did for the original pipeline. They
// are done with the same double precision operations in the same order, so the
// results are the same to the last bit.

#ifndef PREDICT_H
#define PREDICT_H

#include <cstdint>
#include <string>
#include <vector>

#include "model.h"

// A, C, G, T as 0, 1, 2, 3. The sequence must hold nothing else.
std::vector<uint8_t> encode(const std::string& seq);

// For each window of model.length() bp, the log probability of the nucleosome model
// compared with its own background model (NucleosomeWeightMatrix_cl). Element p is
// the window that starts at p. Empty if the sequence is shorter than the model.
std::vector<double> window_log_probs(const NucleosomeModel& model, const std::vector<uint8_t>& seq);

// The raw binding of the window that starts at p: the window's log probability minus
// the log of its probability under the uniform model, times the temperature.
double raw_binding(const NucleosomeModel& model, const std::vector<uint8_t>& seq, size_t p,
                   double window_log_prob, double temperature);

// The probability that a nucleosome starts at each position, from the forward-backward
// pass of map_learn_static (SequenceGHMMBasicInst_cl) over two states: a nucleosome
// (weight concentration * window probability ^ temperature) and one free base pair.
// window_log_probs is used as working space and is left empty.
std::vector<double> start_probabilities(const NucleosomeModel& model, const std::vector<uint8_t>& seq,
                                        std::vector<double>&& window_log_probs, double temperature,
                                        double concentration);

#endif
