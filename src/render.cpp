#include "render.h"
#include "car_vs.h"
#include "car_ps.h"
#include "dyn_vs.h"
#include "dyn_ps.h"
#include <mutex>

// ------------------------------------------------------------------ векторы
V3 M34::dir(V3 v) const { return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z, m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z}; }
V3 M34::pt(V3 v) const { return dir(v) + V3{m[0][3], m[1][3], m[2][3]}; }
V3 M34::back(V3 v) const { return {m[0][0] * v.x + m[1][0] * v.y + m[2][0] * v.z, m[0][1] * v.x + m[1][1] * v.y + m[2][1] * v.z, m[0][2] * v.x + m[1][2] * v.y + m[2][2] * v.z}; }
M34 operator*(const M34& a, const M34& b) { M34 r; for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0); return r; }
M34 shift(V3 v) { M34 r; for (int i = 0; i < 3; i++) r.m[i][3] = v[i]; return r; }
M34 rotation(V3 ax, double g) { V3 k = norm(ax); double a = g * 3.14159265358979 / 180, c = cos(a), s = sin(a), t = 1 - c; M34 r; double q[3][3] = {{t * k.x * k.x + c, t * k.x * k.y - s * k.z, t * k.x * k.z + s * k.y}, {t * k.x * k.y + s * k.z, t * k.y * k.y + c, t * k.y * k.z - s * k.x}, {t * k.x * k.z - s * k.y, t * k.y * k.z + s * k.x, t * k.z * k.z + c}}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i][j] = q[i][j]; return r; }
Basis basis(const Cam6& c) { Basis b; b.e = {c[0], c[1], c[2]}; b.f = norm(V3{c[3], c[4], c[5]} - b.e); b.r = cross(b.f, {0, 0, 1}); b.r = len(b.r) < 1e-5 ? V3{1, 0, 0} : norm(b.r); b.u = cross(b.r, b.f); return b; }
bool parseCam(const Str& s0, Cam6& c) { Str s; for (char x : s0) if (!strchr("\"'{} \t", x)) s += x; int n = 0; if (sscanf_s(s.c_str(), "%lf,%lf,%lf,%lf,%lf,%lf%n", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &n) != 6 || n != (int)s.size()) return false; for (double v : c) if (!std::isfinite(v)) return false; return true; }

// ------------------------------------------------------------------ видеокарта
struct Vtx { float p[3]; int8_t n[4]; int16_t uv[2], lv[2]; u32 x; };           // 28 байт
struct DVtx { float p[3], c[4], q[2]; };
struct FrameCB { float vp[4][4]; float eye[3], night, paint[3], tint, la[3], drl, lb[3]; u32 layers; int mode, liv, hasSheet; float pad; };
struct MeshCB { int kind, mat, gen, sheeted; float flat[4]; };
struct Gpu::Prog { ComPtr<ID3D11VertexShader> vs, dvs; ComPtr<ID3D11PixelShader> ps, dps; ComPtr<ID3D11InputLayout> il, dil; ComPtr<ID3D11Buffer> cf, cm, dyn; UINT dynCap = 0; ComPtr<ID3D11BlendState> alpha, add; ComPtr<ID3D11DepthStencilState> on, read, off; ComPtr<ID3D11RasterizerState> solid, decal, wire; ComPtr<ID3D11SamplerState> smp; };

bool Gpu::init(Str& err) {
    D3D_FEATURE_LEVEL fl; const D3D_FEATURE_LEVEL want[] = {D3D_FEATURE_LEVEL_11_0}; UINT f = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
    HRESULT h = E_FAIL; for (auto t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) { h = D3D11CreateDevice(nullptr, t, nullptr, f, want, 1, D3D11_SDK_VERSION, &dev, &fl, &ctx); if (SUCCEEDED(h)) break; }
    if (FAILED(h)) { err = L("нет Direct3D 11: нужна Windows 10 или новее", "no Direct3D 11: Windows 10 or newer is needed"); return false; }
    p = std::make_shared<Prog>(); auto& q = *p; const D3D11_INPUT_ELEMENT_DESC a[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0}, {"NORMAL", 0, DXGI_FORMAT_R8G8B8A8_SNORM, 0, 12}, {"TEXCOORD", 0, DXGI_FORMAT_R16G16_SINT, 0, 16}, {"TEXCOORD", 1, DXGI_FORMAT_R16G16_SINT, 0, 20}, {"TEXCOORD", 2, DXGI_FORMAT_R32_UINT, 0, 24}}, d[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12}, {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 28}};
    dev->CreateVertexShader(g_vs, sizeof g_vs, nullptr, &q.vs); dev->CreatePixelShader(g_ps, sizeof g_ps, nullptr, &q.ps); dev->CreateVertexShader(g_dvs, sizeof g_dvs, nullptr, &q.dvs); dev->CreatePixelShader(g_dps, sizeof g_dps, nullptr, &q.dps); dev->CreateInputLayout(a, 5, g_vs, sizeof g_vs, &q.il); dev->CreateInputLayout(d, 3, g_dvs, sizeof g_dvs, &q.dil);
    D3D11_BUFFER_DESC b{sizeof(FrameCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; dev->CreateBuffer(&b, nullptr, &q.cf); b.ByteWidth = sizeof(MeshCB); dev->CreateBuffer(&b, nullptr, &q.cm);
    D3D11_BLEND_DESC bl{}; auto& r = bl.RenderTarget[0]; r = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, 7}; dev->CreateBlendState(&bl, &q.alpha); r.SrcBlend = r.DestBlend = D3D11_BLEND_ONE; dev->CreateBlendState(&bl, &q.add);
    D3D11_DEPTH_STENCIL_DESC z{TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS_EQUAL}; dev->CreateDepthStencilState(&z, &q.on); z.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dev->CreateDepthStencilState(&z, &q.read); z.DepthEnable = FALSE; dev->CreateDepthStencilState(&z, &q.off);
    D3D11_RASTERIZER_DESC s{}; s.FillMode = D3D11_FILL_SOLID; s.CullMode = D3D11_CULL_NONE; s.DepthClipEnable = TRUE; s.ScissorEnable = TRUE; s.MultisampleEnable = TRUE; dev->CreateRasterizerState(&s, &q.solid); s.DepthBias = -2; s.SlopeScaledDepthBias = -1; dev->CreateRasterizerState(&s, &q.decal); s.FillMode = D3D11_FILL_WIREFRAME; dev->CreateRasterizerState(&s, &q.wire);
    D3D11_SAMPLER_DESC m{}; m.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; m.AddressU = m.AddressV = m.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; m.MaxLOD = D3D11_FLOAT32_MAX; dev->CreateSamplerState(&m, &q.smp); return true;
}

// ------------------------------------------------------------------ сцена
static ComPtr<ID3D11Buffer> fixed(ID3D11Device* d, const void* p, size_t n, UINT bind) { ComPtr<ID3D11Buffer> r; if (!n) return r; D3D11_BUFFER_DESC b{(UINT)n, D3D11_USAGE_IMMUTABLE, bind}; D3D11_SUBRESOURCE_DATA s{p}; d->CreateBuffer(&b, &s, &r); return r; }
Str Scene::levelKey(int l) { return fmt("%s%d", l / 4 == 0 ? "near" : l / 4 == 1 ? "mid" : "far", l % 4); }
Str Scene::levelTitle(int l) { Str s = levelName(l / 4); return l / 4 == 1 || l % 4 ? s + fmt(L(", уровень %d", ", level %d"), l % 4) : s; }

Scene::Scene(Gpu& g, std::shared_ptr<Build> bb) : b(bb), g_(g) {
    auto& pr = *b->prof; for (int lv = 0; lv < 3; lv++) if (auto* m = b->body(lv)) for (auto& x : m->bones) if (ix_.emplace(x.name, (int)bone_.size()).second) { int p = -1; if (x.parent >= 0) p = id(m->bones[x.parent].name); bone_.push_back({x.name, p, x.pos}); }
    if (auto* m = b->body(Near)) for (auto& n : pr.sirenBones) { int i = m->bone(n); if (i >= 0) siren_[n] = lampBox(*m, i, pr.sirenSize); }
    altA_ = pr.sirenA; altB_ = pr.sirenB; if (altA_.empty() && altB_.empty()) for (auto& [n, p] : b->lights) if (has(n, "siren")) { int i = id(n); if (i >= 0) (bone_[i].pos.x <= 0 ? altA_ : altB_).push_back(n); }
    for (auto& [n, l] : b->lights) { Vec<V3> v; for (auto& p : l.p) v.push_back({p[0], p[1], p[2]}); near_.emplace(n, PointTree(std::move(v))); }
    for (auto& [n, e] : b->files) if (!e.error.empty()) { Str s = n; for (auto* x : {"_hi", "_mid"}) if (ends(s, x)) s.resize(s.size() - strlen(x)); brokenParts[s] = n + ": " + e.error; }
    auto* d = g_.dev.Get(); D3D11_BUFFER_DESC q{UINT(bone_.size() * 64), D3D11_USAGE_DYNAMIC, D3D11_BIND_SHADER_RESOURCE, D3D11_CPU_ACCESS_WRITE}; d->CreateBuffer(&q, nullptr, &bones_); D3D11_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; v.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; v.Buffer.NumElements = UINT(bone_.size() * 4); d->CreateShaderResourceView(bones_.Get(), &v, &bonesV_);
    float tn[256][4]; for (int i = 0; i < 256; i++) { auto t = pr.tone.find(i); auto c = t == pr.tone.end() ? pr.toneAny : t->second; memcpy(tn[i], c.data(), 12); tn[i][3] = pr.paintPanels.count(i) ? 1.f : 0.f; } tones_ = fixed(d, tn, sizeof tn, D3D11_BIND_SHADER_RESOURCE); v.Buffer.NumElements = 256; d->CreateShaderResourceView(tones_.Get(), &v, &tonesV_);
    Sheet s; if (!b->folder.empty() && loadSheet(b->folder + L"\\" + wide(b->car) + L".ctex", s)) { D3D11_TEXTURE2D_DESC t{(UINT)s.size, (UINT)s.size, (UINT)s.mip.size(), 1, DXGI_FORMAT_BC1_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE}; D3D11_SUBRESOURCE_DATA r[16]{}; for (size_t i = 0; i < s.mip.size(); i++) r[i] = {s.mip[i].data(), UINT((s.size >> i) / 4 * 8)}; ComPtr<ID3D11Texture2D> x; if (SUCCEEDED(d->CreateTexture2D(&t, r, &x))) d->CreateShaderResourceView(x.Get(), nullptr, &sheet_); }
}
Vec<int> Scene::levels() const { Vec<int> r; for (int lv = 0; lv < 3; lv++) if (auto* m = b->body(lv)) for (int l : m->lods()) r.push_back(lv * 4 + l); return r; }
int Scene::levelOf(const ViewState& s) const {
    auto L = levels(); auto has = [&](int l) { return std::find(L.begin(), L.end(), l) != L.end(); }; if (s.level >= 0 && has(s.level)) return s.level; double r = len({s.cam[0], s.cam[1], s.cam[2]}); auto& p = *b->prof; int w = r <= p.nearTo ? 0 : r <= p.midTo ? 4 : r <= p.farFrom ? 5 : 8;
    static const int order[4][4] = {{0, 4, 5, 8}, {4, 0, 5, 8}, {5, 4, 8, 0}, {8, 5, 4, 0}}; for (int l : order[w == 0 ? 0 : w == 4 ? 1 : w == 5 ? 2 : 3]) if (has(l)) return l; return L.empty() ? 0 : L[0];
}
const Variant& Scene::variant(const ViewState& s) const { static const Variant none; auto& v = b->prof->variants; for (auto& x : v) if (x.key == s.variant) return x; return v.empty() ? none : v[0]; }
bool Scene::partOf(const Variant& v, const Str& p) const { for (auto& x : v.parts) if (x == p || x == "*") return true; for (auto& x : v.manual) if (x == p) return true; return false; }
bool Scene::partOn(const ViewState& s, const Str& p) const { return s.off.count(p) ? false : s.on.count(p) ? true : partOf(variant(s), p); }

LevelData& Scene::need(int lvl) {
    auto f = level_.find(lvl); if (f != level_.end()) return f->second; auto& o = level_[lvl]; Vec<Vtx> V; Vec<u32> I; int lv = lvl / 4, lod = lvl % 4;
    auto emit = [&](const Model& m, const Str& file, const Str& part, V3 off, int bone) {
        Vec<int> map(m.bones.size()); for (size_t i = 0; i < map.size(); i++) map[i] = std::max(0, id(m.bones[i].name));
        for (auto& g0 : m.lod(lod)) {
            Geom g = g0.fresh(); g.decode(); if (g.stub() || g.broken()) continue; auto& mt = g.shader < (int)m.mats.size() ? m.mats[g.shader] : Material(); Kind k = b->kind(m, g); if (!part.empty() && b->isSign(part)) k = Kind::Sign;
            Mesh q; q.file = file; q.part = part; q.model = g.model; q.index = g.index; q.shader = g.shader; q.hash = mt.hash; q.tex = mt.tex.empty() ? 0 : mt.tex[0].second; q.sheet = q.tex && b->isSheet(q.tex); q.kind = k; q.i0 = (u32)I.size(); q.ni = (u32)g.T().size(); q.v0 = (int)V.size(); I.insert(I.end(), g.T().begin(), g.T().end());
            Vec<F3> N; g.normals(N); auto &P = g.P(); auto& B = g.B(); auto s16 = [](float x) { return (int16_t)std::clamp(std::nearbyint(x * 8192.f), -32768.f, 32767.f); };
            for (u32 i = 0; i < g.count; i++) {
                Vtx v; V3 p = V3(P[i]) + off; int bi = B[i] < m.bones.size() ? B[i] : 0; auto a = g.uv(28, i), l = g.uv(30, i); auto c4 = g.col(24, i), c5 = g.col(25, i); for (int t = 0; t < 3; t++) { v.p[t] = (float)p[t]; v.n[t] = (int8_t)std::nearbyint(std::clamp((&N[i].x)[t], -1.f, 1.f) * 127); }
                double ld = 1; if (k == Kind::Lamp && bone < 0) { auto t = near_.find(m.bones[bi].name); if (t != near_.end()) ld = t->second.nearest(P[i]) * (b->lights.at(t->first).p.size() > 1 ? 1 : 80. / 300) / .16; } v.n[3] = (int8_t)std::clamp(ld * 127, 0., 127.);
                v.uv[0] = s16(a[0]); v.uv[1] = s16(a[1]); v.lv[0] = s16(l[0]); v.lv[1] = s16(l[1]); v.x = u32(bone < 0 ? map.empty() ? 0 : map[bi] : bone) | u32(c4[3]) << 16 | u32((c5[0] == 14 ? 1 : 0) | (c5[3] & 1 ? 2 : 0)) << 24; V.push_back(v);
            }
            o.mesh.push_back(std::move(q));
        }
    };
    if (auto* m = b->body(lv)) emit(*m, b->bodyStem(lv), "", {}, -1); for (auto& p : b->parts()) if (auto* m = b->model(p + kSuffix[lv])) emit(*m, p + kSuffix[lv], p, b->offset(p, lv), std::max(0, id(b->attachBone(p))));
    o.vb = fixed(g_.dev.Get(), V.data(), V.size() * sizeof(Vtx), D3D11_BIND_VERTEX_BUFFER); o.ib = fixed(g_.dev.Get(), I.data(), I.size() * 4, D3D11_BIND_INDEX_BUFFER); return o;
}

void Scene::pose(const ViewState& s, double ms) {
    auto& pr = *b->prof; std::map<int, M34> loc; for (auto& m : pr.movers) { auto v = s.mov.find(m.key); if (v == s.mov.end() || !v->second) continue; for (auto& n : m.bones) { int i = id(n); if (i < 0) continue; V3 p = bone_[i].pos; loc[i] = m.slide ? shift(m.move * v->second) : shift(p) * rotation(m.axis, m.hi * v->second) * shift(p * -1); } }
    for (auto& [n, v] : b->followed) { int i = id(n); if (i >= 0) loc[i] = loc.count(i) ? shift(v) * loc[i] : shift(v); }
    D_.assign(bone_.size(), {}); Vec<u8> done(bone_.size()); std::function<const M34&(int)> get = [&](int i) -> const M34& { if (!done[i]) { done[i] = 1; M34 p; if (bone_[i].parent >= 0) p = get(bone_[i].parent); auto l = loc.find(i); D_[i] = l == loc.end() ? p : p * l->second; } return D_[i]; }; for (int i = 0; i < (int)bone_.size(); i++) get(i);
    // что горит
    lit_.assign(bone_.size(), {0, 0, 0}); lights_.assign(bone_.size(), false); int ph = s.phase >= 0 ? s.phase : int(ms / 380) & 1; auto put = [&](const Str& n, std::array<float, 3> c, float k) { int i = id(n); if (i < 0) return; lights_[i] = true; for (int q = 0; q < 3; q++) lit_[i][q] = std::max(lit_[i][q], c[q] * k); };
    drl_ = s.lights.count("drl") ? 1.f : 0.f; auto& v = variant(s); for (auto& l : pr.lamps) { if (!s.lights.count(l.key) || l.key == "drl" || l.key == "siren" || (!l.needs.empty() && !s.lights.count(l.needs)) || (l.blink && ph && s.phase < 0)) continue; for (auto& n : l.bones) put(n, starts(n, "platelight") ? std::array<float, 3>{1, 1, 1} : l.color, l.key == "tail" ? .75f : 1.f); }
    if (s.lights.count("siren") && (v.police || !pr.own)) { for (int g = 0; g < 2; g++) for (auto& n : g ? altB_ : altA_) { bool own = has(n, "siren"); if (g == ph) put(n, own ? (g ? pr.sirenR : pr.sirenL) : std::array<float, 3>{1, .05f, .03f}, 1); else if (!own) { int i = id(n); if (i >= 0) lit_[i] = {0, 0, 0}; } } }
    D3D11_MAPPED_SUBRESOURCE m; if (FAILED(g_.ctx->Map(bones_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return; float* o = (float*)m.pData; for (size_t i = 0; i < bone_.size(); i++) { for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) *o++ = (float)D_[i].m[r][c]; for (int c = 0; c < 3; c++) *o++ = lit_[i][c]; *o++ = 0; } g_.ctx->Unmap(bones_.Get(), 0);
}
void Scene::loadMask(const Variant& v) {
    if (maskName_ == v.mask) return; maskName_ = v.mask; mask_.Reset(); maskOk_ = false; if (v.mask.empty()) return; Image im; if (!loadImage(g_set.livery + L"\\" + wide(v.mask) + L".png", im, 2048)) return;
    D3D11_TEXTURE2D_DESC t{(UINT)im.w, (UINT)im.h, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS}; ComPtr<ID3D11Texture2D> x; if (FAILED(g_.dev->CreateTexture2D(&t, nullptr, &x))) return; g_.ctx->UpdateSubresource(x.Get(), 0, nullptr, im.px.data(), im.w * 4, 0); if (FAILED(g_.dev->CreateShaderResourceView(x.Get(), nullptr, &mask_))) return; g_.ctx->GenerateMips(mask_.Get()); maskOk_ = true;
}

void Scene::draw(const ViewState& s, ID3D11RenderTargetView* rt, ID3D11DepthStencilView* ds, int x, int y, int w, int h, double ms) {
    auto& q = *g_.p; auto* c = g_.ctx.Get(); auto& pr = *b->prof; auto& v = variant(s); loadMask(v); auto& L = need(levelOf(s)); pose(s, ms); const float asp = float(w) / h;
    D3D11_VIEWPORT vp{(float)x, (float)y, (float)w, (float)h, 0, 1}; D3D11_RECT sc{x, y, x + w, y + h}; c->OMSetRenderTargets(1, &rt, ds); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->PSSetSamplers(0, 1, q.smp.GetAddressOf()); c->ClearDepthStencilView(ds, D3D11_CLEAR_DEPTH, 1, 0);
    Basis cb = basis(s.cam); double tg = tan(s.fov * 3.14159265358979 / 360), dist = len(V3{s.cam[3], s.cam[4], s.cam[5]} - cb.e), n = std::max(.01, std::min(.1, dist * .02)), fr = 200; FrameCB f{}; V3 row[4] = {cb.r * (1 / tg / asp), cb.u * (1 / tg), cb.f * (fr / (fr - n)), cb.f}; for (int i = 0; i < 4; i++) { for (int k = 0; k < 3; k++) f.vp[i][k] = (float)row[i][k]; f.vp[i][3] = float(-dot(row[i], cb.e) - (i == 2 ? n * fr / (fr - n) : 0)); }
    for (int i = 0; i < 3; i++) { f.eye[i] = (float)cb.e[i]; f.paint[i] = v.paint[i]; f.la[i] = v.a[i]; f.lb[i] = v.b[i]; } f.night = s.night; f.tint = v.tint; f.drl = drl_; f.layers = v.layers; f.mode = s.mode; f.liv = v.livery && v.livery != 2 && !maskOk_ ? 2 : v.livery; f.hasSheet = sheet_ != nullptr; c->UpdateSubresource(q.cf.Get(), 0, nullptr, &f, 0, 0);
    ID3D11Buffer* bufs[] = {q.cf.Get(), q.cm.Get()}; c->VSSetConstantBuffers(0, 2, bufs); c->PSSetConstantBuffers(0, 2, bufs);
    auto dyn = [&](const Vec<DVtx>& a, D3D_PRIMITIVE_TOPOLOGY t) {
        if (a.empty()) return; UINT nb = UINT(a.size() * sizeof(DVtx)); if (nb > q.dynCap) { q.dynCap = std::max(nb, 65536u); D3D11_BUFFER_DESC d{q.dynCap, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE}; q.dyn.Reset(); g_.dev->CreateBuffer(&d, nullptr, &q.dyn); } D3D11_MAPPED_SUBRESOURCE m; if (FAILED(c->Map(q.dyn.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return; memcpy(m.pData, a.data(), nb); c->Unmap(q.dyn.Get(), 0);
        UINT st = sizeof(DVtx), of = 0; c->IASetVertexBuffers(0, 1, q.dyn.GetAddressOf(), &st, &of); c->IASetInputLayout(q.dil.Get()); c->IASetPrimitiveTopology(t); c->VSSetShader(q.dvs.Get(), nullptr, 0); c->PSSetShader(q.dps.Get(), nullptr, 0); c->Draw((UINT)a.size(), 0);
    };
    auto vx = [](V3 p, std::array<float, 3> k, float a = 1, float u = 0, float w = 0) { return DVtx{{(float)p.x, (float)p.y, (float)p.z}, {k[0], k[1], k[2], a}, {u, w}}; }; const auto LN = D3D11_PRIMITIVE_TOPOLOGY_LINELIST, TR = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    c->OMSetBlendState(nullptr, nullptr, ~0u); c->OMSetDepthStencilState(q.on.Get(), 0); c->RSSetState(q.solid.Get());
    {   // пол и колёса: колёса ставит игра, показан только их контур
        Vec<DVtx> a; std::array<float, 3> k = s.night ? std::array<float, 3>{.09f, .095f, .11f} : std::array<float, 3>{.42f, .445f, .47f}, g = s.night ? std::array<float, 3>{.3f, .33f, .4f} : std::array<float, 3>{.12f, .13f, .15f}; Vec<int> wh; for (auto* nm : {"wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"}) { int i = id(nm); if (i >= 0) wh.push_back(i); } double z = -.4, R = pr.wheelR; if (!wh.empty()) { z = 1e9; for (int i : wh) z = std::min(z, bone_[i].pos.z); z -= R; } for (int i = -6; i <= 6; i++) { double e = i; a.push_back(vx({e, -6, z}, k)); a.push_back(vx({e, 6, z}, k)); a.push_back(vx({-6, e, z}, k)); a.push_back(vx({6, e, z}, k)); }
        auto st = s.mov.find("steer"); double deg = 0; if (st != s.mov.end()) for (auto& m : pr.movers) if (m.key == "steer") deg = m.hi * st->second; const double pi = 3.14159265358979;
        for (int i : wh) { V3 p = bone_[i].pos; M34 fr2 = p.y > 0 ? rotation({0, 0, 1}, deg) : M34(); for (double dx : {-.11, .11}) for (int j = 0; j < 40; j++) for (int o : {j, j + 1}) { double t = o / 20. * pi; a.push_back(vx(p + fr2.dir({dx, cos(t) * R, sin(t) * R}), g)); } for (int j = 0; j < 5; j++) { double t = j / 5. * 2 * pi + s.spin * pi / 180; a.push_back(vx(p, g)); a.push_back(vx(p + fr2.dir({p.x > 0 ? .11 : -.11, cos(t) * R, sin(t) * R}), g)); } } dyn(a, LN);
    }
    if (!L.vb || !L.ib) return;
    auto carState = [&] { UINT st = sizeof(Vtx), of = 0; c->IASetVertexBuffers(0, 1, L.vb.GetAddressOf(), &st, &of); c->IASetIndexBuffer(L.ib.Get(), DXGI_FORMAT_R32_UINT, 0); c->IASetInputLayout(q.il.Get()); c->IASetPrimitiveTopology(TR); c->VSSetShader(q.vs.Get(), nullptr, 0); c->PSSetShader(q.ps.Get(), nullptr, 0); c->VSSetShaderResources(0, 1, bonesV_.GetAddressOf()); ID3D11ShaderResourceView* r[] = {sheet_.Get(), mask_.Get(), tonesV_.Get()}; c->PSSetShaderResources(1, 3, r); };
    auto go = [&](const Mesh& m, bool flat) { MeshCB k{flat ? 20 : (int)m.kind, m.shader + (m.part.empty() ? 0 : 97), pr.paintShader.count(m.hash) ? 1 : 0, m.sheet, {.75f, .85f, 1, 1}}; c->UpdateSubresource(q.cm.Get(), 0, nullptr, &k, 0, 0); c->DrawIndexed(m.ni, m.i0, m.v0); };
    auto clear = [&](const Mesh& m) { return m.kind == Kind::Wiper || (s.mode == 0 && (m.kind == Kind::Glass || m.kind == Kind::Lens)); }; carState(); unknown_ = false;
    for (auto& m : L.mesh) if (visible(s, m) && !clear(m)) { bool e = m.kind == Kind::Decal || m.kind == Kind::Sign; unknown_ |= m.kind == Kind::Sign || (m.kind == Kind::Decal && !(m.sheet && sheet_)); c->RSSetState(e ? q.decal.Get() : q.solid.Get()); go(m, false); } c->RSSetState(q.solid.Get());
    if (v.police && !s.off.count("siren") && !siren_.empty()) {
        static const int F[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}}; Vec<DVtx> a, e; for (auto& [nm, bx] : siren_) { int i = id(nm); if (i < 0) continue; V3 p[8]; for (int k = 0; k < 8; k++) p[k] = D_[i].pt(bx[k]); auto k = lights_[i] ? lit_[i] : std::array<float, 3>{.07f, .07f, .08f}; for (auto& t : F) { for (int j : {0, 1, 2, 0, 2, 3}) a.push_back(vx(p[t[j]], k)); for (int j = 0; j < 4; j++) { e.push_back(vx(p[t[j]], {.5f, .5f, .55f})); e.push_back(vx(p[t[(j + 1) % 4]], {.5f, .5f, .55f})); } } } dyn(a, TR); dyn(e, LN); carState();
    }
    c->OMSetBlendState(q.alpha.Get(), nullptr, ~0u); c->OMSetDepthStencilState(q.read.Get(), 0); for (auto& m : L.mesh) if (visible(s, m) && clear(m)) go(m, false);
    Vec<DVtx> glow, hard; double px = 2 * tg / h;      // размер пикселя на расстоянии 1 м
    for (auto& [nm, l] : b->lights) { int i = id(nm); if (i < 0) continue; auto k = lit_[i]; bool on = k[0] + k[1] + k[2] > .01f; if (!on && !s.points) continue; auto quad = [&](Vec<DVtx>& o, V3 p, std::array<float, 3> k2, double r, float a) { r = std::max(r, 1.5 * px * dot(p - cb.e, cb.f)); static const float Q[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}; for (auto& t : Q) o.push_back(vx(p + cb.r * (t[0] * r) + cb.u * (t[1] * r), k2, a, t[0], t[1])); }; for (auto& p : l.p) { V3 at = D_[i].pt({p[0], p[1], p[2]}); if (on && s.mode == 0) quad(glow, at, k, l.p.size() > 4 ? .045 : .09, 0); if (s.points) quad(hard, at, on ? k : std::array<float, 3>{.35f, .9f, .5f}, .008, 1); } }
    c->OMSetBlendState(q.add.Get(), nullptr, ~0u); dyn(glow, TR); c->OMSetBlendState(nullptr, nullptr, ~0u); c->OMSetDepthStencilState(q.off.Get(), 0); dyn(hard, TR);
    if (s.wire) { carState(); c->OMSetDepthStencilState(q.read.Get(), 0); c->RSSetState(q.wire.Get()); for (auto& m : L.mesh) if (visible(s, m) && m.kind != Kind::Wiper) go(m, true); c->RSSetState(q.solid.Get()); }
    if (s.hasSel) { c->OMSetDepthStencilState(q.off.Get(), 0); double r = len(s.sel - cb.e) * tg * .035; Vec<DVtx> a; for (int i = 0; i < 32; i++) for (int k : {i, i + 1}) { double t = k / 16. * 3.14159265358979; a.push_back(vx(s.sel + cb.r * (r * cos(t)) + cb.u * (r * sin(t)), {1, .8f, .2f})); } dyn(a, LN); }
    ID3D11ShaderResourceView* z[4]{}; c->PSSetShaderResources(0, 4, z);
}

bool Scene::pick(const ViewState& s, double nx, double ny, double asp, Hit& hit) {
    Basis c = basis(s.cam); double t = tan(s.fov * 3.14159265358979 / 360); V3 d = norm(c.f + c.r * (nx * t * asp) + c.u * (ny * t)); int lvl = levelOf(s), lv = lvl / 4; if (D_.empty()) pose(s, 0); double best = 1e9; std::map<Str, const Model*> open; std::mutex mu;
    struct Job { const Geom* g; const Model* m; const Mesh* me; V3 off; int bone; }; Vec<Job> jobs; for (auto& me : need(lvl).mesh) { if (!visible(s, me) || me.kind == Kind::Wiper) continue; auto* m = b->model(me.file); for (auto& g : m->lod(lvl % 4)) if (g.model == me.model && g.index == me.index) jobs.push_back({&g, m, &me, me.part.empty() ? V3{} : b->offset(me.part, lv), me.part.empty() ? -1 : std::max(0, id(b->attachBone(me.part)))}); }
    parallel((int)jobs.size(), [&](int ji) {
        auto& j = jobs[ji]; Geom g = j.g->fresh(); g.decode(); std::map<int, std::pair<V3, V3>> ray; double bias = j.me->kind == Kind::Decal || j.me->kind == Kind::Sign ? .001 : 0, mine = 1e9; u32 at = 0;
        for (u32 i = 0; i < g.triCount(); i++) {
            int bn = j.bone >= 0 ? j.bone : std::max(0, id(j.m->boneName(g.triBone(i)))); auto r = ray.find(bn); if (r == ray.end()) { auto& M = D_[bn]; r = ray.emplace(bn, std::pair(M.back(c.e - V3{M.m[0][3], M.m[1][3], M.m[2][3]}) - j.off, M.back(d))).first; } V3 o = r->second.first, k = r->second.second; Tri q = g.tri(i);
            V3 e1 = q.p[1] - q.p[0], e2 = q.p[2] - q.p[0], p = cross(k, e2); double det = dot(e1, p); if (std::abs(det) < 1e-14) continue; V3 w = o - q.p[0]; double u = dot(w, p) / det; if (u < 0 || u > 1) continue; V3 z = cross(w, e1); double v = dot(k, z) / det; if (v < 0 || u + v > 1) continue; double T = dot(e2, z) / det - bias; if (T > .001 && T < mine) { mine = T; at = i; }
        }
        std::lock_guard lk(mu); if (mine >= best) return; best = mine; auto& me = *j.me; u32 v = g.T()[at * 3]; hit.file = me.file + ".zft"; hit.part = me.part; hit.bone = j.bone >= 0 ? bone_[j.bone].name : j.m->boneName(g.triBone(at)); hit.kind = kindName(me.kind); hit.shader = me.shader; hit.hash = me.hash; hit.model = me.model; hit.index = me.index; hit.panelNo = g.col(24, v)[3]; auto pn = b->prof->panelName.find(hit.panelNo); hit.panel = pn == b->prof->panelName.end() ? "" : pn->second; hit.tex = me.sheet && sheet_ ? L("лист сборки", "the build's sheet") : fmt("%016llx", me.tex) + L(", в сборке нет", ", not in the build"); hit.dist = best; hit.at = c.e + d * best;
    });
    return best < 1e8;
}
