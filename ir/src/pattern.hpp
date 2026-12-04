// The compiled pattern subset of section 5: a backtracking matcher with the
// semantics of Python's re on that subset.
#pragma once

#include <optional>
#include <utility>
#include <vector>

#include "json.hpp"

namespace o2i::ir {

struct Pattern {
  enum Op { Lit, Any, Set, Seq, Alt, Bol, Eol, Group, Star, Plus, Opt, Ahead, Behind };
  Op op = Lit;
  char32_t cp = 0;
  bool neg = false;
  int group = 0;
  std::vector<std::pair<char32_t, char32_t>> ranges;
  std::vector<Pattern> kids;
  int ngroups = 0;  // the highest group number below this node

  static Pattern compile(const Value& node);
};

// A group span; begin < 0 when the group did not take part.
using Span = std::pair<int, int>;
using Groups = std::vector<Span>;

struct Match {
  int start = 0, end = 0;
  Groups groups;
};

// The leftmost match at or after start. A match that is empty at no_empty_at is refused.
std::optional<Match> search(const Pattern& p, const S& s, int start = 0, int no_empty_at = -1);
bool match_at(const Pattern& p, const S& s, int i);

// A template part: a literal string, or the text of a group.
struct TemplatePart {
  bool literal = false;
  S text;
  int group = 0;
};
using Template = std::vector<TemplatePart>;

Template compile_template(const Value& tpl);
// re.sub: replace every non-overlapping match, left to right.
S substitute(const Pattern& p, const Template& tpl, const S& s);

}  // namespace o2i::ir
