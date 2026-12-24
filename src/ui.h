// Небольшой набор элементов окна поверх Direct2D: рисуется и обрабатывается за один проход, только когда что-то изменилось.
#pragma once
#include "base.h"
#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

struct R { float x, y, w, h; bool in(float a, float b) const { return a >= x && a < x + w && b >= y && b < y + h; } };
namespace col { constexpr u32 bg = 0x0d0e10, bar = 0x141518, side = 0x111215, line = 0x26282d, field = 0x30333a, text = 0xc9ccd1, bright = 0xe4e6ea, dim = 0x878b93, accent = 0x5b8fd4, error = 0xe05a4f, warn = 0xd9a441, hover = 0x23252a, row = 0x1b1d21; }

class Ui {
public:
    enum Font { Normal, Bold, Mono, Fonts };
    ComPtr<ID2D1DeviceContext> dc; ComPtr<ID2D1SolidColorBrush> br; ComPtr<IDWriteFactory> dw; ComPtr<IDWriteTextFormat> fnt[Fonts];
    // ввод за этот проход
    float mx = -1, my = -1, wheel = 0; bool down = false, pressed = false, released = false; WStr typed; Vec<int> keys; bool ctrl = false, shift = false; bool again = false;   // again: нужен ещё один проход
    HWND wnd = nullptr;

    bool init(ID2D1DeviceContext* d); void begin(); void end();
    void fill(R r, u32 c, float a = 1); void frame(R r, u32 c); void line(float x0, float y0, float x1, float y1, u32 c);
    void text(R r, const Str& s, u32 c = col::text, Font f = Normal, bool center = false);                 // одна строка с многоточием
    float wrap(float x, float y, float w, const Str& s, u32 c, Font f = Normal, bool draw = true, int bold = 0);   // с переносом; возвращает высоту; bold: первые знаки жирным
    float width(const Str& s, Font f = Normal);
    bool button(R r, const Str& s, bool on = false, bool enabled = true); bool check(R r, const Str& s, bool& v);
    bool slider(R r, const Str& id, double& v, double lo, double hi);
    bool combo(R r, const Str& id, const Vec<std::pair<Str, Str>>& items, Str& v);         // пары: значение, подпись
    bool edit(R r, const Str& id, WStr& v);                                                 // true: нажат Enter или поле покинуто с изменением
    float scrollBegin(R r, const Str& id); void scrollEnd(float contentHeight);             // возвращает смещение
    bool busy() const { return !active_.empty() || !popup_.empty(); } bool typing() const { return !focus_.empty(); } bool hover(R r) const { return live_ && r.in(mx, my) && (!clip_ || area_.in(mx, my)); }
    void tip(const Str& s) { tip_ = s; }
private:
    Str active_, focus_, popup_, scroll_; WStr draft_; int caret_ = 0, anchor_ = 0; std::map<Str, float> at_; R area_{}, pop_{}; bool clip_ = false, live_ = true; float grab_ = 0; Str tip_;
    Vec<std::pair<Str, Str>> items_; Str picked_, pickedFor_, now_; float popAt_ = 0; bool fresh_ = false;
    ComPtr<IDWriteTextLayout> layout(const Str& s, Font f, float w, bool wrap);
};
