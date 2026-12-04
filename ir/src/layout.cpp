// The readable form of a canonical IR document (layout.py decode): each
// string index becomes its string, each entry index its key, and each
// pattern its compiled form.
#include "layout.hpp"

#include <map>
#include <memory>

#include "o2i/ir.hpp"
#include "pattern.hpp"

namespace o2i::ir {

namespace {

struct Type;
using T = std::shared_ptr<const Type>;

struct Type {
  enum K { Str, Int, Pat, Opaque, SSet, Pred, Gate, DPred, Tpl, ESet, List, Pair, Obj } k;
  T a, b;
  std::map<std::string, T, std::less<>> fields;
};

T leaf(Type::K k) { return std::make_shared<Type>(Type{k, nullptr, nullptr, {}}); }
const T S_ = leaf(Type::Str), I_ = leaf(Type::Int), PAT = leaf(Type::Pat), OPAQUE = leaf(Type::Opaque),
        SSET = leaf(Type::SSet), PRED = leaf(Type::Pred), GATE = leaf(Type::Gate), DPRED = leaf(Type::DPred),
        TPL = leaf(Type::Tpl), ESET = leaf(Type::ESet);
T L(T t) { return std::make_shared<Type>(Type{Type::List, std::move(t), nullptr, {}}); }
T Pr(T a, T b) { return std::make_shared<Type>(Type{Type::Pair, std::move(a), std::move(b), {}}); }
T O(std::map<std::string, T, std::less<>> f) { return std::make_shared<Type>(Type{Type::Obj, nullptr, nullptr, std::move(f)}); }

const T& layout() {
  static const T rule = O({{"phonemes", L(S_)}, {"out", L(S_)}, {"aware", L(I_)}, {"when", PRED}, {"slot_when", PRED},
                           {"trig_next", I_}, {"trig_prev", I_}, {"mutate", S_}, {"mutate_at", I_},
                           {"seg", O({{"initial", I_}, {"final", I_}, {"prev", SSET}, {"next", SSET}})}});
  static const T step = O({{"gate", GATE}, {"kind", OPAQUE}, {"find", S_}, {"rep", S_}, {"pattern", PAT},
                           {"template", TPL}, {"on", SSET}, {"off", SSET}, {"when_on", I_}, {"map", L(L(S_))},
                           {"rules", L(L(S_))}, {"when", DPRED}});
  static const T rewrite = O({{"pattern", PAT}, {"template", TPL}});
  static const T root = O({
      {"entries", L(O({{"key", S_}, {"cands", L(S_)}, {"costs", L(I_)}, {"bits", I_}, {"trie", I_},
                       {"onset", L(S_)}, {"positional", L(Pr(PRED, L(S_)))}}))},
      {"fallback", SSET},
      {"word", O({{"exceptions", L(L(S_))}, {"words", L(L(S_))}, {"internal_apostrophe", I_},
                  {"apostrophe_elision", I_}, {"collapse_geminates", I_}, {"context_beam", I_},
                  {"tone_dock", L(S_)}, {"clitic_marks", SSET}, {"silent_stress_marks", SSET},
                  {"virama_final", S_}})},
      {"beam", O({{"tilde", S_}})},
      {"allophone_map", L(Pr(S_, L(S_)))},
      {"syllable",
       O({{"diphthongs", L(S_)}, {"onset_graphemes", SSET}, {"semivowels", L(L(S_))},
          {"closed_hiatus", O({{"pairs", L(S_)}, {"onsets", L(S_)}, {"codas", L(S_)}, {"atonic_onsets", L(S_)},
                               {"written_codas", L(S_)}, {"multi_keys", L(S_)}})},
          {"final_diphthongs", O({{"diphthongs", L(S_)}, {"finals", L(S_)}})},
          {"vowel_letters", SSET}, {"silent_tail", SSET},
          {"onsets", O({{"max", I_}, {"units", L(S_)}, {"velar", SSET}, {"table", L(L(S_))}})},
          {"written_split", SSET}, {"written_join", SSET}, {"cut_pairs", SSET},
          {"glide_hiatus", O({{"glides", SSET}, {"before", L(S_)}, {"codas", SSET}, {"diphthong_words", SSET}})},
          {"stem_cuts", L(Pr(S_, L(I_)))},
          {"prefix_cuts", L(O({{"prefix", S_}, {"onset", SSET}, {"stems", L(S_)}}))},
          {"seams", O({{"suffixes", L(O({{"pattern", PAT}, {"cut", I_}}))}, {"stems", L(S_)}, {"next", SSET},
                       {"closed_next", O({{"letters", SSET}, {"vowels", SSET}})}})},
          {"foreign", O({{"pattern", PAT}, {"nuclei", L(S_)}, {"finals", L(Pr(S_, L(S_)))}})},
          {"hiatus_endings", L(S_)}})},
      {"stress",
       O({{"mark", S_}, {"secondary_mark", S_}, {"alternating", I_}, {"prefixes", L(S_)}, {"schwa_rimes", SSET},
          {"coda_liquid", I_}, {"accent2", O({{"mark", S_}, {"finals", SSET}})},
          {"iambic", O({{"max_onset", I_}})}, {"marked", SSET}, {"final", L(S_)}, {"penult", L(S_)},
          {"antepenult", L(S_)}, {"default", I_}, {"cliticless", SSET}, {"compound_last", I_},
          {"mark_diphthongs", L(S_)}, {"tonic_after_diphthong", L(S_)}, {"stand_in", S_}, {"apply", I_},
          {"contact_units", L(S_)}, {"silent_units", SSET}, {"ipa_diphthongs", L(S_)}, {"ipa_count", I_},
          {"mark_onsets", O({{"max", I_}, {"velar", S_}, {"table", L(L(S_))}})},
          {"weight", O({{"max_onset", I_}, {"superheavy_final", I_}})},
          {"noncohering", O({{"suffixes", L(S_)}, {"exceptions", SSET}})}})},
      {"atoms", O({{"mark", L(S_)}, {"affricates", L(S_)}})},
      {"allophony", O({{"passes", I_}, {"atoms", L(S_)}, {"geminate", I_}, {"rules", L(rule)}})},
      {"sandhi", L(O({{"left", PAT}, {"right", PAT}, {"obligatory", I_}, {"left_out", TPL}, {"right_out", TPL},
                      {"left_spelling", PAT}, {"right_spelling", PAT}, {"left_joined_spelling", PAT},
                      {"right_joined_spelling", PAT}, {"pause", I_}}))},
      {"dialect", L(step)},
      {"char_maps", O({{"casefold", L(Pr(I_, S_))}, {"plain_lower", L(Pr(I_, S_))}, {"nfd", L(Pr(I_, S_))},
                       {"ccc", L(L(I_))}, {"compose", L(L(I_))}, {"presentation", L(Pr(I_, S_))},
                       {"fold", SSET}})},
      {"consonant_nuclei", L(Pr(S_, S_))},
      {"tone", O({{"classes", L(Pr(S_, S_))}, {"marks", L(Pr(S_, S_))}, {"no_mark", S_}, {"dead_codas", L(S_)},
                  {"table", L(L(S_))}, {"atoms", L(S_)}})},
      {"rewrites", L(rewrite)},
      {"inherent", O({{"vowel", S_}, {"final", S_}, {"coda_no", I_}, {"signs", L(Pr(S_, I_))}})},
      {"endings", O({{"table", L(O({{"key", S_}, {"ipa", S_}, {"alts", L(S_)}, {"costs", L(I_)}}))},
                     {"suffix", SSET},
                     {"vowels", L(O({{"key", S_}, {"reduced", SSET}, {"readings", SSET}}))},
                     {"sources", L(O({{"surface", S_}, {"vowels", SSET}}))}})},
      {"phonemes", SSET},
      {"contact", L(O({{"donor", S_}, {"donor_revision", S_}, {"chars", SSET}, {"words", L(L(S_))},
                       {"rewrite", L(rewrite)}, {"map", L(L(S_))}}))},
      {"respell", O({{"words", L(L(S_))}, {"rewrite", L(rewrite)}})},
  });
  return root;
}

// The argument types of each predicate node; nullptr marks "every argument a predicate".
using Args = std::map<std::string, std::vector<T>, std::less<>>;

const Args& pred_args(Type::K k) {
  static const Args slot = {
      {"and", {}}, {"or", {}}, {"not", {PRED}}, {"true", {}}, {"false", {}}, {"exists", {I_}},
      {"ebit", {I_, I_}}, {"entry_in", {I_, ESET}}, {"top_in", {I_, SSET}}, {"top_seg_in", {I_, I_, SSET}},
      {"syll", {OPAQUE}}, {"word_in", {SSET}}, {"word_has", {SSET}}, {"syllpos", {I_, OPAQUE}},
      {"word_final", {}}, {"count", {OPAQUE, OPAQUE, PRED, I_, OPAQUE}}, {"word_has_entry", {ESET}},
      {"reading_vowel", {I_}}, {"top_nucleus", {OPAQUE}}};
  static const Args gate = {{"and", {}}, {"or", {}}, {"not", {GATE}}, {"true", {}}, {"spell_search", {PAT}},
                            {"spell_empty", {}}};
  static const Args dpred = {{"and", {}}, {"or", {}}, {"not", {DPRED}}, {"true", {}}, {"back_reach", {SSET, SSET}},
                             {"at_in", {I_, SSET}}, {"at_end_or_in", {SSET}}, {"ahead_match", {I_, PAT}},
                             {"covered_by", {SSET}}, {"later_has", {SSET}}, {"spell", {GATE}}};
  return k == Type::Pred ? slot : k == Type::Gate ? gate : dpred;
}

struct Walker {
  std::vector<S> strings;
  std::vector<S> keys;

  const S& str(const Value& v) const { return strings.at(static_cast<size_t>(v.num())); }

  Value walk(const T& t, const Value& v) const {
    switch (t->k) {
      case Type::Str: return Value::str(str(v));
      case Type::Int:
      case Type::Opaque: return v;
      case Type::Pat: {
        Value out = v;
        out.k = Value::K::Pat;
        out.p = std::make_shared<Pattern>(Pattern::compile(v));
        return out;
      }
      case Type::SSet:
      case Type::ESet: {
        Value::List out;
        for (size_t x = 0; x < v.size(); ++x)
          out.push_back(Value::str(t->k == Type::SSet ? str(v[x]) : keys.at(static_cast<size_t>(v[x].num()))));
        return Value::list(std::move(out));
      }
      case Type::Tpl: {
        Value::List out;
        for (size_t x = 0; x < v.size(); ++x) {
          const Value& part = v[x];
          out.push_back(Value::list({part[0], part[0].is("lit") ? Value::str(str(part[1])) : part[1]}));
        }
        return Value::list(std::move(out));
      }
      case Type::Pred:
      case Type::Gate:
      case Type::DPred: {
        const Args& table = pred_args(t->k);
        std::string op = narrow(v[0].text());
        auto it = table.find(op);
        if (it == table.end()) throw Error("unknown predicate node " + op);
        Value::List out{v[0]};
        bool preds = op == "and" || op == "or";
        if (preds) {
          for (size_t x = 1; x < v.size(); ++x) out.push_back(walk(t, v[x]));
        } else {
          for (size_t x = 0; x < it->second.size() && x + 1 < v.size(); ++x)
            out.push_back(walk(it->second[x], v[x + 1]));
        }
        return Value::list(std::move(out));
      }
      case Type::List: {
        Value::List out;
        for (size_t x = 0; x < v.size(); ++x) out.push_back(walk(t->a, v[x]));
        return Value::list(std::move(out));
      }
      case Type::Pair:
        return Value::list({walk(t->a, v[0]), walk(t->b, v[1])});
      case Type::Obj: {
        Value::Obj out;
        for (const auto& [key, x] : *v.o) {
          auto f = t->fields.find(key);
          if (f == t->fields.end()) throw Error("unknown IR field " + key);
          if (!x.null()) out[key] = walk(f->second, x);
        }
        return Value::obj(std::move(out));
      }
    }
    return v;
  }
};

}  // namespace

std::string narrow(const S& s) {
  std::string out;
  for (char32_t c : s) out += c < 0x80 ? static_cast<char>(c) : '?';
  return out;
}

Value decode(const Value& doc) {
  Walker w;
  const Value& strings = doc.get("strings");
  for (size_t x = 0; x < strings.size(); ++x) {
    S s;
    for (size_t y = 0; y < strings[x].size(); ++y) s += static_cast<char32_t>(strings[x][y].num());
    w.strings.push_back(std::move(s));
  }
  const Value& entries = doc.get("entries");
  for (size_t x = 0; x < entries.size(); ++x) w.keys.push_back(w.str(entries[x].get("key")));
  Value::Obj body;
  const T& root = layout();
  for (const auto& [key, v] : *doc.o)
    if (root->fields.count(key) && !v.null()) body[key] = v;
  Value ir = w.walk(root, Value::obj(std::move(body)));
  (*ir.o)["ir_version"] = doc.get("ir_version");
  (*ir.o)["lang"] = doc.get("lang");
  (*ir.o)["ranges"] = doc.get("chars").get("ranges");
  (*ir.o)["bits"] = doc.get("bits").null() ? Value::obj() : doc.get("bits");
  return ir;
}

}  // namespace o2i::ir
