// S9 word finalisation, computed tone, endings, contact; S10 to S14 the
// sentence; the dialect program (dialect.py); the public interface.
#include <algorithm>

#include "impl.hpp"
#include "utf.hpp"

namespace o2i::ir {

namespace {

constexpr char32_t LENGTH = U'ː';

}  // namespace

// ─── S9: word finalisation ──────────────────────────────────────────────────

S Impl::collapse_geminates(const S& ipa) const {
  S out;
  for (char32_t x : ipa)
    if (!(!out.empty() && x == out.back() && !c(x, C_vowel_ipa_set) && !c(x, C_length) && !c(x, C_whitespace)))
      out += x;
  return out;
}

S Impl::finalize(const S& word, S ipa, const Path* path, bool collapse) const {
  if (tone_.truthy() && path && !path->graphemes.empty() && ipa == join(path->segs))
    ipa = computed_tones(path->graphemes, path->segs);
  if (collapse && word_.get("collapse_geminates").truthy() && !ipa.empty()) ipa = collapse_geminates(ipa);
  const Value& virama_final = word_.get("virama_final");
  if (!virama_final.null() && !word.empty() && !ipa.empty() && c(at(word, -1), C_virama) &&
      !c(at(ipa, -1), C_ipa_vowel))
    ipa += virama_final.text();
  if (!word_.get("tone_dock").null() && !ipa.empty()) ipa = dock_tone_marks(ipa);
  if (!stress_.null() && stress_.get("iambic").truthy() && !ipa.empty() && !is_cliticless(word))
    ipa = apply_iambic_length(ipa);
  if (!stress_.null() && stress_.get("apply").truthy() && !ipa.empty() && !is_cliticless(word)) {
    if (stress_.get("weight").truthy()) {
      Strs ipa_sylls = syllabify_by_weight(ipa);
      return apply_stress_mark(ipa, stress_by_weight(ipa_sylls), nullptr, &ipa_sylls);
    }
    bool ipa_count = stress_.get("ipa_count").truthy();
    Strs sylls = ipa_count ? syllabify_for_mark(ipa) : syllables(word);
    int idx = detect_stress(word, sylls);
    std::optional<Strs> folded;
    if (!ipa_count) folded = fold_inserted_nuclei(word, ipa, path);
    std::optional<Strs> division = cut_written_syllables(word, ipa, path, sylls, folded);
    std::set<int> positions = secondary_positions(static_cast<int>(sylls.size()), idx);
    std::vector<int> sec(positions.begin(), positions.end());
    const Value& accent2 = stress_.get("accent2");
    std::optional<S> mark;
    if (accent2.truthy() && sylls.size() >= 2 && idx == static_cast<int>(sylls.size()) - 2 && !word.empty() &&
        accent2.get("finals").has(lower(ch(at(word, -1)))))
      mark = accent2.get("mark").text();
    ipa = apply_stress_mark(ipa, idx, &sylls, division ? &*division : nullptr, sec, mark ? &*mark : nullptr);
  }
  return ipa;
}

// ─── S9a: computed tone ─────────────────────────────────────────────────────

// 3.9: append each syllable's tone, from its initial's class, its rime's
// shape and its tone mark.
S Impl::computed_tones(const Strs& graphemes, const Strs& segments) const {
  std::vector<std::vector<int>> sylls = tone_syllables(segments);
  if (sylls.empty()) return join(segments);
  S out;
  for (const auto& syl : sylls) {
    S ipa;
    Strs gs;
    for (int i : syl) {
      ipa += segments[i];
      gs.push_back(graphemes[i]);
    }
    out += ipa + syllable_tone(gs, ipa);
  }
  return out;
}

// Slot indices grouped by maximal onset over slots.
std::vector<std::vector<int>> Impl::tone_syllables(const Strs& segments) const {
  std::vector<int> nuclei;
  for (size_t i = 0; i < segments.size(); ++i)
    for (char32_t x : segments[i])
      if (c(x, C_ipa_vowel)) { nuclei.push_back(static_cast<int>(i)); break; }
  if (nuclei.empty()) return {};
  std::vector<std::vector<int>> sylls(nuclei.size());
  int prev = 0;
  for (size_t n = 0; n < nuclei.size(); ++n) {
    int idx = nuclei[n];
    if (n == 0) {
      for (int i = prev; i < idx; ++i) sylls[0].push_back(i);
      sylls[0].push_back(idx);
    } else if (!segments[idx].empty() && !c(segments[idx][0], C_ipa_vowel)) {
      for (int i = prev; i < idx; ++i) sylls[n - 1].push_back(i);
      sylls[n] = {idx};
    } else {
      int cut = idx;
      for (int i = prev; i < idx; ++i)
        if (!segments[i].empty()) cut = i;
      for (int i = prev; i < idx; ++i)
        if (i < cut) sylls[n - 1].push_back(i);
      for (int i = prev; i < idx; ++i)
        if (i >= cut) sylls[n].push_back(i);
      sylls[n].push_back(idx);
    }
    prev = idx + 1;
  }
  for (int i = prev; i < static_cast<int>(segments.size()); ++i) sylls.back().push_back(i);
  return sylls;
}

S Impl::syllable_tone(const Strs& graphemes, const S& ipa) const {
  const S* cls = nullptr;
  for (const S& g : graphemes) {
    for (char32_t x : g) {
      auto it = tone_classes_.find(x);
      if (it != tone_classes_.end()) { cls = &it->second; break; }
    }
    if (cls) break;
  }
  if (!cls || !tone_class_names_.count(*cls)) return S();
  S mark = tone_.get("no_mark").text();
  for (const S& g : graphemes)
    for (char32_t x : g) {
      auto it = tone_marks_.find(x);
      if (it != tone_marks_.end()) mark = it->second;
    }
  Strs segs = segment(ipa, &tone_atoms_);
  size_t i = 0;
  while (i < segs.size() && !c(at(segs[i], 0), C_ipa_vowel)) ++i;
  if (i == segs.size()) return S();
  size_t j = i;
  while (j < segs.size() && c(at(segs[j], 0), C_ipa_vowel)) ++j;
  bool long_vowel = contains(join(lsl(segs, i, j)), ch(LENGTH));
  S coda = join(lsl(segs, j));
  bool dead;
  if (!coda.empty()) {
    dead = false;
    const Value& dead_codas = tone_.get("dead_codas");
    for (size_t k = 0; k < dead_codas.size(); ++k)
      if (startswith(coda, dead_codas[k].text())) { dead = true; break; }
  } else {
    dead = !long_vowel;
  }
  S shape = dead ? (long_vowel ? U"dead_long" : U"dead_short") : U"live";
  auto it = tone_table_.find(*cls + U'\0' + shape + U'\0' + mark);
  if (it == tone_table_.end()) it = tone_table_.find(*cls + U'\0' + S(U"any") + U'\0' + mark);
  return it == tone_table_.end() ? S() : it->second;
}

// ─── S8b: grammatical endings ───────────────────────────────────────────────

const Value* Impl::match_ending(const Strs& graphemes, long& n) const {
  if (graphemes.size() < 2) return nullptr;
  long suffix = ending_suffix_.count(lower(graphemes.back())) ? 1 : 0;
  long e = static_cast<long>(graphemes.size()) - suffix;
  S surface;
  std::vector<long> starts;
  for (long k = 0; k < e; ++k) {
    starts.push_back(len(surface));
    surface += lower(graphemes[k]);
  }
  for (long cut = 1; cut < len(surface); ++cut) {
    auto entry = endings_.find(sl(surface, cut));
    if (entry == endings_.end()) continue;
    long first = -1;
    for (long k = 0; k < static_cast<long>(starts.size()); ++k)
      if (starts[k] <= cut) first = k;
    if (first >= 1) {
      n = e - first + suffix;
      return &entry->second;
    }
  }
  return nullptr;
}

std::vector<Path> Impl::apply_ending(const S& word, std::vector<Path> paths) const {
  if (paths.empty() || !ir_.get("endings").truthy()) return paths;
  Strs tokens;
  for (const Token& t : tokenize(word))
    if (t.kind == Kind::Word) tokens.push_back(t.grapheme);
  const Value& marks = word_.get("silent_stress_marks");
  std::vector<long> kept;
  Strs kept_g;
  for (size_t i = 0; i < tokens.size(); ++i)
    if (!(tokens[i].size() == 1 && marks.has(tokens[i]))) {
      kept.push_back(static_cast<long>(i));
      kept_g.push_back(tokens[i]);
    }
  long n = 0;
  const Value* entry = match_ending(kept_g, n);
  if (!entry) return paths;
  if (marks.truthy() && n != 0) n = static_cast<long>(tokens.size()) - kept[kept.size() - n];
  auto rewrite = [&](const Path& path, const S& ipa_in, int64_t extra) {
    if (static_cast<long>(path.segs.size()) <= n) return path;
    S ipa = ending_vowels_follow_stress(path, n, ipa_in);
    Strs segs = lsl(path.segs, 0, -n);
    segs.push_back(ipa);
    Strs graphemes;
    if (!path.graphemes.empty()) {
      graphemes = lsl(path.graphemes, 0, -n);
      graphemes.push_back(join(lsl(path.graphemes, -n)));
    }
    return Path{segs, path.cost + extra, graphemes};
  };
  std::vector<Path> out;
  std::set<S> seen;
  const Value& entry_ipa = entry->get("ipa");
  for (const Path& path : paths) {
    Path fresh = entry_ipa.null() ? path : rewrite(path, entry_ipa.text(), 0);
    if (seen.insert(join(fresh.segs)).second) out.push_back(std::move(fresh));
  }
  const Value& alts = entry->get("alts");
  if (alts.truthy() && !out.empty()) {
    for (size_t k = 0; k < alts.size(); ++k) {
      const Value& cost = entry->get("costs")[k + 1];
      if (cost.null()) break;
      Path fresh = rewrite(paths[0], alts[k].text(), cost.num());
      if (seen.insert(join(fresh.segs)).second) out.push_back(std::move(fresh));
    }
    std::stable_sort(out.begin(), out.end(), [](const Path& a, const Path& b) { return a.cost < b.cost; });
  }
  return out;
}

std::vector<std::pair<long, long>> Impl::vowel_runs(const S& ipa) const {
  std::vector<std::pair<long, long>> runs;
  for (long i = 0; i < len(ipa); ++i) {
    char32_t x = ipa[i];
    bool extends = !runs.empty() && runs.back().second == i;
    if (c(x, C_ipa_vowel)) {
      if (extends) runs.back().second = i + 1;
      else runs.emplace_back(i, i + 1);
    } else if (extends && c(x, C_combining)) {
      runs.back().second = i + 1;
    }
  }
  return runs;
}

S Impl::ending_vowels_follow_stress(const Path& path, long tail, const S& ipa) const {
  if (path.graphemes.empty()) return ipa;
  std::vector<std::pair<S, S>> letters;
  Strs gs = lsl(path.graphemes, -tail), ss = lsl(path.segs, -tail);
  for (size_t k = 0; k < std::min(gs.size(), ss.size()); ++k) {
    auto runs = vowel_runs(ss[k]);
    if (runs.size() > 1) return ipa;
    if (runs.size() == 1) letters.emplace_back(lower(gs[k]), sl(ss[k], runs[0].first, runs[0].second));
  }
  auto declared = vowel_runs(ipa);
  if (declared.size() != letters.size()) return ipa;
  S out;
  long last = 0;
  for (size_t k = 0; k < declared.size(); ++k) {
    auto [start, e] = declared[k];
    const S& grapheme = letters[k].first;
    std::optional<S> actual = letters[k].second;
    S written = sl(ipa, start, e);
    if (written == *actual) continue;
    auto v = ending_vowels_.find(grapheme);
    if (v == ending_vowels_.end() || !v->second.first.count(written)) continue;
    const auto& readings = v->second.second;
    if (!readings.count(*actual)) {
      auto src = ending_sources_.find(*actual);
      Strs hits;
      if (src != ending_sources_.end())
        for (const S& s : src->second)
          if (readings.count(s) && std::find(hits.begin(), hits.end(), s) == hits.end()) hits.push_back(s);
      actual = hits.size() == 1 ? std::optional<S>(hits[0]) : std::nullopt;
    }
    if (actual && *actual != written) {
      out += sl(ipa, last, start);
      out += *actual;
      last = e;
    }
  }
  out += sl(ipa, last);
  return out;
}

std::optional<std::pair<S, S>> Impl::noncohering_split(const S& word) const {
  const Value& nc = stress_.truthy() ? stress_.get("noncohering") : null_value();
  if (!nc.truthy()) return std::nullopt;
  S key = nfc(casefold(word));
  if (nc.get("exceptions").has(key)) return std::nullopt;
  for (size_t k = 0; k < nc.get("suffixes").size(); ++k) {
    const S& suffix = nc.get("suffixes")[k].text();
    long n = len(suffix);
    if (len(key) > n && endswith(key, suffix) && c(at(key, -n - 1), C_orth_vowel)) {
      long cut = len(word) - n;
      return std::make_pair(sl(word, 0, cut), sl(word, cut));
    }
  }
  return std::nullopt;
}

// 3.5.1: the reading of a loanword whose letters are all in the chars of a
// contact entry.
std::optional<S> Impl::contact_ipa(const S& word) const {
  if (word.empty()) return std::nullopt;
  const ContactEntry* entry = nullptr;
  for (const ContactEntry& ce : contact_) {
    bool all = true;
    for (char32_t x : word)
      if (!ce.chars.has(ch(x))) { all = false; break; }
    if (all) { entry = &ce; break; }
  }
  if (!entry) return std::nullopt;
  auto donor = donors_.find(entry->donor);
  if (donor == donors_.end()) throw Error("contact: no donor interpreter for " + to_utf8(entry->donor));
  const Impl& it = donor->second.it->impl();
  S key = it.nfc(it.casefold(word));
  S ipa;
  auto own = entry->words.find(key);
  if (own != entry->words.end()) {
    ipa = own->second;
  } else {
    auto listed = donor->second.words.find(key);
    ipa = listed != donor->second.words.end() ? listed->second : it.transcribe_word(word, 1);
  }
  for (const char* name : {"mark", "secondary_mark"}) {
    const S& mark = it.stress().get(name).text();
    if (!mark.empty()) ipa = replace_all(ipa, mark, S());
  }
  for (size_t k = 0; k < entry->rewrite.size(); ++k)
    ipa = sub(entry->rewrite[k].get("pattern"), entry->rewrite[k].get("template"), ipa);
  S out;
  long i = 0, n = len(ipa);
  while (i < n) {
    const Value* hit = nullptr;
    for (size_t k = 0; k < entry->map.size(); ++k)
      if (startswith(ipa, entry->map[k][0].text(), i)) { hit = &entry->map[k]; break; }
    if (!hit) {
      out += ipa[i++];
    } else {
      out += (*hit)[1].text();
      i += len((*hit)[0].text());
    }
  }
  return out;
}

S Impl::transcribe_word(const S& word, int width) const {
  if (auto override = override_for(word)) return finalize(word, *override, nullptr, false);
  if (auto split = noncohering_split(word))
    return replace_all(transcribe_word(split->first, width), stress_.get("mark").text(),
                       stress_.get("secondary_mark").text()) +
           transcribe_word(split->second, width);
  if (auto contact = contact_ipa(word)) return *contact;
  std::vector<Path> paths = apply_ending(word, word_paths(word, width));
  if (paths.empty()) return finalize(word, word, nullptr, true);
  return finalize(word, join(paths[0].segs), &paths[0], true);
}

// ─── S10 to S14: the sentence ───────────────────────────────────────────────

Strs Impl::mark_compounds(const std::vector<WordSpan>& words, const Strs& ipa_words) const {
  const S& mark = stress_.get("mark").text();
  const S& secondary = stress_.get("secondary_mark").text();
  Strs out = ipa_words;
  size_t start = 0;
  for (size_t e = 1; e <= words.size(); ++e) {
    if (e < words.size() && words[e].hyphen_joined) continue;
    std::vector<size_t> marked;
    for (size_t i = start; i < e; ++i)
      if (contains(out[i], mark)) marked.push_back(i);
    for (size_t k = 0; k + 1 < marked.size(); ++k) out[marked[k]] = replace_all(out[marked[k]], mark, secondary);
    start = e;
  }
  return out;
}

Strs Impl::sandhi(const Strs& words, const Strs& surfaces, const std::vector<bool>& pausal, const Strs& joined) const {
  Strs result = words;
  const Value& rules = ir_.get("sandhi");
  for (size_t i = 0; i < result.size(); ++i) {
    if (pausal[i]) {
      S left = result[i];
      for (size_t r = 0; r < rules.size(); ++r) {
        const Value& rule = rules[r];
        if (rule.get("pause").truthy() && side_holds(rule, "left", left, surfaces[i], joined[i])) {
          result[i] = sub(rule.get("left"), rule.get("left_out"), left);
          break;
        }
      }
    } else {
      S left = result[i], right = result[i + 1];
      bool left_done = false, right_done = false;
      for (size_t r = 0; r < rules.size(); ++r) {
        if (left_done && right_done) break;
        const Value& rule = rules[r];
        if (!rule.get("pause").truthy() && side_holds(rule, "left", left, surfaces[i], joined[i]) &&
            side_holds(rule, "right", right, surfaces[i + 1], joined[i + 1])) {
          if (!rule.get("left_out").null() && !left_done) {
            result[i] = sub(rule.get("left"), rule.get("left_out"), left);
            left_done = true;
          }
          if (!rule.get("right_out").null() && !right_done) {
            result[i + 1] = sub(rule.get("right"), rule.get("right_out"), right);
            right_done = true;
          }
        }
      }
    }
  }
  return result;
}

// The side pattern finds a match in the IPA and, when the rule has them, the
// spelling pattern finds a match in the surface of the word and the joined
// spelling pattern in its joined spelling.
bool Impl::side_holds(const Value& rule, const std::string& side, const S& ipa, const S& surface,
                      const S& joined) const {
  if (!search(*rule.get(side).p, ipa, 0)) return false;
  const Value& spelling = rule.get(side + "_spelling");
  if (!spelling.null() && !search(*spelling.p, surface, 0)) return false;
  const Value& pair = rule.get(side + "_joined_spelling");
  return pair.null() || search(*pair.p, joined, 0).has_value();
}

// 3.2.1: the spelling that the rules read for word. A words hit on the
// casefolded NFC word wins; else every rewrite row runs on it in order.
// Without a change, word keeps its case.
S Impl::respell(const S& word) const {
  if (respell_words_.empty() && respell_rewrite_.size() == 0) return word;
  S key = nfc(casefold(word));
  auto hit = respell_words_.find(key);
  if (hit != respell_words_.end()) return hit->second;
  S spelled = key;
  for (size_t k = 0; k < respell_rewrite_.size(); ++k)
    spelled = sub(respell_rewrite_[k].get("pattern"), respell_rewrite_[k].get("template"), spelled);
  return spelled == key ? word : spelled;
}

S Impl::transcribe(const S& text, int width) const {
  S prepared = prepare(text);
  std::vector<WordSpan> words;
  group_words(prepared, words);
  if (words.empty()) return S();
  words.back().pausal = true;
  Strs ipa_words;
  for (const WordSpan& w : words) ipa_words.push_back(transcribe_word(respell(w.surface), width));
  if (!stress_.null() && stress_.get("compound_last").truthy()) ipa_words = mark_compounds(words, ipa_words);
  if (ir_.get("sandhi").truthy()) {
    Strs surfaces, joined;
    std::vector<bool> pausal;
    for (size_t k = 0; k < words.size(); ++k) {
      surfaces.push_back(words[k].surface);
      pausal.push_back(words[k].pausal);
      // A word joined to the one before by a hyphen: that word, "-" and its own surface (3.10.1).
      joined.push_back(k > 0 && words[k].hyphen_joined ? words[k - 1].surface + U'-' + words[k].surface
                                                       : words[k].surface);
    }
    ipa_words = sandhi(ipa_words, surfaces, pausal, joined);
  }
  Strs kept;
  for (const S& w : ipa_words)
    if (!w.empty()) kept.push_back(w);
  S ipa = join(kept, U" ");
  if (ir_.get("dialect").truthy()) {
    Strs surfaces;
    for (const WordSpan& w : words) surfaces.push_back(w.surface);
    ipa = run_program(ir_.get("dialect"), ipa, join(surfaces, U" "));
  }
  // A linking tie joins its two words: no space follows it.
  ipa = replace_all(ipa, U"‿ ", U"‿");
  if (!ipa.empty()) ipa = nfc(ipa);
  return ipa;
}

// The prepared text with "." between the syllables of each word, and the
// 0-based stressed syllable of each word.
std::pair<S, std::vector<int>> Impl::syllabify_text(const S& input, const std::string& mode) const {
  if (mode != "written" && mode != "phonological") throw Error("syllabify_text: unknown mode '" + mode + "'");
  const Value* split = mode == "written" ? &syll_.get("written_split") : nullptr;
  const Value* join_ = mode == "written" ? &syll_.get("written_join") : nullptr;
  std::vector<int> stressed;
  S text = nfc(prepare(input));
  S out;
  long pos = 0, n = len(text);
  while (pos < n) {
    long e = run(text, pos, C_space);
    if (e == pos) {
      while (e < n && !c(text[e], C_space)) ++e;
      out += dotted(sl(text, pos, e), stressed, split, join_);
    } else {
      out += sl(text, pos, e);
    }
    pos = e;
  }
  return {out, stressed};
}

// sylls with the first letter of each split digraph that opens a syllable
// moved to the syllable before it.
Strs Impl::written_split(const Strs& sylls, const Value& split) const {
  Strs out = sylls;
  for (size_t k = 1; k < out.size(); ++k) {
    S low = lower(out[k]);
    for (size_t g = 0; g < split.size(); ++g) {
      const S& graph = split[g].text();
      if (sl(low, 0, len(graph)) == graph) {
        out[k - 1] += at(out[k], 0);
        out[k] = sl(out[k], 1, len(out[k]));
        break;
      }
    }
  }
  return out;
}

// sylls with the last letter of a syllable moved to the next one where the
// two letters are a join cluster and a vowel follows (at.las -> a.tlas).
Strs Impl::written_join(const Strs& sylls, const Value& join_list) const {
  Strs out = sylls;
  for (size_t k = 1; k < out.size(); ++k) {
    S prev = out[k - 1], cur = out[k];
    long np = len(prev);
    if (np > 1 && len(cur) > 1 && vowel_char(cur[1])) {
      S pair = lower(ch(prev[np - 1]) + ch(cur[0]));
      for (size_t g = 0; g < join_list.size(); ++g) {
        if (join_list[g].text() == pair) {
          out[k - 1] = sl(prev, 0, np - 1);
          out[k] = ch(prev[np - 1]) + cur;
          break;
        }
      }
    }
  }
  return out;
}

// sylls with a syllable cut before the second letter of a rule.pairs pair
// that a rule.written_codas letter closes (bain -> ba.in). idx is the 0-based
// index of the first syllable; the stress index moves with the cuts before it.
Strs Impl::written_hiatus(const Strs& sylls, const Value& rule, std::vector<int>& stressed, int& idx) const {
  Strs out;
  for (const S& s : sylls) {
    S low = lower(s);
    long n = len(low);
    long cut = 0;
    for (long j = 1; j <= n - 2; ++j) {
      if (!(rule.get("pairs").has(sl(low, j - 1, j + 1)) && rule.get("written_codas").has(ch(low[j + 1]))))
        continue;
      bool ok = true;
      for (long i = j + 1; i < n; ++i)
        if (vowel_char(low[i])) { ok = false; break; }
      if (ok && j > 1 && !vowel_char(low[j - 2]) && rule.get("multi_keys").has(sl(low, j - 2, j))) ok = false;
      if (ok) {
        cut = j;
        break;
      }
    }
    if (cut > 0) {
      out.push_back(sl(s, 0, cut));
      out.push_back(sl(s, cut, len(s)));
      long k = idx + static_cast<long>(out.size()) - 2;
      if (k >= 0 && k < stressed.back()) stressed.back() += 1;
    } else {
      out.push_back(s);
    }
  }
  idx += static_cast<int>(out.size());
  return out;
}

S Impl::dotted(const S& chunk, std::vector<int>& stressed, const Value* split, const Value* join_list) const {
  long nc = len(chunk);
  std::vector<bool> in_word(nc, false);
  for (const Token& tok : tokenize(chunk))
    if (tok.kind == Kind::Word)
      for (long k = tok.position; k < std::min<long>(tok.position + tok.length, nc); ++k) in_word[k] = true;
  S written;
  for (long k = 0; k < nc; ++k)
    if (in_word[k]) written += chunk[k];
  if (written.empty()) return chunk;
  Strs sylls = syllables(written);
  if (join(sylls) != written) sylls = {written};
  if (stress_.null() || is_cliticless(written)) stressed.push_back(NO_STRESS);
  else if (sylls.size() > 1) stressed.push_back(detect_stress(written, sylls));
  else stressed.push_back(0);
  // "-" is a hard boundary: each part is syllabified on its own.
  long nw = len(written);
  std::vector<long> bounds;
  long seen = 0;
  for (long k = 0; k < nc; ++k) {
    if (in_word[k]) ++seen;
    else if (chunk[k] == U'-' && seen > 0 && seen < nw && (bounds.empty() || bounds.back() != seen))
      bounds.push_back(seen);
  }
  std::vector<Strs> parts{sylls};
  if (!bounds.empty()) {
    int st = stressed.back();
    long last = 0;
    if (st >= 0) {
      last = -1;
      for (int k = 0; k <= st; ++k) last += len(sylls[k]);
    }
    parts.clear();
    long prev = 0;
    bounds.push_back(nw);
    for (long b : bounds) {
      S part = sl(written, prev, b);
      Strs ps = syllables(part);
      if (join(ps) != part) ps = {part};
      parts.push_back(ps);
      prev = b;
    }
    if (st >= 0) {
      int idx = -1;
      long acc = 0;
      bool done = false;
      for (const Strs& ps : parts) {
        for (const S& s : ps) {
          ++idx;
          acc += len(s);
          if (acc > last) { done = true; break; }
        }
        if (done) break;
      }
      stressed.back() = idx;
    }
  }
  if (split && split->size() > 0)
    for (Strs& ps : parts) ps = written_split(ps, *split);
  if (join_list && join_list->size() > 0)
    for (Strs& ps : parts) ps = written_join(ps, *join_list);
  const Value& hiatus = syll_.get("closed_hiatus");
  if (hiatus.truthy() && hiatus.get("written_codas").truthy()) {
    int idx = 0;
    for (Strs& ps : parts) ps = written_hiatus(ps, hiatus, stressed, idx);
  }
  std::set<long> cuts;
  long acc = 0;
  for (const Strs& ps : parts) {
    for (size_t k = 0; k + 1 < ps.size(); ++k) {
      acc += len(ps[k]);
      cuts.insert(acc);
    }
    acc += len(ps.back());
  }
  S res;
  seen = 0;
  for (long k = 0; k < nc; ++k) {
    if (in_word[k]) {
      if (cuts.count(seen)) res += U'.';
      ++seen;
    }
    res += chunk[k];
  }
  return res;
}

// The unknown-token graphemes and the digit chars of text, in text order.
Strs Impl::unmapped(const S& text) const {
  Strs out;
  for (const Token& tok : tokenize(nfc(prepare(text)))) {
    if (tok.kind == Kind::Unknown) out.push_back(tok.grapheme);
    else if (tok.kind == Kind::Digit)
      for (char32_t x : tok.grapheme) out.push_back(ch(x));
  }
  return out;
}

void Impl::set_lexicon(const std::vector<std::pair<S, S>>& entries) {
  for (const auto& [word, ipa] : entries) lexicon_[nfc(word)] = ipa;
}

// ─── the dialect program (dialect.py, primitives 13 to 16) ──────────────────

bool Impl::gate(const Value& g, const S& spelling) const {
  const Value& op = g[0];
  if (op.is("true")) return true;
  if (op.is("spell_search")) return search(*g[1].p, spelling, 0).has_value();
  if (op.is("spell_empty")) return spelling.empty();
  if (op.is("and")) {
    for (size_t k = 1; k < g.size(); ++k)
      if (!gate(g[k], spelling)) return false;
    return true;
  }
  if (op.is("or")) {
    for (size_t k = 1; k < g.size(); ++k)
      if (gate(g[k], spelling)) return true;
    return false;
  }
  if (op.is("not")) return !gate(g[1], spelling);
  throw Error("unknown gate node " + narrow(op.text()));
}

bool Impl::dpred(const Value& p, const S& x, long i, long n, const S& spelling) const {
  const Value& op = p[0];
  long xl = len(x);
  if (op.is("back_reach")) {
    for (long j = i - 1; j >= 0; --j) {
      S here = ch(x[j]);
      if (p[1].has(here)) return true;
      if (p[2].has(here)) return false;
    }
    return false;
  }
  if (op.is("at_in")) {
    long j = i + p[1].num();
    return 0 <= j && j < xl && p[2].has(ch(x[j]));
  }
  if (op.is("at_end_or_in")) return i + n >= xl || p[1].has(ch(x[i + n]));
  if (op.is("ahead_match")) {
    long j = i + p[1].num();
    return j <= xl && match_at(*p[2].p, x, static_cast<int>(j));
  }
  if (op.is("covered_by")) {
    for (size_t k = 0; k < p[1].size(); ++k) {
      const S& s = p[1][k].text();
      for (long j = std::max(0L, i - len(s) + 1); j <= i; ++j)
        if (startswith(x, s, j)) return true;
    }
    return false;
  }
  if (op.is("later_has")) {
    for (long j = i; j < xl; ++j)
      if (p[1].has(ch(x[j]))) return true;
    return false;
  }
  if (op.is("spell")) return gate(p[1], spelling);
  if (op.is("true")) return true;
  if (op.is("and")) {
    for (size_t k = 1; k < p.size(); ++k)
      if (!dpred(p[k], x, i, n, spelling)) return false;
    return true;
  }
  if (op.is("or")) {
    for (size_t k = 1; k < p.size(); ++k)
      if (dpred(p[k], x, i, n, spelling)) return true;
    return false;
  }
  if (op.is("not")) return !dpred(p[1], x, i, n, spelling);
  throw Error("unknown dialect predicate node " + narrow(op.text()));
}

S Impl::contextual(const S& x, const S& find, const S& rep, const Value& when, const S& spelling) const {
  S out;
  long i = 0, n = len(find), xl = len(x);
  while (i < xl) {
    if (sl(x, i, i + n) == find && dpred(when, x, i, n, spelling)) {
      out += rep;
      i += n;
    } else {
      out += x[i++];
    }
  }
  return out;
}

Strs Impl::split_ws(const S& text) const {
  Strs words;
  S current;
  for (char32_t x : text) {
    if (c(x, C_whitespace)) {
      if (!current.empty()) {
        words.push_back(current);
        current.clear();
      }
    } else {
      current += x;
    }
  }
  if (!current.empty()) words.push_back(current);
  return words;
}

S Impl::lexical(const S& x, const S& spelling, const Value& rules) const {
  Strs xw = split_ws(x), sw = split_ws(spelling);
  if (xw.size() != sw.size()) return x;
  for (size_t w = 0; w < xw.size(); ++w) {
    S original = xw[w];
    S key = lower(sw[w]);
    for (size_t r = 0; r < rules.size(); ++r)
      if (key == rules[r][0].text()) xw[w] = replace_all(original, rules[r][1].text(), rules[r][2].text());
  }
  return join(xw, U" ");
}

S Impl::run_program(const Value& steps, S ipa, const S& spelling) const {
  for (size_t k = 0; k < steps.size(); ++k) {
    const Value& step = steps[k];
    if (!gate(step.get("gate"), spelling)) continue;
    const Value& kind = step.get("kind");
    if (kind.is("replace")) {
      ipa = replace_all(ipa, step.get("find").text(), step.get("rep").text());
    } else if (kind.is("sub")) {
      ipa = sub(step.get("pattern"), step.get("template"), ipa);
    } else if (kind.is("contextual")) {
      ipa = contextual(ipa, step.get("find").text(), step.get("rep").text(), step.get("when"), spelling);
    } else if (kind.is("chain")) {
      std::unordered_map<char32_t, S> mapping;
      const Value& map = step.get("map");
      for (size_t x = 0; x < map.size(); ++x)
        if (map[x][0].text().size() == 1) mapping[map[x][0].text()[0]] = map[x][1].text();
      bool when_on = step.get("when_on").truthy();
      bool state = false;
      S out;
      for (char32_t x : ipa) {
        if (step.get("on").has(ch(x))) {
          state = true;
          out += x;
          continue;
        }
        auto it = mapping.find(x);
        if (when_on && !state) out += x;
        else out += it == mapping.end() ? ch(x) : it->second;
        if (step.get("off").has(ch(x)) && state) state = false;
      }
      ipa = out;
    } else if (kind.is("lexical")) {
      ipa = lexical(ipa, spelling, step.get("rules"));
    } else {
      throw Error("unknown dialect step " + narrow(kind.text()));
    }
  }
  return ipa;
}

// ─── the public interface ───────────────────────────────────────────────────

Interpreter::Interpreter(const std::string& ir_json, const Donors& donors)
    : impl_(std::make_unique<Impl>(ir_json, donors)) {}

Interpreter::Interpreter(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

Interpreter::~Interpreter() = default;

std::string Interpreter::transcribe(const std::string& utf8_text, int width) const {
  return to_utf8(impl_->transcribe(from_utf8(utf8_text), width));
}

std::u32string Interpreter::transcribe(const std::u32string& text, int width) const {
  return impl_->transcribe(text, width);
}

std::vector<std::string> Interpreter::unmapped(const std::string& utf8_text) const {
  std::vector<std::string> out;
  for (const S& s : impl_->unmapped(from_utf8(utf8_text))) out.push_back(to_utf8(s));
  return out;
}

void Interpreter::set_lexicon(const std::vector<std::pair<std::string, std::string>>& entries) {
  std::vector<std::pair<S, S>> own;
  for (const auto& [word, ipa] : entries) own.emplace_back(from_utf8(word), from_utf8(ipa));
  impl_->set_lexicon(own);
}

std::vector<std::string> Interpreter::syllables(const std::string& word) const {
  std::vector<std::string> out;
  for (const S& s : impl_->syllables(from_utf8(word))) out.push_back(to_utf8(s));
  return out;
}

std::vector<std::u32string> Interpreter::syllables(const std::u32string& word) const { return impl_->syllables(word); }

std::pair<std::string, std::vector<int>> Interpreter::syllabify_text(const std::string& text,
                                                                     const std::string& mode) const {
  auto [dotted, stressed] = impl_->syllabify_text(from_utf8(text), mode);
  return {to_utf8(dotted), stressed};
}

std::pair<std::u32string, std::vector<int>> Interpreter::syllabify_text(const std::u32string& text,
                                                                        const std::string& mode) const {
  return impl_->syllabify_text(text, mode);
}

}  // namespace o2i::ir
