#include "zft.h"

// ------------------------------------------------------------------ имена
u32 joaat(const Str& s) {
    u32 h = 0; for (unsigned char c : lower(s)) { h += c; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; return h + (h << 15);
}
u64 name64(const Str& s0) {   // MurmurHash3 x64, 128 бит, первая половина
    Str s = lower(s0); const u64 c1 = 0x87c37b91114253d5, c2 = 0x4cf5ad432745937f; u64 h1 = 0, h2 = 0; size_t n = s.size() / 16;
    auto rot = [](u64 x, int r) { return x << r | x >> (64 - r); };
    auto fin = [](u64 k) { k ^= k >> 33; k *= 0xff51afd7ed558ccd; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53; return k ^ (k >> 33); };
    for (size_t i = 0; i < n; i++) {
        u64 k[2]; memcpy(k, s.data() + i * 16, 16);
        h1 ^= rot(k[0] * c1, 31) * c2; h1 = (rot(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= rot(k[1] * c2, 33) * c1; h2 = (rot(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    u64 k[2]{}; size_t r = s.size() - n * 16; memcpy(k, s.data() + n * 16, r);
    if (r > 8) h2 ^= rot(k[1] * c2, 33) * c1;
    if (r > 0) h1 ^= rot(k[0] * c1, 31) * c2;
    h1 ^= s.size(); h2 ^= s.size(); h1 += h2; h2 += h1; h1 = fin(h1); h2 = fin(h2); return h1 + h2;
}

// ------------------------------------------------------------------ файл
size_t Model::ptr(size_t o) const {
    u64 p = at<u64>(o); u64 a = p & 0xFFFFFFF;
    if (p >> 28 == 5 && a < virt) return (size_t)a;
    if (p >> 28 == 6 && a < phys) return (size_t)(virt + a);
    return none;
}

static bool guessVirt(Model& m) {
    // у файла без заголовка размер первого блока неизвестен: ищем тот, при котором описание кусков сходится само с собой
    if (m.d.size() < 64) return false;
    size_t pm = m.at<u64>(8) & 0xFFFFFFF; if (pm + 32 > m.d.size()) return false;
    for (size_t v = (pm + 31) / 16 * 16; v < std::min(m.d.size(), pm + 0x10000); v += 16) {
        m.virt = (u32)v; m.phys = (u32)(m.d.size() - v);
        try {
            size_t dr = m.ptr(0x18), ml = m.ptr(dr + 0x50), mo = m.ptr(m.ptr(ml)), ge = m.ptr(m.ptr(mo + 8)), mt = m.ptr(ge + 0x40), md = m.ptr(m.ptr(mt) + 0x18);
            if (md != Model::none && m.at<u16>(md) == m.at<u16>(mt + 8) && m.at<u32>(md + 4) == m.at<u16>(mt + 10) && m.at<u16>(mt + 8)) return true;
        } catch (Bad&) {}
    }
    return false;
}

std::unique_ptr<Model> Model::load(const WStr& path) {
    auto m = std::make_unique<Model>(); Vec<u8> raw; if (!readFile(path, raw)) throw Bad(L("файл не открывается", "the file cannot be opened"));
    if (raw.size() < 64) throw Bad(L("файл пустой", "the file is empty"));
    if (!memcmp(raw.data(), "RSC8", 4)) {
        memcpy(&m->u0, raw.data() + 8, 4); memcpy(&m->u1, raw.data() + 12, 4); m->header = true; raw.erase(raw.begin(), raw.begin() + 16); m->d = std::move(raw);
        m->virt = m->u0 & 0x7FFFFFF0; if (m->virt > m->d.size()) throw Bad(L("размер блока больше файла", "the block is bigger than the file")); m->phys = (u32)(m->d.size() - m->virt);
    } else { m->d = std::move(raw); if (!guessVirt(*m)) throw Bad(L("это не модель", "not a model")); }
    m->parse(); return m;
}

static V3 turn(Quat q, V3 v) { V3 u{q.x, q.y, q.z}; V3 t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
static Quat mul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

void Model::parse() {
    dr = ptr(0x18); if (dr == none) throw Bad(L("нет описания модели", "no model description"));
    for (int i = 0; i < 4; i++) lodDist[i] = at<float>(dr + 0x70 + 4 * i);
    size_t sk = ptr(dr + 0x18);
    if (sk != none) {
        int n = at<u16>(sk + 0x6C); size_t bp = ptr(sk + 0x28); if (bp == none && n) throw Bad(L("нет таблицы костей", "no bone table"));
        for (int i = 0; i < n; i++) {
            size_t b = bp + i * 0x50; Bone o; auto f = [&](int k) { return (double)at<float>(b + k * 4); };
            Quat q{f(0), f(1), f(2), f(3)}; V3 t{f(4), f(5), f(6)}; o.scale = {f(8), f(9), f(10)}; o.parent = at<int16_t>(b + 0x46);
            size_t s = ptr(b + 0x30); if (s != none) { size_t e = s; while (at<u8>(e)) e++; o.name.assign((const char*)d.data() + s, e - s); }
            if (o.parent >= i) throw Bad(L("кости не по порядку", "bones are out of order"));
            if (o.parent >= 0) { auto& p = bones[o.parent]; o.pos = p.pos + turn(p.rot, t); o.rot = mul(p.rot, q); } else { o.pos = t; o.rot = q; }
            boneIx.emplace(o.name, i); bones.push_back(std::move(o));
        }
    }
    size_t sg = ptr(dr + 0x10);
    if (sg != none) {
        size_t sp = ptr(sg + 0x10); int n = at<u16>(sg + 0x18);
        for (int i = 0; i < n && sp != none; i++) {
            Material o; size_t s = ptr(sp + i * 8); if (s == none) { mats.push_back(o); continue; }
            o.hash = at<u32>(s); size_t tp = ptr(s + 0x10), pt = ptr(s + 0x20);
            if (tp != none && pt != none) for (int k = 0; k < at<u8>(pt + 1); k++) {
                size_t t = ptr(tp + at<u32>(pt + 12 + k * 8) / 4 * 8), r = t == none ? none : ptr(t + 0x30);
                if (r != none) o.tex.push_back({at<u32>(pt + 8 + k * 8), at<u64>(r + 8)});
            }
            mats.push_back(std::move(o));
        }
    }
    for (int l = 0; l < 4; l++) lod(l);      // читаем сразу: дальше модель смотрят несколько потоков
}

const Vec<Geom>& Model::lod(int l) const {
    if (!got_[l]) { got_[l] = true; try { readGeoms(l, lod_[l]); } catch (Bad&) { lod_[l].clear(); } }
    return lod_[l];
}
Vec<int> Model::lods() const { Vec<int> r; for (int l = 0; l < 4; l++) if (!lod(l).empty()) r.push_back(l); return r; }

void Model::readGeoms(int l, Vec<Geom>& out) const {
    size_t lp = ptr(dr + 0x50 + l * 8); if (lp == none) return;
    size_t mp = ptr(lp); int nm = at<u16>(lp + 8); if (mp == none || nm > 64) return;
    for (int i = 0; i < nm; i++) {
        size_t mo = ptr(mp + i * 8); if (mo == none) throw Bad(L("пустая модель", "empty model"));
        size_t gp = ptr(mo + 8), sh = ptr(mo + 0x20); int ng = at<u16>(mo + 0x10); if (gp == none || sh == none) throw Bad(L("пустая модель", "empty model"));
        for (int k = 0; k < ng; k++) {
            size_t o = ptr(gp + k * 8); if (o == none) throw Bad(L("пустая часть", "empty mesh"));
            Geom g; g.m = this; g.model = i; g.index = k; g.lod = l; g.shader = at<u16>(sh + k * 2);
            size_t vb = ptr(o + 8), mt = ptr(o + 0x40); if (vb == none || mt == none) throw Bad(L("часть без данных", "mesh without data"));
            size_t vlen = (size_t)at<u32>(vb + 8) * (at<u16>(vb + 12) & 0xFFF), dc = ptr(vb + 0x40); g.vd = ptr(vb + 0x18); size_t mb = ptr(mt); if (g.vd == none || dc == none || mb == none) throw Bad(L("часть без данных", "mesh without data"));
            Vec<std::pair<u32, int>> order;
            for (int s = 0; s < 52; s++) { u8 f = at<u8>(dc + 0x104 + s); if (!f) continue; g.slot[s] = {at<u32>(dc + s * 4), at<u8>(dc + 0xD0 + s), f}; if (g.slot[s].size) order.push_back({g.slot[s].off, s}); }
            if (!g.hasSlot(0)) throw Bad(L("часть без точек", "mesh without points"));
            std::sort(order.begin(), order.end()); g.count = UINT32_MAX;      // потоки идут один за другим: число вершин = наименьшее, что помещается
            for (size_t q = 0; q < order.size(); q++) { size_t e = q + 1 < order.size() ? order[q + 1].first : vlen; u32 b = order[q].first; g.count = std::min(g.count, e > b ? (u32)((e - b) / g.slot[order[q].second].size) : 0u); }
            for (auto& [b, s] : order) span(g.vd + b, (size_t)g.count * g.slot[s].size);
            span(g.vd, 0x80); g.md = ptr(mb + 0x18); if (g.md == none) throw Bad(L("часть без треугольников", "mesh without triangles"));
            g.clusters = at<u16>(g.md); g.tris = at<u32>(g.md + 4); g.refs = at<u32>(g.md + 8);
            span(g.md + 12, (size_t)g.clusters * 16 + (size_t)g.tris * 4 + (size_t)g.refs * 2); out.push_back(std::move(g));
        }
    }
}

// ------------------------------------------------------------------ части
template <class T> static T rd(const u8* p) { T v; memcpy(&v, p, sizeof v); return v; }

const Vec<F3>& Geom::P() const {
    if (!p_.empty() || !count) return p_;
    const u8 *b = m->d.data() + vd, *s = b + slot[0].off; p_.resize(count);
    if (slot[0].size == 12) memcpy(p_.data(), s, (size_t)count * 12);
    else if (slot[0].size == 8) {
        float o[3], k[3]; memcpy(o, b + 0x60, 12); memcpy(k, b + 0x70, 12); u32 mode = rd<u32>(b + 0x6C); static const int ax[3][3] = {{2, 1, 0}, {2, 0, 1}, {0, 1, 2}};
        if (mode > 2) { p_.clear(); throw Bad(L("неизвестная запись точек", "unknown point format")); }
        for (u32 i = 0; i < count; i++) {
            u64 w = rd<u64>(s + i * 8); double f[3] = {double(w >> 8 & 0xFFFFFF), double((w >> 32 & 0xFFFF) << 8 | (w & 0xFF)), double(w >> 48)}; float v[3];
            for (int q = 0; q < 3; q++) v[ax[mode][q]] = float(f[q] * k[q] + o[q]);
            p_[i] = {v[0], v[1], v[2]};
        }
    } else { p_.clear(); throw Bad(L("неизвестная запись точек", "unknown point format")); }
    return p_;
}

const Vec<u32>& Geom::T() const {
    if (!t_.empty() || !tris) return t_;
    const u8 *rec = m->d.data() + md + 12, *w = rec + (size_t)clusters * 16, *ref = w + (size_t)tris * 4;
    Vec<u32> base(clusters); u32 add = 0, prev = 0;       // начало куска хранится в 16 битах: у больших частей счёт переполняется
    for (u32 i = 0; i < clusters; i++) { u32 v = rd<u16>(rec + i * 16 + 4); if (i && v < prev) add += 65536; prev = v; base[i] = v + add; }
    Vec<u32> t(tris * 3);
    for (u32 i = 0; i < tris; i++) {
        u32 x = rd<u32>(w + i * 4), k = x >> 21; if (k >= clusters) throw Bad(L("треугольник из чужого куска", "a triangle uses another cluster"));
        for (int q = 0; q < 3; q++) { u32 r = base[k] + (x >> (7 * q) & 127); if (r >= refs) throw Bad(L("ссылка за концом", "a reference past the end")); t[i * 3 + q] = rd<u16>(ref + r * 2); }
    }
    return t_ = std::move(t);
}

const Vec<u16>& Geom::B() const {
    if (!b_.empty() || !count) return b_;
    b_.assign(count, 0); auto& s = slot[20]; if (!s.size) return b_;
    const u8 *p = m->d.data() + vd + s.off, *w = slot[16].size == 4 ? m->d.data() + vd + slot[16].off : nullptr;
    for (u32 i = 0; i < count; i++) {
        const u8* q = p + (size_t)i * s.size;
        if (s.size == 1) { b_[i] = q[0]; continue; }
        if (s.size == 2) { b_[i] = rd<u16>(q); continue; }
        int j = 0; if (w) for (int k = 1; k < 4; k++) if (w[i * 4 + k] > w[i * 4 + j]) j = k;
        b_[i] = s.size == 4 ? q[j] : s.size == 8 ? rd<u16>(q + j * 2) : s.size == 16 ? u16(rd<u32>(q + j * 4) & 0xFFF) : 0xFFFF;
    }
    return b_;
}

void Geom::decode() const {
    if (!error.empty()) return;
    try { P(); B(); for (u32 v : T()) if (v >= count && (badIndex < 0 || (int)v > badIndex)) badIndex = (int)v; } catch (std::exception& e) { error = e.what(); drop(); }
}

void Geom::normals(Vec<F3>& out) const {
    out.assign(count, {0, 0, 1}); auto& s = slot[4]; if (!s.size) return; const u8* p = m->d.data() + vd + s.off;
    for (u32 i = 0; i < count; i++) {
        if (s.size == 12) { out[i] = rd<F3>(p + i * 12); continue; }
        if (s.size != 4) return;
        u32 w = rd<u32>(p + i * 4); double x, y, z;
        if (s.fmt == 0x18) { x = (w & 1023) / 1023. * 2 - 1; y = (w >> 10 & 1023) / 1023. * 2 - 1; z = (w >> 20 & 1023) / 1023. * 2 - 1; }
        else {
            if (w >> 31) { x = (w & 1023) / 1023. * 2 - 1; y = (w >> 10 & 1023) / 1023. * 2 - 1; } else { x = (w & 255) / 255. * 2 - 1; y = (w >> 8 & 255) / 255. * 2 - 1; }
            z = 1 - fabs(x) - fabs(y); if (z < 0) { x += x >= 0 ? z : -z; y += y >= 0 ? z : -z; }
        }
        V3 n = norm({x, y, z}); out[i] = {(float)n.x, (float)n.y, (float)n.z};
    }
}
std::array<float, 2> Geom::uv(int s, u32 v) const {
    if (!slot[s].size) return {0, 0}; const u8* p = m->d.data() + vd + slot[s].off + (size_t)v * slot[s].size;
    if (slot[s].size == 4) return {rd<int16_t>(p) / 8192.f, rd<int16_t>(p + 2) / 8192.f};
    if (slot[s].size == 8) return {rd<float>(p), rd<float>(p + 4)}; return {0, 0};
}
std::array<u8, 4> Geom::col(int s, u32 v) const { if (slot[s].size != 4) return {0, 0, 0, 0}; return rd<std::array<u8, 4>>(m->d.data() + vd + slot[s].off + (size_t)v * 4); }

// ------------------------------------------------------------------ сетка повреждений
bool readCage(const Model& m, Cage& c) {
    try {
        size_t k = m.ptr(0xA0); if (k == Model::none) return false;
        size_t pn = m.ptr(k + 0x40), pc = m.ptr(k + 0x60), pr = m.ptr(k + 0x70); if (pn == Model::none || pc == Model::none || pr == Model::none) return false;
        size_t end = m.virt; for (int o = 0x20; o < 0x100; o += 16) { size_t p = m.ptr(k + o); if (p != Model::none && p > pc) end = std::min(end, p); }
        int nc = int((end - pc) / 32); static const int ord[8] = {0, 4, 2, 6, 1, 5, 3, 7}; if (nc < 1 || nc > 60000) return false;
        Vec<std::array<u16, 8>> cell(nc); int nn = 0;
        for (int i = 0; i < nc; i++) for (int q = 0; q < 8; q++) { cell[i][q] = m.at<u16>(pc + i * 32 + ord[q] * 2); nn = std::max(nn, cell[i][q] + 1); }
        if (nn <= c.first || nn > 20000) return false;
        for (int i = 0; i < nn; i++) c.node.push_back(m.at<F3>(pn + i * 12));
        for (int i = c.first; i < nn; i++) {
            size_t r = pr + (i - c.first) * 8; int ci = m.at<u16>(r); if (ci >= nc) { c.held.push_back(c.node[i]); c.gap.push_back(0); continue; }
            double x = m.at<u16>(r + 2) / 65535., y = m.at<u16>(r + 4) / 65535., z = m.at<u16>(r + 6) / 65535.; V3 e;
            for (int q = 0; q < 8; q++) e += c.node[cell[ci][q]] * ((q & 1 ? x : 1 - x) * (q & 2 ? y : 1 - y) * (q & 4 ? z : 1 - z));
            c.held.push_back(e); c.gap.push_back(len(e - c.node[i]) * 1000);
        }
        return true;
    } catch (Bad&) { return false; }
}

// ------------------------------------------------------------------ точки света
static u32 be(const u8* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

bool readLights(const WStr& path, const Str& car, const Vec<Str>& names, LightPoints& out) {
    Vec<u8> d; if (!readFile(path, d) || d.size() < 64 || memcmp(d.data(), "PSIN", 4)) return false;
    size_t end = std::min<size_t>(be(&d[4]), d.size()); struct Block { u32 type, size; size_t at; }; Vec<Block> b; size_t o = 8;
    while (o + 16 <= end && rd<u64>(&d[o + 8]) == 0xAAAAAAAAAAAAAAAA) { b.push_back({rd<u32>(&d[o]), rd<u32>(&d[o + 4]), 0}); o += 16; }
    size_t p = (o + 15) / 16 * 16; for (auto& x : b) { x.at = p; p = (p + x.size + 15) / 16 * 16; }
    auto ref = [&](u64 v, size_t need) -> size_t { v &= (1ull << 56) - 1; size_t i = v & 0xFFFFF; if (!i || i > b.size()) return SIZE_MAX; size_t a = b[i - 1].at + (size_t)(v >> 20); return a <= end && need <= end - a ? a : SIZE_MAX; };
    u64 key = name64(car); std::unordered_map<u32, Str> hn; for (auto& n : names) hn[joaat(n)] = n;
    for (auto& x : b) {
        if (x.type != 0x35113883) continue;                       // записи машин
        for (size_t a = x.at; a + 168 <= std::min(end, x.at + x.size); a += 8) {
            if (rd<u64>(&d[a]) != key) continue;
            u32 n = rd<u32>(&d[a + 104]), g = rd<u32>(&d[a + 152]); if (n > 100000 || g > 1024) continue;
            size_t pp = ref(rd<u64>(&d[a + 112]), (size_t)n * 16), mp = ref(rd<u64>(&d[a + 160]), (size_t)g * 272); if (pp == SIZE_MAX || mp == SIZE_MAX) continue;
            for (u32 i = 0; i < g; i++) for (int j = 0; j < 16; j++) {
                const u8* q = &d[mp + i * 272]; if (q[j] & 0x80) continue; q += 16 + j * 16; u32 h = rd<u32>(q); u16 st = rd<u16>(q + 8), c = rd<u16>(q + 10); if (!c || u32(st) + c > n) continue;
                auto it = hn.find(h); auto& r = out[it == hn.end() ? fmt("%08x", h) : it->second]; r.flags = rd<u32>(q + 12); r.p.resize(c); memcpy(r.p.data(), &d[pp + (size_t)st * 16], (size_t)c * 16);
            }
            return true;
        }
    }
    return false;
}
bool lightsChecksum(const Vec<u8>& d) {
    size_t n = d.size(); if (n < 32 || memcmp(&d[n - 20], "CHKS", 4)) return false; u32 h = 0x3FAC7125;
    for (size_t i = 0; i < n; i++) { signed char c = i >= n - 12 && i < n - 4 ? 0 : (signed char)d[i]; h += (int)c; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15; return h == be(&d[n - 8]);
}
