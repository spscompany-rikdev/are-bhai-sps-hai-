// Small JSON reader (no dependencies, so it is unit-tested without CEF).  Strict RFC 8259 grammar, depth-limited.
#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace sps::mj {
struct Value {
  enum Type { kNull, kBool, kNum, kStr, kArr, kObj } t = kNull;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Value> a;
  std::vector<std::pair<std::string, Value>> o;
  const Value* Get(const std::string& k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
  std::string Str(const std::string& k, const std::string& d = "") const { auto v = Get(k); return v && v->t == kStr ? v->s : d; }
  bool Bool(const std::string& k, bool d = false) const { auto v = Get(k); return v && v->t == kBool ? v->b : d; }
  double Num(const std::string& k, double d = 0) const { auto v = Get(k); return v && v->t == kNum ? v->n : d; }
  std::vector<std::string> Strs(const std::string& k) const { std::vector<std::string> r; auto v = Get(k); if (v && v->t == kArr) for (auto& x : v->a) if (x.t == kStr) r.push_back(x.s); return r; }
};

namespace detail {
struct P {
  const std::string& s; size_t i = 0; int depth = 0; std::string err;
  explicit P(const std::string& t) : s(t) {}
  void Ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
  bool Fail(const char* m) { if (err.empty()) err = std::string(m) + " at " + std::to_string(i); return false; }
  static void Utf8(std::string& o, unsigned c) {
    if (c < 0x80) o.push_back(static_cast<char>(c));
    else if (c < 0x800) { o.push_back(static_cast<char>(0xC0 | (c >> 6))); o.push_back(static_cast<char>(0x80 | (c & 63))); }
    else if (c < 0x10000) { o.push_back(static_cast<char>(0xE0 | (c >> 12))); o.push_back(static_cast<char>(0x80 | ((c >> 6) & 63))); o.push_back(static_cast<char>(0x80 | (c & 63))); }
    else { o.push_back(static_cast<char>(0xF0 | (c >> 18))); o.push_back(static_cast<char>(0x80 | ((c >> 12) & 63))); o.push_back(static_cast<char>(0x80 | ((c >> 6) & 63))); o.push_back(static_cast<char>(0x80 | (c & 63))); }
  }
  bool Hex4(unsigned* out) {
    if (i + 4 > s.size()) return false;
    unsigned v = 0;
    for (int k = 0; k < 4; ++k) { char c = s[i + k]; v <<= 4; if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return false; }
    i += 4; *out = v; return true;
  }
  bool Str(std::string* o) {
    if (s[i] != '"') return Fail("string expected");
    ++i;
    while (i < s.size() && s[i] != '"') {
      unsigned char c = static_cast<unsigned char>(s[i]);
      if (c < 0x20) return Fail("control character in string");
      if (c != '\\') { o->push_back(s[i++]); continue; }
      if (++i >= s.size()) return Fail("bad escape");
      switch (s[i++]) {
        case '"': o->push_back('"'); break; case '\\': o->push_back('\\'); break; case '/': o->push_back('/'); break;
        case 'b': o->push_back('\b'); break; case 'f': o->push_back('\f'); break; case 'n': o->push_back('\n'); break;
        case 'r': o->push_back('\r'); break; case 't': o->push_back('\t'); break;
        case 'u': { unsigned u; if (!Hex4(&u)) return Fail("bad \\\\u escape");
          if (u >= 0xD800 && u < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') { i += 2; unsigned lo; if (!Hex4(&lo)) return Fail("bad surrogate"); u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); }
          Utf8(*o, u); break; }
        default: return Fail("bad escape");
      }
    }
    if (i >= s.size()) return Fail("unterminated string");
    ++i; return true;
  }
  bool Val(Value* v) {
    Ws();
    if (i >= s.size()) return Fail("unexpected end");
    if (++depth > 64) return Fail("too deep");
    bool ok = false;
    const char c = s[i];
    if (c == '{') {
      v->t = Value::kObj; ++i; Ws();
      if (i < s.size() && s[i] == '}') { ++i; ok = true; }
      else for (;;) {
        Ws(); std::string k; if (i >= s.size() || !Str(&k)) { Fail("key expected"); break; }
        Ws(); if (i >= s.size() || s[i] != ':') { Fail("':' expected"); break; } ++i;
        Value x; if (!Val(&x)) break; v->o.emplace_back(std::move(k), std::move(x));
        Ws(); if (i < s.size() && s[i] == ',') { ++i; continue; } if (i < s.size() && s[i] == '}') { ++i; ok = true; break; } Fail("',' or '}' expected"); break;
      }
    } else if (c == '[') {
      v->t = Value::kArr; ++i; Ws();
      if (i < s.size() && s[i] == ']') { ++i; ok = true; }
      else for (;;) {
        Value x; if (!Val(&x)) break; v->a.push_back(std::move(x));
        Ws(); if (i < s.size() && s[i] == ',') { ++i; continue; } if (i < s.size() && s[i] == ']') { ++i; ok = true; break; } Fail("',' or ']' expected"); break;
      }
    } else if (c == '"') { v->t = Value::kStr; ok = Str(&v->s); }
    else if (s.compare(i, 4, "true") == 0) { v->t = Value::kBool; v->b = true; i += 4; ok = true; }
    else if (s.compare(i, 5, "false") == 0) { v->t = Value::kBool; i += 5; ok = true; }
    else if (s.compare(i, 4, "null") == 0) { i += 4; ok = true; }
    else if (c == '-' || (c >= '0' && c <= '9')) {
      size_t st = i; if (s[i] == '-') ++i;
      while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) ++i;
      v->t = Value::kNum; v->n = std::strtod(s.substr(st, i - st).c_str(), nullptr); ok = true;
    } else Fail("unexpected character");
    --depth; return ok;
  }
};
}  // namespace detail

inline bool Parse(const std::string& text, Value* out, std::string* err = nullptr) {
  std::string t = text;
  if (t.size() >= 3 && static_cast<unsigned char>(t[0]) == 0xEF && static_cast<unsigned char>(t[1]) == 0xBB && static_cast<unsigned char>(t[2]) == 0xBF) t.erase(0, 3);  // BOM
  detail::P p(t);
  const bool ok = p.Val(out);
  if (ok) { p.Ws(); if (p.i != t.size()) { if (err) *err = "trailing data"; return false; } }
  if (!ok && err) *err = p.err;
  return ok;
}
}  // namespace sps::mj
