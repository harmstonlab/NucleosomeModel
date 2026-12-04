#include "model.h"

#include <cmath>
#include <cstdlib>
#include <map>

// Made by the Makefile from models/*.gxw.
#include "models_data.h"

namespace {

using Attributes = std::map<std::string, std::string>;

struct Element {
   Attributes attributes;
   std::string body;
};

// Reads name="value" pairs from tag text such as ' Name="Nuc74" Order="0">'.
Attributes parse_attributes(const std::string& text)
{
   Attributes attributes;
   size_t pos = 0;
   while (true) {
      size_t eq = text.find('=', pos);
      if (eq == std::string::npos) break;
      size_t name_begin = text.find_last_of(" \t\r\n", eq);
      name_begin = name_begin == std::string::npos ? pos : name_begin + 1;
      size_t open = text.find('"', eq);
      if (open == std::string::npos) break;
      size_t close = text.find('"', open + 1);
      if (close == std::string::npos) break;
      attributes[text.substr(name_begin, eq - name_begin)] = text.substr(open + 1, close - open - 1);
      pos = close + 1;
   }
   return attributes;
}

// All <tag ...>body</tag> elements in xml, in order. Without a closing tag the body
// is empty.
std::vector<Element> find_elements(const std::string& xml, const std::string& tag, bool with_body)
{
   std::vector<Element> elements;
   std::string open = "<" + tag + " ";
   std::string close = "</" + tag + ">";
   size_t pos = 0;
   while ((pos = xml.find(open, pos)) != std::string::npos) {
      size_t tag_end = xml.find('>', pos);
      if (tag_end == std::string::npos) break;
      Element e;
      e.attributes = parse_attributes(xml.substr(pos + open.size(), tag_end - pos - open.size()));
      pos = tag_end + 1;
      if (with_body) {
         size_t body_end = xml.find(close, pos);
         if (body_end == std::string::npos) break;
         e.body = xml.substr(pos, body_end - pos);
         pos = body_end + close.size();
      }
      elements.push_back(e);
   }
   return elements;
}

std::vector<std::string> split(const std::string& s, char sep)
{
   std::vector<std::string> parts;
   size_t pos = 0;
   while (true) {
      size_t next = s.find(sep, pos);
      parts.push_back(s.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
      if (next == std::string::npos) break;
      pos = next + 1;
   }
   return parts;
}

bool parse_number(const std::string& s, double& value)
{
   if (s.empty()) return false;
   char* end = nullptr;
   value = std::strtod(s.c_str(), &end);
   return *end == '\0';
}

bool parse_markov(const Element& e, MarkovMatrix& m, std::string& err)
{
   m.name = e.attributes.count("Name") ? e.attributes.at("Name") : "";
   double order = 0;
   if (!e.attributes.count("Order") || !parse_number(e.attributes.at("Order"), order) || order < 0 || order > 8) {
      err = "matrix " + m.name + " has no valid order";
      return false;
   }
   m.order = static_cast<int>(order);
   m.rows.assign(m.order + 1, {});
   std::vector<std::vector<bool>> seen(m.order + 1);
   for (int k = 0; k <= m.order; ++k) {
      m.rows[k].assign(size_t(1) << (2 * k), {0.0, 0.0, 0.0, 0.0});
      seen[k].assign(m.rows[k].size(), false);
   }

   for (const Element& row : find_elements(e.body, "Order", false)) {
      double level = 0;
      if (!row.attributes.count("Markov") || !parse_number(row.attributes.at("Markov"), level) ||
          level < 0 || level > m.order) {
         err = "matrix " + m.name + " has a row with a bad Markov level";
         return false;
      }
      int k = static_cast<int>(level);
      size_t context = 0;
      if (k > 0) {
         std::vector<std::string> parents = split(row.attributes.count("Parents") ? row.attributes.at("Parents") : "", ';');
         if (static_cast<int>(parents.size()) != k) {
            err = "matrix " + m.name + " has a row with the wrong number of parents";
            return false;
         }
         for (const std::string& p : parents) {
            double base = 0;
            if (!parse_number(p, base) || base < 0 || base > 3) {
               err = "matrix " + m.name + " has a bad parent";
               return false;
            }
            context = context * 4 + static_cast<size_t>(base);
         }
      }
      std::vector<std::string> weights = split(row.attributes.count("Weights") ? row.attributes.at("Weights") : "", ';');
      if (weights.size() != 4) {
         err = "matrix " + m.name + " has a row without 4 weights";
         return false;
      }
      for (int x = 0; x < 4; ++x) {
         if (!parse_number(weights[x], m.rows[k][context][x])) {
            err = "matrix " + m.name + " has a bad weight";
            return false;
         }
      }
      seen[k][context] = true;
   }

   for (int k = 0; k <= m.order; ++k)
      for (bool s : seen[k])
         if (!s) {
            err = "matrix " + m.name + " is missing rows";
            return false;
         }
   return true;
}

void compute_logs(MarkovMatrix& m)
{
   m.forward.assign(m.order + 1, {});
   m.reverse.assign(m.order + 1, {});
   for (int k = 0; k <= m.order; ++k) {
      for (const std::array<double, 4>& row : m.rows[k])
         for (double w : row) m.forward[k].push_back(std::log(w));
      // Complementing every digit of a code made of k + 1 bases gives n - 1 - code.
      const size_t n = m.forward[k].size();
      m.reverse[k].resize(n);
      for (size_t code = 0; code < n; ++code) m.reverse[k][code] = m.forward[k][n - 1 - code];
   }
}

}  // namespace

bool load_model(NucleosomeModel& model, std::string& err)
{
   std::map<std::string, MarkovMatrix> markov;
   std::vector<std::string> composite;
   for (const Element& e : find_elements(kNucleosomeModelGxw, "WeightMatrix", true)) {
      std::string type = e.attributes.count("Type") ? e.attributes.at("Type") : "";
      std::string name = e.attributes.count("Name") ? e.attributes.at("Name") : "";
      if (type == "MarkovOrder") {
         MarkovMatrix m;
         if (!parse_markov(e, m, err)) return false;
         markov[name] = m;
      } else if (type == "Nucleosome" && name == "Nucleosome") {
         for (const Element& sub : find_elements(e.body, "SubMatrix", false))
            composite.push_back(sub.attributes.count("Name") ? sub.attributes.at("Name") : "");
      }
   }

   // The first sub-matrix is the background, the others are the chain from the dyad
   // outwards.
   if (composite.size() < 2) {
      err = "the Nucleosome matrix is missing";
      return false;
   }
   for (const std::string& name : composite) {
      if (!markov.count(name)) {
         err = "the matrix " + name + " is missing";
         return false;
      }
   }
   model.background = markov[composite[0]];
   model.chain.clear();
   for (size_t i = 1; i < composite.size(); ++i) model.chain.push_back(markov[composite[i]]);

   std::vector<MarkovMatrix>& chain = model.chain;
   if (chain[0].order != 0) {
      err = "the dyad matrix isn't order 0";
      return false;
   }
   for (size_t k = 1; k < chain.size(); ++k) {
      if (chain[k].order != 1) {
         err = "the matrix " + chain[k].name + " isn't order 1";
         return false;
      }
   }

   // Turn the chain into probabilities, in the same way and order as map_learn_static
   // (NucleosomeWeightMatrix_cl::UpdateMyParametersWeights2Probabilities). Going from
   // the outside in, each row of matrix k is normalised, and its total is moved into
   // the weight of the base it follows in matrix k-1. The dyad matrix is then made
   // the same on both strands and normalised.
   for (size_t k = chain.size() - 1; k >= 1; --k) {
      std::array<double, 4> total;
      for (int context = 0; context < 4; ++context) {
         std::array<double, 4>& w = chain[k].rows[1][context];
         double sum = 0.0;
         for (int x = 0; x < 4; ++x) sum += w[x];
         double f = 1.0 / sum;
         for (int x = 0; x < 4; ++x) w[x] = f * w[x];
         total[context] = 1.0 / f;
      }
      MarkovMatrix& prev = chain[k - 1];
      for (std::array<double, 4>& w : prev.rows[prev.order])
         for (int x = 0; x < 4; ++x) w[x] = w[x] * total[x];
   }
   std::array<double, 4>& dyad = chain[0].rows[0][0];
   for (int a = 0; a < 2; ++a) {
      double s = dyad[a] + dyad[3 - a];
      dyad[a] = s;
      dyad[3 - a] = s;
   }
   double sum = 0.0;
   for (int x = 0; x < 4; ++x) sum += dyad[x];
   double f = 1.0 / sum;
   for (int x = 0; x < 4; ++x) dyad[x] = f * dyad[x];

   compute_logs(model.background);
   for (MarkovMatrix& m : chain) compute_logs(m);

   // The uniform model
   std::vector<Element> uniform = find_elements(kUniformGxw, "WeightMatrix", true);
   MarkovMatrix u;
   if (uniform.empty() || !parse_markov(uniform[0], u, err)) {
      if (err.empty()) err = "the uniform model is missing";
      return false;
   }
   if (u.order != 0) {
      err = "the uniform model isn't order 0";
      return false;
   }
   model.uniform = u.rows[0][0];
   for (int x = 0; x < 4; ++x) model.log_uniform[x] = std::log(model.uniform[x]);

   if (model.length() != 147) {
      err = "the model isn't 147 bp long";
      return false;
   }
   return true;
}
