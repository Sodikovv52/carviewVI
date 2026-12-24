// Общие типы: векторы, строки, язык сообщений.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef near
#undef far
#undef NEAR
#undef FAR
#define NEAR
#define FAR
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
template <class T> using Vec = std::vector<T>;
using Str = std::string; using WStr = std::wstring;

struct V3 {
    double x = 0, y = 0, z = 0;
    double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
    double& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(double k) const { return {x * k, y * k, z * k}; }
    V3& operator+=(V3 b) { x += b.x; y += b.y; z += b.z; return *this; }
};
struct F3 { float x, y, z; operator V3() const { return {x, y, z}; } };
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { double l = len(a); return l > 0 ? a * (1 / l) : a; }
struct Quat { double x = 0, y = 0, z = 0, w = 1; };

struct Tri { V3 p[3]; V3 mid() const { return (p[0] + p[1] + p[2]) * (1. / 3); } double area() const { return len(cross(p[1] - p[0], p[2] - p[0])) / 2; } };

// ---- строки
WStr wide(const Str& s);
Str utf8(const WStr& s);
Str fmt(const char* f, ...);
Str lower(Str s);
Str join(const Vec<Str>& v, const char* sep);
inline bool ends(const Str& s, const char* e) { size_t n = strlen(e); return s.size() >= n && !s.compare(s.size() - n, n, e); }
inline bool starts(const Str& s, const Str& b) { return s.size() >= b.size() && !s.compare(0, b.size(), b); }
inline bool has(const Str& s, const char* x) { return s.find(x) != Str::npos; }
Str num(double v);   // коротко, без лишних нулей

// ---- язык: L("по-русски", "in English")
extern bool g_ru;
inline const char* L(const char* ru, const char* en) { return g_ru ? ru : en; }

// ---- файлы (только чтение; запись идёт лишь в свои настройки, отчёты и снимки)
bool readFile(const WStr& path, Vec<u8>& out);
bool writeFile(const WStr& path, const void* data, size_t n);
bool isFile(const WStr& p);
bool isDir(const WStr& p);
struct DirItem { WStr name; bool dir; u64 size, time; };
Vec<DirItem> listDir(const WStr& dir);
WStr baseName(const WStr& p);
WStr dirName(const WStr& p);
WStr fullPath(const WStr& p);
