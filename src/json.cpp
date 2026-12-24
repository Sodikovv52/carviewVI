#include "json.h"
static const Json nil;
const Json& Json::operator[](const char* k) const { for (auto& x : o) if (x.first == k) return x.second; return nil; }
const Json& Json::operator[](size_t i) const { return i < a.size() ? a[i] : nil; }
Json& Json::set(const Str& k, Json v) { kind = Dict; for (auto& x : o) if (x.first == k) { x.second = std::move(v); return x.second; } o.push_back({k, std::move(v)}); return o.back().second; }

namespace { struct P {
    const char *p, *e; int deep = 0;
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool lit(const char* t) { size_t n = strlen(t); if (size_t(e - p) < n || memcmp(p, t, n)) return false; p += n; return true; }
    bool text(Str& s) {
        if (p >= e || *p != '"') return false; p++;
        while (p < e && *p != '"') {
            if (*p != '\\') { s += *p++; continue; } if (++p >= e) return false; char c = *p++;
            if (c == 'n') s += '\n'; else if (c == 't') s += '\t'; else if (c == 'r') s += '\r'; else if (c == 'b') s += '\b'; else if (c == 'f') s += '\f';
            else if (c == 'u') { wchar_t w[2]{}; int n = 0; for (;;) { if (e - p < 4) return false; int v = 0; for (int i = 0; i < 4; i++) { char h = *p++; int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1; if (d < 0) return false; v = v * 16 + d; } w[n++] = (wchar_t)v; if (n == 1 && v >= 0xD800 && v < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; continue; } break; } s += utf8(WStr(w, n)); }
            else s += c;
        }
        if (p >= e) return false; p++; return true;
    }
    bool val(Json& j) {
        ws(); if (p >= e || ++deep > 64) return false; bool r = one(j); deep--; return r;
    }
    bool one(Json& j) {
        if (*p == '"') { j.kind = Json::Text; return text(j.s); }
        if (*p == '{') { j.kind = Json::Dict; p++; ws(); if (p < e && *p == '}') { p++; return true; } for (;;) { ws(); Str k; if (!text(k)) return false; ws(); if (p >= e || *p++ != ':') return false; Json v; if (!val(v)) return false; j.o.push_back({std::move(k), std::move(v)}); ws(); if (p >= e) return false; if (*p == ',') { p++; continue; } return *p++ == '}'; } }
        if (*p == '[') { j.kind = Json::List; p++; ws(); if (p < e && *p == ']') { p++; return true; } for (;;) { Json v; if (!val(v)) return false; j.a.push_back(std::move(v)); ws(); if (p >= e) return false; if (*p == ',') { p++; continue; } return *p++ == ']'; } }
        if (lit("true")) { j = Json(true); return true; } if (lit("false")) { j = Json(false); return true; } if (lit("null")) { j = Json(); return true; }
        char b[48]; int n = 0; while (p < e && n < 47 && strchr("+-.eE0123456789", *p)) b[n++] = *p++; b[n] = 0; char* z; double v = strtod(b, &z); if (!n || *z) return false; j = Json(v); return true;
    }
}; }
bool Json::parse(const Str& t, Json& out) { P p{t.data(), t.data() + t.size()}; if (t.size() > 2 && !memcmp(t.data(), "\xEF\xBB\xBF", 3)) p.p += 3; out = Json(); if (!p.val(out)) return false; p.ws(); return p.p == p.e; }
bool Json::load(const WStr& path, Json& out) { Vec<u8> d; return readFile(path, d) && parse(Str((const char*)d.data(), d.size()), out); }

static void esc(Str& r, const Str& s) { r += '"'; for (char c : s) { if (c == '"' || c == '\\') { r += '\\'; r += c; } else if (c == '\n') r += "\\n"; else if (c == '\t') r += "\\t"; else if ((u8)c < 32) r += fmt("\\u%04x", c); else r += c; } r += '"'; }
static void put(Str& r, const Json& j, int ind, int lv) {
    auto nl = [&](int k) { if (ind) { r += '\n'; r.append(size_t(ind) * k, ' '); } };
    switch (j.kind) {
    case Json::Null: r += "null"; break; case Json::Bool: r += j.n ? "true" : "false"; break; case Json::Text: esc(r, j.s); break;
    case Json::Num: r += j.n == std::floor(j.n) && std::abs(j.n) < 1e15 ? fmt("%.0f", j.n) : fmt("%.6g", j.n); break;
    case Json::List: { bool flat = true; for (auto& x : j.a) flat &= x.kind == Json::Num; r += '['; for (size_t i = 0; i < j.a.size(); i++) { if (i) r += flat ? ", " : ","; if (!flat) nl(lv + 1); put(r, j.a[i], ind, lv + 1); } if (!flat) nl(lv); r += ']'; break; }
    case Json::Dict: r += '{'; for (size_t i = 0; i < j.o.size(); i++) { if (i) r += ','; nl(lv + 1); esc(r, j.o[i].first); r += ": "; put(r, j.o[i].second, ind, lv + 1); } if (!j.o.empty()) nl(lv); r += '}'; break;
    }
}
Str Json::dump(int ind) const { Str r; put(r, *this, ind, 0); return r; }
