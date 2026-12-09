#pragma once
#include <Arduino.h>

// Tiny helpers for building JSON responses without external libraries.
inline String jsonEscape(const String& s) {
  String o;
  o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case '"':  o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n";  break;
      case '\r': o += "\\r";  break;
      case '\t': o += "\\t";  break;
      default:
        if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += c;
    }
  }
  return o;
}

class JsonObj {
 public:
  JsonObj() : _s("{"), _first(true) {}
  JsonObj& str(const char* k, const String& v)  { key(k); _s += '"'; _s += jsonEscape(v); _s += '"'; return *this; }
  JsonObj& num(const char* k, long long v)      { key(k); _s += String((long)v); return *this; }
  JsonObj& unum(const char* k, uint64_t v)      { key(k); char b[24]; snprintf(b, sizeof(b), "%llu", (unsigned long long)v); _s += b; return *this; }
  JsonObj& flt(const char* k, float v, int d=1) { key(k); _s += isnan(v) ? String("null") : String(v, d); return *this; }
  JsonObj& boolean(const char* k, bool v)       { key(k); _s += v ? "true" : "false"; return *this; }
  JsonObj& raw(const char* k, const String& v)  { key(k); _s += v; return *this; }
  String end() { return _s + "}"; }
 private:
  void key(const char* k) { if (!_first) _s += ','; _first = false; _s += '"'; _s += k; _s += "\":"; }
  String _s;
  bool _first;
};
