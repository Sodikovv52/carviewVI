// Окно программы.
#include "checks.h"
#include "render.h"
#include "shot.h"
#include "ui.h"
#include <commdlg.h>
#include <condition_variable>
#include <deque>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <mutex>
#include <shellapi.h>
#include <shobjidl.h>
#include <thread>
#include <windowsx.h>

static void trimHeap() { HEAP_OPTIMIZE_RESOURCES_INFORMATION i{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0}; HeapSetInformation(nullptr, HeapOptimizeResources, &i, sizeof i); HeapCompact(GetProcessHeap(), 0); }   // вернуть системе освобождённое

// ------------------------------------------------------------------ работа в фоне: один поток, задания по очереди
class Worker {
public:
    HWND wnd = nullptr; void start() { t_ = std::thread([this] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); run(); }); }
    void add(std::function<std::function<void()>()> job) { { std::lock_guard l(m_); q_.push_back(std::move(job)); } c_.notify_one(); }      // задание возвращает то, что надо сделать в окне
    void drain() { std::deque<std::function<void()>> d; { std::lock_guard l(m_); d.swap(done_); } for (auto& f : d) f(); }
    void stop() { { std::lock_guard l(m_); quit_ = true; q_.clear(); } c_.notify_one(); if (t_.joinable()) t_.join(); }
private:
    std::thread t_; std::mutex m_; std::condition_variable c_; std::deque<std::function<std::function<void()>()>> q_; std::deque<std::function<void()>> done_; bool quit_ = false;
    void run() { for (;;) { std::function<std::function<void()>()> j; { std::unique_lock l(m_); c_.wait(l, [&] { return quit_ || !q_.empty(); }); if (quit_) return; j = std::move(q_.front()); q_.pop_front(); } std::function<void()> r = [] {}; try { r = j(); } catch (std::exception&) {} j = nullptr; { std::lock_guard l(m_); done_.push_back(std::move(r)); } PostMessageW(wnd, WM_APP, 0, 0); } }
};

struct Slot { WStr path; bool stock = false; std::shared_ptr<Scene> scene; u64 stamp = 0; int gen = 0; bool some() const { return scene != nullptr; } };

class App {
public:
    HWND wnd = nullptr; int run(HINSTANCE inst, const WStr& open, int show); LRESULT msg(HWND w, UINT m, WPARAM a, LPARAM b);
    void say(const Str& s, u32 c = col::warn) { status = s; statusCol = c; dirty = true; }
private:
    Gpu gpu; ComPtr<IDXGISwapChain1> swap; ComPtr<ID3D11Texture2D> ms, dsT; ComPtr<ID3D11RenderTargetView> rt; ComPtr<ID3D11DepthStencilView> ds; ComPtr<ID2D1Device> d2; ComPtr<ID2D1DeviceContext> dc; ComPtr<ID2D1Bitmap1> target; Ui ui; Worker bg;
    int W = 0, H = 0, samples = 4; float k = 1; bool dirty = true, sleeping = false; ViewState S; Slot A, B; bool showB = false; Str cmp = "side", tab = "report", status; u32 statusCol = col::warn; Vec<std::pair<Str, Str>> list; WStr lib; std::shared_ptr<Report> rep; std::shared_ptr<DiffResult> dif; bool checking = false; int diffGen = 0;
    WStr camText, fovText; std::shared_ptr<Hit> hit; WStr photo; ComPtr<ID2D1Bitmap> photoBmp; bool photoOver = true; double alpha = .5; Vec<std::pair<Str, Str>> shots; int dragBtn = 0; float dx0 = 0, dy0 = 0, moved = 0; bool dragging = false; R stage{}; Str selItem; bool saved = false; bool hasStock = false, tidy = false; int shown = -1; std::shared_ptr<Build> stock_; WStr stockAt;   // stock_ и stockAt только для фонового потока
    std::shared_ptr<Build> stockFor(const Str& car, std::shared_ptr<Profile> pr) { if (!stock_ || stock_->car != car || stock_->prof != pr || stockAt != g_set.stock) { stock_.reset(); stock_ = Build::openStock(car, pr); stockAt = g_set.stock; } return stock_; }
    void letGo() { stock_.reset(); trimHeap(); }     // родная машина нужна только на время проверки

    bool graphics(); void targets(); void paint(); void draw3d(); void header(); void side(); void footer(); void overlay(); void tabReport(R r); void tabParts(R r); void tabMove(R r); void tabShot(R r); void tabDiff(R r);
    void open(const WStr& p, const Str& car = {}); void load(Slot& s, const WStr& path, bool stock, const Str& car, bool keep); void check(); void diff(); void scan(); void watch(); static u64 stampOf(const WStr& dir); void setCam(const Cam6& c, double f) { S.cam = c; S.fov = std::clamp(f, 1., 150.); dirty = true; } void syncCam(); void goItem(const Item& i); void pickAt(float x, float y); void loadPhoto(const WStr& p, bool cam); void listShots(); void saveCam(); void savePicture();
    WStr dialog(bool folder, const wchar_t* title); void remember(); void restore(); R photoBox() const; void lose(); void rename(bool ru); void chooseStock();
    static float zoom() { return (float)std::clamp(g_set.j["scale"].num(1), .7, 3.); }     // размер надписей и кнопок поверх масштаба Windows
    Str car() const { return A.some() ? A.scene->b->car : ""; }
};
static App* app;

// ------------------------------------------------------------------ графика
bool App::graphics() {
    Str e; if (!gpu.init(e)) { MessageBoxW(wnd, wide(e).c_str(), L"carviewVI", MB_ICONERROR); return false; }
    ComPtr<IDXGIDevice1> dx; ComPtr<IDXGIAdapter> ad; ComPtr<IDXGIFactory2> fa; if (FAILED(gpu.dev.As(&dx)) || FAILED(dx->GetAdapter(&ad)) || FAILED(ad->GetParent(IID_PPV_ARGS(&fa)))) return false; dx->SetMaximumFrameLatency(1);
    DXGI_SWAP_CHAIN_DESC1 d{}; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Scaling = DXGI_SCALING_NONE; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    swap.Reset(); if (FAILED(fa->CreateSwapChainForHwnd(gpu.dev.Get(), wnd, &d, nullptr, nullptr, &swap))) return false; fa->MakeWindowAssociation(wnd, DXGI_MWA_NO_ALT_ENTER);
    ComPtr<ID2D1Factory1> f; D2D1_FACTORY_OPTIONS o{}; if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &o, (void**)f.GetAddressOf())) || FAILED(f->CreateDevice(dx.Get(), &d2)) || FAILED(d2->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc))) return false;
    d2->SetMaximumTextureMemory(8 << 20); UINT q = 0; gpu.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, 4, &q); samples = q ? 4 : 1; W = H = 0; return ui.init(dc.Get());
}
void App::targets() {
    RECT r; GetClientRect(wnd, &r); int w = std::max(8l, r.right), h = std::max(8l, r.bottom); if (w == W && h == H && target) return; W = w; H = h; dc->SetTarget(nullptr); target.Reset(); rt.Reset(); ds.Reset(); ms.Reset(); dsT.Reset(); gpu.ctx->ClearState(); gpu.ctx->Flush();
    if (swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0) == DXGI_ERROR_DEVICE_REMOVED) return lose(); ComPtr<IDXGISurface> s; if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&s)))) return; D2D1_BITMAP_PROPERTIES1 p{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96, D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW}; dc->CreateBitmapFromDxgiSurface(s.Get(), &p, &target);
}
void App::lose() {      // драйвер перезапустился: собираем всё заново
    A.scene.reset(); B.scene.reset(); photoBmp.Reset(); target.Reset(); dc.Reset(); d2.Reset(); rt.Reset(); ds.Reset(); ms.Reset(); dsT.Reset(); swap.Reset(); gpu = {}; if (!graphics()) { PostQuitMessage(1); return; } if (A.stock || !A.path.empty()) load(A, A.path, A.stock, "", true); if (B.stock || !B.path.empty()) load(B, B.path, B.stock, "", true); if (!photo.empty()) loadPhoto(photo, false);
}
void App::draw3d() {    // только область машины: сглаженная картинка занимает память, лишнего не берём
    int x = int(stage.x * k + .5f), y = int(stage.y * k + .5f), w = std::max(8, int(stage.w * k)), h = std::max(8, int(stage.h * k)); D3D11_TEXTURE2D_DESC d{}; if (ms) ms->GetDesc(&d); auto* v = gpu.dev.Get();
    if (!ms || (int)d.Width != w || (int)d.Height != h) { rt.Reset(); ds.Reset(); ms.Reset(); dsT.Reset(); d = {(UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {(UINT)samples, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; if (FAILED(v->CreateTexture2D(&d, nullptr, &ms))) return; v->CreateRenderTargetView(ms.Get(), nullptr, &rt); d.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; d.BindFlags = D3D11_BIND_DEPTH_STENCIL; if (FAILED(v->CreateTexture2D(&d, nullptr, &dsT))) return; v->CreateDepthStencilView(dsT.Get(), nullptr, &ds); }
    static const float bgc[2][4] = {{.33f, .355f, .38f, 1}, {.06f, .066f, .08f, 1}}, dark[4] = {.05f, .055f, .065f, 1}; double t = (double)GetTickCount64(); bool half = !B.some() && photoBmp && !photoOver;
    if (half) { gpu.ctx->ClearRenderTargetView(rt.Get(), dark); R b = photoBox(); int pw = int(b.w * k), ph = int(b.h * k), m = w / 2; if (pw > 7 && ph > 7) { ComPtr<ID3D11DeviceContext1> c1; D3D11_RECT q{m + (w - m - pw) / 2, (h - ph) / 2, m + (w - m - pw) / 2 + pw, (h - ph) / 2 + ph}; if (SUCCEEDED(gpu.ctx.As(&c1))) c1->ClearView(rt.Get(), bgc[S.night], &q, 1); A.scene->draw(S, rt.Get(), ds.Get(), q.left, q.top, pw, ph, t); } }
    else { gpu.ctx->ClearRenderTargetView(rt.Get(), bgc[S.night]); if (B.some() && cmp == "side") { int m = w / 2; A.scene->draw(S, rt.Get(), ds.Get(), 0, 0, m, h, t); B.scene->draw(S, rt.Get(), ds.Get(), m, 0, w - m, h, t); } else (B.some() && showB ? B : A).scene->draw(S, rt.Get(), ds.Get(), 0, 0, w, h, t); }
    ComPtr<ID3D11Texture2D> back; if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&back)))) return; static ComPtr<ID3D11Texture2D> flat; D3D11_TEXTURE2D_DESC f{}; if (flat) { ComPtr<ID3D11Device> o; flat->GetDevice(&o); flat->GetDesc(&f); if (o != gpu.dev) f.Width = 0; } if ((int)f.Width != w || (int)f.Height != h) { flat.Reset(); f = {(UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; if (FAILED(v->CreateTexture2D(&f, nullptr, &flat))) return; }
    gpu.ctx->OMSetRenderTargets(0, nullptr, nullptr); if (samples > 1) gpu.ctx->ResolveSubresource(flat.Get(), 0, ms.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM); else gpu.ctx->CopyResource(flat.Get(), ms.Get()); D3D11_BOX bx{0, 0, 0, (UINT)std::min(w, W - x), (UINT)std::min(h, H - y), 1}; gpu.ctx->CopySubresourceRegion(back.Get(), 0, x, y, 0, flat.Get(), 0, &bx);
}
void App::paint() {
    targets(); if (!target) return; float w = W / k, h = H / k; stage = {0, 29, std::max(100.f, w - 330), std::max(60.f, h - 29 - 27)}; dirty = false; syncCam(); SetCursor(LoadCursor(nullptr, IDC_ARROW));
    if (A.some()) draw3d(); dc->SetTarget(target.Get()); dc->SetDpi(96 * k, 96 * k); dc->BeginDraw(); dc->SetTransform(D2D1::Matrix3x2F::Identity()); ui.begin(); if (!A.some()) ui.fill(stage, 0x17191c); overlay(); header(); side(); footer(); ui.end(); HRESULT r = dc->EndDraw(); dc->SetTarget(nullptr);
    if (r == D2DERR_RECREATE_TARGET) return lose(); DXGI_PRESENT_PARAMETERS p{}; r = swap->Present1(1, 0, &p); if (r == DXGI_ERROR_DEVICE_REMOVED || r == DXGI_ERROR_DEVICE_RESET) return lose(); if (ui.again) dirty = true;
}

// ------------------------------------------------------------------ открытие
u64 App::stampOf(const WStr& d) { u64 h = 1469598103934665603ull; for (auto& f : listDir(d)) { for (wchar_t c : f.name) h = (h ^ c) * 1099511628211ull; h = (h ^ f.time) * 1099511628211ull; h = (h ^ f.size) * 1099511628211ull; } return h; }
void App::scan() {      // соседние папки со сборками
    list.clear(); auto L0 = listDir(lib); auto key = [](const WStr& s) { WStr r; for (size_t i = 0; i < s.size();) { if (iswdigit(s[i])) { size_t j = i; while (j < s.size() && iswdigit(s[j])) j++; r += WStr(j - i < 9 ? 9 - (j - i) : 0, L'0') + s.substr(i, j - i); i = j; } else r += towlower(s[i++]); } return r; }; std::sort(L0.begin(), L0.end(), [&](auto& a, auto& b) { return key(a.name) > key(b.name); });
    for (auto& d : L0) { if (!d.dir) continue; if (!Build::looksLike(lib + L"\\" + d.name)) continue; list.push_back({utf8(lib + L"\\" + d.name), utf8(d.name)}); if (list.size() > 400) break; }
}
void App::load(Slot& s, const WStr& path, bool stock, const Str& want, bool keep) {
    s.path = path; s.stock = stock; int gen = ++s.gen; bool first = &s == &A; if (!keep && first) { rep.reset(); hit.reset(); S.hasSel = false; selItem.clear(); } auto prof = first ? nullptr : A.some() ? A.scene->b->prof : nullptr; Str c = first ? want : car(); say(Str(L("загружаю ", "loading ")) + utf8(stock ? L"stock" : baseName(path))); if (first && stock && c.empty()) c = car(); if (stock && !prof && A.some() && A.scene->b->car == c) prof = A.scene->b->prof;
    bg.add([=, this, &s]() -> std::function<void()> {
        Str err; std::shared_ptr<Build> b, st; u64 stamp = stock ? 0 : stampOf(path);
        try {
            auto pr = prof; if (stock) { if (!pr) { pr = std::make_shared<Profile>(); pr->read(c); } b = stockFor(c, pr); if (!b) throw Bad(Str(L("родных файлов нет в папке ", "no stock files in ")) + utf8(g_set.stock)); st = b; stock_.reset(); }
            else { b = Build::open(path, c, pr); st = stockFor(b->car, b->prof); b->prepare(st.get()); }
        } catch (std::exception& e) { err = e.what(); }
        return [=, has = st != nullptr, st = nullptr, this, &s] {
            if (gen != s.gen) return; if (!err.empty()) { say(Str(L("Не открылось: ", "Cannot open: ")) + err, col::error); if (!s.scene) { s.path.clear(); s.stock = false; } s.stamp = stamp; return; }
            s.scene = std::make_shared<Scene>(gpu, b); hasStock = has; s.stamp = stamp; status.clear(); dirty = true; if (first) { if (S.variant.empty() || std::none_of(b->prof->variants.begin(), b->prof->variants.end(), [&](auto& v) { return v.key == S.variant; })) S.variant = b->prof->variants.empty() ? "" : b->prof->variants[0].key; if (S.level >= 0) { auto l = s.scene->levels(); if (std::find(l.begin(), l.end(), S.level) == l.end()) S.level = -1; } check(); if (B.some() && B.scene->b->car != b->car) { B = {{}, false, nullptr, 0, B.gen + 1}; } SetWindowTextW(wnd, (wide(b->name) + L" - carviewVI").c_str()); } if (B.some()) diff();
        };
    });
}
void App::open(const WStr& p, const Str& c) { WStr f = fullPath(isFile(p) ? dirName(p) : p); while (f.size() > 3 && (f.back() == '\\' || f.back() == '/')) f.pop_back(); lib = dirName(f); scan(); Str me = utf8(f); if (std::none_of(list.begin(), list.end(), [&](auto& x) { return x.first == me; })) list.insert(list.begin(), {me, utf8(baseName(f))}); load(A, f, false, c, false); }
void App::check() {
    auto b = A.scene->b; int gen = A.gen; checking = true; bg.add([=, this]() -> std::function<void()> { if (gen != A.gen) return [] {}; auto st = b->stock ? b : stockFor(b->car, b->prof); b->decode(); if (st && st != b) st->decode(); auto r = std::make_shared<Report>(runChecks(*b, st.get())); b->drop(); st.reset(); letGo(); return [=, this] { if (gen == A.gen) { rep = r; checking = false; dirty = true; } }; });
}
void App::diff() {
    dif.reset(); int gen = ++diffGen; if (!A.some() || !B.some()) return; auto a = A.scene->b, b = B.scene->b; bg.add([=, this]() -> std::function<void()> { if (gen != diffGen) return [] {}; auto st = stockFor(a->car, a->prof); a->decode(); b->decode(); if (st) st->decode(); auto r = std::make_shared<DiffResult>(compareBuilds(*a, *b, st.get())); a->drop(); b->drop(); st.reset(); letGo(); return [=, this] { if (gen == diffGen) { dif = r; dirty = true; } }; });
}
void App::watch() { for (Slot* s : {&A, &B}) if (s->some() && !s->stock) { u64 t = stampOf(s->path); if (t && t != s->stamp) { static u64 seen[2]; u64& q = seen[s == &B]; if (q == t) load(*s, s->path, false, s->scene->b->car, true); q = t; } } }      // два одинаковых взгляда подряд: запись закончена

// ------------------------------------------------------------------ окно: верх, низ, картинка
void App::header() {
    float w = W / k; ui.fill({0, 0, w, 28}, col::bar); ui.line(0, 28.5f, w, 28.5f, col::line); float x = 4; auto lab = [&](const char* s) { float q = ui.width(s); ui.text({x, 0, q + 2, 28}, s, col::dim); x += q + 6; }; float sq = std::clamp((w - 760) / 420, .55f, 1.f);
    float bw = ui.width(L("Открыть…", "Open…")) + 14; if (ui.button({x, 3, bw, 22}, L("Открыть…", "Open…"))) { WStr p = dialog(true, wide(L("Папка сборки", "Build folder")).c_str()); if (!p.empty()) open(p); } x += bw + 6;
    lab(L("Сборка", "Build")); auto li = list; Str cur = A.stock ? "stock" : utf8(A.path); if (A.some() && hasStock) li.push_back({"stock", Str(L("родной ", "stock ")) + car()}); float cw = 130 * sq + 10; if (ui.combo({x, 4, cw, 20}, "a", li, cur)) { Str c = car(); load(A, cur == "stock" ? WStr() : wide(cur), cur == "stock", cur == "stock" ? c : "", false); } x += cw + 10;
    if (A.some()) {
        auto& sc = *A.scene; Vec<std::pair<Str, Str>> v; for (auto& q : sc.b->prof->variants) v.push_back({q.key, q.title + (q.unverified.empty() ? "" : " *")}); lab(L("Версия", "Version")); cw = 120 * sq + 10; if (ui.combo({x, 4, cw, 20}, "variant", v, S.variant)) { S.on.clear(); S.off.clear(); dirty = true; } x += cw + 10;
        v = {{"-1", L("по расстоянию", "by distance")}}; for (int l : sc.levels()) v.push_back({fmt("%d", l), Scene::levelTitle(l)}); Str lv = fmt("%d", S.level); lab(L("Дальность", "Distance")); cw = 125 * sq + 10; if (ui.combo({x, 4, cw, 20}, "level", v, lv)) S.level = atoi(lv.c_str()); x += cw + 10;
        v = {{"0", L("как есть", "as is")}, {"1", L("по костям", "by bone")}, {"2", L("по материалам", "by material")}, {"3", L("по панелям", "by panel")}}; Str md = fmt("%d", S.mode); lab(L("Вид", "View")); cw = 105 * sq + 10; if (ui.combo({x, 4, cw, 20}, "mode", v, md)) S.mode = atoi(md.c_str()); x += cw + 10;
        for (auto [t, p] : {std::pair(L("сетка", "wireframe"), &S.wire), std::pair(L("ночь", "night"), &S.night)}) { float q = ui.width(t) + 20; ui.check({x, 0, q, 28}, t, *p); x += q + 8; }
        // правая часть
        float r = w - 34; bool cmpOn = B.some(); float cm = cmpOn ? 118 * sq + 10 : 0; Vec<std::pair<Str, Str>> o{{"", L("не сравнивать", "nothing")}}; if (hasStock) o.push_back({"stock", Str(L("родной ", "stock ")) + car()}); o.insert(o.end(), list.begin(), list.end()); if (cmpOn) { r -= cm; if (ui.combo({r, 4, cm - 6, 20}, "cmp", {{"side", L("рядом", "side by side")}, {"over", L("наложением (пробел)", "overlay (space)")}}, cmp)) dirty = true; }
        float bq = 120 * sq + 10; r -= bq + 4; Str bv = B.stock ? "stock" : utf8(B.path); if (r > x + 70) { float lw = ui.width(L("Сравнить с", "Compare with")); if (r - lw - 6 > x) ui.text({r - lw - 6, 0, lw + 2, 28}, L("Сравнить с", "Compare with"), col::dim); } if (ui.combo({r, 4, bq, 20}, "b", o, bv)) { if (bv.empty()) { B = {{}, false, nullptr, 0, B.gen + 1}; dif.reset(); diffGen++; showB = false; } else load(B, bv == "stock" ? WStr() : wide(bv), bv == "stock", "", false); }
    }
    if (ui.button({w - 30, 3, 26, 22}, g_ru ? "EN" : "RU")) rename(!g_ru);
}
void App::footer() {
    float w = W / k, y = H / k - 27; ui.fill({0, y, w, 27}, col::bar); ui.line(0, y + .5f, w, y + .5f, col::line); if (!A.some()) return; auto& c = A.scene->b->prof->cams; float x = 4, right = w - 330; int i = 0; bool tight = w < 1420;
    for (auto& q : c) { i++; Str t = tight ? fmt("%d", i) : q.title; float bw = ui.width(t) + 12; if (x + bw > w - 640 && !tight) break; R b{x, y + 3, bw, 21}; if (ui.button(b, t)) setCam(q.c, q.fov); if (ui.hover(b)) ui.tip(q.title + fmt(L(", клавиша %d", ", key %d"), i)); x += bw; } x += 8;
    float q = ui.width(L("Камера", "Camera")); ui.text({x, y, q + 2, 27}, L("Камера", "Camera"), col::dim); x += q + 6; R e{x, y + 4, 262, 19}; if (ui.hover(e)) ui.tip(L("x,y,z,tx,ty,tz: где камера и куда смотрит, метры", "x,y,z,tx,ty,tz: camera place and target, metres")); if (ui.edit(e, "cam", camText)) { Cam6 v; if (parseCam(utf8(camText), v)) setCam(v, S.fov); else say(L("Камера: нужны шесть чисел через запятую", "Camera: six numbers separated by commas")); } x += 268;
    q = ui.width(L("угол", "fov")); ui.text({x, y, q + 2, 27}, L("угол", "fov"), col::dim); x += q + 6; if (ui.edit({x, y + 4, 44, 19}, "fov", fovText)) { double f = _wtof(fovText.c_str()); if (f > 0) setCam(S.cam, f); } x += 54; (void)right;
    int l = A.scene->levelOf(S); auto& p = *A.scene->b->prof; Str t = fmt(L("%.1f м · ", "%.1f m · "), len({S.cam[0], S.cam[1], S.cam[2]})) + Scene::levelTitle(l); t += S.level >= 0 ? L(" (вручную)", " (manual)") : l == 0 ? fmt(L(" (порог %g м по наблюдению)", " (limit %g m, observed)"), p.nearTo) : l == 5 || l == 8 ? fmt(L(" (порог дальней неизвестен, условно %g м)", " (far limit unknown, assumed %g m)"), p.farFrom) : ""; ui.text({x, y, w - x - 6, 27}, t, col::dim);
}
void App::overlay() {
    if (!A.some()) { if (!status.empty()) { ui.text({stage.x, stage.y + stage.h / 2 + 46, stage.w, 20}, status, statusCol, Ui::Normal, true); } float y = stage.y + stage.h / 2 - 40; ui.text({stage.x, y, stage.w, 20}, L("Перетащи сюда папку сборки с файлами .zft", "Drop a build folder with .zft files here"), col::text, Ui::Bold, true); ui.text({stage.x, y + 20, stage.w, 20}, L("Программа только читает файлы и ничего в них не меняет", "The program only reads the files and never changes them"), col::dim, Ui::Normal, true); R b{stage.x + stage.w / 2 - 65, y + 50, 130, 26}; ui.frame(b, col::field); if (ui.button(b, L("Выбрать папку…", "Choose a folder…"))) { WStr p = dialog(true, wide(L("Папка сборки", "Build folder")).c_str()); if (!p.empty()) open(p); } return; }
    dc->PushAxisAlignedClip({stage.x, stage.y, stage.x + stage.w, stage.y + stage.h}, D2D1_ANTIALIAS_MODE_ALIASED);
    if (photoBmp) { auto z = photoBmp->GetSize(); if (photoOver || B.some()) { float w = stage.h * z.width / z.height; dc->DrawBitmap(photoBmp.Get(), D2D1_RECT_F{stage.x + (stage.w - w) / 2, stage.y, stage.x + (stage.w + w) / 2, stage.y + stage.h}, float(alpha), D2D1_INTERPOLATION_MODE_LINEAR); } else { R b = photoBox(); float x = stage.x + (stage.w / 2 - b.w) / 2, y = stage.y + (stage.h - b.h) / 2; dc->DrawBitmap(photoBmp.Get(), D2D1_RECT_F{x, y, x + b.w, y + b.h}, 1, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); } }
    auto sh = [&](float x, float y, const Str& s) { ui.text({x + 1, y + 1, stage.w, 18}, s, 0); ui.text({x, y, stage.w, 18}, s, col::bright); }; bool side = B.some() && cmp == "side"; sh(stage.x + 8, stage.y + 5, B.some() && !side && showB ? B.scene->b->name : A.scene->b->name); if (side) sh(stage.x + stage.w / 2 + 8, stage.y + 5, B.scene->b->name); if (!status.empty()) { ui.text({stage.x + 9, stage.y + 24, stage.w - 16, 18}, status, 0); ui.text({stage.x + 8, stage.y + 23, stage.w - 16, 18}, status, statusCol); }
    auto& v = A.scene->variant(S); Vec<Str> n; if (!v.unverified.empty()) n.push_back(Str(L("Непроверенное: ", "Not verified: ")) + join(v.unverified, "; ")); if (A.scene->showsUnknown(S)) n.push_back(L("Клетка: рисунок цифр и надписей подставляет игра, в сборке его нет", "Checkers: the game supplies digits and lettering, the build has no picture")); if (v.livery == 2 || (v.livery && !v.mask.empty() && !isFile(g_set.livery + L"\\" + wide(v.mask) + L".png"))) n.push_back(L("Клетка на кузове: рисунок ливреи не найден", "Checkers on the body: the livery picture was not found")); if (S.lights.count("tail") && !S.lights.count("head")) n.push_back(L("Габариты горят только при включённых фарах", "Tail lights need the headlights on"));
    if (!n.empty()) { Str t = join(n, ". "); float h = ui.wrap(0, 0, stage.w - 16, t, 0, Ui::Normal, false); ui.wrap(stage.x + 9, stage.y + stage.h - h - 4, stage.w - 16, t, 0); ui.wrap(stage.x + 8, stage.y + stage.h - h - 5, stage.w - 16, t, 0xb9bdc5); }
    if (hit) {
        auto& q = *hit; const Str rows[][2] = {{L("файл", "file"), q.file}, {L("деталь", "part"), q.part.empty() ? L("кузов", "body") : q.part}, {L("кость", "bone"), q.bone}, {L("материал", "material"), fmt("%d (%08x), ", q.shader, q.hash) + q.kind}, {L("часть", "mesh"), fmt("%d.%d", q.model, q.index)}, {L("панель", "panel"), fmt("%d", q.panelNo) + (q.panel.empty() ? "" : ", " + q.panel)}, {L("уровень", "level"), Scene::levelTitle(A.scene->levelOf(S))}, {L("картинка", "texture"), q.tex}, {L("место", "place"), fmt("%.3f, %.3f, %.3f", q.at.x, q.at.y, q.at.z)}};
        float w = 0; for (auto& r : rows) w = std::max(w, ui.width(r[1], Ui::Mono)); w = std::min(w + 84, stage.w - 16); R b{stage.x + stage.w - w - 8, stage.y + 6, w, 9 * 15 + 12}; ui.fill(b, 0x101114); ui.frame(b, col::field); float y = b.y + 6; for (auto& r : rows) { ui.text({b.x + 8, y, 64, 15}, r[0], col::dim, Ui::Mono); ui.text({b.x + 74, y, w - 80, 15}, r[1], col::bright, Ui::Mono); y += 15; }
    }
    dc->PopAxisAlignedClip();
}
R App::photoBox() const { float w = stage.w / 2, h = stage.h, a = w / h; if (photoBmp) { auto z = photoBmp->GetSize(); a = z.width / z.height; } w = std::min(w, h * a); return {0, 0, w, w / a}; }

// ------------------------------------------------------------------ правая панель
void App::side() {
    float x = W / k - 330, y = 29, h = stage.h; ui.fill({x, y, 330, h}, col::side); ui.line(x + .5f, y, x + .5f, y + h, col::line); static const char* key[] = {"report", "parts", "move", "shot", "diff"}; const char* nm[] = {L("Отчёт", "Report"), L("Детали", "Parts"), L("Свет и ход", "Lights, motion"), L("Снимок", "Photo"), L("Разница", "Changes")}; const float tw[] = {62, 60, 92, 58, 57};
    float tx = x + 1; for (int i = 0; i < 5; i++) { R r{tx, y, tw[i], 27}; if (ui.button(r, nm[i], tab == key[i])) { tab = key[i]; if (tab == "shot") listShots(); dirty = true; } if (tab == key[i]) ui.fill({tx, y + 25, tw[i], 2}, col::accent); tx += tw[i]; } ui.line(x, y + 27.5f, x + 330, y + 27.5f, col::line);
    R r{x + 1, y + 28, 329, h - 28}; if (!A.some()) return; float o = ui.scrollBegin(r, tab); R in{r.x, r.y - o, r.w, r.h}; if (tab == "report") tabReport(in); else if (tab == "parts") tabParts(in); else if (tab == "move") tabMove(in); else if (tab == "shot") tabShot(in); else tabDiff(in);
}
void App::tabReport(R r) {
    float x = r.x, y = r.y, w = r.w - 8; auto head = [&](const Str& s) { y += 8; ui.text({x + 10, y, w - 20, 18}, s, col::bright, Ui::Bold); y += 22; }; auto note = [&](const Str& s, u32 c = col::dim) { y += ui.wrap(x + 10, y, w - 20, s, c) + 5; };
    y += 6; if (!rep) { note(checking ? L("Проверяю…", "Checking…") : L("Отчёта нет", "No report")); ui.scrollEnd(y - r.y); return; } note(rep->name + fmt(L(": ошибок %d, подозрений %d", ": errors %d, suspicions %d"), rep->errors, rep->suspicions) + (checking ? L(" · проверяю заново…", " · checking again…") : ""), col::text);
    for (auto& s : rep->notes) { note(s, col::warn); Str t = L("Указать папку с родными файлами…", "Choose the folder with stock files…"); float bw = ui.width(t) + 16; R b{x + 10, y, bw, 22}; ui.frame(b, col::field); if (ui.button(b, t)) { chooseStock(); } y += 28; } ui.line(x, y + .5f, x + r.w, y + .5f, 0x202227); y += 1;
    int n = 0; for (auto& i : rep->items) {
        Str gr = groupName(i.group), a = gr + ": " + i.what, v = valueText(i), b = Str(sevName(i.sev)) + (i.where.empty() ? "" : " · " + i.where) + (v.empty() ? "" : " · " + v), id = i.code + i.where; int bl = (int)wide(gr).size() + 1; float h1 = ui.wrap(0, 0, w - 22, a, 0, Ui::Normal, false, bl), h2 = ui.wrap(0, 0, w - 22, b, 0, Ui::Normal, false); R q{x, y, r.w, h1 + h2 + 11}; bool hv = ui.hover(q); if (hv || id == selItem) ui.fill(q, id == selItem ? 0x1c2129 : 0x191a1e); ui.fill({x, y, 3, q.h}, i.sev == Sev::Error ? col::error : i.sev == Sev::Suspicion ? col::warn : col::accent); ui.wrap(x + 11, y + 5, w - 22, a, col::text, Ui::Normal, true, bl); ui.wrap(x + 11, y + 5 + h1, w - 22, b, col::dim); y += q.h; ui.line(x, y - .5f, x + r.w, y - .5f, col::row);
        if (hv && ui.pressed) { selItem = id; goItem(i); } n++;
    }
    if (!n) { y += 6; note(L("Замечаний нет.", "Nothing found.")); } head(L("Проверить в игре одним запуском", "Check in game in one run")); int c = 0; for (auto& p : inGamePlan()) note(fmt("%d. ", ++c) + p, col::text); y += 6;
    Str t = L("Сохранить отчёт в JSON…", "Save the report as JSON…"); float bw = ui.width(t) + 16; R b{x + 10, y, bw, 22}; ui.frame(b, col::field); if (ui.button(b, t)) { wchar_t f[1024]; wcscpy_s(f, wide(rep->name + ".json").c_str()); OPENFILENAMEW o{sizeof o}; o.hwndOwner = wnd; o.lpstrFile = f; o.nMaxFile = 1024; o.lpstrFilter = L"JSON\0*.json\0"; o.lpstrDefExt = L"json"; o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR; if (GetSaveFileNameW(&o)) { Str s = rep->json().dump(1); say(writeFile(f, s.data(), s.size()) ? L("Отчёт сохранён", "Report saved") : L("Файл не записан", "The file was not written")); } } y += 32; ui.scrollEnd(y - r.y);
}
void App::tabParts(R r) {
    auto& sc = *A.scene; auto& v = sc.variant(S); float x = r.x, y = r.y + 6, w = r.w - 8; y += ui.wrap(x + 10, y, w - 20, fmt(L("Набор версии «%s». Галочка меняет только показ.", "Parts of \"%s\". A tick changes only the picture."), v.title.c_str()), col::dim) + 8; auto from = [&](const Str& p) -> Str { for (auto& q : v.parts) if (q == p) return L("по записям игры", "from game records"); for (auto& [q, c] : v.chance) if (q == p) return fmt(L("случайно, %d%%", "by chance, %d%%"), c); for (auto& q : v.manual) if (q == p) return L("вручную, непроверенное", "by hand, not verified"); return ""; }; auto cut = [&](const Str& p) { return starts(p, car() + "_") ? p.substr(car().size() + 1) : p; }; auto P = sc.b->parts();
    if (P.empty()) y += ui.wrap(x + 10, y, w - 20, L("Отдельных деталей в папке нет", "No separate parts in the folder"), col::dim) + 6;
    for (auto& p : P) { bool on = sc.partOn(S, p), was = on; auto br = sc.brokenParts.find(p); Str n = br != sc.brokenParts.end() ? L("файл не читается", "cannot be read") : from(p); float nw = n.empty() ? 0 : std::min(130.f, ui.width(n) + 4); R q{x + 10, y, w - 24 - nw, 20}; ui.check(q, cut(p), on); if (ui.hover(q)) ui.tip(p + L("\nкость ", "\nbone ") + sc.b->attachBone(p)); if (nw) ui.text({x + w - 12 - nw, y, nw, 20}, n, br != sc.brokenParts.end() ? col::error : 0x7a7e86); if (on != was) { S.on.erase(p); S.off.erase(p); if (on != sc.partOn(S, p)) (on ? S.on : S.off).insert(p); dirty = true; } y += 20; }
    Vec<Str> miss; auto gone = [&](const Str& p) { if (p != "*" && std::find(P.begin(), P.end(), p) == P.end()) miss.push_back(p); }; for (auto& p : v.parts) gone(p); for (auto& p : v.chance) gone(p.first); for (auto& p : v.manual) gone(p); if (!miss.empty()) { y += 8; ui.text({x + 10, y, w - 20, 18}, L("Ставит игра, в сборке файла нет", "Set by the game, not in the build"), col::bright, Ui::Bold); y += 20; for (auto& p : miss) { ui.text({x + 10, y, w - 20, 18}, cut(p) + " · " + from(p), 0x7a7e86); y += 18; } }
    y += 8; y += ui.wrap(x + 10, y, w - 20, L("Колёса, световая балка, антенны и прожектор лежат в файлах игры. Колёса показаны контуром условного размера, мигалки бруском.", "Wheels, the light bar, aerials and the spotlight live in the game files. Wheels are outlines of an assumed size, siren modules are plain boxes."), 0x7a7e86) + 8; ui.scrollEnd(y - r.y);
}
void App::tabMove(R r) {
    auto& pr = *A.scene->b->prof; float x = r.x, y = r.y + 6, w = r.w - 8; auto head = [&](const char* s) { ui.text({x + 10, y, w, 18}, s, col::bright, Ui::Bold); y += 22; }; head(L("Свет", "Lights"));
    for (auto& l : pr.lamps) { bool on = S.lights.count(l.key) != 0, was = on; R q{x + 10, y, w - 20, 20}; ui.check(q, l.title, on); if (!l.note.empty() && ui.hover(q)) ui.tip(l.note); if (on != was) { if (on) S.lights.insert(l.key); else S.lights.erase(l.key); dirty = true; } y += 20; } ui.check({x + 10, y, w - 20, 20}, L("Показать все точки света", "Show all light points"), S.points); y += 24; y += ui.wrap(x + 10, y, w - 20, L("Тёмное место на горящей лампе: рядом нет точки света.", "A dark spot on a lit lamp: no light point near it."), 0x7a7e86) + 10; head(L("Движение", "Motion"));
    for (auto& m : pr.movers) { bool any = false; for (auto& n : m.bones) if (auto* b = A.scene->b->body(Near)) any |= b->bone(n) >= 0; if (!any && A.scene->b->body(Near)) continue; double v = S.mov.count(m.key) ? S.mov[m.key] : 0; ui.text({x + 10, y, w - 160, 20}, m.title); if (ui.slider({x + w - 145, y, 135, 20}, m.key, v, m.lo < 0 && m.hi > 0 ? -1 : 0, 1)) { S.mov[m.key] = v; dirty = true; } y += 20; }
    ui.text({x + 10, y, w - 160, 20}, L("Вращение колёс", "Wheel spin")); if (ui.slider({x + w - 145, y, 135, 20}, "spin", S.spin, 0, 360)) dirty = true; y += 26; if (ui.button({x + 6, y, 90, 22}, L("Закрыть всё", "Close all"))) { S.mov.clear(); S.spin = 0; dirty = true; } y += 28; y += ui.wrap(x + 10, y, w - 20, L("Углы открытия условные: в файлах модели их нет.", "Opening angles are assumed: the model files do not hold them."), 0x7a7e86) + 8; ui.scrollEnd(y - r.y);
}
void App::tabShot(R r) {
    float x = r.x, y = r.y + 6, w = r.w - 8; y += ui.wrap(x + 10, y, w - 20, L("Снимок из игры или фото рядом с машиной или поверх неё", "A game screenshot or a photo beside the car or over it"), col::dim) + 6; Vec<std::pair<Str, Str>> o{{"", L("без снимка", "no photo")}}; o.insert(o.end(), shots.begin(), shots.end()); Str cur = utf8(photo); if (!cur.empty() && std::none_of(o.begin(), o.end(), [&](auto& q) { return q.first == cur; })) o.push_back({cur, utf8(baseName(photo))});
    if (ui.combo({x + 10, y, w - 22, 21}, "photo", o, cur)) loadPhoto(wide(cur), true); y += 27; auto btn = [&](const char* t) { float q = ui.width(t) + 16; R b{x + 10, y, q, 22}; ui.frame(b, col::field); bool c = ui.button(b, t); y += 28; return c; }; if (btn(L("Выбрать файл…", "Choose a file…"))) { WStr p = dialog(false, wide(L("Снимок", "Photo")).c_str()); if (!p.empty()) loadPhoto(p, true); }
    if (photoBmp) { Str m = photoOver ? "over" : "side"; ui.text({x + 10, y, 100, 21}, L("Показать", "Show")); if (ui.combo({x + w - 145, y, 133, 21}, "pmode", {{"over", L("поверх", "over the car")}, {"side", L("рядом", "side by side")}}, m)) { photoOver = m == "over"; dirty = true; } y += 26; ui.text({x + 10, y, 100, 20}, L("Прозрачность", "Opacity")); if (ui.slider({x + w - 145, y, 135, 20}, "alpha", alpha, 0, 1)) dirty = true; y += 28; if (btn(L("Записать эту камеру рядом со снимком", "Save this camera next to the photo"))) saveCam(); }
    y += 4; y += ui.wrap(x + 10, y, w - 20, L("Угол обзора вертикальный, как в игре. Если камера снимка не записана, подбери её мышью и запиши.", "The field of view is vertical, as in the game. If the photo has no saved camera, find it with the mouse and save it."), 0x7a7e86) + 12; if (btn(L("Сохранить этот вид в PNG…", "Save this view as PNG…"))) savePicture(); ui.scrollEnd(y - r.y);
}
void App::tabDiff(R r) {
    float x = r.x, y = r.y + 6, w = r.w - 8; if (!B.some()) y += ui.wrap(x + 10, y, w - 20, L("Выбери вторую сборку в поле «Сравнить с».", "Choose a second build in \"Compare with\"."), col::dim); else if (!dif) y += ui.wrap(x + 10, y, w - 20, L("Сравниваю…", "Comparing…"), col::dim); else { size_t a = 0; float top = 57, bot = stage.y + stage.h; while (a < dif->text.size()) { size_t b = dif->text.find('\n', a); if (b == Str::npos) b = dif->text.size(); Str s = dif->text.substr(a, b - a); a = b + 1; bool h = !s.empty() && s[0] != ' '; if (s.empty()) { y += 8; continue; } if (y > bot + 4000) { y += 15; continue; } float q = ui.wrap(0, 0, w - 20, s, 0, h ? Ui::Bold : Ui::Mono, false); if (y + q > top && y < bot) ui.wrap(x + 10, y, w - 20, s, h ? col::bright : col::text, h ? Ui::Bold : Ui::Mono); y += q + 1; } } ui.scrollEnd(y - r.y + 8);
}

// ------------------------------------------------------------------ действия
void App::syncCam() { if (ui.typing()) return; WStr c; for (int i = 0; i < 6; i++) { Str s = fmt("%.3f", S.cam[i]); while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); if (s == "-0") s = "0"; c += (i ? L"," : L"") + wide(s); } camText = c; fovText = wide(num(S.fov)); }
void App::goItem(const Item& i) {
    if (i.level >= 0) S.level = i.level * 4 + i.lod; Str st = i.file; for (auto* s : {"_hi", "_mid"}) if (ends(st, s)) st.resize(st.size() - strlen(s)); auto P = A.scene->b->parts(); if (std::find(P.begin(), P.end(), st) != P.end()) { S.on.insert(st); S.off.erase(st); } if (starts(i.code, "light")) S.points = true; if (starts(i.code, "paint")) S.mode = 3; dirty = true; if (!i.hasAt) return;
    V3 p = i.at, d = p.z > .85 ? V3{p.x < 0 ? -.8 : .8, -.45, .5} : std::abs(p.y) > 1.6 ? V3{p.x * .5, p.y < 0 ? -1. : 1., .22} : V3{p.x < 0 ? -1. : 1., -.15, .22}, e = p + norm(d) * 2; S.cam = {e.x, e.y, e.z, p.x, p.y, p.z}; S.fov = 32; S.hasSel = true; S.sel = p;
}
void App::pickAt(float x, float y) {
    float w = stage.w, h = stage.h; x -= stage.x; y -= stage.y; Slot* s = &A; if (!B.some() && photoBmp && !photoOver) { R b = photoBox(); x -= w / 2 + (w / 2 - b.w) / 2; y -= (h - b.h) / 2; w = b.w; h = b.h; if (x < 0 || y < 0 || x > w || y > h) return; } if (B.some()) { if (cmp == "side") { w /= 2; if (x > w) { x -= w; s = &B; } } else if (showB) s = &B; }
    tidy = true; auto q = std::make_shared<Hit>(); if (s->scene->pick(S, x / w * 2 - 1, 1 - y / h * 2, w / h, *q)) { hit = q; S.hasSel = true; S.sel = q->at; } else { hit.reset(); S.hasSel = false; } dirty = true;
}
WStr App::dialog(bool folder, const wchar_t* title) {
    ComPtr<IFileOpenDialog> d; WStr r; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return r; d->SetTitle(title); DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST)); if (!folder) { COMDLG_FILTERSPEC f[] = {{L"PNG, JPG, BMP, WEBP", L"*.png;*.jpg;*.jpeg;*.bmp;*.webp"}}; d->SetFileTypes(1, f); }
    if (FAILED(d->Show(wnd))) return r; ComPtr<IShellItem> i; PWSTR p; if (SUCCEEDED(d->GetResult(&i)) && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { r = p; CoTaskMemFree(p); } return r;
}
void App::chooseStock() { WStr p = dialog(true, wide(L("Папка с родными файлами машины", "Folder with the car's stock files")).c_str()); if (p.empty()) return; bg.add([p]() -> std::function<void()> { g_set.stock = p; return [] {}; }); g_set.j.set("stock", utf8(p)); remember(); if (A.some()) load(A, A.path, A.stock, car(), true); }
void App::listShots() { shots.clear(); auto L0 = listDir(g_set.shots); std::set<WStr> cams; for (auto& f : L0) if (ends(utf8(f.name), ".cam.json")) cams.insert(f.name.substr(0, f.name.size() - 9)); for (auto& f : L0) { Str n = lower(utf8(f.name)); if (f.dir || !(ends(n, ".png") || ends(n, ".jpg") || ends(n, ".jpeg") || ends(n, ".bmp"))) continue; shots.push_back({utf8(g_set.shots + L"\\" + f.name), utf8(f.name) + (cams.count(f.name) ? L(" · камера есть", " · camera saved") : "")}); } }
void App::loadPhoto(const WStr& p, bool cam) {
    photo = p; photoBmp.Reset(); dirty = true; if (p.empty()) return; Image im; if (!loadImage(p, im, 2560)) { say(L("Снимок не читается", "The photo cannot be read"), col::error); photo.clear(); return; } for (size_t i = 0; i < im.px.size(); i += 4) { std::swap(im.px[i], im.px[i + 2]); im.px[i + 3] = 255; } D2D1_BITMAP_PROPERTIES b{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96}; dc->CreateBitmap({(UINT)im.w, (UINT)im.h}, im.px.data(), im.w * 4, &b, &photoBmp);
    Json j; Cam6 c; if (cam && Json::load(p + L".cam.json", j) && parseCam(j["cam"].str(), c)) { setCam(c, j["fov"].num(35)); Str v = j["variant"].str(); if (A.some()) for (auto& x : A.scene->b->prof->variants) if (x.key == v) S.variant = v; }
}
void App::saveCam() { Json j = Json::dict(); Str c; for (int i = 0; i < 6; i++) c += (i ? "," : "") + fmt("%.4f", S.cam[i]); j.set("cam", c); j.set("fov", std::round(S.fov * 100) / 100); j.set("variant", S.variant); Str s = j.dump(1); say(writeFile(photo + L".cam.json", s.data(), s.size()) ? L("Камера записана рядом со снимком", "The camera was saved next to the photo") : L("Файл камеры не записан", "The camera file was not written")); listShots(); }
void App::savePicture() { wchar_t f[1024]; wcscpy_s(f, (wide(A.scene->b->name) + L".png").c_str()); OPENFILENAMEW o{sizeof o}; o.hwndOwner = wnd; o.lpstrFile = f; o.nMaxFile = 1024; o.lpstrFilter = L"PNG\0*.png\0"; o.lpstrDefExt = L"png"; o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR; if (!GetSaveFileNameW(&o)) return; Image im; bool ok = renderImage(gpu, *A.scene, S, int(stage.w * k), int(stage.h * k), im) && savePng(f, im); say(ok ? L("Картинка сохранена", "Picture saved") : L("Картинка не сохранена", "The picture was not saved")); }
void App::rename(bool ru) { g_ru = ru; g_set.j.set("language", ru ? "ru" : "en"); if (A.some()) { load(A, A.path, A.stock, car(), true); } if (B.some()) { WStr p = B.path; bool s = B.stock; load(B, p, s, "", true); } dirty = true; }
void App::remember() {
    Json v = Json::dict(); v.set("open", utf8(A.path)); v.set("variant", S.variant); v.set("level", S.level); v.set("mode", S.mode); v.set("wire", S.wire); v.set("night", S.night); v.set("points", S.points); v.set("lights", Json::list(Vec<Str>(S.lights.begin(), S.lights.end()))); v.set("cam", Json::list(Vec<double>(S.cam.begin(), S.cam.end()))); v.set("fov", S.fov); v.set("tab", tab); v.set("compare", cmp);
    WINDOWPLACEMENT p{sizeof p}; GetWindowPlacement(wnd, &p); auto& r = p.rcNormalPosition; v.set("window", Json::list(Vec<int>{(int)r.left, (int)r.top, (int)r.right, (int)r.bottom, p.showCmd == SW_SHOWMAXIMIZED})); g_set.j.set("view", v); g_set.save();
}
void App::restore() { auto& v = g_set.j["view"]; if (!v) return; S.variant = v["variant"].str(); S.level = (int)v["level"].num(-1); S.mode = std::clamp((int)v["mode"].num(), 0, 3); S.wire = v["wire"].flag(); S.night = v["night"].flag(); S.points = v["points"].flag(); for (auto& l : v["lights"].texts()) S.lights.insert(l); if (v["cam"].size() == 6) for (int i = 0; i < 6; i++) S.cam[i] = v["cam"][i].num(); if (len(V3{S.cam[0] - S.cam[3], S.cam[1] - S.cam[4], S.cam[2] - S.cam[5]}) < .01) S.cam = {4.2, 5.2, 1.7, 0, .2, .35}; S.fov = std::clamp(v["fov"].num(35), 1., 150.); tab = v["tab"].str("report"); cmp = v["compare"].str("side"); if (tab == "shot") listShots(); }

// ------------------------------------------------------------------ сообщения
LRESULT App::msg(HWND w, UINT m, WPARAM a, LPARAM b) {
    auto mouse = [&] { ui.mx = GET_X_LPARAM(b) / k; ui.my = GET_Y_LPARAM(b) / k; };
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT p; BeginPaint(w, &p); EndPaint(w, &p); dirty = true; return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: sleeping = a == SIZE_MINIMIZED; if (sleeping) { ComPtr<IDXGIDevice3> d; if (swap && SUCCEEDED(gpu.dev.As(&d))) { gpu.ctx->ClearState(); d->Trim(); } } else if (swap) { dirty = true; paint(); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)b)->ptMinTrackSize = {LONG(900 * k), LONG(520 * k)}; return 0;
    case WM_DPICHANGED: { k = HIWORD(a) / 96.f * zoom(); auto* r = (RECT*)b; SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); dirty = true; return 0; }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: mouse(); SetCapture(w); ui.shift = GetKeyState(VK_SHIFT) < 0; if (m == WM_LBUTTONDOWN) { ui.down = ui.pressed = true; } if (stage.in(ui.mx, ui.my) && A.some() && !ui.busy()) { dragging = true; dragBtn = m == WM_LBUTTONDOWN ? 0 : 2; dx0 = ui.mx; dy0 = ui.my; moved = 0; } dirty = true; return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: mouse(); if (dragging && dragBtn == 0 && moved < 4 && m == WM_LBUTTONUP && !ui.busy()) pickAt(ui.mx, ui.my); dragging = false; ReleaseCapture(); if (m == WM_LBUTTONUP) { ui.down = false; ui.released = true; } dirty = true; return 0;
    case WM_CAPTURECHANGED: dragging = false; ui.down = false; ui.released = true; dirty = true; return 0;
    case WM_MOUSEMOVE: {
        mouse(); if (!dragging) { static bool over = false; bool in = stage.in(ui.mx, ui.my) && !ui.busy() && !ui.down; if (!in || !over) dirty = true; over = in; TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, w}; TrackMouseEvent(&t); return 0; } float dx = ui.mx - dx0, dy = ui.my - dy0; dx0 = ui.mx; dy0 = ui.my; moved += std::abs(dx) + std::abs(dy); if (moved < 4) return 0;
        Basis c = basis(S.cam); V3 t{S.cam[3], S.cam[4], S.cam[5]}, v = c.e - t; double r = len(v); if (dragBtn == 2 || GetKeyState(VK_SHIFT) < 0) { double q = 2 * r * tan(S.fov * 3.14159265358979 / 360) / stage.h; V3 s = c.r * (-dx * q) + c.u * (dy * q); c.e += s; t += s; } else { double az = atan2(v.y, v.x) - dx * .006, el = std::clamp(asin(std::clamp(v.z / r, -1., 1.)) + dy * .006, -1.5, 1.5); c.e = t + V3{r * cos(el) * cos(az), r * cos(el) * sin(az), r * sin(el)}; } S.cam = {c.e.x, c.e.y, c.e.z, t.x, t.y, t.z}; dirty = true; return 0; }
    case WM_MOUSELEAVE: if (!ui.down) { ui.mx = ui.my = -1; dirty = true; } return 0;
    case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)}; ScreenToClient(w, &p); ui.mx = p.x / k; ui.my = p.y / k; double d = GET_WHEEL_DELTA_WPARAM(a) / 120.; if (stage.in(ui.mx, ui.my) && !ui.busy()) { V3 e{S.cam[0], S.cam[1], S.cam[2]}, t{S.cam[3], S.cam[4], S.cam[5]}, v = e - t; double r = std::clamp(len(v) * exp(-d * .1), .15, 90.); e = t + norm(v) * r; S.cam[0] = e.x; S.cam[1] = e.y; S.cam[2] = e.z; } else ui.wheel += (float)d; dirty = true; return 0; }
    case WM_CHAR: if (ui.typing() && a >= 32) { ui.typed += (wchar_t)a; dirty = true; } return 0;
    case WM_KEYDOWN: ui.ctrl = GetKeyState(VK_CONTROL) < 0; ui.shift = GetKeyState(VK_SHIFT) < 0; ui.keys.push_back((int)a); dirty = true; if (ui.typing() || ui.busy()) return 0;
        if (ui.ctrl && a == 'O') { WStr p = dialog(true, wide(L("Папка сборки", "Build folder")).c_str()); if (!p.empty()) open(p); } else if (a == VK_F5 && A.some()) { if (!lib.empty()) scan(); load(A, A.path, A.stock, car(), true); } else if (a == VK_SPACE && B.some()) { if (cmp != "over") { cmp = "over"; showB = false; } showB = !showB; } else if (a >= '1' && a <= '9' && A.some() && !ui.ctrl) { auto& c = A.scene->b->prof->cams; if (size_t(a - '1') < c.size()) setCam(c[a - '1'].c, c[a - '1'].fov); } else if (a == VK_ESCAPE) { hit.reset(); S.hasSel = false; } return 0;
    case WM_DROPFILES: { wchar_t p[1024]; if (DragQueryFileW((HDROP)a, 0, p, 1024)) { Str n = lower(utf8(p)); if (ends(n, ".png") || ends(n, ".jpg") || ends(n, ".jpeg")) { if (A.some()) { loadPhoto(p, true); tab = "shot"; listShots(); } } else open(p); } DragFinish((HDROP)a); return 0; }
    case WM_TIMER: if (!sleeping) { if (a == 1) { watch(); int q = A.some() ? A.scene->levelOf(S) : -1; if (tidy || q != shown) { tidy = false; shown = q; trimHeap(); } } } return 0;
    case WM_ACTIVATE: dirty = true; return 0;
    case WM_APP: bg.drain(); dirty = true; return 0;
    case WM_CLOSE: remember(); DestroyWindow(w); return 0;
    case WM_ENDSESSION: if (a) remember(); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
int App::run(HINSTANCE inst, const WStr& first, int show) {
    WNDCLASSEXW c{sizeof c}; c.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT { if (!app) return DefWindowProcW(w, m, a, b); try { return app->msg(w, m, a, b); } catch (std::exception& e) { app->say(e.what(), col::error); return 0; } }; c.hInstance = inst; c.hCursor = LoadCursor(nullptr, IDC_ARROW); c.hIcon = c.hIconSm = LoadIconW(inst, MAKEINTRESOURCEW(1)); c.lpszClassName = L"carviewVI"; RegisterClassExW(&c); app = this; auto& q = g_set.j["view"]["window"]; int x = CW_USEDEFAULT, y = CW_USEDEFAULT, w = 1400, h = 860; k = GetDpiForSystem() / 96.f * zoom(); w = int(w * k); h = int(h * k);
    if (q.size() == 5) { RECT r{(LONG)q[size_t(0)].num(), (LONG)q[1].num(), (LONG)q[2].num(), (LONG)q[3].num()}; if (r.right - r.left > 300 && MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) { x = r.left; y = r.top; w = r.right - r.left; h = r.bottom - r.top; if (q[4].num() && show == SW_SHOWDEFAULT) show = SW_SHOWMAXIMIZED; } } else { RECT a; SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0); w = std::min(w, int(a.right - a.left)); h = std::min(h, int(a.bottom - a.top)); }
    wnd = CreateWindowExW(0, L"carviewVI", L"carviewVI", WS_OVERLAPPEDWINDOW, x, y, w, h, nullptr, nullptr, inst, nullptr); if (!wnd) return 1; k = GetDpiForWindow(wnd) / 96.f * zoom(); BOOL dark = TRUE; if (HMODULE dm = LoadLibraryW(L"dwmapi.dll")) if (auto f = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))GetProcAddress(dm, "DwmSetWindowAttribute")) f(wnd, 20, &dark, sizeof dark); DragAcceptFiles(wnd, TRUE); ui.wnd = wnd;
    if (!graphics()) return 1; restore(); bg.wnd = wnd; bg.start(); WStr p = first.empty() ? wide(g_set.j["view"]["open"].str()) : first; if (!p.empty() && isDir(p)) open(p); else if (!first.empty()) say(Str(L("нет такой папки: ", "no such folder: ")) + utf8(first), col::error); ShowWindow(wnd, show); SetTimer(wnd, 1, 1500, nullptr); int blink = -1;
    for (;;) {      // рисуем, только когда что-то изменилось; иначе спим и не тратим процессор
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) { bg.stop(); A = {}; B = {}; return (int)m.wParam; } TranslateMessage(&m); DispatchMessageW(&m); }
        bool live = S.blinks() && A.some() && !sleeping; if (live) { int b = int(GetTickCount64() / 380) & 1; if (b != blink) { blink = b; dirty = true; } } if (dirty && !sleeping) paint(); if (!dirty || sleeping) MsgWaitForMultipleObjectsEx(0, nullptr, live ? 380 - DWORD(GetTickCount64() % 380) : INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); OleInitialize(nullptr); g_set.load(); int n; LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n); WStr first = n > 1 ? a[1] : L""; LocalFree(a); static App x; int r = x.run(inst, first, show); app = nullptr; return r;
}
