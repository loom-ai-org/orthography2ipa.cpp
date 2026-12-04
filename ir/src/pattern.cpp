#include "pattern.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace o2i::ir {

namespace {

// A non-owning reference to a continuation k(j, groups) -> matched.
class Cont {
 public:
  template <class F>
  Cont(const F& f) : obj_(&f), call_([](const void* o, int j, const Groups& g) { return (*static_cast<const F*>(o))(j, g); }) {}
  bool operator()(int j, const Groups& g) const { return call_(obj_, j, g); }

 private:
  const void* obj_;
  bool (*call_)(const void*, int, const Groups&);
};

bool one(const Pattern& p, const S& s, int i) {
  if (i >= static_cast<int>(s.size())) return false;
  char32_t c = s[i];
  if (p.op == Pattern::Lit) return c == p.cp;
  if (p.op == Pattern::Any) return c != 10;
  bool hit = false;
  for (const auto& r : p.ranges)
    if (r.first <= c && c <= r.second) { hit = true; break; }
  return hit != p.neg;
}

bool match(const Pattern& p, const S& s, int i, const Groups& g, Cont k);

bool seq(const Pattern& p, size_t a, const S& s, int i, const Groups& g, Cont k) {
  if (a >= p.kids.size()) return k(i, g);
  auto next = [&](int j, const Groups& g2) { return seq(p, a + 1, s, j, g2, k); };
  return match(p.kids[a], s, i, g, next);
}

bool repeat(const Pattern& p, const S& s, int i, const Groups& g, Cont k, int count) {
  int limit = p.op == Pattern::Opt ? 1 : -1;
  if (limit < 0 || count < limit) {
    auto more = [&](int j, const Groups& g2) {
      if (j == i) return false;  // an empty iteration ends the loop, as in re
      return repeat(p, s, j, g2, k, count + 1);
    };
    if (match(p.kids[0], s, i, g, more)) return true;
  }
  if (p.op == Pattern::Plus && count == 0) return false;
  return k(i, g);
}

bool match(const Pattern& p, const S& s, int i, const Groups& g, Cont k) {
  switch (p.op) {
    case Pattern::Lit:
    case Pattern::Any:
    case Pattern::Set:
      return one(p, s, i) && k(i + 1, g);
    case Pattern::Seq:
      return seq(p, 0, s, i, g, k);
    case Pattern::Alt:
      for (const Pattern& a : p.kids)
        if (match(a, s, i, g, k)) return true;
      return false;
    case Pattern::Bol:
      return i == 0 && k(i, g);
    case Pattern::Eol: {
      int n = static_cast<int>(s.size());
      return (i == n || (i == n - 1 && s[i] == 10)) && k(i, g);
    }
    case Pattern::Group: {
      auto close = [&](int j, const Groups& g2) {
        Groups g3 = g2;
        g3[p.group] = {i, j};
        return k(j, g3);
      };
      return match(p.kids[0], s, i, g, close);
    }
    case Pattern::Star:
    case Pattern::Plus:
    case Pattern::Opt:
      return repeat(p, s, i, g, k, 0);
    case Pattern::Ahead: {
      std::optional<Groups> found;
      auto capture = [&](int, const Groups& g2) { found = g2; return true; };
      match(p.kids[0], s, i, g, capture);
      if (p.neg) return !found && k(i, g);
      return found && k(i, *found);
    }
    case Pattern::Behind: {
      bool ok = i > 0 && one(p.kids[0], s, i - 1);
      return ok != p.neg && k(i, g);
    }
  }
  return false;
}

}  // namespace

Pattern Pattern::compile(const Value& node) {
  Pattern p;
  const Value& head = node[0];
  auto kids_from = [&](size_t first) {
    for (size_t x = first; x < node.size(); ++x) p.kids.push_back(compile(node[x]));
  };
  if (head.is("lit")) {
    p.op = Lit;
    p.cp = static_cast<char32_t>(node[1].num());
  } else if (head.is("any")) {
    p.op = Any;
  } else if (head.is("set")) {
    p.op = Set;
    p.neg = node[1].truthy();
    for (size_t x = 0; x < node[2].size(); ++x)
      p.ranges.emplace_back(static_cast<char32_t>(node[2][x][0].num()), static_cast<char32_t>(node[2][x][1].num()));
  } else if (head.is("seq")) {
    p.op = Seq;
    kids_from(1);
  } else if (head.is("alt")) {
    p.op = Alt;
    kids_from(1);
  } else if (head.is("bol")) {
    p.op = Bol;
  } else if (head.is("eol")) {
    p.op = Eol;
  } else if (head.is("group")) {
    p.op = Group;
    p.group = static_cast<int>(node[1].num());
    kids_from(2);
  } else if (head.is("star") || head.is("plus") || head.is("opt")) {
    p.op = head.is("star") ? Star : head.is("plus") ? Plus : Opt;
    kids_from(1);
  } else if (head.is("ahead") || head.is("behind")) {
    p.op = head.is("ahead") ? Ahead : Behind;
    p.neg = node[1].truthy();
    kids_from(2);
  } else {
    std::string name;
    for (char32_t c : head.text()) name += static_cast<char>(c);
    throw std::runtime_error("unknown pattern node " + name);
  }
  p.ngroups = p.op == Group ? p.group : 0;
  for (const Pattern& kid : p.kids) p.ngroups = std::max(p.ngroups, kid.ngroups);
  return p;
}

std::optional<Match> search(const Pattern& p, const S& s, int start, int no_empty_at) {
  Groups empty(p.ngroups + 1, Span{-1, -1});
  Match m;
  for (int i = start; i <= static_cast<int>(s.size()); ++i) {
    auto capture = [&](int j, const Groups& g) {
      if (i == no_empty_at && j == i) return false;
      m.end = j;
      m.groups = g;
      return true;
    };
    if (match(p, s, i, empty, capture)) {
      m.start = i;
      return m;
    }
  }
  return std::nullopt;
}

bool match_at(const Pattern& p, const S& s, int i) {
  Groups empty(p.ngroups + 1, Span{-1, -1});
  auto accept = [](int, const Groups&) { return true; };
  return match(p, s, i, empty, accept);
}

Template compile_template(const Value& tpl) {
  Template out;
  for (size_t x = 0; x < tpl.size(); ++x) {
    TemplatePart part;
    part.literal = tpl[x][0].is("lit");
    if (part.literal) part.text = tpl[x][1].text();
    else part.group = static_cast<int>(tpl[x][1].num());
    out.push_back(std::move(part));
  }
  return out;
}

S substitute(const Pattern& p, const Template& tpl, const S& s) {
  S out;
  int pos = 0, done = 0, no_empty_at = -1;
  int n = static_cast<int>(s.size());
  while (pos <= n) {
    auto m = search(p, s, pos, no_empty_at);
    if (!m) break;
    out.append(s, done, m->start - done);
    for (const TemplatePart& part : tpl) {
      if (part.literal) {
        out += part.text;
      } else if (part.group < static_cast<int>(m->groups.size())) {
        const Span& span = m->groups[part.group];
        if (span.first >= 0) out.append(s, span.first, span.second - span.first);
      }
    }
    done = pos = m->end;
    no_empty_at = m->end == m->start ? m->end : -1;
  }
  out.append(s, done, std::string::npos);
  return out;
}

}  // namespace o2i::ir
