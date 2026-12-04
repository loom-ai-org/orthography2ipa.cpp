#include "json.hpp"

#include <cstdlib>
#include <stdexcept>

#include "utf.hpp"

namespace o2i::ir {

Value Value::str(S text) {
  Value v;
  v.k = K::Str;
  v.s = std::make_shared<S>(std::move(text));
  return v;
}

Value Value::list(List items) {
  Value v;
  v.k = K::List;
  v.l = std::make_shared<List>(std::move(items));
  return v;
}

Value Value::obj(Obj fields) {
  Value v;
  v.k = K::Obj;
  v.o = std::make_shared<Obj>(std::move(fields));
  return v;
}

Value Value::integer(int64_t n) {
  Value v;
  v.k = K::Int;
  v.i = n;
  return v;
}

const Value& null_value() {
  static const Value null;
  return null;
}

bool Value::truthy() const {
  switch (k) {
    case K::Null: return false;
    case K::Bool: return b;
    case K::Int: return i != 0;
    case K::Real: return d != 0;
    case K::Str: return !s->empty();
    case K::List: return !l->empty();
    case K::Obj: return !o->empty();
    case K::Pat: return true;
  }
  return false;
}

size_t Value::size() const {
  if (k == K::List) return l->size();
  if (k == K::Obj) return o->size();
  if (k == K::Str) return s->size();
  return 0;
}

const Value& Value::operator[](size_t idx) const {
  if (k != K::List || idx >= l->size()) return null_value();
  return (*l)[idx];
}

const Value& Value::get(std::string_view key) const {
  if (k != K::Obj) return null_value();
  auto it = o->find(key);
  return it == o->end() ? null_value() : it->second;
}

const S& Value::text() const {
  static const S empty;
  return k == K::Str ? *s : empty;
}

bool Value::is(std::string_view ascii) const {
  if (k != K::Str || s->size() != ascii.size()) return false;
  for (size_t n = 0; n < ascii.size(); ++n)
    if ((*s)[n] != static_cast<unsigned char>(ascii[n])) return false;
  return true;
}

bool Value::has(const S& x) const {
  if (k != K::List) return false;
  if (!set_view) {
    auto view = std::make_shared<std::unordered_set<S>>();
    for (const Value& item : *l) view->insert(item.text());
    set_view = view;
  }
  return set_view->count(x) != 0;
}

namespace {

struct Reader {
  std::string_view src;
  size_t pos = 0;

  [[noreturn]] void fail(const char* what) const {
    throw std::runtime_error(std::string("json: ") + what + " at " + std::to_string(pos));
  }

  void ws() {
    while (pos < src.size() && (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n')) ++pos;
  }

  unsigned hex4() {
    if (pos + 4 > src.size()) fail("short escape");
    unsigned v = 0;
    for (int n = 0; n < 4; ++n) {
      char c = src[pos++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0';
      else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
      else fail("bad escape");
    }
    return v;
  }

  std::string raw_string() {
    ++pos;  // the opening quote
    std::string out;
    while (true) {
      if (pos >= src.size()) fail("unterminated string");
      char c = src[pos];
      if (c == '"') { ++pos; return out; }
      if (c != '\\') { out += c; ++pos; continue; }
      char e = src[pos + 1];
      pos += 2;
      switch (e) {
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          char32_t cp = hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF && src.substr(pos, 2) == "\\u") {
            pos += 2;
            char32_t lo = hex4();
            cp = 0x10000 + (cp - 0xD800) * 1024 + (lo - 0xDC00);
          }
          append_utf8(out, cp);
          break;
        }
        default: out += e;
      }
    }
  }

  Value value() {
    ws();
    if (pos >= src.size()) fail("unexpected end");
    char c = src[pos];
    if (c == '{') {
      ++pos;
      Value::Obj obj;
      ws();
      if (src[pos] == '}') { ++pos; return Value::obj(std::move(obj)); }
      while (true) {
        ws();
        if (src[pos] != '"') fail("expected key");
        std::string key = raw_string();
        ws();
        if (src[pos] != ':') fail("expected ':'");
        ++pos;
        obj[key] = value();
        ws();
        char d = src[pos++];
        if (d == '}') return Value::obj(std::move(obj));
        if (d != ',') fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      ++pos;
      Value::List arr;
      ws();
      if (src[pos] == ']') { ++pos; return Value::list(std::move(arr)); }
      while (true) {
        arr.push_back(value());
        ws();
        char d = src[pos++];
        if (d == ']') return Value::list(std::move(arr));
        if (d != ',') fail("expected ',' or ']'");
      }
    }
    if (c == '"') return Value::str(from_utf8(raw_string()));
    if (src.substr(pos, 4) == "true") { pos += 4; Value v; v.k = Value::K::Bool; v.b = true; return v; }
    if (src.substr(pos, 5) == "false") { pos += 5; Value v; v.k = Value::K::Bool; return v; }
    if (src.substr(pos, 4) == "null") { pos += 4; return Value(); }
    size_t start = pos;
    bool real = false;
    if (src[pos] == '-') ++pos;
    while (pos < src.size()) {
      char d = src[pos];
      if (d >= '0' && d <= '9') { ++pos; continue; }
      if (d == '.' || d == 'e' || d == 'E' || d == '+' || d == '-') { real = true; ++pos; continue; }
      break;
    }
    if (pos == start) fail("bad value");
    std::string num(src.substr(start, pos - start));
    Value v;
    if (real) {
      v.k = Value::K::Real;
      v.d = std::strtod(num.c_str(), nullptr);
    } else {
      v.k = Value::K::Int;
      v.i = std::strtoll(num.c_str(), nullptr, 10);
    }
    return v;
  }
};

}  // namespace

Value parse_json(std::string_view utf8) {
  Reader r{utf8};
  return r.value();
}

}  // namespace o2i::ir
