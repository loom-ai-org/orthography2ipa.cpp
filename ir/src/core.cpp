// The interpreter set-up, characters, S1 to S4 (tokens, words, overrides).
#include <algorithm>
#include <fstream>
#include <sstream>

#include "impl.hpp"
#include "utf.hpp"

namespace o2i::ir {

// ─── string helpers ─────────────────────────────────────────────────────────

S replace_all(const S& s, const S& a, const S& b) {
  S out;
  if (a.empty()) {
    out = b;
    for (char32_t c : s) {
      out += c;
      out += b;
    }
    return out;
  }
  size_t pos = 0;
  while (true) {
    size_t x = s.find(a, pos);
    if (x == S::npos) break;
    out.append(s, pos, x - pos);
    out += b;
    pos = x + a.size();
  }
  out.append(s, pos, S::npos);
  return out;
}

S join(const Strs& parts, const S& sep) {
  S out;
  for (size_t k = 0; k < parts.size(); ++k) {
    if (k) out += sep;
    out += parts[k];
  }
  return out;
}

S ascii(const char* text) {
  S out;
  for (; *text; ++text) out += static_cast<char32_t>(static_cast<unsigned char>(*text));
  return out;
}

namespace {

// The semantics version of every primitive and predicate node (section 8.1).
const std::map<std::string, int>& semantics() {
  static const std::map<std::string, int> table = {
      {"codepoint_map", 1}, {"contact", 1}, {"respell", 1}, {"pattern", 1}, {"trie", 1}, {"bits", 1},
      {"predicate", 1}, {"candidates", 1}, {"beam", 1}, {"splitter", 1}, {"decision", 1}, {"sequencer", 1},
      {"segment", 1}, {"word_has", 1}, {"spell_gate", 1}, {"positional_rewrite", 1}, {"gated_map", 1},
      {"aligned_rewrite", 1}, {"allophony", 1}, {"mark_placement", 1}, {"sandhi", 1}, {"sandhi_spelling", 1},
      {"sandhi_joined", 1}, {"sandhi_pause", 1}, {"rewrite", 1}, {"endings", 1}, {"inherent", 1},
      {"written_onsets", 1}, {"vowel_letters", 1}, {"secondary", 1}, {"aperture", 1}, {"prefixes", 1},
      {"coda_liquid", 1}, {"mutate", 1}, {"accent2", 1}, {"fold", 1}, {"tone_dock", 1}, {"iambic", 1},
      {"prevocalic_backoff", 1}, {"ipa_count", 1}, {"consonant_nuclei", 1}, {"computed_tone", 1},
      {"internal_apostrophe", 1}, {"apostrophe_elision", 1}, {"collapse_geminates", 1}, {"context_beam", 1},
      {"clitic_marks", 1}, {"silent_stress_marks", 1}, {"overrides", 1}, {"words", 1}, {"allophone_map", 1},
      {"hiatus", 2}, {"semivowels", 1}, {"cliticless", 1}, {"compound_last", 1}, {"noncohering", 1},
      {"tonic_after_diphthong", 1}, {"ipa_diphthongs", 1}, {"mark_onsets", 1}, {"allophony_geminate", 1},
      {"written_split", 1}, {"written_join", 1}, {"written_codas", 1}, {"cut_pairs", 1}, {"glide_hiatus", 1},
      {"stem_cuts", 1}, {"prefix_cuts", 1}, {"seams", 1}, {"seam_closed_next", 1}, {"foreign_nuclei", 1},
      {"weight", 1}, {"virama_final", 1}, {"vowel_signs", 1}, {"preposed", 1},
      {"node.and", 1}, {"node.or", 1}, {"node.not", 1}, {"node.true", 1}, {"node.false", 1},
      {"node.exists", 1}, {"node.ebit", 1}, {"node.entry_in", 1}, {"node.top_in", 1}, {"node.top_seg_in", 1},
      {"node.syll", 1}, {"node.word_in", 1}, {"node.word_has", 1}, {"node.syllpos", 1}, {"node.word_final", 1},
      {"node.count", 1}, {"node.word_has_entry", 1}, {"node.reading_vowel", 1},
      {"syll.has_stress", 1}, {"syll.idx_eq_stressed", 1}, {"syll.idx_lt_stressed", 1},
      {"syll.idx_gt_stressed", 1}, {"syll.idx_eq_stressed_minus_1", 1}, {"syll.idx_in_secondary", 1},
      {"syll.open", 1}, {"syll.closed", 1}, {"node.top_nucleus", 1},
  };
  return table;
}

const char* const CHAR_NAMES[C_COUNT] = {
    "known", "space", "punct", "digit", "alpha", "letter_or_mark", "combining", "mn_mc",
    "a_mark", "modifier", "orth_vowel", "ipa_vowel", "basic_vowel", "front_letter", "length",
    "non_syllabic", "glide", "offglide", "nasal_carrier", "apostrophe", "hyphen", "pause",
    "edge_punct", "word_letter", "elision_apostrophe", "virama", "vowel_ipa_set",
    "glide_head", "elision_h", "whitespace", "syllabic_mark", "mark_spells_nothing", "supplies_vowel",
    "vowel_phone", "nucleus_base", "syllabic", "liquid", "tone_mark"};
const char* const ENTRY_NAMES[E_COUNT] = {
    "vowel", "consonant", "front", "back", "palatal", "emphatic",
    "base_a", "base_e", "base_i", "base_o", "base_u", "base_y",
    "after_a", "after_e", "after_i", "after_o", "after_u", "after_front", "after_back",
    "silent_final", "transparent_final", "carries_nucleus", "spells_nothing",
    "multi_not_mute_digraph", "holds_vowel", "readings_hold_vowel", "orth_vowel_first",
    "glide_final_key", "fallback", "cluster_next", "cluster_prev", "coda_nasal_reading",
    "has_reading", "glide_vowel_cons", "glide_vowel_final", "glide_marker",
    "takes_inherent", "silent_before_consonant", "postvocalic", "vowel_inherent", "vowel_inherent_final",
    "vowel_sign", "preposed", "preposed_host", "preposed_open", "silent_head", "head_not_coda",
    "audible", "circumfix_tail", "vowel_nucleus", "prevocalic_backoff"};

std::string version_text(const Value& v) { return v.null() ? "nil" : std::to_string(v.num()); }

Strs strs(const Value& list) {
  Strs out;
  for (size_t k = 0; k < list.size(); ++k) out.push_back(list[k].text());
  return out;
}

std::unordered_map<char32_t, S> char_map(const Value& list) {
  std::unordered_map<char32_t, S> m;
  for (size_t k = 0; k < list.size(); ++k) m[static_cast<char32_t>(list[k][0].num())] = list[k][1].text();
  return m;
}

// The first position of each name in the IR's bit list.
std::map<std::string, int> first_index(const Value& names) {
  std::map<std::string, int> idx;
  for (size_t k = names.size(); k-- > 0;) idx[narrow(names[k].text())] = static_cast<int>(k);
  return idx;
}

}  // namespace

// ─── set-up ─────────────────────────────────────────────────────────────────

Impl::Impl(const std::string& ir_json, const Donors& donors) : Impl(parse_json(ir_json), donors) {}

Impl::Impl(const Value& doc, const Donors& donors) {
  const Value& version = doc.get("ir_version");
  if (!(version.k == Value::K::Int && version.i == 1))
    throw Error("unsupported ir_version " + version_text(version));
  const Value& primitives = doc.get("primitives");
  if (primitives.k == Value::K::Obj) {
    for (const auto& [name, v] : *primitives.o) {  // std::map: sorted names
      auto known = semantics().find(name);
      if (known == semantics().end() || v.k != Value::K::Int || known->second != v.i)
        throw Error("unsupported primitive version: " + name + " needs " + version_text(v) +
                    ", this interpreter has " + (known == semantics().end() ? "nil" : std::to_string(known->second)));
    }
  }
  ir_ = decode(doc);
  for (const auto& [code, d] : donors) {
    Donor own{d.interpreter, {}};
    for (const auto& [k, v] : d.words) own.words[from_utf8(k)] = from_utf8(v);
    donors_[from_utf8(code)] = std::move(own);
  }
  const Value& contact = ir_.get("contact");
  for (size_t k = 0; k < contact.size(); ++k) {
    const Value& c = contact[k];
    ContactEntry entry{c.get("donor").text(), c.get("chars"), {}, c.get("rewrite"), c.get("map")};
    for (size_t x = 0; x < c.get("words").size(); ++x)
      entry.words[c.get("words")[x][0].text()] = c.get("words")[x][1].text();
    contact_.push_back(std::move(entry));
  }

  auto cidx = first_index(ir_.get("bits").get("char"));
  auto eidx = first_index(ir_.get("bits").get("entry"));
  std::vector<std::string> missing, emissing;
  for (const char* n : CHAR_NAMES)
    if (!cidx.count(n)) missing.push_back(n);
  for (const char* n : ENTRY_NAMES)
    if (!eidx.count(n)) emissing.push_back(n);
  std::sort(missing.begin(), missing.end());
  std::sort(emissing.begin(), emissing.end());
  missing.insert(missing.end(), emissing.begin(), emissing.end());
  if (!missing.empty()) {
    std::string text;
    for (size_t k = 0; k < missing.size(); ++k) text += (k ? ", " : "") + missing[k];
    throw Error("the IR's bit table lacks " + text);
  }
  for (int n = 0; n < C_COUNT; ++n) cbit_[n] = uint64_t{1} << cidx[CHAR_NAMES[n]];
  for (int n = 0; n < E_COUNT; ++n) ebit_[n] = uint64_t{1} << eidx[ENTRY_NAMES[n]];
  const Value& ranges = ir_.get("ranges");
  for (size_t k = 0; k < ranges.size(); ++k)
    ranges_.push_back({ranges[k][0].num(), ranges[k][1].num(), ranges[k][2].num()});

  const Value& maps = ir_.get("char_maps");
  casefold_ = char_map(maps.get("casefold"));
  lower_ = char_map(maps.get("plain_lower"));
  nfd_ = char_map(maps.get("nfd"));
  for (size_t k = 0; k < maps.get("ccc").size(); ++k)
    ccc_[static_cast<char32_t>(maps.get("ccc")[k][0].num())] = static_cast<int>(maps.get("ccc")[k][1].num());
  for (size_t k = 0; k < maps.get("compose").size(); ++k) {
    const Value& row = maps.get("compose")[k];
    compose_[(static_cast<uint64_t>(row[0].num()) << 32) | static_cast<uint64_t>(row[1].num())] =
        static_cast<char32_t>(row[2].num());
  }
  presentation_ = char_map(maps.get("presentation"));
  for (const S& f : strs(maps.get("fold")))
    if (f.size() == 1) fold_.insert(f[0]);

  for (size_t k = 0; k < ir_.get("consonant_nuclei").size(); ++k) {
    const Value& pr = ir_.get("consonant_nuclei")[k];
    if (!nuclei_.count(pr[0].text())) nuclei_order_.push_back(pr[0].text());
    nuclei_[pr[0].text()] = pr[1].text();
  }
  tone_ = ir_.get("tone");
  if (tone_.truthy()) {
    for (size_t k = 0; k < tone_.get("classes").size(); ++k) {
      const Value& pr = tone_.get("classes")[k];
      if (pr[0].text().size() == 1) tone_classes_[pr[0].text()[0]] = pr[1].text();
    }
    for (size_t k = 0; k < tone_.get("marks").size(); ++k) {
      const Value& pr = tone_.get("marks")[k];
      if (pr[0].text().size() == 1) tone_marks_[pr[0].text()[0]] = pr[1].text();
    }
    for (size_t k = 0; k < tone_.get("table").size(); ++k) {
      const Value& row = tone_.get("table")[k];
      S key = row[0].text() + U'\0' + row[1].text() + U'\0' + row[2].text();
      tone_table_.emplace(key, row[3].text());
      tone_class_names_.insert(row[0].text());
    }
    tone_atoms_ = strs(tone_.get("atoms"));
  }
  rewrites_ = ir_.get("rewrites");
  inherent_ = ir_.get("inherent");
  const Value& endings = ir_.get("endings");
  if (endings.truthy()) {
    for (size_t k = 0; k < endings.get("table").size(); ++k)
      endings_[endings.get("table")[k].get("key").text()] = endings.get("table")[k];
    for (const S& x : strs(endings.get("suffix"))) ending_suffix_.insert(x);
    for (size_t k = 0; k < endings.get("vowels").size(); ++k) {
      const Value& v = endings.get("vowels")[k];
      auto& slot = ending_vowels_[v.get("key").text()];
      slot = {};
      for (const S& x : strs(v.get("reduced"))) slot.first.insert(x);
      for (const S& x : strs(v.get("readings"))) slot.second.insert(x);
    }
    for (size_t k = 0; k < endings.get("sources").size(); ++k) {
      const Value& v = endings.get("sources")[k];
      ending_sources_[v.get("surface").text()] = strs(v.get("vowels"));
    }
  }

  const Value& entries = ir_.get("entries");
  trie_.emplace_back();
  for (size_t k = 0; k < entries.size(); ++k) {
    const Value& e = entries[k];
    Entry entry;
    entry.key = e.get("key").text();
    entry.cands = strs(e.get("cands"));
    for (size_t x = 0; x < e.get("costs").size(); ++x) entry.costs.push_back(e.get("costs")[x].num());
    entry.bits = static_cast<uint64_t>(e.get("bits").num());
    entry.trie = e.get("trie").truthy();
    entry.onset = strs(e.get("onset"));
    for (size_t x = 0; x < e.get("positional").size(); ++x)
      entry.positional.emplace_back(e.get("positional")[x][0], strs(e.get("positional")[x][1]));
    key_index_[entry.key] = static_cast<int>(k);
    if (entry.trie) {
      trie_keys_.insert(entry.key);
      max_key_ = std::max(max_key_, len(entry.key));
      int node = 0;
      for (char32_t ch : entry.key) {
        auto it = trie_[node].next.find(ch);
        int nxt;
        if (it == trie_[node].next.end()) {
          nxt = static_cast<int>(trie_.size());
          trie_[node].next[ch] = nxt;
          trie_.emplace_back();
        } else {
          nxt = it->second;
        }
        node = nxt;
      }
      trie_[node].entry = static_cast<int>(k);
    }
    entries_.push_back(std::move(entry));
  }
  for (const S& f : strs(ir_.get("fallback"))) fallback_.insert(f);
  word_ = ir_.get("word");
  for (size_t k = 0; k < word_.get("exceptions").size(); ++k)
    exceptions_[word_.get("exceptions")[k][0].text()] = word_.get("exceptions")[k][1].text();
  const Value& respell = ir_.get("respell");
  for (size_t k = 0; k < respell.get("words").size(); ++k)
    respell_words_[respell.get("words")[k][0].text()] = respell.get("words")[k][1].text();
  respell_rewrite_ = respell.get("rewrite");
  for (size_t k = 0; k < word_.get("words").size(); ++k)
    fragment_words_[word_.get("words")[k][0].text()] = word_.get("words")[k][1].text();
  for (const S& m : strs(word_.get("silent_stress_marks"))) silent_stress_marks_.insert(m);
  tone_dock_ = strs(word_.get("tone_dock"));
  stress_ = ir_.get("stress");
  syll_ = ir_.get("syllable");
  allo_ = ir_.get("allophony");
  if (!ir_.get("allophone_map").null()) {
    allophone_map_.emplace();
    for (size_t k = 0; k < ir_.get("allophone_map").size(); ++k) {
      const Value& p = ir_.get("allophone_map")[k];
      (*allophone_map_)[p[0].text()] = strs(p[1]);
    }
  }
  mark_atoms_ = strs(ir_.get("atoms").get("mark"));
  affricates_ = strs(ir_.get("atoms").get("affricates"));
  tilde_ = ir_.get("beam").get("tilde").text();
  if (stress_.truthy()) {
    for (const S& x : strs(stress_.get("cliticless"))) cliticless_.insert(x);
    const Value& onsets = stress_.get("mark_onsets");
    if (onsets.truthy())
      for (size_t k = 0; k < onsets.get("table").size(); ++k) mark_table_.insert(strs(onsets.get("table")[k]));
  }
  hiatus_endings_ = strs(syll_.get("hiatus_endings"));
  hiatus_on_ = syll_.get("closed_hiatus").truthy() || syll_.get("final_diphthongs").truthy() || !hiatus_endings_.empty();
  for (size_t k = 0; k < syll_.get("semivowels").size(); ++k) {
    const Value& p = syll_.get("semivowels")[k];
    semivowels_[p[0].text()] = narrow(p[1].text());  // the role is a data string: read it as ASCII
  }
  if (syll_.get("vowel_letters").truthy()) vowel_letters_ = syll_.get("vowel_letters");
  onsets_ = syll_.get("onsets");
  if (onsets_.truthy()) {
    onset_units_ = strs(onsets_.get("units"));
    for (size_t k = 0; k < onsets_.get("table").size(); ++k) onset_table_.insert(strs(onsets_.get("table")[k]));
    for (const S& x : strs(onsets_.get("velar"))) onset_velar_.insert(x);
  }
  cuts_on_ = syll_.get("cut_pairs").truthy() || syll_.get("glide_hiatus").truthy() || syll_.get("stem_cuts").truthy() ||
             syll_.get("prefix_cuts").truthy() || syll_.get("seams").truthy() || syll_.get("foreign").truthy();
  if (!allo_.null()) {
    allo_atoms_ = strs(allo_.get("atoms"));
    const Value& rules = allo_.get("rules");
    for (size_t k = 0; k < rules.size(); ++k) {
      const Value& r = rules[k];
      Rule rule;
      rule.phonemes = strs(r.get("phonemes"));
      rule.out = strs(r.get("out"));
      for (size_t x = 0; x < r.get("aware").size(); ++x) rule.aware.push_back(r.get("aware")[x].num());
      rule.when = r.get("when");
      rule.slot_when = r.get("slot_when");
      rule.trig_next = r.get("trig_next").truthy();
      rule.trig_prev = r.get("trig_prev").truthy();
      if (!r.get("mutate").null()) rule.mutate = r.get("mutate").text();
      if (!r.get("mutate_at").null()) rule.mutate_at = r.get("mutate_at").num();
      const Value& seg = r.get("seg");
      if (!seg.null()) {
        rule.has_seg = true;
        rule.seg_initial = seg.get("initial").num();
        rule.seg_final = seg.get("final").num();
        rule.seg_prev = seg.get("prev");
        rule.seg_next = seg.get("next");
      }
      for (size_t x = rule.phonemes.size(); x-- > 0;) rule.index[rule.phonemes[x]] = static_cast<int>(x);
      rules_.push_back(std::move(rule));
    }
  }
}

// ─── characters ─────────────────────────────────────────────────────────────

uint64_t Impl::char_bits(char32_t ch) const {
  auto hit = cc_.find(ch);
  if (hit != cc_.end()) return hit->second;
  int64_t cp = ch;
  long lo = 0, hi = static_cast<long>(ranges_.size()) - 1;
  uint64_t bits = 0;
  while (lo <= hi) {
    long mid = (lo + hi) / 2;
    const auto& r = ranges_[mid];
    if (cp < r[0]) hi = mid - 1;
    else if (cp > r[1]) lo = mid + 1;
    else { bits = static_cast<uint64_t>(r[2]); break; }
  }
  cc_[ch] = bits;
  return bits;
}

// The entry bits of slot j, with the vowel bit as the token's inherent vowel leaves it.
uint64_t Impl::slot_bits(const Ctx& ctx, int j) const {
  uint64_t bits = entries_[ctx.entries[j]].bits;
  int vowel = ctx.tokens[j]->vowel;
  if (vowel < 0) return bits;
  return vowel ? (bits | ebit_[E_vowel]) : (bits & ~ebit_[E_vowel]);
}

S Impl::map_chars(const std::unordered_map<char32_t, S>& map, const S& text) {
  S out;
  out.reserve(text.size());
  for (char32_t c : text) {
    auto it = map.find(c);
    if (it == map.end()) out += c;
    else out += it->second;
  }
  return out;
}

// S1: NFC, the fold, the presentation-form map, then the rewrites in order.
S Impl::prepare(const S& input) const {
  S text = nfc(input);
  if (!fold_.empty()) {
    S out;
    for (char32_t c : text) {
      auto d = nfd_.find(c);
      S parts = d == nfd_.end() ? ch(c) : d->second;
      for (char32_t x : parts)
        if (!fold_.count(x)) out += x;
    }
    text = nfc(out);
  }
  if (!presentation_.empty()) text = map_chars(presentation_, text);
  for (size_t k = 0; k < rewrites_.size(); ++k)
    text = sub(rewrites_[k].get("pattern"), rewrites_[k].get("template"), text);
  return text;
}

// NFC by table: full decomposition, canonical order, composition.
S Impl::nfc(const S& text) const {
  auto ccc = [&](char32_t c) {
    auto it = ccc_.find(c);
    return it == ccc_.end() ? 0 : it->second;
  };
  S out;
  for (char32_t c : text) {
    auto d = nfd_.find(c);
    if (d == nfd_.end()) out += c;
    else out += d->second;
  }
  size_t i = 0;
  while (i < out.size()) {
    if (ccc(out[i]) != 0) {
      size_t j = i;
      while (j < out.size() && ccc(out[j]) != 0) ++j;
      for (size_t a = i + 1; a < j; ++a) {  // stable insertion sort by combining class
        char32_t c = out[a];
        long b = static_cast<long>(a) - 1;
        while (b >= static_cast<long>(i) && ccc(out[b]) > ccc(c)) {
          out[b + 1] = out[b];
          --b;
        }
        out[b + 1] = c;
      }
      i = j;
    } else {
      ++i;
    }
  }
  S result;
  long starter = -1;
  int last_ccc = -1;
  for (char32_t c : out) {
    int cc = ccc(c);
    bool skip = false;
    if (starter >= 0 && (last_ccc < cc || (last_ccc == 0 && static_cast<long>(result.size()) == starter + 1))) {
      auto composed = compose_.find((static_cast<uint64_t>(result[starter]) << 32) | c);
      if (composed != compose_.end()) {
        result[starter] = composed->second;
        skip = true;
      }
    }
    if (!skip) {
      if (cc == 0) {
        starter = static_cast<long>(result.size());
        last_ccc = -1;
      } else {
        last_ccc = cc;
      }
      result += c;
      if (cc == 0) last_ccc = 0;
    }
  }
  return result;
}

S Impl::sub(const Value& pattern, const Value& tpl, const S& s) const {
  return substitute(*pattern.p, compile_template(tpl), s);
}

// ─── segmentation (primitive 11) ────────────────────────────────────────────

Strs Impl::segment(const S& ipa, const Strs* atoms) const {
  static const Strs no_atoms;
  if (!atoms) atoms = &no_atoms;
  auto& cache = seg_cache_[atoms];
  auto hit = cache.find(ipa);
  if (hit != cache.end()) return hit->second;
  Strs segments;
  long i = 0, n = len(ipa);
  while (i < n) {
    const S* seg = nullptr;
    S own;
    for (const S& atom : *atoms) {
      long e = i + len(atom);
      if (startswith(ipa, atom, i) && !(e < n && c(ipa[e], C_modifier)))
        if (!seg || atom.size() > seg->size()) seg = &atom;
    }
    if (!seg) {
      long j = i + 1;
      while (j < n && c(ipa[j], C_modifier)) ++j;
      own = sl(ipa, i, j);
      seg = &own;
    }
    segments.push_back(*seg);
    i += len(*seg);
  }
  cache.emplace(ipa, segments);
  return segments;
}

// ─── S1, S4: tokenization ───────────────────────────────────────────────────

const S* Impl::longest_match(const S& text, long start) const {
  int node = 0;
  const S* best = nullptr;
  long stop = std::min(start + max_key_, len(text));
  for (long i = start; i < stop; ++i) {
    char32_t c = text[i];
    auto f = casefold_.find(c);
    if (f != casefold_.end()) {
      if (f->second.size() != 1) break;
      c = f->second[0];
    }
    auto it = trie_[node].next.find(c);
    if (it == trie_[node].next.end()) break;
    node = it->second;
    if (trie_[node].entry >= 0) best = &entries_[trie_[node].entry].key;
  }
  return best;
}

long Impl::run(const S& text, long pos, CharBit bit) const {
  long e = pos, n = len(text);
  while (e < n && c(text[e], bit)) ++e;
  return e;
}

std::vector<Token> Impl::tokenize(const S& text) const {
  std::vector<Token> tokens;
  long n = len(text), pos = 0, nucleus_at = -1;
  while (pos < n) {
    long end = run(text, pos, C_space);
    if (end > pos) {
      tokens.push_back({Kind::Space, ch(U' '), -1, {}, static_cast<int>(pos), static_cast<int>(end - pos)});
      pos = end;
      continue;
    }
    bool done = false;
    for (auto [bit, kind] : {std::pair{C_punct, Kind::Punct}, std::pair{C_digit, Kind::Digit}}) {
      end = run(text, pos, bit);
      if (end > pos) {
        S span = sl(text, pos, end);
        if (!(trie_keys_.count(span) || longest_match(text, pos))) {
          tokens.push_back({kind, span, -1, {}, static_cast<int>(pos), static_cast<int>(end - pos)});
          pos = end;
          done = true;
          break;
        }
      }
    }
    if (done) continue;
    const S* match = longest_match(text, pos);
    std::optional<long> stop;
    if (match && e(key_index(*match), E_preposed)) stop = preposed(text, pos, *match, tokens);
    if (stop) {
      pos = *stop;
    } else if (match) {
      S gkey = backoff(text, pos, *match, tokens);
      if (!nuclei_order_.empty()) gkey = unfuse_nucleus(text, pos, gkey, tokens);
      int ei = key_index(gkey);
      Strs readings = entries_[ei].cands;
      int length = static_cast<int>(gkey.size());
      int vowel = -1;
      auto nucleus = nuclei_.find(gkey);
      if (pos == nucleus_at && nucleus != nuclei_.end()) {
        readings = {nucleus->second};
        vowel = e(ei, E_vowel_nucleus);
      } else if (inherent_.truthy() && e(ei, E_takes_inherent)) {
        inherent_vowel(text, pos, ei, readings, length, vowel, nucleus_at, tokens);
      }
      tokens.push_back({Kind::Word, gkey, ei, readings, static_cast<int>(pos), length, vowel});
      pos += length;
    } else {
      S one = ch(text[pos]);
      if (fallback_.count(one)) {
        int ei = key_index(one);
        tokens.push_back({Kind::Word, one, ei, entries_[ei].cands, static_cast<int>(pos), 1});
      } else {
        tokens.push_back({Kind::Unknown, one, -1, {}, static_cast<int>(pos), 1});
      }
      ++pos;
    }
  }
  return tokens;
}

// 3.3.2 item 6: the inherent vowel of an abugida consonant letter.
void Impl::inherent_vowel(const S& text, long pos, int ei, Strs& readings, int& length, int& vowel, long& nucleus_at,
                          const std::vector<Token>& tokens) const {
  length = static_cast<int>(entries_[ei].key.size());
  vowel = -1;
  long after = pos + length;
  nucleus_at = consonant_nucleus_at(text, after, tokens);
  char32_t next = after < len(text) ? text[after] : 0;
  if (next && c(next, C_virama)) {
    length += 1;
    return;
  }
  if (nucleus_at >= 0 || supplies_vowel_at(text, after)) return;
  if (inherent_.get("coda_no").truthy() && syllable_has_nucleus(tokens)) return;
  if (next && e(ei, E_silent_before_consonant)) return;
  S v = inherent_.get("vowel").text();
  EntryBit bit = E_vowel_inherent;
  if (!next && !inherent_.get("final").null() && syllable_has_nucleus(tokens)) {
    v = inherent_.get("final").text();
    bit = E_vowel_inherent_final;
  }
  for (S& r : readings) r += v;
  vowel = e(ei, bit);
}

// 3.3.2 item 5: the offset of a consonant letter at pos that is the nucleus
// between an onset with no vowel and a coda, or -1.
long Impl::consonant_nucleus_at(const S& text, long pos, const std::vector<Token>& tokens) const {
  if (nuclei_order_.empty() || syllable_has_nucleus(tokens)) return -1;
  pos = skip_silent_marks(text, pos);
  const S* letter = longest_match(text, pos);
  if (!letter || !nuclei_.count(*letter)) return -1;
  long close = skip_silent_marks(text, pos + len(*letter));
  const S* coda = longest_match(text, close);
  const Strs* coda_ipa = (coda && !coda->empty()) ? &entries_[key_index(*coda)].cands : nullptr;
  if (!coda_ipa || coda_ipa->empty() || (*coda_ipa)[0].empty() || is_nucleus((*coda_ipa)[0]) ||
      supplies_vowel_at(text, close + len(*coda)))
    return -1;
  return pos;
}

long Impl::skip_silent_marks(const S& text, long pos) const {
  while (pos < len(text) && c(text[pos], C_mark_spells_nothing)) ++pos;
  return pos;
}

// A cluster key that ends in a consonant nucleus backs off to its head when
// the letter is the nucleus.
S Impl::unfuse_nucleus(const S& text, long pos, const S& gkey, const std::vector<Token>& tokens) const {
  const Strs& cands = entries_[key_index(gkey)].cands;
  if (cands.empty() || is_nucleus(cands[0])) return gkey;
  for (const S& letter : nuclei_order_) {
    S head = sl(gkey, 0, len(gkey) - len(letter));
    if (!head.empty() && endswith(gkey, letter) && trie_keys_.count(head) &&
        consonant_nucleus_at(text, pos + len(head), tokens) == pos + len(head))
      return head;
  }
  return gkey;
}

// 3.3.2 item 1: a vowel written before its consonant and read after it.
std::optional<long> Impl::preposed(const S& text, long pos, const S& gkey, std::vector<Token>& tokens) const {
  long after = pos + len(gkey);
  const S* found = longest_match(text, after);
  if (!found) return std::nullopt;
  S ckey = *found;
  int cidx = key_index(ckey);
  if (e(cidx, E_silent_head) && head_is_the_onset(gkey, cidx, text, after)) {
    ckey = ch(ckey[0]);
    cidx = key_index(ckey);
  }
  if (!e(cidx, E_preposed_host)) return std::nullopt;
  int ei = key_index(gkey);
  const Entry& ce = entries_[cidx];
  const Strs& host = ce.onset.empty() ? ce.cands : ce.onset;
  long post = after + len(ckey);
  auto [pkey, pend] = match_transparent(text, post);
  bool tail = pkey && e(key_index(*pkey), E_circumfix_tail);
  Strs readings;
  if (tail) {
    readings = host;
  } else {
    for (const S& r : host)
      for (const S& v : entries_[ei].cands) readings.push_back(r + v);
  }
  tokens.push_back({Kind::Word, gkey, ei, {}, static_cast<int>(pos), static_cast<int>(gkey.size())});
  tokens.push_back({Kind::Word, ckey, cidx, readings, static_cast<int>(after), static_cast<int>(ckey.size())});
  if (!tail) return post;
  if (pend > post) {
    int p = key_index(*pkey);
    tokens.push_back({Kind::Word, sl(text, post, pend), p, entries_[p].cands, static_cast<int>(post),
                      static_cast<int>(pend - post)});
    return pend;
  }
  return post;
}

// The silent head of the host is the onset when the vowel ends open and
// nothing audible follows the tail.
bool Impl::head_is_the_onset(const S& gkey, int cidx, const S& text, long after) const {
  if (!e(key_index(gkey), E_preposed_open) || e(cidx, E_head_not_coda)) return false;
  long pos = after + len(entries_[cidx].key);
  bool first = true;
  while (pos < len(text)) {
    const S* nkey = longest_match(text, pos);
    if (!nkey) return !c(text[pos], C_alpha);
    int n = key_index(*nkey);
    if (e(n, E_audible) || (first && e(n, E_spells_nothing))) return false;
    first = false;
    pos += len(*nkey);
  }
  return true;
}

// The longest trie match at start that steps over chars with bit
// mark_spells_nothing once the match has begun.
std::pair<const S*, long> Impl::match_transparent(const S& text, long start) const {
  int node = 0;
  const S* best = nullptr;
  long best_end = start, i = start;
  while (i < len(text)) {
    char32_t c0 = text[i];
    auto f = casefold_.find(c0);
    bool single = f == casefold_.end() || f->second.size() == 1;
    char32_t folded = f == casefold_.end() ? c0 : (single ? f->second[0] : 0);
    auto it = single ? trie_[node].next.find(folded) : trie_[node].next.end();
    if (single && it != trie_[node].next.end()) {
      node = it->second;
      ++i;
      if (trie_[node].entry >= 0) {
        best = &entries_[trie_[node].entry].key;
        best_end = i;
      }
    } else if (i > start && c(text[i], C_mark_spells_nothing)) {
      ++i;
    } else {
      break;
    }
  }
  return {best, best_end};
}

bool Impl::supplies_vowel_at(const S& text, long pos) const {
  long n = len(text);
  while (pos < n && c(text[pos], C_mark_spells_nothing)) ++pos;
  const Value& signs = inherent_.get("signs");
  for (size_t k = 0; k < signs.size(); ++k)
    if (startswith(text, signs[k][0].text(), pos)) return signs[k][1].truthy();
  return pos < n && c(text[pos], C_supplies_vowel);
}

bool Impl::is_nucleus(const S& ipa) const {
  for (char32_t x : ipa)
    if (c(x, C_ipa_vowel) || c(x, C_syllabic_mark)) return true;
  return false;
}

bool Impl::syllable_has_nucleus(const std::vector<Token>& tokens) const {
  for (size_t k = tokens.size(); k-- > 0;) {
    const Token& tok = tokens[k];
    if (tok.kind != Kind::Word) return false;
    S first = tok.readings.empty() ? S() : tok.readings[0];
    if (!(tok.readings.size() == 1 && tok.readings[0].empty() && e(tok.entry, E_spells_nothing))) {
      if (e(tok.entry, E_vowel_sign) || (!first.empty() && is_nucleus(first))) return true;
      if (!(!first.empty() && e(tok.entry, E_postvocalic))) return false;
    }
  }
  return false;
}

S Impl::backoff(const S& text, long pos, S gkey, const std::vector<Token>& tokens) const {
  long n = len(text);
  if (hiatus_on_ && gkey.size() > 1 && (!hiatus_endings_.empty() || c(gkey[0], C_orth_vowel)))
    gkey = hiatus_prefix(text, pos, gkey);
  int ei = key_index(gkey);
  long after = pos + len(gkey);
  if (e(ei, E_prevocalic_backoff) && after < n && c(text[after], C_orth_vowel)) {
    gkey = sl(gkey, 0, len(gkey) - 1);
    ei = key_index(gkey);
  }
  if (e(ei, E_glide_final_key)) {
    after = pos + len(gkey);
    char32_t next = after < n ? text[after] : 0;
    if (next && c(next, C_elision_apostrophe) && after + 1 < n && c(text[after + 1], C_alpha)) {
      ++after;
      S low = casefold(ch(text[after]));
      bool silent = false;
      if (trie_keys_.count(low)) {
        const Strs& cands = entries_[key_index(low)].cands;
        silent = cands.size() == 1 && cands[0].empty();
      }
      if (silent && after + 1 < n && c(text[after + 1], C_alpha)) ++after;
      next = text[after];
    }
    S nlow = next ? casefold(ch(next)) : S();
    if (!(next && c(next, C_orth_vowel))) {
      EntryBit bit = next ? E_glide_vowel_cons : E_glide_vowel_final;
      if (!e(ei, bit)) gkey = sl(gkey, 0, -1);
    } else if (!(nlow.size() == 1 && c(nlow[0], C_front_letter))) {
      const Token* prev = nullptr;
      for (size_t k = tokens.size(); k-- > 0;)
        if (tokens[k].kind == Kind::Word) { prev = &tokens[k]; break; }
      S prev_ipa = (prev && !prev->readings.empty()) ? prev->readings[0] : S();
      bool prev_is_vowel = !prev_ipa.empty() && c(at(prev_ipa, -1), C_ipa_vowel);
      if (prev_is_vowel && e(ei, E_glide_marker) && trie_keys_.count(ch(at(gkey, -1)) + nlow))
        gkey = sl(gkey, 0, -1);
    }
  }
  return gkey;
}

S Impl::hiatus_prefix(const S& text, long pos, const S& gkey) const {
  long start = pos;
  while (start > 0 && c(text[start - 1], C_letter_or_mark)) --start;
  long e = pos;
  while (e < len(text) && c(text[e], C_letter_or_mark)) ++e;
  S word = sl(text, start, e);
  auto cached = hiatus_cache_.find(word);
  if (cached == hiatus_cache_.end()) {
    std::set<long> positions = hiatus_positions(word);
    cached = hiatus_cache_.emplace(word, std::move(positions)).first;
  }
  const std::set<long> hiatus = cached->second;
  for (long cut = 1; cut < len(gkey); ++cut)
    if (hiatus.count(pos - start + cut) && trie_keys_.count(sl(gkey, 0, cut))) return sl(gkey, 0, cut);
  if (!hiatus_endings_.empty() && pos - start + len(gkey) == ending_cut(lower(word)) && c(at(gkey, -1), C_orth_vowel) &&
      trie_keys_.count(sl(gkey, 0, len(gkey) - 1)))
    return sl(gkey, 0, len(gkey) - 1);
  return gkey;
}

std::vector<Token> Impl::grapheme_tokens(const S& word) const {
  std::vector<Token> out;
  for (Token& t : tokenize(word))
    if (t.kind == Kind::Word) out.push_back(std::move(t));
  return out;
}

// ─── S2: words ──────────────────────────────────────────────────────────────

void Impl::group_words(const S& text, std::vector<WordSpan>& words) const {
  std::vector<Token> tokens = tokenize(text);
  S current;
  bool have = false, joined = false, after_hyphen = false;
  auto flush = [&]() {
    if (have) {
      words.push_back({current, joined, false});
      current.clear();
      have = false;
    }
  };
  for (const Token& token : tokens) {
    if (token.kind == Kind::Space) {
      flush();
      after_hyphen = false;
    } else if (token.kind == Kind::Punct && internal_apostrophe(text, token)) {
      current += token.grapheme;
      have = true;
    } else if (token.kind == Kind::Punct && opens_listed_word(text, token)) {
      flush();
      joined = after_hyphen;
      after_hyphen = false;
      current += token.grapheme;
      have = true;
    } else if (token.kind == Kind::Punct) {
      after_hyphen = have && token.grapheme.size() == 1 && c(token.grapheme[0], C_hyphen);
      flush();
      if (!words.empty())
        for (char32_t x : token.grapheme)
          if (c(x, C_pause)) { words.back().pausal = true; break; }
    } else {
      S tail = sl(sl(text, token.position, token.position + token.length), len(token.grapheme));
      if (!have) {
        joined = after_hyphen;
        after_hyphen = false;
      }
      current += token.grapheme + tail;
      have = true;
    }
  }
  flush();
}

bool Impl::apostrophe_token(const Token& t) const { return t.grapheme.size() == 1 && c(t.grapheme[0], C_apostrophe); }

bool Impl::internal_apostrophe(const S& text, const Token& t) const {
  long start = t.position, end = t.position + t.length;
  return word_.get("internal_apostrophe").truthy() && apostrophe_token(t) && 0 < start && end < len(text) &&
         c(text[start - 1], C_alpha) && c(text[end], C_alpha);
}

bool Impl::opens_listed_word(const S& text, const Token& t) const {
  long start = t.position, end = t.position + t.length;
  if (!(word_.get("internal_apostrophe").truthy() && apostrophe_token(t) &&
        (start == 0 || c(text[start - 1], C_whitespace))))
    return false;
  long stop = run(text, end, C_word_letter);
  if (stop == end) return false;
  S key = casefold(ch(U'\'') + sl(text, end, stop));
  return exceptions_.count(key) || lexicon_.count(nfc(key)) || fragment_words_.count(nfc(key));
}

// ─── S3: overrides ──────────────────────────────────────────────────────────

S Impl::strip_edges(const S& key) const {
  long i = 0, j = len(key);
  while (i < j && c(key[i], C_edge_punct)) ++i;
  if (i == j) return S();
  while (j > i && c(key[j - 1], C_edge_punct)) --j;
  return sl(key, i, j);
}

std::optional<S> Impl::whole_word_override(const S& word) const {
  S kept;
  for (char32_t x : word)
    if (!silent_stress_marks_.count(ch(x))) kept += x;
  S key = casefold(kept);
  Strs keys{key};
  S stripped = strip_edges(key);
  if (!stripped.empty() && stripped != key) keys.push_back(stripped);
  if (word_.get("internal_apostrophe").truthy()) {
    size_t n = keys.size();
    for (size_t k = 0; k < n; ++k)
      if (contains(keys[k], ch(U'’'))) keys.push_back(replace_all(keys[k], ch(U'’'), ch(U'\'')));
  }
  for (const S& k : keys) {
    auto hit = exceptions_.find(k);
    if (hit != exceptions_.end()) return hit->second;
    S folded = nfc(k);
    hit = lexicon_.find(folded);
    if (hit != lexicon_.end()) return hit->second;
    hit = fragment_words_.find(folded);
    if (hit != fragment_words_.end()) return hit->second;
  }
  return std::nullopt;
}

std::vector<std::pair<long, S>> Impl::elided_hosts(const S& word) const {
  std::vector<std::pair<long, S>> splits;
  if (!(word_.get("apostrophe_elision").truthy() && word_.get("internal_apostrophe").truthy())) return splits;
  bool any = false;
  for (char32_t x : word)
    if (c(x, C_apostrophe)) { any = true; break; }
  if (!any) return splits;
  std::vector<Token> tokens = grapheme_tokens(word);
  for (long i = 0; i < len(word); ++i) {
    if (!(c(word[i], C_apostrophe) && 0 < i && i < len(word) - 1)) continue;
    S host = sl(word, i + 1);
    const S* before = nullptr;
    for (const Token& t : tokens)
      if (t.position < i) before = &t.grapheme;
    if (c(word[i - 1], C_alpha) && before && !c(at(*before, 0), C_orth_vowel) &&
        (c(host[0], C_orth_vowel) || c(host[0], C_elision_h)))
      splits.emplace_back(i, host);
  }
  return splits;
}

std::optional<S> Impl::override_for(const S& word) const {
  if (auto hit = whole_word_override(word)) return hit;
  for (const auto& [apostrophe, host] : elided_hosts(word))
    if (auto host_ipa = whole_word_override(host)) return join_clitic(clitic_ipa(word, apostrophe), *host_ipa);
  return std::nullopt;
}

S Impl::join_clitic(const S& clitic, const S& host_ipa) const {
  if (!word_.get("clitic_marks").has(sl(host_ipa, 0, 1))) return clitic + host_ipa;
  bool vowel = false;
  for (char32_t x : clitic)
    if (c(x, C_ipa_vowel)) { vowel = true; break; }
  if (!vowel) return ch(at(host_ipa, 0)) + clitic + sl(host_ipa, 1);
  Strs segments = segment(clitic, &affricates_);
  if (c(at(segments.back(), 0), C_ipa_vowel)) return clitic + host_ipa;
  Strs head(segments.begin(), segments.end() - 1);
  return join(head) + ch(at(host_ipa, 0)) + segments.back() + sl(host_ipa, 1);
}

S Impl::clitic_ipa(const S& word, long apostrophe) const {
  std::vector<Path> paths = word_paths(word, 1);
  if (paths.empty()) return S();
  long count = 0;
  for (const Token& t : grapheme_tokens(word))
    if (t.position < apostrophe) ++count;
  return join(lsl(paths[0].segs, 0, count));
}

bool Impl::is_cliticless(const S& word, bool elided) const {
  if (!stress_.truthy() || cliticless_.empty()) return false;
  S key = nfc(casefold(word));
  if (cliticless_.count(key)) return true;
  S stripped = strip_edges(key);
  if (!stripped.empty() && stripped != key && cliticless_.count(stripped)) return true;
  if (elided)
    for (const auto& split : elided_hosts(word))
      if (is_cliticless(split.second, false)) return true;
  return false;
}

}  // namespace o2i::ir
