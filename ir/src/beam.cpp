// Predicates (primitive 5), S6 candidates, S7 allophony, S8 the beam.
#include <algorithm>
#include <unordered_map>

#include "impl.hpp"

namespace o2i::ir {

namespace {

enum Op {
  And, Or, Not, True, False, Exists, Ebit, EntryIn, Syll, Syllpos, WordIn, WordHas, WordFinal, TopSegIn,
  TopNucleus, TopIn, Count, ReadingVowel, WordHasEntry, Unknown
};

int op_of(const Value& p) {
  if (p.tag >= 0) return p.tag;
  static const std::unordered_map<S, int> ops = {
      {U"and", And}, {U"or", Or}, {U"not", Not}, {U"true", True}, {U"false", False}, {U"exists", Exists},
      {U"ebit", Ebit}, {U"entry_in", EntryIn}, {U"syll", Syll}, {U"syllpos", Syllpos}, {U"word_in", WordIn},
      {U"word_has", WordHas}, {U"word_final", WordFinal}, {U"top_seg_in", TopSegIn},
      {U"top_nucleus", TopNucleus}, {U"top_in", TopIn}, {U"count", Count}, {U"reading_vowel", ReadingVowel},
      {U"word_has_entry", WordHasEntry}};
  auto it = ops.find(p[0].text());
  p.tag = it == ops.end() ? Unknown : it->second;
  return p.tag;
}

Value word_final_node() { return Value::list({Value::str(U"word_final")}); }

template <class T, class Less>
void stable_sort(std::vector<T>& v, Less less) {
  std::stable_sort(v.begin(), v.end(), less);
}

bool by_cost_then_ipa(const Branch& a, const Branch& b) {
  if (a.cost != b.cost) return a.cost < b.cost;
  return a.ipa < b.ipa;
}

std::vector<int64_t> rank_costs(size_t n) {
  std::vector<int64_t> costs(n);
  for (size_t r = 0; r < n; ++r) costs[r] = static_cast<int64_t>(r) * 1000000;
  return costs;
}

}  // namespace

// ─── predicates (primitive 5) ───────────────────────────────────────────────

bool Impl::eval(const Value& p, const Ctx& ctx, int i) const {
  int n = static_cast<int>(ctx.entries.size());
  switch (op_of(p)) {
    case And:
      for (size_t k = 1; k < p.size(); ++k)
        if (!eval(p[k], ctx, i)) return false;
      return true;
    case Or:
      for (size_t k = 1; k < p.size(); ++k)
        if (eval(p[k], ctx, i)) return true;
      return false;
    case Not: return !eval(p[1], ctx, i);
    case True: return true;
    case False: return false;
    case Exists: {
      long j = i + p[1].num();
      return 0 <= j && j < n;
    }
    case Ebit: {
      long j = i + p[1].num();
      return 0 <= j && j < n && (slot_bits(ctx, static_cast<int>(j)) >> p[2].num()) & 1;
    }
    case EntryIn: {
      long j = i + p[1].num();
      return 0 <= j && j < n && p[2].has(entries_[ctx.entries[j]].key);
    }
    case Syll: return syll_rel(p[1], ctx, i);
    case Syllpos: {
      long j = i + p[1].num();
      return 0 <= j && j < n && syllable_position(ctx, static_cast<int>(j)) == p[2].text();
    }
    case WordIn: return p[1].has(lower(ctx.source));
    case WordHas: {
      S word = lower(ctx.source);
      for (size_t k = 0; k < p[1].size(); ++k)
        if (contains(word, p[1][k].text())) return true;
      return false;
    }
    case WordFinal: {
      if (i + 1 >= n) return true;
      if (!ctx.cands) return false;
      for (int j = i + 1; j < n; ++j) {
        const Branches& cand = (*ctx.cands)[j];
        if (!(cand.empty() || cand[0].ipa.empty())) return false;
      }
      return true;
    }
    case TopSegIn: {
      long j = i + p[1].num();
      if (!(0 <= j && j < n)) return false;
      const Branches& cand = ctx.cands.value()[j];
      if (cand.empty() || cand[0].ipa.empty()) return false;
      Strs segs = segment(cand[0].ipa, &allo_atoms_);
      return p[3].has(p[2].truthy() ? segs.back() : segs.front());
    }
    case TopNucleus: {
      for (int j = p[1].is("later") ? i + 1 : 0; j < n; ++j) {
        const Branches& cand = ctx.cands.value()[j];
        if (j == i || cand.empty()) continue;
        for (const S& seg : segment(cand[0].ipa)) {
          if (c(at(seg, 0), C_nucleus_base)) return true;
          for (char32_t x : seg)
            if (c(x, C_syllabic)) return true;
        }
      }
      return false;
    }
    case TopIn: {
      long j = i + p[1].num();
      if (!(0 <= j && j < n)) return false;
      const Branches& cand = ctx.cands.value()[j];
      return !cand.empty() && p[2].has(cand[0].ipa);
    }
    case Count: {
      long lo = p[1].is("start") ? 0 : std::max(0L, i + static_cast<long>(p[1].num()));
      long hi = p[2].is("end") ? n - 1 : std::min(static_cast<long>(n) - 1, i + static_cast<long>(p[2].num()));
      long skip = (p.size() == 6 && p[5].is("others")) ? i : -1;
      int64_t hits = 0;
      for (long j = lo; j <= hi; ++j)
        if (j != skip && eval(p[3], ctx, static_cast<int>(j))) ++hits;
      return hits >= p[4].num();
    }
    case ReadingVowel: {
      long j = i + p[1].num();
      if (!(0 <= j && j < n)) return false;
      const Strs& readings = ctx.tokens[j]->readings;
      if (readings.empty()) return false;
      for (char32_t x : readings[0])
        if (c(x, C_ipa_vowel)) return true;
      return false;
    }
    case WordHasEntry:
      for (int ei : ctx.entries)
        if (p[1].has(entries_[ei].key)) return true;
      return false;
  }
  throw Error("unknown predicate node " + narrow(p[0].text()));
}

bool Impl::syll_rel(const Value& rel, const Ctx& ctx, int i) const {
  if (rel.is("open") || rel.is("closed")) {
    if (!ctx.aperture) return false;
    int status = (*ctx.aperture)[i];
    return status >= 0 && (status == 1) == rel.is("open");
  }
  std::optional<int> idx;
  if (ctx.syll_idx) idx = (*ctx.syll_idx)[i];
  const std::optional<int>& st = ctx.stressed;
  if (rel.is("has_stress")) return st && idx;
  if (!st || !idx) return false;
  if (rel.is("idx_eq_stressed")) return *idx == *st;
  if (rel.is("idx_lt_stressed")) return *idx < *st;
  if (rel.is("idx_gt_stressed")) return *idx > *st;
  if (rel.is("idx_eq_stressed_minus_1")) return *idx == *st - 1;
  if (rel.is("idx_in_secondary")) return ctx.secondary.count(*idx) != 0;
  throw Error("unknown syll relation " + narrow(rel.text()));
}

S Impl::syllable_position(const Ctx& ctx, int j) const {
  if (slot_bits(ctx, j) & ebit_[E_vowel]) return U"nucleus";
  size_t k = j + 1;
  while (k < ctx.entries.size() && e(ctx.entries[k], E_spells_nothing)) ++k;
  if (k < ctx.entries.size() && (slot_bits(ctx, static_cast<int>(k)) & ebit_[E_vowel])) return U"onset";
  return U"coda";
}

// ─── S6: positional candidates; 3.3.5 candidate lists ───────────────────────

Branches Impl::branches(const Ctx& ctx, int i, const Token& token) const {
  const Entry& entry = entries_[ctx.entries[i]];
  const Strs& base = token.readings;
  Strs candidates;
  std::vector<int64_t> costs;
  bool ruled = false;
  for (const auto& [when, list] : entry.positional) {
    if (eval(when, ctx, i)) {
      candidates = list;
      for (const S& r : base)
        if (std::find(list.begin(), list.end(), r) == list.end()) candidates.push_back(r);
      costs = rank_costs(candidates.size());
      ruled = true;
      break;
    }
  }
  if (!ruled) {
    candidates = base;
    costs = token.readings == entry.cands ? entry.costs : rank_costs(candidates.size());
  }
  Branches all;
  for (size_t rank = 0; rank < candidates.size(); ++rank) {
    const S& ipa = candidates[rank];
    const Strs* allophones = nullptr;
    if (allophone_map_ && !allophone_map_->empty()) {
      auto it = allophone_map_->find(ipa);
      if (it != allophone_map_->end()) allophones = &it->second;
    }
    if (allophones) {
      for (size_t a = 0; a < allophones->size(); ++a)
        all.push_back({(*allophones)[a], costs[rank] + 500000 * static_cast<int64_t>(a)});
    } else {
      all.push_back({ipa, costs[rank]});
    }
  }
  std::unordered_map<S, int64_t> best;
  Strs order;
  for (const Branch& b : all) {
    auto it = best.find(b.ipa);
    if (it == best.end()) {
      order.push_back(b.ipa);
      best[b.ipa] = b.cost;
    } else if (b.cost < it->second) {
      it->second = b.cost;
    }
  }
  Branches out;
  for (const S& ipa : order) out.push_back({ipa, best[ipa]});
  std::sort(out.begin(), out.end(), by_cost_then_ipa);
  return out;
}

// ─── S7: allophony ──────────────────────────────────────────────────────────

std::vector<Branches> Impl::rescore_pass(const std::vector<std::pair<int, int>>& runs, const std::vector<Token>& tokens,
                                         const std::vector<int>& entries, const std::vector<Branches>& cands,
                                         const std::optional<std::vector<int>>& syll_idx,
                                         std::optional<int> stressed, const std::set<int>& secondary) const {
  std::vector<Branches> out = cands;
  for (const auto& [start, end] : runs) {
    Ctx ctx;
    ctx.entries = lsl(entries, start, end);
    S source;
    for (int k = start; k < end; ++k) {
      ctx.tokens.push_back(&tokens[k]);
      source += tokens[k].grapheme;
    }
    if (syll_idx) ctx.syll_idx = lsl(*syll_idx, start, end);
    ctx.stressed = stressed;
    ctx.secondary = secondary;
    ctx.cands = lsl(cands, start, end);
    ctx.source = source;
    for (int loc = 0; loc < end - start; ++loc) {
      auto fresh = rescore_slot(ctx, loc);
      if (fresh) {
        std::stable_sort(fresh->begin(), fresh->end(), by_cost_then_ipa);
        out[start + loc] = std::move(*fresh);
      }
    }
  }
  return out;
}

std::optional<Branches> Impl::rescore_slot(const Ctx& ctx, int i) const {
  std::optional<Branches> fresh;
  const Branches& own = (*ctx.cands)[i];
  for (size_t idx = 0; idx < own.size(); ++idx) {
    auto surface = realize(own[idx].ipa, ctx, i);
    if (surface && *surface != own[idx].ipa) {
      if (!fresh) fresh = own;
      (*fresh)[idx] = {*surface, own[idx].cost};
    }
  }
  auto feature = neighbor_mutation(ctx, i);
  if (feature && !feature->empty()) {
    const Branches& base = fresh ? *fresh : own;
    Branches mutated;
    bool changed = false;
    for (const Branch& cand : base) {
      if (!cand.ipa.empty() && !contains(cand.ipa, *feature)) {
        mutated.push_back({cand.ipa + *feature, cand.cost});
        changed = true;
      } else {
        mutated.push_back(cand);
      }
    }
    if (changed) fresh = std::move(mutated);
  }
  return fresh;
}

std::optional<S> Impl::neighbor_mutation(const Ctx& ctx, int i) const {
  for (int step : {1, -1}) {
    int j = i + step;
    if (0 <= j && j < static_cast<int>(ctx.entries.size()) && !(*ctx.cands)[j].empty()) {
      const S& ipa = (*ctx.cands)[j][0].ipa;
      const Ctx* marker = &ctx;
      Ctx copy;
      if (ctx.syll_idx) {
        copy = ctx;
        (*copy.syll_idx)[j] = (*ctx.syll_idx)[i];
        marker = &copy;
      }
      for (const Rule& rule : rules_)
        if (rule.mutate_at && *rule.mutate_at == step && rule.index.count(ipa) && eval(rule.when, *marker, j))
          return rule.mutate ? *rule.mutate : S();
    }
  }
  return std::nullopt;
}

std::optional<int> Impl::twin_side(const S& ipa, const Ctx& ctx, int i) const {
  if (!allo_.get("geminate").truthy() || ipa.empty()) return std::nullopt;
  for (const S& seg : segment(ipa))
    if (c(at(seg, 0), C_ipa_vowel)) return std::nullopt;
  S own = lower(ctx.tokens[i]->grapheme);
  for (int step : {1, -1}) {
    int j = i + step;
    if (0 <= j && j < static_cast<int>(ctx.entries.size())) {
      const Branches& cand = (*ctx.cands)[j];
      if (!cand.empty() && cand[0].ipa == ipa && own == lower(ctx.tokens[j]->grapheme)) {
        const Token& a = *ctx.tokens[i];
        const Token& b = *ctx.tokens[j];
        if (a.position + a.length == b.position || b.position + b.length == a.position) return step;
      }
    }
  }
  return std::nullopt;
}

bool Impl::heterosyllabic(const Ctx& ctx, int i, int step) const {
  int before = i - step, after = i + 2 * step;
  int n = static_cast<int>(ctx.entries.size());
  return 0 <= before && before < n && (slot_bits(ctx, before) & ebit_[E_vowel]) && 0 <= after && after < n &&
         (slot_bits(ctx, after) & ebit_[E_vowel]);
}

std::optional<S> Impl::realize(const S& ipa, const Ctx& ctx, int i) const {
  auto twin = twin_side(ipa, ctx, i);
  for (const Rule& rule : rules_) {
    auto k = rule.index.find(ipa);
    if (k != rule.index.end() && eval(rule.when, ctx, i)) {
      bool skip = false;
      bool aware = k->second < static_cast<int>(rule.aware.size()) && rule.aware[k->second] != 0;
      if (twin && !aware) {
        bool trig = *twin > 0 ? rule.trig_next : rule.trig_prev;
        skip = !(trig && heterosyllabic(ctx, i, *twin));
      }
      if (!skip) return rule.out.at(k->second);
    }
  }
  Strs segments = segment(ipa, &allo_atoms_);
  if (segments.size() <= 1) return std::nullopt;
  return realize_segments(segments, ctx, i);
}

std::optional<S> Impl::realize_segments(const Strs& segments, const Ctx& ctx, int i) const {
  bool changed = false;
  S out;
  std::optional<Ctx> inserted;
  for (size_t k = 0; k < segments.size(); ++k) {
    const S& seg = segments[k];
    const Ctx* slot_ctx = &ctx;
    if (c(at(seg, 0), C_ipa_vowel) && !holds_vowel(ctx, i)) {
      if (!inserted) inserted = inserted_vowel_context(ctx, i);
      slot_ctx = &*inserted;
    }
    auto surface = realize_one_segment(seg, segments, static_cast<int>(k), ctx, i, *slot_ctx);
    if (surface && *surface != seg) {
      changed = true;
      out += *surface;
    } else {
      out += seg;
    }
  }
  if (!changed) return std::nullopt;
  return out;
}

bool Impl::holds_vowel(const Ctx& ctx, int i) const {
  if (e(ctx.entries[i], E_holds_vowel)) return true;
  for (const S& r : ctx.tokens[i]->readings)
    for (char32_t x : r)
      if (c(x, C_ipa_vowel)) return true;
  return false;
}

// The slot context of a vowel a rule inserted: its own unstressed syllable
// after the nearest earlier slot that holds a vowel.
Ctx Impl::inserted_vowel_context(const Ctx& ctx, int i) const {
  if (!ctx.syll_idx || !ctx.stressed) return ctx;
  int before = -1;
  for (int step = 1; step <= i; ++step) {
    if (holds_vowel(ctx, i - step)) {
      before = (*ctx.syll_idx)[i - step];
      break;
    }
  }
  Ctx fresh = ctx;
  (*fresh.syll_idx)[i] = before + 1;
  fresh.stressed = *ctx.stressed > before ? *ctx.stressed + 1 : *ctx.stressed;
  return fresh;
}

std::optional<S> Impl::realize_one_segment(const S& seg, const Strs& segments, int k, const Ctx& ctx, int i,
                                           const Ctx& slot_ctx) const {
  static const Value word_final = word_final_node();
  int n = static_cast<int>(ctx.entries.size());
  std::optional<S> prev, nxt;
  if (k > 0) {
    prev = segments[k - 1];
  } else if (i > 0 && !(*ctx.cands)[i - 1].empty()) {
    Strs prev_segs = segment((*ctx.cands)[i - 1][0].ipa, &allo_atoms_);
    if (!prev_segs.empty()) prev = prev_segs.back();
  }
  if (k < static_cast<int>(segments.size()) - 1) {
    nxt = segments[k + 1];
  } else if (i + 1 < n && !(*ctx.cands)[i + 1].empty()) {
    Strs next_segs = segment((*ctx.cands)[i + 1][0].ipa, &allo_atoms_);
    if (!next_segs.empty()) nxt = next_segs.front();
  }
  bool initial = i == 0 && k == 0;
  bool final = eval(word_final, ctx, i) && k == static_cast<int>(segments.size()) - 1;
  for (const Rule& rule : rules_) {
    if (!rule.has_seg) continue;
    auto idx = rule.index.find(seg);
    if (idx == rule.index.end()) continue;
    if (rule.seg_initial >= 0 && (rule.seg_initial != 0) != initial) continue;
    if (rule.seg_final >= 0 && (rule.seg_final != 0) != final) continue;
    if (rule.seg_prev.truthy() && (!prev || !rule.seg_prev.has(*prev))) continue;
    if (rule.seg_next.truthy() && (!nxt || !rule.seg_next.has(*nxt))) continue;
    if (eval(rule.slot_when, slot_ctx, i)) return rule.out.at(idx->second);
  }
  return std::nullopt;
}

// ─── S8: the beam ───────────────────────────────────────────────────────────

long Impl::carrier_split(const S& seg) const {
  long j = len(seg);
  while (j > 0) {
    char32_t x = seg[j - 1];
    if (!(c(x, C_length) || (ch(x) != tilde_ && comb(x)))) break;
    --j;
  }
  return j;
}

char32_t Impl::carrier_tail(const S& seg) const {
  long j = carrier_split(seg);
  return j > 0 ? seg[j - 1] : 0;
}

Strs Impl::splice(const Strs& segs) const {
  Strs fresh = segs;
  for (size_t i = fresh.size(); i-- > 0;) {
    if (!fresh[i].empty()) {
      long j = carrier_split(fresh[i]);
      fresh[i] = sl(fresh[i], 0, j) + tilde_ + sl(fresh[i], j);
      fresh.emplace_back();
      return fresh;
    }
  }
  fresh.push_back(tilde_);
  return fresh;
}

void Impl::constrain_nasal_carriers(std::vector<Branches>& slots) const {
  for (size_t idx = 1; idx < slots.size(); ++idx) {
    const Branches& branches = slots[idx];
    bool only_tilde = !branches.empty();
    for (const Branch& b : branches)
      if (b.ipa != tilde_) { only_tilde = false; break; }
    if (!only_tilde) continue;
    for (long j = static_cast<long>(idx) - 1; j >= 0; --j) {
      Branches& prev = slots[j];
      if (prev.empty()) break;
      bool has_empty = false;
      Branches kept;
      for (const Branch& b : prev) {
        if (b.ipa.empty()) has_empty = true;
        if (b.ipa.empty() || is_carrier(carrier_tail(b.ipa))) kept.push_back(b);
      }
      if (!kept.empty() && kept.size() != prev.size()) prev = kept;
      if (!has_empty) break;
    }
  }
}

std::vector<std::pair<Strs, int64_t>> Impl::expand(const std::vector<std::pair<Strs, int64_t>>& beam,
                                                   const Branches& branches, int width) const {
  std::vector<std::pair<Strs, int64_t>> fresh;
  for (const auto& [segs, sc] : beam) {
    for (const Branch& br : branches) {
      if (br.ipa == tilde_) {
        char32_t tail = 0;
        for (size_t k = segs.size(); k-- > 0;)
          if (!segs[k].empty()) { tail = carrier_tail(segs[k]); break; }
        if (tail && ch(tail) == tilde_) {
          Strs s2 = segs;
          s2.emplace_back();
          fresh.emplace_back(std::move(s2), sc + br.cost);
        } else if (is_carrier(tail)) {
          fresh.emplace_back(splice(segs), sc + br.cost);
        }
      } else {
        Strs s2 = segs;
        s2.push_back(br.ipa);
        fresh.emplace_back(std::move(s2), sc + br.cost);
      }
    }
  }
  if (fresh.empty()) {
    for (const auto& [segs, sc] : beam) {
      for (const Branch& br : branches) {
        if (br.ipa == tilde_) {
          fresh.emplace_back(splice(segs), sc + br.cost);
        } else {
          Strs s2 = segs;
          s2.push_back(br.ipa);
          fresh.emplace_back(std::move(s2), sc + br.cost);
        }
      }
    }
  }
  std::stable_sort(fresh.begin(), fresh.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
  if (static_cast<long>(fresh.size()) > width) fresh.resize(std::max(0, width));
  return fresh;
}

// Beam paths of word: segments, cost and graphemes, best first.
std::vector<Path> Impl::word_paths(const S& word, int width) const {
  std::vector<Token> tokens = tokenize(word);
  std::vector<Token> g_tokens;
  std::vector<int> entries;
  for (const Token& t : tokens)
    if (t.kind == Kind::Word) {
      g_tokens.push_back(t);
      entries.push_back(t.entry);
    }
  std::optional<std::vector<int>> syll_idx, aperture_;
  std::optional<int> stressed;
  std::set<int> secondary;
  std::vector<std::pair<int, int>> runs;
  int ng = static_cast<int>(g_tokens.size());
  if (word_.get("context_beam").truthy() && ng > 0) {
    runs = {{0, ng}};
    Strs sylls;
    if (!stress_.null() || !syll_.get("silent_tail").null()) sylls = syllables(word);
    if (!stress_.null()) {
      stressed = sylls.size() > 1 ? detect_stress(word, sylls) : 0;
      if (is_cliticless(word)) stressed = NO_STRESS;
      secondary = secondary_positions(static_cast<int>(sylls.size()), *stressed);
    }
    syll_idx = map_tokens_to_syllables(g_tokens, sylls);
    if (!syll_.get("silent_tail").null()) aperture_ = aperture(sylls, *syll_idx);
  } else {
    int start = 0, g = 0;
    for (const Token& t : tokens) {
      if (t.kind == Kind::Word) {
        ++g;
      } else if (g > start) {
        runs.emplace_back(start, g);
        start = g;
      }
    }
    if (g > start) runs.emplace_back(start, g);
  }
  std::vector<Branches> cands(ng);
  for (const auto& [start, end] : runs) {
    Ctx ctx;
    ctx.entries = lsl(entries, start, end);
    for (int k = start; k < end; ++k) ctx.tokens.push_back(&g_tokens[k]);
    if (syll_idx) ctx.syll_idx = lsl(*syll_idx, start, end);
    ctx.stressed = stressed;
    ctx.secondary = secondary;
    if (aperture_) ctx.aperture = lsl(*aperture_, start, end);
    for (int loc = 0; loc < end - start; ++loc) cands[start + loc] = branches(ctx, loc, g_tokens[start + loc]);
  }
  if (allo_.truthy()) {
    int64_t passes = allo_.get("passes").num();
    for (int64_t p = 0; p < passes; ++p)
      cands = rescore_pass(runs, g_tokens, entries, cands, syll_idx, stressed, secondary);
  }
  constrain_nasal_carriers(cands);
  std::vector<std::pair<Strs, int64_t>> beam = {{Strs(), 0}};
  Strs spelled;
  for (int i = 0; i < ng; ++i) {
    if (!cands[i].empty()) {
      spelled.push_back(g_tokens[i].grapheme);
      beam = expand(beam, cands[i], width);
    }
  }
  std::vector<std::pair<Path, S>> ranked;
  for (auto& [segs, cost] : beam) {
    S ipa = join(segs);
    ranked.push_back({Path{segs, cost, spelled}, ipa});
  }
  std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
    if (a.first.cost != b.first.cost) return a.first.cost < b.first.cost;
    return a.second < b.second;
  });
  std::vector<Path> paths;
  for (auto& r : ranked) paths.push_back(std::move(r.first));
  return paths;
}

}  // namespace o2i::ir
