// S5 written syllables, hiatus and the stress decision; weight; S9f mark placement.
#include <algorithm>

#include "impl.hpp"

namespace o2i::ir {

namespace {

constexpr char32_t LENGTH = U'ː';
constexpr int CONTEXTUAL = -1;

// mask[i] as Python reads it, with false past the end.
bool m(const std::vector<int>& mask, long i) { return i >= 0 && i < static_cast<long>(mask.size()) && mask[i] == 1; }

}  // namespace

S Impl::strip_silent_tail(S syllable) const {
  const Value& tail = syll_.get("silent_tail");
  bool changed = true;
  while (changed && !syllable.empty()) {
    changed = false;
    for (long size = std::min(3L, len(syllable)); size >= 1; --size) {
      if (tail.has(lower(sl(syllable, -size)))) {
        syllable = sl(syllable, 0, -size);
        changed = true;
        break;
      }
    }
  }
  return syllable;
}

S Impl::trim_edge(S syllable, bool* trimmed) const {
  if (trimmed) *trimmed = false;
  while (!syllable.empty() && !(c(at(syllable, -1), C_alpha) || comb(at(syllable, -1)))) {
    syllable = sl(syllable, 0, -1);
    if (trimmed) *trimmed = true;
  }
  return syllable;
}

bool Impl::has_orth_vowel(const S& s) const {
  for (char32_t x : s)
    if (c(x, C_orth_vowel)) return true;
  return false;
}

// Per slot: 1 for an open written syllable, 0 for a closed one, -1 when the
// slot has no syllable with a vowel.
std::vector<int> Impl::aperture(const Strs& sylls, const std::vector<int>& syll_idx) const {
  Strs merged = sylls;
  if (merged.size() >= 2) {
    S core = strip_silent_tail(trim_edge(merged.back()));
    if (!(!core.empty() && has_orth_vowel(core))) {
      S last = merged.back();
      merged.pop_back();
      merged.back() += last;
    }
  }
  long nm = static_cast<long>(merged.size());
  std::vector<int> out;
  for (int idx : syll_idx) {
    if (merged.size() < sylls.size()) idx = static_cast<int>(std::min<long>(idx, nm - 1));
    int status = -1;
    if (0 <= idx && idx < nm) {
      bool final = false;
      S syllable = trim_edge(merged[idx], &final);
      if (final || idx == nm - 1) syllable = strip_silent_tail(syllable);
      if (!syllable.empty() && has_orth_vowel(syllable)) status = c(at(syllable, -1), C_orth_vowel) ? 1 : 0;
    }
    out.push_back(status);
  }
  return out;
}

std::set<int> Impl::secondary_positions(int n, int stressed) const {
  std::set<int> out;
  if (!stress_.get("alternating").truthy() || stressed < 0 || n < 3) return out;
  for (int k = stressed % 2; k <= stressed - 2; k += 2) out.insert(k);
  return out;
}

std::vector<int> Impl::map_tokens_to_syllables(const std::vector<Token>& tokens, const Strs& sylls) const {
  if (sylls.empty()) return std::vector<int>(tokens.size(), 0);
  std::vector<int> owner;
  for (size_t idx = 0; idx < sylls.size(); ++idx)
    for (size_t k = 0; k < sylls[idx].size(); ++k) owner.push_back(static_cast<int>(idx));
  auto fold = [&](const S& text) {
    S out;
    for (char32_t x : text) {
      auto it = lower_.find(x);
      out += (it != lower_.end() && it->second.size() == 1) ? it->second[0] : x;
    }
    return out;
  };
  S folded = fold(join(sylls));
  std::vector<int> result;
  long cursor = 0;
  for (const Token& token : tokens) {
    long pos = token.grapheme.empty() ? -1 : find_from(folded, fold(token.grapheme), cursor);
    if (pos < 0) {
      result.push_back(result.empty() ? 0 : result.back());
    } else {
      result.push_back(pos < static_cast<long>(owner.size()) ? owner[pos] : static_cast<int>(sylls.size()) - 1);
      cursor = pos + len(token.grapheme);
    }
  }
  return result;
}

S Impl::known_only(const S& word) const {
  S out;
  for (char32_t x : word)
    if (c(x, C_known)) out += x;
  return out;
}

Strs Impl::syllables(const S& word) const {
  auto hit = syll_cache_.find(word);
  if (hit != syll_cache_.end()) return hit->second;
  S written = known_only(word);
  Strs sylls = bundled(written, hiatus_positions(written));
  syll_cache_.emplace(word, sylls);
  return sylls;
}

std::vector<int> Impl::nucleus_mask(const S& word, const std::unordered_map<S, std::string>& semivowels,
                                    const Value* vowels) const {
  std::vector<int> fixed;
  for (char32_t x : word) {
    S low = lower(ch(x));
    auto role = semivowels.find(low);
    if (comb(x)) fixed.push_back(0);
    else if (role == semivowels.end() && vowels) fixed.push_back(vowels->has(low));
    else if (role == semivowels.end()) fixed.push_back(vowel_char(x));
    else if (role->second == "contextual") fixed.push_back(CONTEXTUAL);
    else fixed.push_back(role->second == "nucleus");
  }
  std::vector<int> mask;
  long n = len(word);
  for (long i = 0; i < n; ++i) {
    int status = fixed[i];
    if (status == CONTEXTUAL) {
      int before = 0, after = 0;
      for (long k = i - 1; k >= 0; --k)
        if (!comb(word[k])) { before = fixed[k]; break; }
      for (long k = i + 1; k < n; ++k)
        if (!comb(word[k])) { after = fixed[k]; break; }
      status = !(before == 1 || after == 1);
    }
    mask.push_back(status);
  }
  return mask;
}

Strs Impl::split_nuclei(const S& run, const Strs& diphthongs, const std::set<long>& hiatus,
                        const std::map<long, long>& joins) const {
  if (len(run) < 2) return {run};
  Strs ordered = diphthongs;
  std::stable_sort(ordered.begin(), ordered.end(), [](const S& a, const S& b) { return a.size() > b.size(); });
  S lowered = lower(run);
  Strs nuclei;
  long i = 0, n = len(run);
  while (i < n) {
    bool matched = false;
    auto join_at = joins.find(i);
    if (join_at != joins.end()) {
      nuclei.push_back(sl(run, i, i + join_at->second));
      i += join_at->second;
      matched = true;
    }
    if (!matched) {
      for (const S& diph : ordered) {
        if (!startswith(lowered, diph, i)) continue;
        long dl = len(diph);
        bool cut = false;
        for (long h : hiatus)
          if (i < h && h < i + dl) { cut = true; break; }
        if (!cut) {
          nuclei.push_back(sl(run, i, i + dl));
          i += dl;
          matched = true;
          break;
        }
      }
    }
    if (!matched) {
      nuclei.push_back(ch(run[i]));
      ++i;
    }
    while (i < n && (comb(run[i]) || run[i] == LENGTH)) {
      if (!nuclei.empty()) nuclei.back() += run[i];
      else nuclei.push_back(ch(run[i]));
      ++i;
    }
  }
  return nuclei;
}

Strs Impl::with_diphthongs(const S& word, const std::vector<int>& nucleus, const Strs& diphthongs,
                           const Strs& onset_graphemes, const std::set<long>& hiatus,
                           const std::map<long, long>& joins) const {
  Strs syllables;
  S onset;
  long i = 0, n = len(word);
  while (i < n) {
    bool glued = false;
    if (!onset.empty() && i + 1 < n && m(nucleus, i + 1)) {
      S low = lower(ch(word[i]));
      for (const S& g : onset_graphemes) {
        if (ch(at(g, -1)) == low && lower(sl(onset, len(onset) - len(g) + 1)) == sl(g, 0, -1)) {
          glued = true;
          break;
        }
      }
    }
    if (glued) {
      onset += word[i];
      ++i;
    } else if (!m(nucleus, i)) {
      onset += word[i];
      ++i;
      while (i < n && comb(word[i])) onset += word[i++];
    } else {
      long j = i;
      while (j < n && (m(nucleus, j) || comb(word[j]) || word[j] == LENGTH)) ++j;
      std::set<long> run_hiatus;
      for (long h : hiatus)
        if (i < h && h < j) run_hiatus.insert(h - i);
      std::map<long, long> run_joins;
      for (const auto& [h, w] : joins)
        if (i <= h && h + w <= j) run_joins[h - i] = w;
      Strs pieces = split_nuclei(sl(word, i, j), diphthongs, run_hiatus, run_joins);
      for (size_t k = 0; k < pieces.size(); ++k) syllables.push_back((k == 0 ? onset : S()) + pieces[k]);
      onset.clear();
      i = j;
    }
  }
  if (!onset.empty()) {
    if (!syllables.empty()) syllables.back() += onset;
    else syllables.push_back(onset);
  }
  return syllables;
}

Strs Impl::vowel_groups(const S& word, const std::vector<int>& nucleus) const {
  auto any_true = [&](long i, long j) {
    for (long k = i; k < std::min<long>(j, static_cast<long>(nucleus.size())); ++k)
      if (nucleus[k] == 1) return true;
    return false;
  };
  Strs syllables;
  S current;
  long current_start = 0;
  bool in_nucleus = false;
  for (long i = 0; i < len(word); ++i) {
    char32_t x = word[i];
    if (comb(x) || x == LENGTH) {
      current += x;
      continue;
    }
    bool is_vowel = m(nucleus, i);
    if (is_vowel && !in_nucleus && !current.empty() && any_true(current_start, i)) {
      syllables.push_back(current);
      current = ch(x);
      current_start = i;
    } else if (!is_vowel && in_nucleus) {
      syllables.push_back(current);
      current = ch(x);
      current_start = i;
    } else {
      current += x;
    }
    in_nucleus = is_vowel;
  }
  if (!current.empty()) {
    if (any_true(current_start, static_cast<long>(nucleus.size())) || syllables.empty()) syllables.push_back(current);
    else syllables.back() += current;
  }
  return syllables;
}

Strs Impl::bundled(const S& word, const std::set<long>& hiatus) const {
  if (word.empty()) return {};
  std::vector<int> nucleus = nucleus_mask(word, semivowels_, vowel_letters_ ? &*vowel_letters_ : nullptr);
  std::set<long> cuts;
  std::map<long, long> joins;
  if (cuts_on_) fragment_cuts(word, cuts, joins);
  Strs diphthongs;
  for (size_t k = 0; k < syll_.get("diphthongs").size(); ++k) diphthongs.push_back(syll_.get("diphthongs")[k].text());
  Strs sylls;
  if (!diphthongs.empty()) {
    std::set<long> both = hiatus;
    both.insert(cuts.begin(), cuts.end());
    Strs onset_graphemes;
    for (size_t k = 0; k < syll_.get("onset_graphemes").size(); ++k)
      onset_graphemes.push_back(syll_.get("onset_graphemes")[k].text());
    sylls = with_diphthongs(word, nucleus, diphthongs, onset_graphemes, both, joins);
  } else {
    sylls = vowel_groups(word, nucleus);
  }
  if (onsets_.truthy())
    return rebalance(
        sylls, nucleus, [&](const S& run) { return written_units(run); },
        [&](const S& run) { return licit_written_onset(run); }, cuts);
  if (!cuts.empty())
    return rebalance(
        sylls, nucleus,
        [](const S& run) {
          Strs out;
          for (char32_t x : run) out.push_back(ch(x));
          return out;
        },
        [](const S&) { return true; }, cuts);
  return sylls;
}

// 3.7.6: the offsets where the fragment tables start a syllable, and the
// spans they join into one nucleus, as start -> length.
void Impl::fragment_cuts(const S& word, std::set<long>& cuts, std::map<long, long>& joins) const {
  const Value& sy = syll_;
  S low = lower(word);
  long n = len(low);
  auto vowel = [&](long k) { return k >= 0 && k < n && c(low[k], C_orth_vowel); };
  Strs multi;
  if (onsets_.truthy())
    for (const S& u : onset_units_)
      if (u.size() > 1) multi.push_back(u);
  std::set<long> inside;
  long k = 0;
  while (k < n) {
    long width = 1;
    for (const S& u : multi)
      if (startswith(low, u, k)) { width = len(u); break; }
    for (long x = k + 1; x < k + width; ++x) inside.insert(x);
    k += width;
  }
  for (long x = 0; x < n - 1; ++x) {
    char32_t nxt = low[x + 1];
    if (c(low[x], C_hyphen) && !(c(nxt, C_hyphen) || c(nxt, C_apostrophe))) cuts.insert(x + 1);
  }
  const Value& pairs = sy.get("cut_pairs");
  for (size_t p = 0; p < pairs.size(); ++p) {
    const S& pair = pairs[p].text();
    k = find_from(low, pair, 0);
    while (k >= 0) {
      if (!inside.count(k + 1)) cuts.insert(k + 1);
      k = find_from(low, pair, k + 1);
    }
  }
  const Value& rule = sy.get("glide_hiatus");
  if (rule.truthy()) {
    if (rule.get("diphthong_words").has(low)) {
      k = 0;
      while (k < n) {
        long j = k;
        while (j < n && vowel(j)) ++j;
        if (j - k > 1) joins[k] = j - k;
        k = j + 1;
      }
    }
    for (long x = 1; x < n; ++x) {
      char32_t g = low[x];
      if (rule.get("glides").has(ch(g)) && vowel(x - 1) && g != low[x - 1] && !(x + 1 < n && vowel(x + 1))) {
        S rest = sl(low, x + 1);
        bool hit = false;
        for (size_t b = 0; b < rule.get("before").size(); ++b)
          if (startswith(rest, rule.get("before")[b].text())) { hit = true; break; }
        if (!hit && rule.get("codas").has(sl(rest, 0, 1))) {
          hit = !(len(rest) > 1 && (vowel(x + 2) || rest[1] == rest[0]));
          for (const S& u : multi)
            if (startswith(rest, u)) { hit = false; break; }
        }
        if (hit) cuts.insert(x);
      }
    }
  }
  const Value& stem_cuts = sy.get("stem_cuts");
  for (size_t s = 0; s < stem_cuts.size(); ++s) {
    k = find_from(low, stem_cuts[s][0].text(), 0);
    if (k >= 0)
      for (size_t o = 0; o < stem_cuts[s][1].size(); ++o) cuts.insert(k + stem_cuts[s][1][o].num());
  }
  const Value& prefix_cuts = sy.get("prefix_cuts");
  for (size_t r = 0; r < prefix_cuts.size(); ++r) {
    const S& prefix = prefix_cuts[r].get("prefix").text();
    if (!startswith(low, prefix)) continue;
    S stem = sl(low, len(prefix));
    if (prefix_cuts[r].get("onset").has(sl(stem, 0, 1))) {
      const Value& stems = prefix_cuts[r].get("stems");
      for (size_t t = 0; t < stems.size(); ++t)
        if (startswith(stem, stems[t].text())) { cuts.insert(len(prefix)); break; }
    }
    break;
  }
  const Value& seams = sy.get("seams");
  if (seams.truthy()) {
    bool done = false;
    const Value& suffixes = seams.get("suffixes");
    for (size_t r = 0; r < suffixes.size(); ++r) {
      auto hit = search(*suffixes[r].get("pattern").p, low, 0);
      if (hit) {
        cuts.insert(hit->start + suffixes[r].get("cut").num());
        done = true;
        break;
      }
    }
    if (!done) {
      const Value& stems = seams.get("stems");
      const Value& closed_next = seams.get("closed_next");
      for (size_t s = 0; s < stems.size(); ++s) {
        const S& stem = stems[s].text();
        k = find_from(low, stem, 0);
        long e = k + len(stem);
        bool closed = closed_next.truthy() && closed_next.get("letters").has(sl(low, e, e + 1)) &&
                      closed_next.get("vowels").has(sl(low, e + 1, e + 2));
        if (k >= 0 && seams.get("next").has(sl(low, e, e + 1)) && n > e + 1 && !closed) {
          cuts.insert(e);
          break;
        }
      }
    }
  }
  const Value& foreign = sy.get("foreign");
  if (foreign.truthy()) {
    const Value& finals = foreign.get("finals");
    for (size_t f = 0; f < finals.size(); ++f) {
      const S& head = finals[f][0].text();
      for (size_t t = 0; t < finals[f][1].size(); ++t) {
        S whole = head + finals[f][1][t].text();
        if (endswith(low, whole)) joins[n - len(whole)] = len(head);
      }
    }
    const Value& nuclei = foreign.get("nuclei");
    if (nuclei.truthy() && search(*foreign.get("pattern").p, low, 0)) {
      for (size_t x = 0; x < nuclei.size(); ++x) {
        const S& nuc = nuclei[x].text();
        k = find_from(low, nuc, 0);
        while (k >= 0) {
          bool covered = false;
          for (const auto& [h, w] : joins)
            if (h <= k && k < h + w) { covered = true; break; }
          if (!covered) joins[k] = len(nuc);
          k = find_from(low, nuc, k + len(nuc));
        }
      }
    }
  }
}

Strs Impl::units_by(const S& run, const Strs& units, bool fold) const {
  Strs out;
  long i = 0, n = len(run);
  while (i < n) {
    bool matched = false;
    for (const S& g : units) {
      long gl = len(g);
      if (gl <= n - i) {
        S piece = sl(run, i, i + gl);
        if ((fold ? casefold(piece) : lower(piece)) == g) {
          out.push_back(piece);
          i += gl;
          matched = true;
          break;
        }
      }
    }
    if (!matched) {
      out.push_back(ch(run[i]));
      ++i;
    }
    while (i < n && comb(run[i])) out.back() += run[i++];
  }
  return out;
}

Strs Impl::written_units(const S& run) const { return units_by(run, onset_units_, false); }

bool Impl::letters_or_marks(const S& run) const {
  for (char32_t x : run)
    if (!(c(x, C_alpha) || comb(x))) return false;
  return true;
}

bool Impl::licit_written_onset(const S& run) const {
  if (run.empty()) return true;
  if (!letters_or_marks(run)) return false;
  Strs units = written_units(run);
  int64_t cap = onsets_.get("max").num();
  if (cap >= 0 && static_cast<int64_t>(units.size()) > cap) return false;
  if (onset_velar_.count(lower(units[0]))) return false;
  if (units.size() == 1) return true;
  Strs low;
  for (const S& u : units) low.push_back(lower(u));
  return onset_table_.count(low) != 0;
}

long Impl::ending_cut(const S& low) const {
  long k = len(low) - 1;
  if (k >= 1 && c(low[k - 1], C_orth_vowel))
    for (const S& ending : hiatus_endings_)
      if (endswith(low, ending)) return k;
  return -1;
}

std::set<long> Impl::hiatus_positions(const S& word) const {
  if (stress_.null()) return {};
  std::vector<long> found;
  S lowered = lower(word);
  long ln = len(lowered);
  std::set<long> atonic;
  const Value& rule = syll_.get("closed_hiatus");
  if (rule.truthy()) {
    for (long k = 1; k < ln; ++k) {
      if (!rule.get("pairs").has(sl(lowered, k - 1, k + 1))) continue;
      S rest = sl(lowered, k + 1);
      bool hit = false;
      for (size_t o = 0; o < rule.get("onsets").size(); ++o)
        if (startswith(rest, rule.get("onsets")[o].text())) { hit = true; break; }
      if (!hit && rule.get("codas").has(sl(rest, 0, 1)) &&
          !(len(rest) > 1 && (c(rest[1], C_orth_vowel) || rest[1] == rest[0]))) {
        hit = true;
        for (size_t g = 0; g < rule.get("multi_keys").size(); ++g)
          if (startswith(rest, rule.get("multi_keys")[g].text())) { hit = false; break; }
      }
      if (!hit) {
        for (size_t o = 0; o < rule.get("atonic_onsets").size(); ++o)
          if (startswith(rest, rule.get("atonic_onsets")[o].text())) {
            hit = true;
            atonic.insert(k);
            break;
          }
      }
      if (hit) found.push_back(k);
    }
  }
  const Value& fd = syll_.get("final_diphthongs");
  if (fd.truthy()) {
    for (size_t d = 0; d < fd.get("diphthongs").size(); ++d) {
      const S& diphthong = fd.get("diphthongs")[d].text();
      Strs finals{S()};
      for (size_t f = 0; f < fd.get("finals").size(); ++f) finals.push_back(fd.get("finals")[f].text());
      for (const S& final : finals) {
        long k = ln - len(diphthong) - len(final);
        if (k >= 1 && endswith(lowered, diphthong + final) && c(lowered[k - 1], C_orth_vowel)) found.push_back(k);
      }
    }
  }
  long cut = ending_cut(lowered);
  if (cut > 0) {
    found.push_back(cut);
    atonic.insert(cut);
  }
  if (found.empty()) return {};
  std::set<long> set(found.begin(), found.end());
  Strs sylls = bundled(word, set);
  int stressed = detect_stress(word, sylls);
  long start = 0;
  for (long k = 0; k < std::min<long>(stressed, static_cast<long>(sylls.size())); ++k) start += len(sylls[k]);
  std::set<long> out;
  for (long k : found)
    if (k == start || atonic.count(k)) out.insert(k);
  return out;
}

int Impl::detect_stress(const S& word, const Strs& sylls) const {
  int n = static_cast<int>(sylls.size());
  if (n <= 1) return 0;
  const Value& st = stress_;
  if (st.get("marked").truthy()) {
    for (int idx = 0; idx < n; ++idx)
      for (char32_t x : sylls[idx])
        if (st.get("marked").has(ch(x))) return idx;
  }
  S lowered = lower(word);
  for (size_t k = 0; k < st.get("final").size(); ++k)
    if (endswith(lowered, st.get("final")[k].text())) return n - 1;
  for (size_t k = 0; k < st.get("penult").size(); ++k)
    if (endswith(lowered, st.get("penult")[k].text())) return n - 2;
  for (size_t k = 0; k < st.get("antepenult").size(); ++k)
    if (endswith(lowered, st.get("antepenult")[k].text())) return std::max(0, n - 3);
  int64_t pos = st.get("default").num();
  int index = pos >= 1 ? static_cast<int>(std::min<int64_t>(pos - 1, n - 1)) : static_cast<int>(std::max<int64_t>(0, n + pos));
  const Value& prefixes = st.get("prefixes");
  for (size_t p = 0; p < prefixes.size(); ++p) {
    const S& prefix = prefixes[p].text();
    if (!startswith(lowered, prefix)) continue;
    int inside = 0;
    long e = 0;
    for (const S& syll : sylls) {
      e += len(syll);
      if (e > len(prefix)) break;
      ++inside;
    }
    char32_t last = 0;
    for (char32_t x : sylls[n - 1])
      if (c(x, C_alpha)) last = x;
    bool final_open = last != 0 && c(last, C_orth_vowel);
    bool final_schwa = st.get("schwa_rimes").has(rime(lower(sylls[n - 1])));
    if (index < inside && inside < n && !(inside == n - 1 && (final_open || final_schwa))) return inside;
    break;
  }
  return index;
}

S Impl::rime(const S& syllable) const {
  for (long i = 0; i < len(syllable); ++i)
    if (c(syllable[i], C_orth_vowel)) return sl(syllable, i);
  return S();
}

S Impl::dock_tone_marks(const S& ipa) const {
  bool any = false;
  for (char32_t x : ipa)
    if (c(x, C_tone_mark)) { any = true; break; }
  if (!any) return ipa;
  auto nucleus = [&](const S& seg) { return c(at(seg, 0), C_ipa_vowel) || !c(at(seg, 0), C_alpha); };
  S out;
  long i = 0, n = len(ipa);
  while (i < n) {
    if (!c(ipa[i], C_tone_mark)) {
      out += ipa[i++];
      continue;
    }
    long j = i;
    while (j < n && c(ipa[j], C_tone_mark)) ++j;
    S tone = sl(ipa, i, j);
    long t = j;
    while (t < n && !c(ipa[t], C_tone_mark)) ++t;
    Strs segs = segment(sl(ipa, j, t), &tone_dock_);
    bool all = !segs.empty();
    for (const S& sg : segs)
      if (!nucleus(sg)) { all = false; break; }
    if (all && t < n) {
      out += tone;
      i = j;
    } else {
      long k = 0, ns = static_cast<long>(segs.size());
      while (k < ns && nucleus(segs[k])) ++k;
      long cc = k;
      while (cc < ns && !nucleus(segs[cc])) ++cc;
      if (cc < ns && cc > k) --cc;
      S coda = join(lsl(segs, 0, cc));
      out += coda;
      out += tone;
      i = j + len(coda);
    }
  }
  return out;
}

S Impl::apply_iambic_length(const S& ipa) const {
  if (contains(ipa, ch(LENGTH))) return ipa;
  const Value& max_onset = stress_.get("iambic").get("max_onset");
  Strs sylls = syllabify_by_weight(ipa, max_onset.null() ? std::nullopt : std::optional<int64_t>(max_onset.num()));
  long n = static_cast<long>(sylls.size());
  if (n < 3) return ipa;
  long start = syllable_weight(sylls[0]) != 0 ? 0 : 1;
  for (long i = start; i <= n - 2; i += 2) {
    if (syllable_weight(sylls[i]) == 0) {
      Strs segs = segment(sylls[i], &affricates_);
      for (S& seg : segs)
        if (vowel_segment(seg)) { seg += LENGTH; break; }
      sylls[i] = join(segs);
    }
  }
  return join(sylls);
}

Strs Impl::syllabify_by_weight(const S& ipa, std::optional<int64_t> max_onset) const {
  if (ipa.empty()) return {};
  Strs segs = segment(ipa, &affricates_);
  long ns = static_cast<long>(segs.size());
  std::vector<std::pair<long, long>> nuclei;
  long i = 0;
  while (i < ns) {
    if (vowel_segment(segs[i])) {
      long start = i;
      while (i < ns && vowel_segment(segs[i])) ++i;
      nuclei.emplace_back(start, i);
    } else {
      ++i;
    }
  }
  if (nuclei.empty()) return {ipa};
  long mo = max_onset ? *max_onset : stress_.get("weight").get("max_onset").num();
  Strs out;
  for (size_t n = 0; n < nuclei.size(); ++n) {
    auto [start, e] = nuclei[n];
    long onset = n == 0 ? 0 : start - std::min(mo, start - nuclei[n - 1].second);
    long coda;
    if (n + 1 < nuclei.size()) {
      long nxt = nuclei[n + 1].first;
      coda = nxt - std::min(mo, nxt - e);
    } else {
      coda = ns;
    }
    out.push_back(join(lsl(segs, onset, coda)));
  }
  return out;
}

bool Impl::holds_diphthong(const S& seg) const {
  S letters;
  for (char32_t x : seg)
    if (!comb(x)) letters += x;
  long nl = len(letters);
  std::vector<int> vowel;
  for (char32_t x : letters) vowel.push_back(c(x, C_ipa_vowel) || c(x, C_vowel_phone));
  for (long i = 0; i + 1 < nl; ++i) {
    char32_t x = letters[i + 1];
    if (m(vowel, i) && (m(vowel, i + 1) || (c(x, C_offglide) && !m(vowel, i + 2)))) return true;
  }
  return false;
}

// 0 light, 1 heavy, 2 superheavy.
int Impl::syllable_weight(const S& syllable) const {
  Strs segs = segment(syllable, &affricates_);
  long ns = static_cast<long>(segs.size());
  long start = -1;
  for (long k = 0; k < ns; ++k)
    if (vowel_segment(segs[k])) { start = k; break; }
  if (start < 0) return 0;
  long e = start;
  while (e < ns && vowel_segment(segs[e])) ++e;
  long coda = ns - e;
  bool long_vowel = e - start > 1;
  for (long k = start; k < e; ++k)
    if (contains(segs[k], ch(LENGTH)) || holds_diphthong(segs[k])) long_vowel = true;
  if ((long_vowel && coda > 0) || coda >= 2) return 2;
  return (long_vowel || coda > 0) ? 1 : 0;
}

int Impl::stress_by_weight(const Strs& sylls) const {
  int n = static_cast<int>(sylls.size());
  if (n <= 1) return -1;
  if (stress_.get("weight").get("superheavy_final").truthy() && syllable_weight(sylls[n - 1]) == 2) return -1;
  if (syllable_weight(sylls[n - 2]) >= 1) return -2;
  int64_t def = stress_.get("default").num();
  if (def < 0) return n >= -def ? static_cast<int>(def) : -n;
  return -n;
}

// ─── S9f: mark placement ────────────────────────────────────────────────────

bool Impl::licit_onset(const S& run) const {
  if (run.empty()) return true;
  if (!letters_or_marks(run)) return false;
  Strs units = segment(run, &mark_atoms_);
  const Value& onsets = stress_.get("mark_onsets");
  int64_t cap = onsets.get("max").num();
  if (cap >= 0 && static_cast<int64_t>(units.size()) > cap) return false;
  if (startswith(units[0], onsets.get("velar").text())) return false;
  if (units.size() == 1) return true;
  return mark_table_.count(units) != 0;
}

template <class Split, class Licit>
Strs Impl::rebalance(const Strs& syllables, const std::vector<int>& nucleus, Split split, Licit licit,
                     const std::set<long>& cuts) const {
  if (syllables.size() < 2) return syllables;
  Strs out{syllables[0]};
  long start = len(syllables[0]);
  for (size_t k = 1; k < syllables.size(); ++k) {
    const S& syll = syllables[k];
    long j = 0, n = len(syll);
    while (j < n && (comb(syll[j]) || !m(nucleus, start + j))) ++j;
    std::optional<long> cut;
    for (long x : cuts)
      if (start <= x && x <= start + j && (!cut || x - start < *cut)) cut = x - start;
    start += n;
    S onset = sl(syll, 0, j);
    if (onset.empty() || out.back().empty()) {
      out.push_back(syll);
      continue;
    }
    long keep = 0;
    if (cut) {
      keep = len(onset) - *cut;
    } else {
      Strs units = split(onset);
      long nu = static_cast<long>(units.size());
      for (long kk = nu; kk >= 1; --kk) {
        S tail = join(lsl(units, nu - kk, nu));
        if (licit(tail)) {
          keep = len(tail);
          break;
        }
      }
    }
    long on = len(onset);
    if (keep >= on) {
      out.push_back(syll);
    } else {
      out.back() += sl(onset, 0, on - keep);
      out.push_back(sl(syll, on - keep));
    }
  }
  return out;
}

Strs Impl::syllabify_for_mark(const S& ipa) const {
  const Value& st = stress_;
  static const std::unordered_map<S, std::string> no_semivowels;
  std::vector<int> nucleus = nucleus_mask(ipa, no_semivowels, nullptr);
  auto strs = [](const Value& list) {
    Strs out;
    for (size_t k = 0; k < list.size(); ++k) out.push_back(list[k].text());
    return out;
  };
  Strs sylls;
  if (st.get("ipa_diphthongs").null()) {
    if (st.get("mark_diphthongs").truthy()) sylls = with_diphthongs(ipa, nucleus, strs(st.get("mark_diphthongs")));
    else if (!ipa.empty()) sylls = vowel_groups(ipa, nucleus);
  } else {
    sylls = with_diphthongs(ipa, nucleus, strs(st.get("ipa_diphthongs")));
  }
  if (!st.get("mark_onsets").null())
    sylls = rebalance(
        sylls, nucleus, [&](const S& run) { return segment(run, &mark_atoms_); },
        [&](const S& run) { return licit_onset(run); }, {});
  if (st.get("coda_liquid").truthy()) sylls = capture_coda_liquids(sylls, nucleus);
  return sylls;
}

Strs Impl::capture_coda_liquids(const Strs& syllables, const std::vector<int>& nucleus) const {
  if (syllables.size() < 2) return syllables;
  Strs out{syllables[0]};
  long start = len(syllables[0]);
  for (size_t k = 1; k < syllables.size(); ++k) {
    const S& syll = syllables[k];
    long j = 0, n = len(syll);
    while (j < n && (comb(syll[j]) || !m(nucleus, start + j))) ++j;
    start += n;
    S cons;
    for (char32_t x : sl(syll, 0, j))
      if (!comb(x)) cons += x;
    if (cons.size() >= 2 && c(cons[0], C_liquid) && !c(cons[1], C_glide) && !out.back().empty()) {
      long kk = 1;
      while (kk < n && comb(syll[kk])) ++kk;
      out.back() += sl(syll, 0, kk);
      out.push_back(sl(syll, kk));
    } else {
      out.push_back(syll);
    }
  }
  return out;
}

S Impl::prefix_mark(const S& syll, const S& mark) const {
  long i = 0, n = len(syll);
  while (i < n && (c(syll[i], C_length) || comb(syll[i]))) ++i;
  return sl(syll, 0, i) + mark + sl(syll, i);
}

// The 1-based positions i where syllable i ends and syllable i + 1 starts in a basic vowel each.
std::vector<int> Impl::merge_sites(const Strs& syllables) const {
  std::vector<int> out;
  for (size_t i = 0; i + 1 < syllables.size(); ++i) {
    const S& a = syllables[i];
    const S& b = syllables[i + 1];
    if (!a.empty() && !b.empty() && c(at(a, -1), C_basic_vowel) && c(at(b, 0), C_basic_vowel))
      out.push_back(static_cast<int>(i) + 1);
  }
  return out;
}

// Keys are 1-based positions as in merge_sites; 1 hiatus, 2 merge.
std::map<int, int> Impl::vowel_contacts(const Strs& syllables) const {
  std::unordered_set<S> diphthongs;
  for (size_t k = 0; k < stress_.get("mark_diphthongs").size(); ++k)
    diphthongs.insert(lower(stress_.get("mark_diphthongs")[k].text()));
  const Value& silent = stress_.get("silent_units");
  Strs contact_units;
  for (size_t k = 0; k < stress_.get("contact_units").size(); ++k)
    contact_units.push_back(stress_.get("contact_units")[k].text());
  std::map<int, int> contacts;
  bool ending_hiatus = !hiatus_endings_.empty() && ending_cut(lower(join(syllables))) > 0;
  int ns = static_cast<int>(syllables.size());
  for (int i = 1; i <= ns - 1; ++i) {
    const S& before = syllables[i - 1];
    const S& after = syllables[i];
    if (before.empty() || !c(at(before, -1), C_basic_vowel)) continue;
    long j = 0, n = len(after);
    while (j < n && !c(after[j], C_basic_vowel)) ++j;
    if (j == n) continue;
    bool ok = true;
    if (j > 0)
      for (const S& g : units_by(casefold(sl(after, 0, j)), contact_units, true))
        if (!silent.has(g)) { ok = false; break; }
    if (!ok) continue;
    if ((ending_hiatus && i == ns - 1) || !diphthongs.count(lower(ch(at(before, -1)) + ch(after[j]))))
      contacts[i] = 1;
    else if (j > 0)
      contacts[i] = 2;
  }
  return contacts;
}

std::optional<std::pair<S, S>> Impl::split_first_nucleus(const S& syll) const {
  long i = 0, n = len(syll);
  while (i < n && !vowel_char(syll[i])) ++i;
  if (i == n) return std::nullopt;
  ++i;
  while (i < n && (comb(syll[i]) || c(syll[i], C_length))) {
    if (c(syll[i], C_non_syllabic)) return std::nullopt;
    ++i;
  }
  if (i == n || !vowel_char(syll[i])) return std::nullopt;
  if (i + 1 < n && c(syll[i + 1], C_non_syllabic)) return std::nullopt;
  return std::make_pair(sl(syll, 0, i), sl(syll, i));
}

bool Impl::align(const Strs& syllables, const Strs& ipa_sylls, Strs& out, std::vector<int>& slots) const {
  std::map<int, int> contacts = vowel_contacts(syllables);
  if (contacts.empty()) return false;
  out.clear();
  slots = {0};
  S pending = ipa_sylls[0];
  long j = 0, ni = static_cast<long>(ipa_sylls.size());
  for (int k = 1; k <= static_cast<int>(syllables.size()) - 1; ++k) {
    auto it = contacts.find(k);
    int kind = it == contacts.end() ? 0 : it->second;
    std::optional<std::pair<S, S>> cut;
    if (kind) cut = split_first_nucleus(pending);
    if (kind == 2 && cut) {
      slots.push_back(static_cast<int>(out.size()));
      continue;
    }
    if (kind == 2 || !cut) {
      ++j;
      if (j == ni) return false;
      out.push_back(pending);
      pending = ipa_sylls[j];
    } else {
      out.push_back(cut->first);
      pending = cut->second;
    }
    slots.push_back(static_cast<int>(out.size()));
  }
  if (j != ni - 1) return false;
  out.push_back(pending);
  return true;
}

bool Impl::any_marked(const S& syllable) const {
  for (char32_t x : syllable)
    if (stress_.get("marked").has(ch(x))) return true;
  return false;
}

std::optional<int> Impl::glide_anchored(const Strs* syllables, const Strs& ipa_sylls, int stress_index) const {
  if (!syllables || ipa_sylls.empty() || !(0 <= stress_index && stress_index < static_cast<int>(syllables->size())))
    return std::nullopt;
  if (!stress_.get("marked").truthy() || !any_marked((*syllables)[stress_index])) return std::nullopt;
  std::vector<int> sites = merge_sites(*syllables);
  if (syllables->size() - sites.size() != ipa_sylls.size()) return std::nullopt;
  int shifted = stress_index;
  for (int site : sites)
    if (site <= stress_index) --shifted;
  if (0 <= shifted && shifted < static_cast<int>(ipa_sylls.size())) return shifted;
  return std::nullopt;
}

bool Impl::ends_in_vowel(const S& ipa) const {
  for (long i = len(ipa) - 1; i >= 0; --i)
    if (!comb(ipa[i])) return vowel_char(ipa[i]);
  return false;
}

bool Impl::lost_after_stress(const S& ipa, const Strs* syllables, const Strs& ipa_sylls, int stress_index) const {
  if (ends_in_vowel(ipa)) return false;
  std::vector<int> merged;
  for (int site : merge_sites(*syllables)) {
    long slot = site - static_cast<long>(merged.size());
    if (slot >= static_cast<long>(ipa_sylls.size()) ||
        !(vowel_char(at(ipa_sylls[slot], 0)) || c(at(ipa_sylls[slot], 0), C_glide)))
      merged.push_back(site);
  }
  if (syllables->size() - merged.size() != ipa_sylls.size()) return true;
  for (int s : merged)
    if (s > stress_index) return true;
  return false;
}

Strs Impl::glide_to_diphthong(const Strs& syllables, const Strs& ipa_sylls, int stress_index) const {
  const Value& letters = stress_.get("tonic_after_diphthong");
  if (!letters.truthy() || ipa_sylls.size() != syllables.size()) return ipa_sylls;
  int ns = static_cast<int>(syllables.size());
  int i = stress_index >= 0 ? stress_index : ns + stress_index;
  if (!(1 <= i && i < ns)) return ipa_sylls;
  S stressed = lower(nfc(syllables[i]));
  S before = lower(nfc(syllables[i - 1]));
  if (stressed.empty() || !letters.has(ch(stressed[0]))) return ipa_sylls;
  bool hit = false;
  const Value& diphthongs = stress_.get("mark_diphthongs");
  for (size_t k = 0; k < diphthongs.size(); ++k) {
    const S& d = diphthongs[k].text();
    if (d.size() > 1 && endswith(before, lower(d))) { hit = true; break; }
  }
  if (!hit) return ipa_sylls;
  const S& head = ipa_sylls[i];
  const S& prev = ipa_sylls[i - 1];
  if (head.size() < 2 || !c(head[0], C_glide_head) || !vowel_char(head[1]) || prev.empty() ||
      !vowel_char(at(prev, -1)))
    return ipa_sylls;
  Strs out = ipa_sylls;
  out[i - 1] = prev + head[0];
  out[i] = sl(head, 1);
  return out;
}

S Impl::apply_stress_mark(const S& ipa, int stress_index, const Strs* syllables, const Strs* ipa_syllables,
                          const std::vector<int>& secondary, const S* mark_in) const {
  const S& smark = stress_.get("secondary_mark").text();
  const S& main_mark = stress_.get("mark").text();
  if (contains(ipa, main_mark) || (mark_in && contains(ipa, *mark_in))) return ipa;
  S mark = (mark_in && !mark_in->empty()) ? *mark_in : main_mark;
  Strs ipa_sylls = (ipa_syllables && !ipa_syllables->empty()) ? *ipa_syllables : syllabify_for_mark(ipa);
  if (ipa_sylls.empty()) return ipa;
  if (syllables) ipa_sylls = glide_to_diphthong(*syllables, ipa_sylls, stress_index);
  long ni = static_cast<long>(ipa_sylls.size());
  if (syllables && ni < static_cast<long>(syllables->size()) && -static_cast<long>(syllables->size()) <= stress_index &&
      stress_index < static_cast<long>(syllables->size())) {
    Strs aligned;
    std::vector<int> slots;
    if (align(*syllables, ipa_sylls, aligned, slots)) {
      int si = stress_index < 0 ? stress_index + static_cast<int>(slots.size()) : stress_index;
      int main = slots[si];
      std::set<int> marked{main};
      for (int sec : secondary) {
        if (0 <= sec && sec < static_cast<int>(slots.size()) && !marked.count(slots[sec])) {
          marked.insert(slots[sec]);
          aligned[slots[sec]] = prefix_mark(aligned[slots[sec]], smark);
        }
      }
      aligned[main] = prefix_mark(aligned[main], mark);
      return join(aligned);
    }
  }
  long offset_from_end;
  if (stress_index < 0) {
    offset_from_end = -stress_index;
  } else {
    long n_orth = syllables ? static_cast<long>(syllables->size()) : ni;
    long overflow = ni - n_orth;
    if (overflow > 0) {
      const S& stand_in = stress_.get("stand_in").text();
      auto epenthetic = [&](const S& syll, bool final) {
        S vowels;
        for (char32_t x : syll)
          if (vowel_char(x)) vowels += x;
        if (!(vowels.size() == 1 && vowels == stand_in)) return false;
        return !(final && endswith(syll, stand_in));
      };
      Strs merged{ipa_sylls[0]};
      for (long i = 1; i < ni; ++i) {
        const S& syll = ipa_sylls[i];
        if (overflow > 0 && epenthetic(syll, i == ni - 1)) {
          merged.back() += syll;
          --overflow;
        } else {
          merged.push_back(syll);
        }
      }
      ipa_sylls = merged;
      ni = static_cast<long>(ipa_sylls.size());
    } else if (overflow < 0 && stress_index <= ni - 1 &&
               (lost_after_stress(ipa, syllables, ipa_sylls, stress_index) ||
                glide_anchored(syllables, ipa_sylls, stress_index))) {
      bool lost = lost_after_stress(ipa, syllables, ipa_sylls, stress_index);
      int target = lost ? stress_index : *glide_anchored(syllables, ipa_sylls, stress_index);
      for (int sec : secondary)
        if (0 <= sec && sec < ni && sec != target) ipa_sylls[sec] = prefix_mark(ipa_sylls[sec], smark);
      ipa_sylls[target] = prefix_mark(ipa_sylls[target], mark);
      return join(ipa_sylls);
    }
    offset_from_end = std::max(1L, n_orth - stress_index);
  }
  long target = std::max(0L, ni - offset_from_end);
  std::set<long> marked{target};
  long n = syllables ? static_cast<long>(syllables->size()) : ni;
  for (int sec : secondary) {
    long slot = sec < 0 ? std::max(0L, ni + sec) : std::max(0L, ni - std::max(1L, n - sec));
    if (!marked.count(slot)) {
      marked.insert(slot);
      ipa_sylls[slot] = prefix_mark(ipa_sylls[slot], smark);
    }
  }
  ipa_sylls[target] = prefix_mark(ipa_sylls[target], mark);
  return join(ipa_sylls);
}

// Pairs (token index, segment) of a path's graphemes on the word's tokens.
std::vector<std::pair<int, S>> Impl::token_index(const std::vector<Token>& tokens, const Strs& graphemes,
                                                 const Strs& segments) const {
  std::vector<std::pair<int, S>> out;
  size_t t = 0;
  for (size_t k = 0; k < std::min(graphemes.size(), segments.size()); ++k) {
    while (t < tokens.size() && tokens[t].grapheme != graphemes[k]) ++t;
    if (t == tokens.size()) return out;
    out.emplace_back(static_cast<int>(t), segments[k]);
    ++t;
  }
  return out;
}

std::vector<long> Impl::vowel_offsets(const S& ipa) const {
  std::vector<long> out;
  for (long i = 0; i < len(ipa); ++i)
    if (c(ipa[i], C_ipa_vowel)) out.push_back(i);
  return out;
}

std::optional<Strs> Impl::fold_inserted_nuclei(const S& word, const S& ipa, const Path* path) const {
  if (!path || path->graphemes.empty() || join(path->segs) != ipa) return std::nullopt;
  std::vector<Token> tokens = grapheme_tokens(word);
  std::set<long> inserted;
  long offset = 0;
  auto pairs = token_index(tokens, path->graphemes, path->segs);
  if (pairs.size() != path->graphemes.size()) return std::nullopt;
  for (const auto& [t, segment] : pairs) {
    if (!e(tokens[t].entry, E_readings_hold_vowel))
      for (long i : vowel_offsets(segment)) inserted.insert(offset + i);
    offset += len(segment);
  }
  if (inserted.empty()) return std::nullopt;
  Strs syllables = syllabify_for_mark(ipa);
  Strs folded;
  offset = 0;
  for (const S& syllable : syllables) {
    std::vector<long> nuclei = vowel_offsets(syllable);
    bool all = !nuclei.empty();
    for (long i : nuclei)
      if (!inserted.count(offset + i)) { all = false; break; }
    if (!folded.empty() && all) folded.back() += syllable;
    else folded.push_back(syllable);
    offset += len(syllable);
  }
  if (folded.size() < syllables.size()) return folded;
  return std::nullopt;
}

std::optional<Strs> Impl::cut_written_syllables(const S& word, const S& ipa, const Path* path, const Strs& syllables,
                                                const std::optional<Strs>& division) const {
  if (!path || path->graphemes.empty() || join(path->segs) != ipa) return division;
  Strs sylls = (division && !division->empty()) ? *division : syllabify_for_mark(ipa);
  if (sylls.size() >= syllables.size() || join(syllables) != word) return division;
  std::vector<Token> tokens = grapheme_tokens(word);
  std::vector<int> token_syllable = map_tokens_to_syllables(tokens, syllables);
  std::vector<int> owner, source;
  auto pairs = token_index(tokens, path->graphemes, path->segs);
  if (pairs.size() != path->graphemes.size()) return division;
  for (const auto& [t, segment] : pairs) {
    for (size_t k = 0; k < segment.size(); ++k) {
      owner.push_back(token_syllable[t]);
      source.push_back(tokens[t].position);
    }
  }
  long ln = len(ipa);
  if (static_cast<long>(owner.size()) != ln) return division;
  std::vector<long> starts;
  long acc = 0;
  for (const S& s : syllables) {
    starts.push_back(acc);
    acc += len(s);
  }
  std::unordered_set<S> diphthongs;
  for (size_t k = 0; k < stress_.get("mark_diphthongs").size(); ++k)
    diphthongs.insert(lower(stress_.get("mark_diphthongs")[k].text()));
  std::set<long> cuts;
  std::optional<long> last;
  for (long o = 0; o < ln; ++o) {
    char32_t x = ipa[o];
    if (!c(x, C_ipa_vowel)) {
      if (!(comb(x) || c(x, C_length))) last.reset();
      continue;
    }
    bool following_non_syllabic = o + 1 < ln && c(ipa[o + 1], C_non_syllabic);
    if (last && owner[o] == owner[*last] + 1 && !following_non_syllabic) {
      const S& before = syllables[owner[*last]];
      const S& after = syllables[owner[o]];
      S first;
      for (char32_t y : after)
        if (c(y, C_orth_vowel)) { first = ch(y); break; }
      S lead = sl(after, 0, source[o] - starts[owner[o]]);
      bool alpha = false;
      for (char32_t y : lead)
        if (c(y, C_alpha)) { alpha = true; break; }
      if (alpha && !diphthongs.count(lower(sl(before, -1) + first))) cuts.insert(o);
    }
    last = o;
  }
  std::set<long> read;
  for (const Token& token : tokens)
    for (long i = token.position; i < token.position + token.length; ++i) read.insert(i);
  std::vector<long> drops;
  for (size_t k = 0; k < syllables.size(); ++k) {
    std::vector<long> segments;
    for (long o = 0; o < static_cast<long>(owner.size()); ++o)
      if (owner[o] == static_cast<int>(k)) segments.push_back(o);
    std::vector<long> dropped;
    for (long i0 = 0; i0 < len(syllables[k]); ++i0) {
      long i = starts[k] + i0;
      if (c(syllables[k][i0], C_orth_vowel) && !read.count(i)) dropped.push_back(i);
    }
    if (segments.empty() || dropped.empty()) continue;
    bool vowel = false;
    for (long o : segments)
      if (c(ipa[o], C_ipa_vowel)) { vowel = true; break; }
    if (vowel) continue;
    long pick = segments.back() + 1;
    for (long o : segments)
      if (source[o] > dropped[0]) { pick = o; break; }
    drops.push_back(pick);
  }
  if (!drops.empty()) {
    const S& stand_in = stress_.get("stand_in").text();
    Strs pieces;
    long a = 0;
    for (size_t k = 0; k <= drops.size(); ++k) {
      long b = k < drops.size() ? drops[k] : ln;
      pieces.push_back(sl(ipa, a, b));
      a = b;
    }
    S probe = join(pieces, stand_in);
    std::vector<long> stand_ins;
    for (size_t i = 0; i < drops.size(); ++i) stand_ins.push_back(drops[i] + static_cast<long>(i));
    std::vector<long> ends{0};
    long e = 0;
    for (const S& s : syllabify_for_mark(probe)) {
      e += len(s);
      ends.push_back(e);
    }
    for (long p : stand_ins) {
      std::optional<long> start, stop;
      for (long x : ends) {
        if (x <= p && (!start || x > *start)) start = x;
        if (x > p && (!stop || x < *stop)) stop = x;
      }
      if (!stop) throw Error("min() arg is an empty sequence");
      long ds = 0, de = 0;
      for (long q : stand_ins) {
        if (q < *start) ++ds;
        if (q < *stop) ++de;
      }
      cuts.insert(*start - ds);
      cuts.insert(*stop - de);
    }
  }
  std::set<long> bounds;
  acc = 0;
  for (size_t k = 0; k + 1 < sylls.size(); ++k) {
    acc += len(sylls[k]);
    bounds.insert(acc);
  }
  bounds.insert(cuts.begin(), cuts.end());
  std::vector<long> edges{0};
  for (long b : bounds)
    if (0 < b && b < ln) edges.push_back(b);
  edges.push_back(ln);
  Strs cut;
  for (size_t k = 0; k + 1 < edges.size(); ++k) cut.push_back(sl(ipa, edges[k], edges[k + 1]));
  if (cut.size() > sylls.size()) return cut;
  return division;
}

}  // namespace o2i::ir
