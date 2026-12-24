#include "ui.h"
static D2D1_COLOR_F rgb(u32 c, float a = 1) { return {(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a}; }
static D2D1_RECT_F rc(R r) { return {r.x, r.y, r.x + r.w, r.y + r.h}; }

bool Ui::init(ID2D1DeviceContext* d) {
    dc = d; if (!dw && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf()))) return false;
    if (!fnt[0]) { const struct { const wchar_t* n; DWRITE_FONT_WEIGHT w; float s; } q[] = {{L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 12}, {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 12}, {L"Consolas", DWRITE_FONT_WEIGHT_NORMAL, 11}}; for (int i = 0; i < 3; i++) if (FAILED(dw->CreateTextFormat(q[i].n, nullptr, q[i].w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, q[i].s, L"", &fnt[i]))) return false; }
    br.Reset(); return SUCCEEDED(dc->CreateSolidColorBrush(rgb(0), &br));
}
void Ui::begin() { live_ = popup_.empty(); fresh_ = false; clip_ = false; tip_.clear(); again = false; }
void Ui::end() {
    if (!popup_.empty()) {
        live_ = true; float h = 20; R& p = pop_; float all = items_.size() * h, mx0 = std::max(0.f, all - p.h); fill(p, col::bg); if (p.in(mx, my)) popAt_ -= wheel * 60; popAt_ = std::clamp(popAt_, 0.f, mx0); dc->PushAxisAlignedClip(rc(p), D2D1_ANTIALIAS_MODE_ALIASED);
        for (size_t i = 0; i < items_.size(); i++) { R r{p.x, p.y + i * h - popAt_, p.w, h}; if (r.y + h < p.y || r.y > p.y + p.h) continue; bool hv = p.in(mx, my) && r.in(mx, my); if (hv || items_[i].first == now_) fill(r, hv ? col::accent : col::hover, hv ? .55f : 1); text({r.x + 7, r.y, r.w - 12, h}, items_[i].second, hv ? 0xffffff : col::text); if (hv && pressed && !fresh_) { picked_ = items_[i].first; pickedFor_ = popup_; } }
        dc->PopAxisAlignedClip(); if (all > p.h) fill({p.x + p.w - 5, p.y + popAt_ / all * p.h, 3, p.h * p.h / all}, col::dim); frame(p, col::field); bool esc = std::find(keys.begin(), keys.end(), VK_ESCAPE) != keys.end(); if ((pressed && !fresh_) || esc) { popup_.clear(); again = true; }
    }
    if (!tip_.empty() && popup_.empty() && !down) { float w = std::min(width(tip_) + 14, 420.f), h = wrap(0, 0, w - 14, tip_, 0, Normal, false) + 6; D2D1_SIZE_F z = dc->GetSize(); float x = std::min(mx + 12, z.width - w - 4), y = my + 18; if (y + h > z.height - 4) y = my - h - 6; R r{x, y, w, h}; fill(r, col::bg); frame(r, col::field); wrap(x + 7, y + 3, w - 14, tip_, col::text); }
    if (pressed && focus_.empty() == false && fresh_ == false) {} if (released) active_.clear(); pressed = released = false; wheel = 0; typed.clear(); keys.clear();
}
void Ui::fill(R r, u32 c, float a) { br->SetColor(rgb(c, a)); dc->FillRectangle(rc(r), br.Get()); }
void Ui::frame(R r, u32 c) { br->SetColor(rgb(c)); dc->DrawRectangle({r.x + .5f, r.y + .5f, r.x + r.w - .5f, r.y + r.h - .5f}, br.Get(), 1); }
void Ui::line(float a, float b, float c, float d, u32 k) { br->SetColor(rgb(k)); dc->DrawLine({a, b}, {c, d}, br.Get(), 1); }
ComPtr<IDWriteTextLayout> Ui::layout(const Str& s, Font f, float w, bool wr) { WStr t = wide(s); ComPtr<IDWriteTextLayout> l; dw->CreateTextLayout(t.data(), (UINT32)t.size(), fnt[f].Get(), std::max(1.f, w), 10000, &l); if (l && !wr) l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); return l; }
float Ui::width(const Str& s, Font f) { auto l = layout(s, f, 10000, false); DWRITE_TEXT_METRICS m{}; if (l) l->GetMetrics(&m); return m.widthIncludingTrailingWhitespace; }
void Ui::text(R r, const Str& s, u32 c, Font f, bool mid) {
    auto l = layout(s, f, r.w, false); if (!l) return; DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER}; ComPtr<IDWriteInlineObject> e; dw->CreateEllipsisTrimmingSign(fnt[f].Get(), &e); l->SetTrimming(&tr, e.Get()); if (mid) l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); br->SetColor(rgb(c)); dc->DrawTextLayout({r.x, std::round(r.y + (r.h - m.height) / 2)}, l.Get(), br.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
float Ui::wrap(float x, float y, float w, const Str& s, u32 c, Font f, bool draw, int bold) { auto l = layout(s, f, w, true); if (!l) return 0; if (bold) l->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, (UINT32)bold}); DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); if (draw) { br->SetColor(rgb(c)); dc->DrawTextLayout({x, y}, l.Get(), br.Get()); } return std::ceil(m.height); }

bool Ui::button(R r, const Str& s, bool on, bool en) { bool h = en && hover(r) && active_.empty(); if (h) fill(r, col::hover); text(r, s, !en ? 0x50535a : on || h ? 0xffffff : 0xaeb2ba, Normal, true); return h && pressed; }
bool Ui::check(R r, const Str& s, bool& v) { bool h = hover(r) && active_.empty(); R b{r.x, std::round(r.y + (r.h - 12) / 2), 12, 12}; fill(b, v ? col::accent : col::bg); frame(b, v ? col::accent : h ? col::dim : 0x4a4d55); if (v) { br->SetColor(rgb(0xffffff)); dc->DrawLine({b.x + 3, b.y + 6}, {b.x + 5.3f, b.y + 8.5f}, br.Get(), 1.6f); dc->DrawLine({b.x + 5.3f, b.y + 8.5f}, {b.x + 9.3f, b.y + 3.5f}, br.Get(), 1.6f); } text({r.x + 18, r.y, r.w - 18, r.h}, s, h ? col::bright : col::text); if (h && pressed) { v = !v; again = true; return true; } return false; }
bool Ui::slider(R r, const Str& id, double& v, double lo, double hi) {
    bool h = hover(r) && active_.empty(); if (h && pressed) active_ = id; bool a = active_ == id; float m = r.y + r.h / 2; double old = v; if (a && down) { v = std::clamp(lo + (mx - r.x - 5) / (r.w - 10) * (hi - lo), lo, hi); if (lo < 0 && std::abs(v) < (hi - lo) * .02) v = 0; } float k = float((v - lo) / (hi - lo)), z = float((0 - lo) / (hi - lo)), x = r.x + 5, w = r.w - 10; z = std::clamp(z, 0.f, 1.f);
    fill({x, m - 1, w, 2}, 0x3a3d44); fill({x + w * std::min(z, k), m - 1, w * std::abs(k - z), 2}, col::accent); br->SetColor(rgb(a || h ? 0x8db4ea : col::accent)); dc->FillEllipse({{x + w * k, m}, 5, 5}, br.Get()); return v != old;
}
bool Ui::combo(R r, const Str& id, const Vec<std::pair<Str, Str>>& it, Str& v) {
    bool h = hover(r) && active_.empty(), open = popup_ == id; fill(r, col::bg); frame(r, open ? col::accent : h ? 0x4a4d55 : col::field); Str t; for (auto& x : it) if (x.first == v) t = x.second; text({r.x + 6, r.y, r.w - 20, r.h}, t, col::bright); float ax = r.x + r.w - 11, ay = r.y + r.h / 2; br->SetColor(rgb(col::dim)); dc->DrawLine({ax - 3, ay - 1.5f}, {ax, ay + 1.5f}, br.Get(), 1.2f); dc->DrawLine({ax, ay + 1.5f}, {ax + 3, ay - 1.5f}, br.Get(), 1.2f);
    if (h && pressed && !it.empty()) { popup_ = id; items_ = it; now_ = v; fresh_ = true; float w = r.w; for (auto& x : it) w = std::max(w, width(x.second) + 20); D2D1_SIZE_F z = dc->GetSize(); float below = z.height - r.y - r.h - 6, need = it.size() * 20.f; pop_ = {std::min(r.x, z.width - w - 2), r.y + r.h, w, std::min(need, std::max(60.f, below))}; if (need > below && r.y > below) { float q = std::min(need, r.y - 6); pop_.y = r.y - q; pop_.h = q; } popAt_ = 0; for (size_t i = 0; i < it.size(); i++) if (it[i].first == v) popAt_ = std::max(0.f, i * 20.f - pop_.h / 2); }
    if (pickedFor_ == id) { pickedFor_.clear(); if (picked_ != v) { v = picked_; again = true; return true; } } return false;
}
bool Ui::edit(R r, const Str& id, WStr& v) {
    bool h = hover(r) && active_.empty(), f = focus_ == id, done = false; if (h) SetCursor(LoadCursor(nullptr, IDC_IBEAM));
    auto pos = [&](float px) { auto l = layout(utf8(f ? draft_ : v), Mono, 4000, false); BOOL tr = 0, in; DWRITE_HIT_TEST_METRICS m{}; if (l) l->HitTestPoint(px - r.x - 5, 5, &tr, &in, &m); return int(m.textPosition + (tr ? 1 : 0)); };
    if (pressed) { if (h && !f) { focus_ = id; draft_ = v; anchor_ = 0; caret_ = (int)v.size(); f = true; } else if (h) { caret_ = anchor_ = pos(mx); active_ = id; } else if (f) { focus_.clear(); f = false; done = draft_ != v; if (done) v = draft_; again = true; } } else if (f && active_ == id && down) caret_ = pos(mx);
    if (f) {
        auto cut = [&] { int a = std::min(caret_, anchor_), b = std::max(caret_, anchor_); draft_.erase(a, b - a); caret_ = anchor_ = a; }; auto put = [&](const WStr& s) { cut(); draft_.insert(caret_, s); caret_ = anchor_ = caret_ + (int)s.size(); };
        for (int k : keys) {
            if (k == VK_RETURN) { done = true; v = draft_; focus_.clear(); again = true; break; } if (k == VK_ESCAPE) { focus_.clear(); again = true; break; } int n = (int)draft_.size();
            if (k == VK_LEFT) caret_ = std::max(0, caret_ - 1); else if (k == VK_RIGHT) caret_ = std::min(n, caret_ + 1); else if (k == VK_HOME) caret_ = 0; else if (k == VK_END) caret_ = n; else if (k == VK_BACK || k == VK_DELETE) { if (caret_ == anchor_) { if (k == VK_BACK) anchor_ = std::max(0, caret_ - 1); else anchor_ = std::min(n, caret_ + 1); } cut(); continue; }
            else if (ctrl && k == 'A') { anchor_ = 0; caret_ = n; continue; } else if (ctrl && (k == 'C' || k == 'X')) { int a = std::min(caret_, anchor_), b = std::max(caret_, anchor_); if (b > a && OpenClipboard(wnd)) { EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (b - a + 1) * 2); if (g) { auto* p = (wchar_t*)GlobalLock(g); memcpy(p, draft_.data() + a, (b - a) * 2); p[b - a] = 0; GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); } if (k == 'X') cut(); continue; }
            else if (ctrl && k == 'V') { if (OpenClipboard(wnd)) { if (HANDLE g = GetClipboardData(CF_UNICODETEXT)) { if (auto* p = (const wchar_t*)GlobalLock(g)) { WStr s; for (; *p && s.size() < 300; p++) if (*p >= 32) s += *p; GlobalUnlock(g); put(s); } } CloseClipboard(); } continue; } else continue; if (!shift) anchor_ = caret_;
        }
        for (wchar_t c : typed) if (c >= 32 && c != 127) put(WStr(1, c)); caret_ = std::clamp(caret_, 0, (int)draft_.size()); anchor_ = std::clamp(anchor_, 0, (int)draft_.size());
    }
    f = focus_ == id; fill(r, col::bg); frame(r, f ? col::accent : h ? 0x4a4d55 : col::field); dc->PushAxisAlignedClip(rc({r.x + 2, r.y, r.w - 4, r.h}), D2D1_ANTIALIAS_MODE_ALIASED); const WStr& s = f ? draft_ : v; auto l = layout(utf8(s), Mono, 4000, false);
    if (f && l) { FLOAT a, b, y; DWRITE_HIT_TEST_METRICS m; l->HitTestTextPosition(std::min(caret_, anchor_), FALSE, &a, &y, &m); l->HitTestTextPosition(std::max(caret_, anchor_), FALSE, &b, &y, &m); if (b > a) fill({r.x + 5 + a, r.y + 3, b - a, r.h - 6}, col::accent, .5f); FLOAT c; l->HitTestTextPosition(caret_, FALSE, &c, &y, &m); fill({r.x + 5 + c, r.y + 3, 1, r.h - 6}, 0xffffff); }
    text({r.x + 5, r.y, 4000, r.h}, utf8(s), col::bright, Mono); dc->PopAxisAlignedClip(); return done;
}
float Ui::scrollBegin(R r, const Str& id) { scroll_ = id; area_ = r; clip_ = true; dc->PushAxisAlignedClip(rc(r), D2D1_ANTIALIAS_MODE_ALIASED); return at_[id]; }
void Ui::scrollEnd(float all) {
    clip_ = false; dc->PopAxisAlignedClip(); float& a = at_[scroll_]; R r = area_; float mxs = std::max(0.f, all - r.h), old = a; if (hover(r) && wheel) a -= wheel * 60; Str id = scroll_ + "|"; if (mxs > 0) { float hh = std::max(24.f, r.h * r.h / all); R bar{r.x + r.w - 9, r.y, 9, r.h}; float y = r.y + a / mxs * (r.h - hh); if (hover(bar) && pressed && active_.empty()) { active_ = id; grab_ = my >= y && my < y + hh ? my - y : hh / 2; } if (active_ == id && down) a = (my - grab_ - r.y) / (r.h - hh) * mxs; a = std::clamp(a, 0.f, mxs); y = r.y + a / mxs * (r.h - hh); fill({r.x + r.w - 6, y + 1, 4, hh - 2}, active_ == id || hover(bar) ? 0x5a5e67 : col::field); } else a = 0; if (a != old) again = true;
}
