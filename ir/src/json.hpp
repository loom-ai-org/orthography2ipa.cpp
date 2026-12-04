// A JSON value and reader. Strings are held as codepoints.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace o2i::ir {

using S = std::u32string;
struct Pattern;

struct Value {
  enum class K : uint8_t { Null, Bool, Int, Real, Str, List, Obj, Pat };
  using List = std::vector<Value>;
  using Obj = std::map<std::string, Value, std::less<>>;

  K k = K::Null;
  bool b = false;
  int64_t i = 0;
  double d = 0;
  std::shared_ptr<S> s;
  std::shared_ptr<List> l;
  std::shared_ptr<Obj> o;
  std::shared_ptr<const Pattern> p;
  mutable std::shared_ptr<std::unordered_set<S>> set_view;
  mutable int tag = -1;  // a cached operator code of a predicate node

  static Value str(S text);
  static Value list(List items = {});
  static Value obj(Obj fields = {});
  static Value integer(int64_t n);

  bool null() const { return k == K::Null; }
  // Python truth value.
  bool truthy() const;
  size_t size() const;
  const Value& operator[](size_t idx) const;
  // The field, or a null value when it is absent or this is no object.
  const Value& get(std::string_view key) const;
  int64_t num() const { return k == K::Real ? static_cast<int64_t>(d) : i; }
  const S& text() const;
  bool is(std::string_view ascii) const;
  // Membership of x in a list of strings, through a cached hash view.
  bool has(const S& x) const;
};

const Value& null_value();
Value parse_json(std::string_view utf8);

}  // namespace o2i::ir
