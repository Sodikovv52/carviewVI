// Маленькое чтение и запись JSON.
#pragma once
#include "base.h"
struct Json {
    enum Kind { Null, Bool, Num, Text, List, Dict } kind = Null; double n = 0; Str s; Vec<Json> a; Vec<std::pair<Str, Json>> o;
    Json() {} Json(double v) : kind(Num), n(v) {} Json(int v) : kind(Num), n(v) {} Json(bool v) : kind(Bool), n(v) {} Json(const Str& v) : kind(Text), s(v) {} Json(const char* v) : kind(Text), s(v) {}
    static Json list() { Json j; j.kind = List; return j; } static Json dict() { Json j; j.kind = Dict; return j; }
    template <class T> static Json list(const Vec<T>& v) { Json j = list(); for (auto& x : v) j.a.push_back(Json(x)); return j; }
    const Json& operator[](const char* k) const; const Json& operator[](size_t i) const;
    Json& set(const Str& k, Json v);
    void push(Json v) { kind = List; a.push_back(std::move(v)); }
    explicit operator bool() const { return kind != Null && !(kind == Bool && !n); }
    double num(double d = 0) const { return kind == Num || kind == Bool ? n : d; } Str str(const char* d = "") const { return kind == Text ? s : Str(d); }
    bool flag(bool d = false) const { return kind == Bool || kind == Num ? n != 0 : d; } size_t size() const { return kind == Dict ? o.size() : a.size(); }
    Vec<Str> texts() const { Vec<Str> r; for (auto& x : a) r.push_back(x.str()); return r; }
    V3 vec() const { return {(*this)[size_t(0)].num(), (*this)[1].num(), (*this)[2].num()}; }
    Str dump(int indent = 0) const;
    static bool parse(const Str& text, Json& out);     // лишнее после значения считается ошибкой
    static bool load(const WStr& path, Json& out);
};
