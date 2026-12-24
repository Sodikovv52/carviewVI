#include "base.h"
#include <cstdarg>

bool g_ru = true;

WStr wide(const Str& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); WStr w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w;
}
Str utf8(const WStr& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr); Str r(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr); return r;
}
Str fmt(const char* f, ...) {
    va_list a; va_start(a, f); va_list b; va_copy(b, a); int n = vsnprintf(nullptr, 0, f, a); va_end(a);
    Str s(n > 0 ? n : 0, 0); if (n > 0) vsnprintf(s.data(), n + 1, f, b); va_end(b); return s;
}
Str lower(Str s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
Str join(const Vec<Str>& v, const char* sep) { Str r; for (size_t i = 0; i < v.size(); i++) { if (i) r += sep; r += v[i]; } return r; }
Str num(double v) {
    v = std::round(v * 100) / 100; Str s = fmt("%.2f", v);
    while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s == "-0" ? "0" : s;
}

bool readFile(const WStr& path, Vec<u8>& out) {
    // чужие программы могут в это время переписывать сборку: разрешаем им запись и удаление
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER n; bool ok = GetFileSizeEx(h, &n) && n.QuadPart < (1ll << 30);
    if (ok) { out.resize((size_t)n.QuadPart); DWORD got = 0; ok = ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size(); }
    CloseHandle(h); return ok;
}
bool writeFile(const WStr& path, const void* data, size_t n) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD got = 0; bool ok = WriteFile(h, data, (DWORD)n, &got, nullptr) && got == n; CloseHandle(h); return ok;
}
bool isFile(const WStr& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
bool isDir(const WStr& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
Vec<DirItem> listDir(const WStr& dir) {
    Vec<DirItem> r; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        WStr n = f.cFileName; if (n == L"." || n == L"..") continue;
        r.push_back({n, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, (u64)f.nFileSizeHigh << 32 | f.nFileSizeLow, (u64)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime});
    } while (FindNextFileW(h, &f));
    FindClose(h); std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.name < b.name; }); return r;
}
WStr baseName(const WStr& p) { size_t e = p.find_last_not_of(L"\\/"); if (e == WStr::npos) return p; size_t b = p.find_last_of(L"\\/", e); return p.substr(b == WStr::npos ? 0 : b + 1, e - (b == WStr::npos ? -1 : b)); }
WStr dirName(const WStr& p) { size_t e = p.find_last_not_of(L"\\/"); if (e == WStr::npos) return p; size_t b = p.find_last_of(L"\\/", e); return b == WStr::npos ? L"." : p.substr(0, b); }
WStr fullPath(const WStr& p) { wchar_t b[2048]; DWORD n = GetFullPathNameW(p.c_str(), 2048, b, nullptr); return n && n < 2048 ? WStr(b, n) : p; }
