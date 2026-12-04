// The interpreter state and its stages (docs/ir/o2i-ir-v1.md, section 3).
// Each method follows the function of the same name in the reference
// interpreters (interpreter.py, interpreter.lua).
#pragma once

#include <array>
#include <climits>
#include <unordered_set>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "json.hpp"
#include "layout.hpp"
#include "o2i/ir.hpp"
#include "pattern.hpp"

namespace o2i::ir {

using Strs = std::vector<S>;
constexpr long NIL = LONG_MAX;  // an absent slice bound
constexpr int NO_STRESS = -1;

// ─── strings as codepoint arrays, with Python index rules ──────────────────

inline long len(const S& s) { return static_cast<long>(s.size()); }
// The char at i (negative i counts from the end), or 0 outside the string.
inline char32_t at(const S& s, long i) {
  if (i < 0) i += len(s);
  return (i >= 0 && i < len(s)) ? s[i] : 0;
}
inline void clamp(long& i, long n) {
  if (i < 0) i = std::max(0L, i + n);
  else if (i > n) i = n;
}
inline S sl(const S& s, long i, long j = NIL) {
  long n = len(s);
  clamp(i, n);
  if (j == NIL) j = n;
  else clamp(j, n);
  return j <= i ? S() : s.substr(i, j - i);
}
template <class T>
std::vector<T> lsl(const std::vector<T>& t, long i, long j = NIL) {
  long n = static_cast<long>(t.size());
  clamp(i, n);
  if (j == NIL) j = n;
  else clamp(j, n);
  return j <= i ? std::vector<T>() : std::vector<T>(t.begin() + i, t.begin() + j);
}
inline bool startswith(const S& s, const S& p, long i = 0) {
  if (i > len(s)) return false;
  return s.size() - i >= p.size() && s.compare(i, p.size(), p) == 0;
}
inline bool endswith(const S& s, const S& p) {
  return p.size() <= s.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
inline bool contains(const S& s, const S& p) { return s.find(p) != S::npos; }
inline long find_from(const S& s, const S& p, long i = 0) {
  size_t r = s.find(p, i);
  return r == S::npos ? -1 : static_cast<long>(r);
}
S replace_all(const S& s, const S& a, const S& b);
S join(const Strs& parts, const S& sep = S());
inline S ch(char32_t c) { return S(1, c); }
S ascii(const char* text);

// ─── data of a run ──────────────────────────────────────────────────────────

enum class Kind { Word, Space, Punct, Digit, Unknown };

struct Token {
  Kind kind;
  S grapheme;
  int entry;
  Strs readings;
  int position, length;
  int vowel = -1;  // -1: the token leaves the entry bit as it is
};

struct Branch {
  S ipa;
  int64_t cost;
};
using Branches = std::vector<Branch>;

struct Ctx {
  std::vector<int> entries;
  std::vector<const Token*> tokens;
  std::optional<std::vector<int>> syll_idx;
  std::optional<int> stressed;
  std::set<int> secondary;
  std::optional<std::vector<Branches>> cands;
  S source;
  std::optional<std::vector<int>> aperture;  // 1 open, 0 closed, -1 none
};

struct Path {
  Strs segs;
  int64_t cost;
  Strs graphemes;
};

struct WordSpan {
  S surface;
  bool hyphen_joined, pausal;
};

struct Entry {
  S key;
  Strs cands;
  std::vector<int64_t> costs;
  uint64_t bits;
  bool trie;
  Strs onset;
  std::vector<std::pair<Value, Strs>> positional;
};

struct Rule {
  Strs phonemes, out;
  std::vector<int64_t> aware;
  Value when, slot_when;
  bool trig_next, trig_prev;
  std::optional<S> mutate;
  std::optional<int64_t> mutate_at;
  bool has_seg = false;
  int64_t seg_initial = -1, seg_final = -1;
  Value seg_prev, seg_next;
  std::unordered_map<S, int> index;  // first position of each phoneme
};

struct ContactEntry {
  S donor;
  Value chars;
  std::unordered_map<S, S> words;
  Value rewrite, map;
};

struct TrieNode {
  std::unordered_map<char32_t, int> next;
  int entry = -1;
};

enum CharBit {
  C_known, C_space, C_punct, C_digit, C_alpha, C_letter_or_mark, C_combining, C_mn_mc,
  C_a_mark, C_modifier, C_orth_vowel, C_ipa_vowel, C_basic_vowel, C_front_letter, C_length,
  C_non_syllabic, C_glide, C_offglide, C_nasal_carrier, C_apostrophe, C_hyphen, C_pause,
  C_edge_punct, C_word_letter, C_elision_apostrophe, C_virama, C_vowel_ipa_set,
  C_glide_head, C_elision_h, C_whitespace, C_syllabic_mark, C_mark_spells_nothing, C_supplies_vowel,
  C_vowel_phone, C_nucleus_base, C_syllabic, C_liquid, C_tone_mark, C_COUNT
};
enum EntryBit {
  E_vowel, E_consonant, E_front, E_back, E_palatal, E_emphatic,
  E_base_a, E_base_e, E_base_i, E_base_o, E_base_u, E_base_y,
  E_after_a, E_after_e, E_after_i, E_after_o, E_after_u, E_after_front, E_after_back,
  E_silent_final, E_transparent_final, E_carries_nucleus, E_spells_nothing,
  E_multi_not_mute_digraph, E_holds_vowel, E_readings_hold_vowel, E_orth_vowel_first,
  E_glide_final_key, E_fallback, E_cluster_next, E_cluster_prev, E_coda_nasal_reading,
  E_has_reading, E_glide_vowel_cons, E_glide_vowel_final, E_glide_marker,
  E_takes_inherent, E_silent_before_consonant, E_postvocalic, E_vowel_inherent, E_vowel_inherent_final,
  E_vowel_sign, E_preposed, E_preposed_host, E_preposed_open, E_silent_head, E_head_not_coda,
  E_audible, E_circumfix_tail, E_vowel_nucleus, E_prevocalic_backoff, E_COUNT
};

class Impl {
 public:
  Impl(const std::string& ir_json, const Donors& donors);
  explicit Impl(const Value& doc, const Donors& donors);

  // The public entries, on codepoints.
  S transcribe(const S& text, int width) const;
  Strs syllables(const S& word) const;
  std::pair<S, std::vector<int>> syllabify_text(const S& text, const std::string& mode) const;
  Strs unmapped(const S& text) const;
  void set_lexicon(const std::vector<std::pair<S, S>>& entries);

  S transcribe_word(const S& word, int width) const;
  S nfc(const S& text) const;
  S lower(const S& text) const { return map_chars(lower_, text); }
  S casefold(const S& text) const { return map_chars(casefold_, text); }
  const Value& stress() const { return stress_; }

 private:
  // characters
  uint64_t char_bits(char32_t c) const;
  bool c(char32_t ch, CharBit bit) const { return (char_bits(ch) & cbit_[bit]) != 0; }
  bool e(int entry, EntryBit bit) const { return (entries_[entry].bits & ebit_[bit]) != 0; }
  uint64_t slot_bits(const Ctx& ctx, int j) const;
  bool comb(char32_t ch) const { return c(ch, C_combining); }
  bool vowel_char(char32_t ch) const { return !comb(ch) && (c(ch, C_orth_vowel) || c(ch, C_ipa_vowel)); }
  static S map_chars(const std::unordered_map<char32_t, S>& map, const S& text);
  S prepare(const S& text) const;
  Strs segment(const S& ipa, const Strs* atoms = nullptr) const;
  S sub(const Value& pattern, const Value& tpl, const S& s) const;

  // S1, S4: tokenization
  const S* longest_match(const S& text, long start) const;
  long run(const S& text, long pos, CharBit bit) const;
  std::vector<Token> tokenize(const S& text) const;
  void inherent_vowel(const S& text, long pos, int e, Strs& readings, int& length, int& vowel, long& nucleus_at,
                      const std::vector<Token>& tokens) const;
  long consonant_nucleus_at(const S& text, long pos, const std::vector<Token>& tokens) const;
  long skip_silent_marks(const S& text, long pos) const;
  S unfuse_nucleus(const S& text, long pos, const S& gkey, const std::vector<Token>& tokens) const;
  std::optional<long> preposed(const S& text, long pos, const S& gkey, std::vector<Token>& tokens) const;
  bool head_is_the_onset(const S& gkey, int c, const S& text, long after) const;
  std::pair<const S*, long> match_transparent(const S& text, long start) const;
  bool supplies_vowel_at(const S& text, long pos) const;
  bool is_nucleus(const S& ipa) const;
  bool syllable_has_nucleus(const std::vector<Token>& tokens) const;
  S backoff(const S& text, long pos, S gkey, const std::vector<Token>& tokens) const;
  S hiatus_prefix(const S& text, long pos, const S& gkey) const;
  std::vector<Token> grapheme_tokens(const S& word) const;
  int key_index(const S& key) const { return key_index_.at(key); }
  bool trie_key(const S& key) const { return key_index_.count(key) && trie_keys_.count(key); }

  // S2, S3: words and overrides
  void group_words(const S& text, std::vector<WordSpan>& words) const;
  bool apostrophe_token(const Token& t) const;
  bool internal_apostrophe(const S& text, const Token& t) const;
  bool opens_listed_word(const S& text, const Token& t) const;
  S strip_edges(const S& key) const;
  std::optional<S> whole_word_override(const S& word) const;
  std::vector<std::pair<long, S>> elided_hosts(const S& word) const;
  std::optional<S> override_for(const S& word) const;
  S join_clitic(const S& clitic, const S& host_ipa) const;
  S clitic_ipa(const S& word, long apostrophe) const;
  bool is_cliticless(const S& word, bool elided = true) const;

  // predicates, S6, S7, S8
  bool eval(const Value& p, const Ctx& ctx, int i) const;
  bool syll_rel(const Value& rel, const Ctx& ctx, int i) const;
  S syllable_position(const Ctx& ctx, int j) const;
  Branches branches(const Ctx& ctx, int i, const Token& token) const;
  std::vector<Branches> rescore_pass(const std::vector<std::pair<int, int>>& runs, const std::vector<Token>& tokens,
                                     const std::vector<int>& entries, const std::vector<Branches>& cands,
                                     const std::optional<std::vector<int>>& syll_idx, std::optional<int> stressed,
                                     const std::set<int>& secondary) const;
  std::optional<Branches> rescore_slot(const Ctx& ctx, int i) const;
  std::optional<S> neighbor_mutation(const Ctx& ctx, int i) const;
  std::optional<int> twin_side(const S& ipa, const Ctx& ctx, int i) const;
  bool heterosyllabic(const Ctx& ctx, int i, int step) const;
  std::optional<S> realize(const S& ipa, const Ctx& ctx, int i) const;
  std::optional<S> realize_segments(const Strs& segments, const Ctx& ctx, int i) const;
  bool holds_vowel(const Ctx& ctx, int i) const;
  Ctx inserted_vowel_context(const Ctx& ctx, int i) const;
  std::optional<S> realize_one_segment(const S& seg, const Strs& segments, int k, const Ctx& ctx, int i,
                                       const Ctx& slot_ctx) const;
  long carrier_split(const S& seg) const;
  char32_t carrier_tail(const S& seg) const;
  bool is_carrier(char32_t ch) const { return ch != 0 && c(ch, C_nasal_carrier); }
  Strs splice(const Strs& segs) const;
  void constrain_nasal_carriers(std::vector<Branches>& slots) const;
  std::vector<std::pair<Strs, int64_t>> expand(const std::vector<std::pair<Strs, int64_t>>& beam,
                                               const Branches& branches, int width) const;
  std::vector<Path> word_paths(const S& word, int width) const;

  // S5: written syllables, hiatus, stress
  S strip_silent_tail(S syllable) const;
  S trim_edge(S syllable, bool* trimmed = nullptr) const;
  bool has_orth_vowel(const S& s) const;
  std::vector<int> aperture(const Strs& sylls, const std::vector<int>& syll_idx) const;
  std::set<int> secondary_positions(int n, int stressed) const;
  std::vector<int> map_tokens_to_syllables(const std::vector<Token>& tokens, const Strs& sylls) const;
  S known_only(const S& word) const;
  std::vector<int> nucleus_mask(const S& word, const std::unordered_map<S, std::string>& semivowels,
                                const Value* vowels) const;
  Strs split_nuclei(const S& run, const Strs& diphthongs, const std::set<long>& hiatus,
                    const std::map<long, long>& joins) const;
  Strs with_diphthongs(const S& word, const std::vector<int>& nucleus, const Strs& diphthongs,
                       const Strs& onset_graphemes = {}, const std::set<long>& hiatus = {},
                       const std::map<long, long>& joins = {}) const;
  Strs vowel_groups(const S& word, const std::vector<int>& nucleus) const;
  Strs bundled(const S& word, const std::set<long>& hiatus) const;
  void fragment_cuts(const S& word, std::set<long>& cuts, std::map<long, long>& joins) const;
  Strs units_by(const S& run, const Strs& units, bool fold) const;
  Strs written_units(const S& run) const;
  bool letters_or_marks(const S& run) const;
  bool licit_written_onset(const S& run) const;
  long ending_cut(const S& low) const;
  std::set<long> hiatus_positions(const S& word) const;
  int detect_stress(const S& word, const Strs& sylls) const;
  S rime(const S& syllable) const;
  bool vowel_segment(const S& seg) const { return !seg.empty() && c(seg[0], C_ipa_vowel); }
  S dock_tone_marks(const S& ipa) const;
  S apply_iambic_length(const S& ipa) const;
  Strs syllabify_by_weight(const S& ipa, std::optional<int64_t> max_onset = std::nullopt) const;
  bool holds_diphthong(const S& seg) const;
  int syllable_weight(const S& syllable) const;
  int stress_by_weight(const Strs& sylls) const;

  // S9f: mark placement
  bool licit_onset(const S& run) const;
  template <class Split, class Licit>
  Strs rebalance(const Strs& syllables, const std::vector<int>& nucleus, Split split, Licit licit,
                 const std::set<long>& cuts) const;
  Strs syllabify_for_mark(const S& ipa) const;
  Strs capture_coda_liquids(const Strs& syllables, const std::vector<int>& nucleus) const;
  S prefix_mark(const S& syll, const S& mark) const;
  std::vector<int> merge_sites(const Strs& syllables) const;
  std::map<int, int> vowel_contacts(const Strs& syllables) const;  // 1 hiatus, 2 merge
  std::optional<std::pair<S, S>> split_first_nucleus(const S& syll) const;
  bool align(const Strs& syllables, const Strs& ipa_sylls, Strs& out, std::vector<int>& slots) const;
  bool any_marked(const S& syllable) const;
  std::optional<int> glide_anchored(const Strs* syllables, const Strs& ipa_sylls, int stress_index) const;
  bool ends_in_vowel(const S& ipa) const;
  bool lost_after_stress(const S& ipa, const Strs* syllables, const Strs& ipa_sylls, int stress_index) const;
  Strs glide_to_diphthong(const Strs& syllables, const Strs& ipa_sylls, int stress_index) const;
  S apply_stress_mark(const S& ipa, int stress_index, const Strs* syllables, const Strs* ipa_syllables,
                      const std::vector<int>& secondary = {}, const S* mark = nullptr) const;
  std::vector<std::pair<int, S>> token_index(const std::vector<Token>& tokens, const Strs& graphemes,
                                             const Strs& segments) const;
  std::vector<long> vowel_offsets(const S& ipa) const;
  std::optional<Strs> fold_inserted_nuclei(const S& word, const S& ipa, const Path* path) const;
  std::optional<Strs> cut_written_syllables(const S& word, const S& ipa, const Path* path, const Strs& syllables,
                                            const std::optional<Strs>& division) const;

  // S9: word finalisation, tone, endings
  S collapse_geminates(const S& ipa) const;
  S finalize(const S& word, S ipa, const Path* path, bool collapse) const;
  S computed_tones(const Strs& graphemes, const Strs& segments) const;
  std::vector<std::vector<int>> tone_syllables(const Strs& segments) const;
  S syllable_tone(const Strs& graphemes, const S& ipa) const;
  const Value* match_ending(const Strs& graphemes, long& n) const;
  std::vector<Path> apply_ending(const S& word, std::vector<Path> paths) const;
  std::vector<std::pair<long, long>> vowel_runs(const S& ipa) const;
  S ending_vowels_follow_stress(const Path& path, long tail, const S& ipa) const;
  std::optional<std::pair<S, S>> noncohering_split(const S& word) const;
  std::optional<S> contact_ipa(const S& word) const;

  // S10 to S14: the sentence
  Strs mark_compounds(const std::vector<WordSpan>& words, const Strs& ipa_words) const;
  Strs sandhi(const Strs& words, const Strs& surfaces, const std::vector<bool>& pausal, const Strs& joined) const;
  bool side_holds(const Value& rule, const std::string& side, const S& ipa, const S& surface, const S& joined) const;
  S respell(const S& word) const;
  Strs written_split(const Strs& sylls, const Value& split) const;
  Strs written_join(const Strs& sylls, const Value& join) const;
  Strs written_hiatus(const Strs& sylls, const Value& rule, std::vector<int>& stressed, int& idx) const;
  S dotted(const S& chunk, std::vector<int>& stressed, const Value* split, const Value* join) const;

  // the dialect program
  bool gate(const Value& g, const S& spelling) const;
  bool dpred(const Value& p, const S& x, long i, long n, const S& spelling) const;
  S contextual(const S& x, const S& find, const S& rep, const Value& when, const S& spelling) const;
  Strs split_ws(const S& text) const;
  S lexical(const S& x, const S& spelling, const Value& rules) const;
  S run_program(const Value& steps, S ipa, const S& spelling) const;

  // ─── state ────────────────────────────────────────────────────────────────
  Value ir_;
  struct Donor {
    std::shared_ptr<const Interpreter> it;
    std::unordered_map<S, S> words;
  };
  std::map<S, Donor> donors_;
  std::vector<ContactEntry> contact_;
  uint64_t cbit_[C_COUNT];
  uint64_t ebit_[E_COUNT];
  std::vector<std::array<int64_t, 3>> ranges_;
  mutable std::unordered_map<char32_t, uint64_t> cc_;
  std::unordered_map<char32_t, S> casefold_, lower_, nfd_, presentation_;
  std::unordered_map<char32_t, int> ccc_;
  std::unordered_map<uint64_t, char32_t> compose_;
  std::unordered_set<char32_t> fold_;
  std::unordered_map<S, S> nuclei_;
  Strs nuclei_order_;
  Value tone_;
  std::unordered_map<char32_t, S> tone_classes_, tone_marks_;
  std::map<S, S> tone_table_;
  std::set<S> tone_class_names_;
  Strs tone_atoms_;
  Value rewrites_;
  Value inherent_;
  std::unordered_map<S, Value> endings_;
  std::unordered_set<S> ending_suffix_;
  std::unordered_map<S, std::pair<std::unordered_set<S>, std::unordered_set<S>>> ending_vowels_;
  std::unordered_map<S, Strs> ending_sources_;
  std::vector<Entry> entries_;
  std::unordered_map<S, int> key_index_;
  std::unordered_set<S> trie_keys_;
  long max_key_ = 0;
  std::vector<TrieNode> trie_;
  std::unordered_set<S> fallback_;
  Value word_;
  std::unordered_map<S, S> exceptions_, respell_words_, fragment_words_, lexicon_;
  Value respell_rewrite_;
  Value stress_, syll_, allo_;
  std::vector<Rule> rules_;
  Strs allo_atoms_;
  std::optional<std::unordered_map<S, Strs>> allophone_map_;
  Strs mark_atoms_, affricates_, tone_dock_;
  S tilde_;
  mutable std::unordered_map<S, std::set<long>> hiatus_cache_;
  mutable std::unordered_map<S, Strs> syll_cache_;
  mutable std::map<const Strs*, std::unordered_map<S, Strs>> seg_cache_;
  std::unordered_set<S> cliticless_;
  std::set<Strs> mark_table_;
  Strs hiatus_endings_;
  bool hiatus_on_ = false;
  std::unordered_map<S, std::string> semivowels_;
  std::optional<Value> vowel_letters_;
  Value onsets_;
  Strs onset_units_;
  std::set<Strs> onset_table_;
  std::unordered_set<S> onset_velar_;
  bool cuts_on_ = false;
  std::unordered_set<S> silent_stress_marks_;
};

}  // namespace o2i::ir
