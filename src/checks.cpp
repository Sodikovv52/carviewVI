#include "checks.h"
#include <chrono>

const char* groupName(int g) {
    static const char* n[][2] = {{"Вылет", "Crash"}, {"Стёкла", "Glass"}, {"Висит или утоплено", "Floating or sunk"}, {"Свет", "Lights"}, {"Крепление", "Mounting"}, {"Краска", "Paint"}, {"Удар", "Impact"}, {"Гражданские", "Civilian"}, {"Проверка", "Check"}};
    return n[g][g_ru ? 0 : 1];
}
enum { Crash, Glass, Float, Light, Mount, Paint, Cage_, Civ, Internal };
const char* sevName(Sev s) { return s == Sev::Error ? L("ошибка", "error") : s == Sev::Suspicion ? L("подозрение", "suspicion") : L("проверить в игре", "check in game"); }

namespace {
struct Out {
    Vec<Item> v; Vec<Str> notes;
    Item& add(Sev s, int g, const Str& what, const Str& where, const char* code, const Str& file = {}) { Item i; i.sev = s; i.group = g; i.what = what; i.where = where; i.code = code; i.file = file; v.push_back(i); return v.back(); }
};
Item& val(Item& i, double x, const char* unit) { i.hasValue = true; i.value = std::round(x * 100) / 100; i.unit = unit; return i; }
Item& stk(Item& i, double x) { i.hasStock = true; i.stock = std::round(x * 100) / 100; return i; }
Item& at(Item& i, V3 p) { i.hasAt = true; i.at = p; return i; }
Item& lvl(Item& i, int lv, int lod = 0) { i.level = lv; i.lod = lod; return i; }
Str modelAt(int lv, int lod = -1) { Str s = g_ru ? Str(levelName(lv)) + " модель" : Str(levelName(lv)) + " model"; if (lod >= 0) s += fmt(L(", уровень %d", ", level %d"), lod); return s; }
#define MM L("мм", "mm")
#define PCS L("шт.", "pcs")

using Want = bool (*)(Kind, const Geom&);
struct Soup { Vec<Tri> t; Vec<int> bone; };
Soup soup(const Build& b, int lv, int lod, Want want) {
    Soup s; auto* m = b.body(lv); if (!m) return s;
    for (auto* g : b.geoms(lv, lod)) if (want(b.kind(*m, *g), *g)) for (u32 i = 0; i < g->triCount(); i++) { s.t.push_back(g->tri(i)); s.bone.push_back(g->triBone(i)); }
    return s;
}
bool solid(Kind k, const Geom&) { return k == Kind::Trim || k == Kind::TrimCut; }
V3 center(const Vec<V3>& p) { V3 c; for (auto& x : p) c += x; return p.empty() ? c : c * (1. / p.size()); }
double sgn(double x) { return x < 0 ? -1 : 1; }

struct Ctx { const Build &b; const Build* s; };

// ---------------------------------------------------------------- вылет
void checkCrash(const Ctx& c, Out& R) {
    auto& b = c.b; if (b.stock) return; std::set<Str> body{b.bodyStem(0), b.bodyStem(1), b.bodyStem(2)};
    for (auto& [n, e] : b.files) {
        if (!e.m) { R.add(Sev::Error, Crash, Str(L("файл не разбирается: ", "the file cannot be parsed: ")) + e.error, n, "crash.read", n); continue; }
        auto& M = *e.m; const Model* M0 = c.s ? c.s->model(n) : nullptr;
        if (!M.header) { R.add(Sev::Error, Crash, L("нет заголовка файла", "the file has no header"), n, "crash.header", n); continue; }
        if (c.s && !M0) { R.add(Sev::Suspicion, Crash, L("файл не с чем сверить: родной детали с таким именем нет", "nothing to compare with: there is no stock part with this name"), n, "crash.noref", n); }
        u32 v = M.virt, ph = M.phys, said = M.u1 & 0x7FFFFFF0;
        if (M0 && v != M0->virt) { stk(val(R.add(Sev::Error, Crash, L("размер первого блока не как у родной детали", "the first block is not the size of the stock part's"), n, "crash.virt", n), v, L("байт", "bytes")), M0->virt); continue; }
        if (said != ph) stk(val(R.add(Sev::Error, Crash, L("длина файла не равна записанной в заголовке", "the file length does not match its header"), n, "crash.len", n), ph, L("байт", "bytes")), said);
        try {
            size_t pm = M.at<u64>(8) & 0xFFFFFFF; int have = M.at<u8>(pm + 9);
            if (M0) { size_t pm0 = M0->at<u64>(8) & 0xFFFFFFF; int room = M0->at<u8>(pm0 + 9); if (M.at<u8>(pm + 8) != M0->at<u8>(pm0 + 8) || have > room) stk(val(R.add(Sev::Error, Crash, L("страниц данных больше, чем места в таблице: лишняя запись затирает соседний адрес", "more data pages than the table has room for: the extra entry overwrites the next address"), n, "crash.pages", n), have, L("стр.", "pages")), room); }
            int want = ph < 0x10000 || ph % 0x10000 == 0 ? 1 : 2; if (have != want) stk(val(R.add(Sev::Error, Crash, L("число страниц не соответствует размеру данных", "the page count does not match the data size"), n, "crash.pagecount", n), have, L("стр.", "pages")), want);
            if (M0) { int bad = 0; for (size_t o = 0; o + 8 <= v; o += 8) { u64 w0 = M0->at<u64>(o), w = M.at<u64>(o); if (w0 >= 0x60000000 && w0 < 0x60000000ull + M0->phys && (w < 0x60000000 || w >= 0x60000000ull + ph)) bad++; } if (bad) stk(val(R.add(Sev::Error, Crash, L("адреса указывают за конец файла", "addresses point past the end of the file"), n, "crash.address", n), bad, PCS), 0); }
        } catch (Bad& x) { R.add(Sev::Error, Crash, Str(L("файл не разбирается: ", "the file cannot be parsed: ")) + x.what(), n, "crash.read", n); }
        for (int l = 0; l < 4; l++) {
            auto& G = M.lod(l); if (M0 && M0->lod(l).size() != G.size()) { stk(val(R.add(Sev::Error, Crash, fmt(L("уровень детали %d: частей не столько, сколько в родном файле", "level %d: not the same number of parts as the stock file"), l), n, "crash.levels", n), (double)G.size(), PCS), (double)M0->lod(l).size()); continue; }
            for (auto& g : G) {
                Str w = fmt(L("уровень %d, часть (%d, %d)", "level %d, part (%d, %d)"), l, g.model, g.index); if (!g.error.empty()) { R.add(Sev::Error, Crash, w + L(" не читается: ", " cannot be read: ") + g.error, n, "crash.read", n); continue; }
                if (g.badIndex >= 0) stk(val(R.add(Sev::Error, Crash, w + L(": треугольник ссылается на вершину, которой нет", ": a triangle uses a vertex that does not exist"), n, "crash.index", n), g.badIndex, ""), g.count);
                double far = 0; bool fin = true; for (auto& p : g.P()) { fin &= std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); far = std::max({far, (double)std::abs(p.x), (double)std::abs(p.y), (double)std::abs(p.z)}); }
                double lim = 6; if (M0) for (auto& p : M0->lod(l)[&g - G.data()].P()) lim = std::max({lim, std::abs(p.x) * 1.5, std::abs(p.y) * 1.5, std::abs(p.z) * 1.5});
                if (!fin || far > lim) val(R.add(Sev::Error, Crash, w + L(": точки далеко за пределами машины", ": points far outside the car"), n, "crash.wild", n), far, L("м", "m"));
                if (body.count(n) && g.hasSlot(20)) { int mx = -1; for (u16 x : g.B()) mx = std::max(mx, (int)x); if (mx >= (int)std::max<size_t>(M.bones.size(), 1)) stk(val(R.add(Sev::Error, Crash, w + L(": номер кости больше числа костей", ": a bone number above the bone count"), n, "crash.bone", n), mx, ""), (double)M.bones.size()); }
            }
        }
    }
    for (auto& f : listDir(b.folder)) {
        if (f.dir || !ends(lower(utf8(f.name)), ".zmt")) continue; Vec<u8> d; Str n = utf8(f.name); if (!readFile(b.folder + L"\\" + f.name, d) || d.size() < 32 || memcmp(d.data(), "PSIN", 4)) continue;
        WIN32_FILE_ATTRIBUTE_DATA a; if (c.s && GetFileAttributesExW((c.s->folder + L"\\" + f.name).c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow != d.size()) R.add(Sev::Error, Crash, L("файл точек света другого размера", "the light points file has another size"), n, "crash.zmt", n);
        else if (!lightsChecksum(d)) R.add(Sev::Error, Crash, L("контрольная сумма файла точек света не сходится", "the checksum of the light points file is wrong"), n, "crash.zmtsum", n);
    }
}

// ---------------------------------------------------------------- стёкла
Vec<const Geom*> glassParts(const Build& b, int lv, int lod) { Vec<const Geom*> r; auto* m = b.body(lv); for (auto* g : b.geoms(lv, lod)) if (b.kind(*m, *g) == Kind::Glass) r.push_back(g); return r; }
Vec<std::pair<Str, bool>> glassRuns(const Build& b, int lv) {      // в каком порядке рисуются окна и их внутренние стороны
    Vec<std::pair<Str, bool>> o; auto* m = b.body(lv);
    for (auto* g : glassParts(b, lv, 0)) for (u32 i = 0; i < g->triCount(); i++) { std::pair<Str, bool> k{m->boneName(g->triBone(i)), (g->col(25, g->T()[i * 3])[3] & 1) != 0}; if (o.empty() || o.back() != k) o.push_back(k); }
    return o;
}
void checkGlass(const Ctx& c, Out& R) {
    auto& b = c.b;
    for (int lv = 0; lv < 3; lv++) {
        auto* m = b.body(lv); if (!m) continue; Str f = b.bodyStem(lv);
        for (int l : m->lods()) {
            auto G = glassParts(b, lv, l), G0 = c.s && c.s->body(lv) ? glassParts(*c.s, lv, l) : Vec<const Geom*>{};
            for (size_t i = 0; i < std::min(G.size(), G0.size()); i++) {
                u32 a[3] = {G[i]->count, G[i]->tris, G[i]->clusters}, a0[3] = {G0[i]->count, G0[i]->tris, G0[i]->clusters}; const char* nm[3] = {L("вершин", "vertices"), L("треугольников", "triangles"), L("кусков", "clusters")}; int first = -1; Str t;
                for (int k = 0; k < 3; k++) if (a[k] > a0[k]) { if (first < 0) first = k; else t += ", "; t += fmt(L("%s %u против %u", "%s %u against %u"), nm[k], a[k], a0[k]); } if (first < 0) continue;
                V3 q; for (auto& p : G[i]->P()) q += V3(p); auto& it = R.add(Sev::Error, Glass, fmt(L("часть со стёклами больше родной (%s): стекло бьётся сплошной плёнкой", "the glass part is bigger than stock (%s): glass breaks as one film"), t.c_str()), modelAt(lv, l), "glass.size", f);
                lvl(at(stk(val(it, a[first] - a0[first], ""), a0[first]), q * (1. / std::max(1u, G[i]->count))), lv, l).unit = Str(nm[first]) + L(" лишних", " too many");
            }
        }
        if (lv == Far || glassParts(b, lv, 0).empty()) continue;
        for (int l : m->lods()) {
            std::map<Str, int> seen; for (auto* g : glassParts(b, lv, l)) for (u32 i = 0; i < g->triCount(); i++) seen[m->boneName(g->triBone(i))]++;
            Vec<Str> miss, alien; for (auto& p : b.prof->panes) if (!seen.count(p) && m->bone(p) >= 0) miss.push_back(p); for (auto& [k, n] : seen) if (std::find(b.prof->panes.begin(), b.prof->panes.end(), k) == b.prof->panes.end() && (c.s || (!starts(k, "window") && !starts(k, "windscreen") && !starts(k, "sunroof")))) alien.push_back(fmt("%s (%d)", k.c_str(), n));
            if (c.s && c.s->body(lv)) {     // у другой машины окон может быть больше или меньше: сверяем с родной
                std::set<Str> s0; for (auto* g : glassParts(*c.s, lv, l)) for (u32 i = 0; i < g->triCount(); i++) s0.insert(c.s->body(lv)->boneName(g->triBone(i)));
                miss.erase(std::remove_if(miss.begin(), miss.end(), [&](Str& x) { return !s0.count(x); }), miss.end()); alien.erase(std::remove_if(alien.begin(), alien.end(), [&](Str& x) { return s0.count(x.substr(0, x.find(' '))) != 0; }), alien.end());
            }
            if (!miss.empty() || !alien.empty()) lvl(stk(val(R.add(Sev::Suspicion, Glass, fmt(L("стёкла висят не на своих костях: нет %s; чужие кости %s", "glass hangs on the wrong bones: missing %s; foreign bones %s"), miss.empty() ? L("ничего", "none") : join(miss, ", ").c_str(), alien.empty() ? L("нет", "none") : join(alien, ", ").c_str()), modelAt(lv, l), "glass.bone", f), (double)miss.size(), L("окон", "panes")), 0), lv, l);
        }
        if (!c.s || !c.s->body(lv)) continue;       // порядок у каждой машины свой, без родной сверять не с чем
        auto o = glassRuns(b, lv); int lastIn = -1; bool in = false, outS = false; std::map<Str, int> firstOut; for (int i = 0; i < (int)o.size(); i++) { if (o[i].second) { lastIn = i; in = true; } else { outS = true; firstOut.emplace(o[i].first, i); } }
        Vec<std::pair<int, Str>> bad0; for (auto& [k, i] : firstOut) if (i < lastIn) bad0.push_back({i, k}); std::sort(bad0.begin(), bad0.end()); Vec<Str> bad; for (auto& x : bad0) bad.push_back(x.second);
        auto o0 = glassRuns(*c.s, lv); if (o == o0) continue;
        auto& it = R.add(!bad.empty() && in && outS ? Sev::Error : Sev::Suspicion, Glass, Str(L("стёкла рисуются не в родном порядке", "glass is not drawn in the stock order")) + (bad.empty() ? Str() : fmt(L(": наружная сторона (%s) раньше чужой внутренней, тонировка пропадёт", ": the outer side (%s) comes before another inner one, the tint will vanish"), join(bad, ", ").c_str())), modelAt(lv), "glass.order", f);
        lvl(stk(val(it, (double)o.size(), L("участков", "runs")), (double)o0.size()), lv);
    }
}

// ---------------------------------------------------------------- висит или утоплено
struct Gap { double v; V3 at; double low; };
bool gap(const TriTree& t, V3 p, int axis, double sg, double& out) {     // зазор над наружной поверхностью; + висит, - утоплено
    static thread_local Vec<double> h; t.along(p, axis, sg, h); double best = -1e18, me = p[axis] * sg; for (double x : h) if (std::abs(x - me) < .16) best = std::max(best, x); if (best < -1e17) return false; out = me - best; return true;
}
struct Dir { int axis; double sg; bool both; };
Dir signDir(const Str& s) {
    if (has(s, "door_dside") || has(s, "wing_l")) return {0, -1, false}; if (has(s, "door_pside") || has(s, "wing_r")) return {0, 1, false}; if (has(s, "bumper_f")) return {1, 1, false};
    if (has(s, "bumper_r") || has(s, "boot")) return {1, -1, false}; if (has(s, "roof") || has(s, "bonnet")) return {2, 1, false}; return {0, 0, true};
}
Str shortName(const Build& b, const Str& s) { return starts(s, b.car + "_") ? s.substr(b.car.size() + 1) : s; }

void checkFloat(const Ctx& c, Out& R) {
    auto& b = c.b; auto* s = c.s;
    if (s) for (int lv = 0; lv < 2; lv++) {
        auto* m = b.body(lv); if (!m) continue; std::set<Str> used; for (auto* g : glassParts(b, lv, 0)) for (u32 i = 0; i < g->triCount(); i++) used.insert(m->boneName(g->triBone(i)));
        for (auto& [w, d] : b.prof->follow) { if (!used.count(w)) continue; V3 sh = b.follow(s, w, lv) * 1000; double e = len(sh); if (e > 5) lvl(at(stk(val(R.add(Sev::Error, Float, fmt(L("стекло отстанет от рамки: кость стекла не сдвинута вместе с дверью (%+.0f, %+.0f, %+.0f мм)", "the window will leave its frame: its bone was not moved with the door (%+.0f, %+.0f, %+.0f mm)"), sh.x, sh.y, sh.z), w + ", " + modelAt(lv), "float.window", b.bodyStem(lv)), e, MM), 0), m->bones[m->bone(w)].pos), lv); }
    }
    // каждая дальность детали проверяется на той модели корпуса, с которой её видно
    static const int pairs[4][4] = {{0, 0, 0, 0}, {1, 0, 1, 0}, {1, 1, 1, 1}, {2, 0, 2, 0}}; Vec<Str> list; for (auto& p : b.parts()) if (b.isSign(p) || b.isMount(p)) list.push_back(p);
    std::unique_ptr<TriTree> skin[2][4];
    for (int i = 0; i < 8; i++) { const Build* bb = i < 4 ? &b : s; int k = i % 4; if (bb && !list.empty()) skin[i / 4][k] = std::make_unique<TriTree>(soup(*bb, pairs[k][2], pairs[k][3], pairs[k][2] == Far ? Want([](Kind q, const Geom&) { return q == Kind::Trim; }) : Want([](Kind q, const Geom& g) { return q == Kind::Trim && g.model == 1; })).t); }
    for (auto& stem : list) for (int pi = 0; pi < 4; pi++) {
        int lv = pairs[pi][0], l = pairs[pi][1]; bool sign = b.isSign(stem); Str sh = shortName(b, stem), fn = stem + kSuffix[lv];
        if (lv == Far && sign && s && !b.has(fn) && (b.has(stem + "_hi") || b.has(stem + "_mid"))) R.add(Sev::Suspicion, Float, L("дальнего файла этой детали в сборке нет: игра возьмёт родной, он стоит по родному корпусу", "the far file of this part is missing: the game will take the stock one, which fits the stock body"), sh, "float.nofar", stem);
        std::unique_ptr<Gap> r[2];
        for (int k = 0; k < 2; k++) {
            const Build* bb = k ? s : &b; if (!bb) continue; auto G = Build::good(bb->model(fn), l); if (G.empty()) continue; V3 off = bb->offset(stem, lv); auto& Q = *skin[k][pi];
            if (sign) {
                Dir d = signDir(stem);
                for (double sd : {-1., 1.}) {
                    Vec<V3> X; for (auto* g : G) for (auto& p : g->P()) { V3 q = V3(p) + off; if (!d.both || q.x * sd > 0) X.push_back(q); }
                    Vec<double> e; V3 mid; double v; for (size_t i = 0, st = std::max<size_t>(1, X.size() / 150); i < X.size(); i += st) if (gap(Q, X[i], d.axis, d.both ? sd : d.sg, v)) { e.push_back(v); mid += X[i]; }
                    if (e.size() > 2) { double md = median(e); if (!r[k] || std::abs(md) > std::abs(r[k]->v)) r[k] = std::make_unique<Gap>(Gap{md, mid * (1. / e.size()), percentile(e, 10)}); }
                    if (!d.both) break;
                }
            } else {
                // крепления стоят на крыше и багажнике по отдельности: берём низ каждого
                Vec<Vec<V3>> piece; for (auto* g : G) { auto q = pieces(g->P(), g->T()); size_t o = piece.size(); piece.resize(o + q.count); for (size_t t = 0; t < q.of.size(); t++) for (int j = 0; j < 3; j++) piece[o + q.of[t]].push_back(V3(g->P()[g->T()[t * 3 + j]]) + off); }
                Vec<V3> ce; for (auto& x : piece) ce.push_back(center(x)); auto cl = cluster(ce, .12); int n = 0; for (int x : cl) n = std::max(n, x + 1); Vec<Gap> all;
                for (int i = 0; i < n; i++) { Vec<V3> X; for (size_t j = 0; j < cl.size(); j++) if (cl[j] == i) X.insert(X.end(), piece[j].begin(), piece[j].end()); size_t few = std::min<size_t>(40, X.size()); std::partial_sort(X.begin(), X.begin() + few, X.end(), [](V3 a, V3 q) { return a.z < q.z; }); Gap g{1e9, {}, 0}; double v; for (size_t j = 0; j < few; j++) if (gap(Q, X[j], 2, 1, v) && v < g.v) g = {v, X[j], 0}; if (g.v < 1e8) all.push_back(g); }
                if (!all.empty()) { Gap w = all[0]; double lo = 1e9; for (auto& g : all) { if (g.v > w.v) w = g; lo = std::min(lo, g.v); } w.low = lo; r[k] = std::make_unique<Gap>(w); }
            }
        }
        if (!r[0]) continue; double mm = r[0]->v * 1000, st = r[1] ? r[1]->v * 1000 : 0, tol = l == 1 ? 25 : lv == 0 ? 12 : lv == 1 ? 15 : 35; const char* what = nullptr;
        if (sign) { if (mm > tol + std::max(0., st)) what = L("висит над поверхностью", "floats above the surface"); else if (mm < -tol + std::min(0., st)) what = L("утоплено под поверхность", "sunk below the surface"); }
        else if (mm > st + tol) what = L("крепление висит", "the mount floats"); else if (r[0]->low * 1000 < (r[1] ? r[1]->low * 1000 : 0) - 2.5 * tol) { what = L("крепление утоплено", "the mount is sunk"); mm = r[0]->low * 1000; }
        if (!what) continue; auto& it = R.add(lv != Far && std::abs(mm - st) > 2 * tol ? Sev::Error : Sev::Suspicion, Float, what, sh + ", " + modelAt(lv) + (l ? L(", уровень 1", ", level 1") : ""), "float.part", fn); lvl(at(val(it, mm, MM), r[0]->at), lv, l); if (r[1]) stk(it, st);
    }
    // наклейки и мигалки: расстояние до ближайшей поверхности кузова и оборудования
    auto* m = b.body(Near); if (!m) return; bool need = b.prof->sirenModule; for (auto* g : b.geoms(Near)) need |= b.kind(*m, *g) == Kind::Decal; if (!need) return;
    auto base = soup(b, Near, 0, [](Kind k, const Geom&) { return k == Kind::Trim || k == Kind::TrimCut || k == Kind::Lens || k == Kind::Glass; }).t; if (base.empty()) return;
    for (auto& st : b.parts()) if (!b.isSign(st)) { V3 o = b.offset(st, Near); for (auto* g : Build::good(b.model(st + "_hi"), 0)) for (u32 i = 0; i < g->triCount(); i++) { Tri t = g->tri(i); for (auto& p : t.p) p += o; base.push_back(t); } }
    TriTree S(std::move(base)); Str f = b.bodyStem(Near);
    for (auto* g : b.geoms(Near)) {
        if (b.kind(*m, *g) != Kind::Decal) continue; auto q = pieces(g->P(), g->T()); struct A { double ar = 0; Vec<double> d; V3 c; int n = 0; std::map<int, int> bone; }; Vec<A> a(q.count);
        for (u32 i = 0; i < g->triCount(); i++) { Tri t = g->tri(i); auto& x = a[q.of[i]]; x.ar += t.area(); x.d.push_back(S.nearest(t.mid()) * 1000); x.c += t.mid(); x.n++; x.bone[g->triBone(i)]++; }
        for (auto& x : a) { double d; if (x.ar > 4e-4 && (d = median(x.d)) > 15) { int bn = 0, mx = 0; for (auto& [k, n] : x.bone) if (n > mx) { mx = n; bn = k; } at(val(R.add(Sev::Suspicion, Float, L("наклейка или номер далеко от поверхности", "a decal or number is far from the surface"), m->boneName(bn), "float.decal", f), d, MM), x.c * (1. / x.n)); } }
    }
    for (auto& n : b.prof->sirenBones) { int i = m->bone(n); if (i < 0) continue; auto c8 = lampBox(*m, i, b.prof->sirenSize); V3 mid; double d = 1e9; for (auto& p : c8) { mid += p * .125; d = std::min(d, S.nearest(p)); } d = std::min(d, S.nearest(mid)) * 1000; if (d > 30) at(val(R.add(Sev::Suspicion, Float, L("мигалка висит в стороне от кузова", "a light bar module floats away from the body"), n, "float.siren", f), d, MM), mid); }
}

// ---------------------------------------------------------------- свет
double outside(const TriTree& lens, V3 p) {       // насколько точка света вынесена наружу за стекло лампы, мм
    double y = sgn(p.y), best = -1e18; Vec<double> h; lens.along(p, 1, y, h); for (double x : h) if (std::abs(x - p.y * y) < .5) best = std::max(best, x); if (best > -1e17) return (p.y * y - best) * 1000;
    V3 q; if (lens.nearest(p, &q) < .3) { V3 n = norm({(p.x > 0 ? .5 : p.x < 0 ? -.5 : 0), y, 0}); return dot(p - q, n) * 1000; } return -1e9;
}
double covered(const Vec<Tri>& X, const TriTree& Q, V3* where) {
    Vec<std::pair<double, V3>> a; for (auto& t : X) a.push_back({t.area(), t.mid()}); size_t n = std::min<size_t>(120, a.size()); std::partial_sort(a.begin(), a.begin() + n, a.end(), [](auto& x, auto& y) { return x.first > y.first; });
    double ym = 0, all = 0, hid = 0; for (size_t i = 0; i < n; i++) ym += a[i].second.y; double y = sgn(ym); V3 c; int k = 0; Vec<double> h;
    for (size_t i = 0; i < n; i++) { V3 p = a[i].second; all += a[i].first; Q.along(p, 1, y, h); bool in = false; for (double x : h) in |= x > p.y * y + .0015 && x < p.y * y + .12; if (in) { hid += a[i].first; c += p; k++; } }
    if (k && where) *where = c * (1. / k); return all > 0 ? 100 * hid / all : 0;
}
int differentNumbers(const Vec<float>& u) { std::set<int> s; for (float x : u) s.insert((int)std::nearbyint(x * 1000)); return (int)s.size(); }

void checkLight(const Ctx& c, Out& R) {
    auto& b = c.b; auto* s = c.s; auto* m = b.body(Near); if (!m) return; auto lens = [](Kind k, const Geom&) { return k == Kind::Lens; }; TriTree surf(soup(b, Near, 0, lens).t); std::unique_ptr<TriTree> surf0; if (s) surf0 = std::make_unique<TriTree>(soup(*s, Near, 0, lens).t);
    auto &P = b.lights; auto LT = lampTris(b); std::map<Str, LampTris> L0; if (s) L0 = lampTris(*s); Str f = b.lightsFile, fb = b.bodyStem(Near); std::map<Str, Str> title; for (auto& l : b.prof->lamps) for (auto& n : l.bones) title[n] = l.title;
    auto named = [&](const Str& n) { auto i = title.find(n); return n + " (" + (i == title.end() ? Str(L("лампа", "lamp")) : i->second) + ")"; }; auto plateLamp = [](const Str& n) { return starts(n, "platelight"); };
    if (P.empty()) R.add(Sev::Suspicion, Light, b.hasLightsFile || !f.empty() ? L("в файле точек света нет записи этой машины: проверка света пропущена", "the light points file has no record of this car: the lights check was skipped") : L("файла точек света в сборке нет: проверка света пропущена", "no light points file in the build: the lights check was skipped"), f.empty() ? "*.zmt" : f, "light.nofile");
    if (!surf.empty()) for (auto& n : b.prof->outsideGroups) {
        auto g = P.find(n); if (g == P.end()) continue; double w = -1e18; V3 q; for (auto& p : g->second.p) { V3 v{p[0], p[1], p[2]}; double o = outside(surf, v); if (o > w) { w = o; q = v; } } if (w <= 25) continue;
        double w0 = -1e18; if (s) { auto g0 = s->lights.find(n); if (g0 != s->lights.end()) for (auto& p : g0->second.p) w0 = std::max(w0, outside(*surf0, {p[0], p[1], p[2]})); }
        if (w0 > 25 && w <= w0 + 10) continue;      // у родной машины точка стоит так же
        auto& it = at(val(R.add(Sev::Error, Light, L("точка света снаружи стекла: в игре это огонёк в воздухе", "a light point outside the lens: in game it is a spark in the air"), named(n), "light.outside", f), w, MM), q); if (w0 > -1e5) stk(it, w0);
    }
    if (!P.empty()) for (auto& [n, x] : LT) {
        if (!title.count(n) || plateLamp(n)) continue; double all = areaOf(x.t); auto g = P.find(n);
        if (g == P.end()) { if (all > 1e-4) { V3 q; for (auto& t : x.t) q += t.mid(); at(val(R.add(Sev::Suspicion, Light, L("у лампы нет ни одной точки света: она останется тёмной", "the lamp has no light point: it will stay dark"), named(n), "light.nopoint", fb), all * 1e4, L("см²", "cm²")), q * (1. / x.t.size())); } continue; }
        Vec<V3> pt; for (auto& p : g->second.p) pt.push_back({p[0], p[1], p[2]}); double lim = pt.size() > 1 ? .08 : .3, dark = 0, far = 0; V3 q; PointTree tree(std::move(pt)); for (auto& t : x.t) { double d = tree.nearest(t.mid()); if (d > lim) { dark += t.area(); if (d > far) { far = d; q = t.mid(); } } }
        if (dark > .06 * all && dark > 2e-4) at(val(R.add(Sev::Suspicion, Light, L("участок лампы без точки света рядом: останется тёмным", "part of the lamp has no light point near: it will stay dark"), named(n), "light.dark", fb), 100 * dark / all, L("% площади", "% of area")), q);
    }
    TriTree Q(soup(b, Near, 0, solid).t); std::unique_ptr<TriTree> Q0; if (s) Q0 = std::make_unique<TriTree>(soup(*s, Near, 0, solid).t);
    for (auto& [n, x] : LT) {
        auto g = P.find(n); if (!title.count(n) || plateLamp(n) || n == "brakelight_m" || g == P.end()) continue; double a = 0, y = 0; for (auto& p : g->second.p) a += p[1]; for (auto& t : x.t) y += t.mid().y; if (std::abs(a / g->second.p.size() - y / x.t.size()) > .5) continue;   // точки спрятаны нарочно
        V3 q; double v = covered(x.t, Q, &q); auto l0 = L0.find(n); double v0 = l0 == L0.end() ? 0 : covered(l0->second.t, *Q0, nullptr); if (v > std::max(35., v0 + 25)) { auto& it = at(val(R.add(Sev::Suspicion, Light, L("лампа частично закрыта корпусом (смотреть прямо)", "the lamp is partly hidden by the body (seen straight on)"), named(n), "light.covered", fb), v, L("% площади", "% of area")), q); if (s) stk(it, v0); }
    }
    if (b.body(Mid)) for (auto& [n, x] : lampTris(b, Mid)) {
        auto g = P.find(n); auto l = LT.find(n); if (g == P.end() || l == LT.end() || g->second.p.size() <= 4 || x.t.size() <= 6) continue; int a = differentNumbers(x.u), k = differentNumbers(l->second.u); if (a != 1 || k <= 3) continue; V3 q; for (auto& t : x.t) q += t.mid();
        lvl(at(stk(val(R.add(Sev::Error, Light, L("на средней модели вся лампа привязана к одной точке света: с нескольких метров погаснет", "on the mid model the whole lamp uses one light point: it goes dark from a few metres"), named(n), "light.midnumbers", b.bodyStem(Mid)), a, L("точек", "points")), k), q * (1. / x.t.size())), Mid);
    }
    // мигалки поверх цифр номера
    if (b.prof->plate && b.prof->sirenModule) {
        V3 lo = b.prof->plateLo, hi = b.prof->plateHi; double r[4]; bool got = false;
        for (auto* g : b.geoms(Near)) { if (b.kind(*m, *g) != Kind::Decal) continue; int k = 0; double q[4] = {1e9, -1e9, 1e9, -1e9}; for (u32 i = 0; i < g->triCount(); i++) { Tri t = g->tri(i); V3 v = t.mid(); if (!(v.x > lo.x && v.y > lo.y && v.z > lo.z && v.x < hi.x && v.y < hi.y && v.z < hi.z)) continue; k++; for (auto& p : t.p) { q[0] = std::min(q[0], p.x); q[1] = std::max(q[1], p.x); q[2] = std::min(q[2], p.z); q[3] = std::max(q[3], p.z); } } if (k > 20) { got = true; memcpy(r, q, sizeof r); } }
        if (got) { double w = b.prof->digits, x0 = std::max(r[0], -w), x1 = std::min(r[1], w); for (auto& n : b.prof->plateBones) { int i = m->bone(n); if (i < 0) continue; Box o; V3 mid; for (auto& p : lampBox(*m, i, b.prof->sirenSize)) { o.add(p); mid += p * .125; } double ox = std::min(o.hi.x, x1) - std::max(o.lo.x, x0), oz = std::min(o.hi.z, r[3]) - std::max(o.lo.z, r[2]); if (ox > .003 && oz > .003) at(stk(val(R.add(Sev::Error, Light, L("мигалка стоит поверх цифр номера", "a light covers the plate digits"), n, "light.plate", fb), ox * 1000, L("мм перекрытия", "mm of overlap")), 0), mid); } }
    }
    bool drl = false; for (auto* g : b.geoms(Near)) drl |= b.kind(*m, *g) == Kind::SelfLit; if (!drl) R.add(Sev::InGame, Light, L("своей полосы ДХО нет: без фар контур не светится", "no DRL strip of its own: the outline is dark without headlights"), L("перед", "front"), "light.nodrl");
}

// ---------------------------------------------------------------- крепление
struct Hit { double ar; V3 c; int bone; };
std::map<int, Vec<Hit>> leftOnBody(const Build& b, int lv) {
        std::map<int, Vec<Hit>> found; auto* m = b.body(lv); if (!m) return found; std::set<int> roots; for (auto* n : {"boot", "door_dside_f", "door_pside_f", "door_dside_r", "door_pside_r", "mirror_l", "mirror_r", "bonnet"}) { int i = m->bone(n); if (i >= 0) roots.insert(i); }
        Vec<int> under(m->bones.size(), -1); for (int i = 0; i < (int)under.size(); i++) under[i] = roots.count(i) ? i : m->bones[i].parent >= 0 ? under[m->bones[i].parent] : -1;
        struct Piece { double ar = 0; int n = 0; bool body = true; Vec<V3> v; std::map<int, int> bone; V3 c; }; Vec<Piece> pc; Vec<V3> V; Vec<int> VC, VO;
        for (auto* g : b.geoms(lv)) {
            Kind k = b.kind(*m, *g); if (k == Kind::Glass || k == Kind::Wiper || k == Kind::SelfLit || g->model == 2) continue; auto q = pieces(g->P(), g->T()); int o = (int)pc.size(); pc.resize(o + q.count);
            for (u32 i = 0; i < g->triCount(); i++) { Tri t = g->tri(i); auto& x = pc[o + q.of[i]]; int bn = g->triBone(i), u = under[bn]; x.ar += t.area(); x.n++; x.body &= u < 0; x.bone[bn]++; for (auto& p : t.p) { x.v.push_back(p); V.push_back(p); VC.push_back(o + q.of[i]); VO.push_back(u); } }
        }
        if (V.empty()) return found; PointTree t(std::move(V));
        // кусок кузова, вокруг которого в 2 см почти только подвижная деталь; пороги подобраны на настоящих сборках
        for (int i = 0; i < (int)pc.size(); i++) {
            auto& x = pc[i]; if (!x.body || x.ar <= 1e-3 || x.n <= 8) continue; Box q; for (auto& p : x.v) q.add(p); V3 z = q.hi - q.lo; if (std::max({z.x, z.y, z.z}) > .9) continue;
            std::map<int, int> nr; int cnt = 0; for (size_t j = 0, st = std::max<size_t>(1, x.v.size() / 60); j < x.v.size(); j += st) { cnt++; std::set<int> o; t.within(x.v[j], .02, [&](int k) { if (VC[k] != i) o.insert(VO[k]); }); for (int k : o) nr[k]++; }
            int own = -1, mx = 0; for (auto& [k, n] : nr) if (k >= 0 && (n > mx || n == mx && own >= 0 && m->boneName(k) > m->boneName(own))) { mx = n; own = k; } if (own < 0 || double(mx) / cnt < .3 || double(nr.count(-1) ? nr[-1] : 0) / cnt > .2) continue;
            int bn = 0, bx = 0; for (auto& [k, n] : x.bone) if (n > bx) { bx = n; bn = k; } found[own].push_back({x.ar, center(x.v), bn});
        }
        return found;
}
void checkMount(const Ctx& c, Out& R) {
    auto& b = c.b;
    for (int lv = 0; lv < 2; lv++) {
        auto* m = b.body(lv); if (!m) continue; auto found = leftOnBody(b, lv); std::map<Str, size_t> own; if (!found.empty() && c.s && c.s->body(lv)) for (auto& [k, v] : leftOnBody(*c.s, lv)) own[c.s->body(lv)->boneName(k)] = v.size();
        for (auto& [k, v] : found) { size_t n0 = own.count(m->boneName(k)) ? own[m->boneName(k)] : 0; if (v.size() <= n0) continue;      // у родной машины то же самое
            auto a = *std::max_element(v.begin(), v.end(), [](auto& x, auto& y) { return x.ar < y.ar; }); lvl(at(stk(val(R.add(c.s ? Sev::Suspicion : Sev::InGame, Mount, fmt(L("кусков лежит на подвижной детали, но держится за кузов (%s): при открывании останется в воздухе", "pieces lie on a moving part but are attached to the body (%s): they stay in the air when it opens"), m->boneName(a.bone).c_str()), m->boneName(k) + ", " + modelAt(lv), "mount.left", b.bodyStem(lv)), (double)v.size(), PCS), (double)n0), a.c), lv); }
    }
}

// ---------------------------------------------------------------- краска
struct PT { Tri t; V3 mid; double ar; int panel, shader; std::array<u8, 4> c; std::array<float, 2> uv[3]; };
Vec<PT> panelTris(const Build& b, int lv) {
    Vec<PT> r; auto* m = b.body(lv); if (!m) return r;
    for (auto* g : b.geoms(lv)) { if (b.kind(*m, *g) != Kind::Trim || g->model == 2) continue; for (u32 i = 0; i < g->triCount(); i++) { PT p; p.t = g->tri(i); p.mid = p.t.mid(); p.ar = p.t.area(); u32 v = g->T()[i * 3]; p.panel = g->col(24, v)[3]; p.c = g->col(25, v); p.shader = g->shader; for (int k = 0; k < 3; k++) p.uv[k] = g->uv(30, g->T()[i * 3 + k]); r.push_back(p); } }
    return r;
}
double stretched(const Vec<PT>& X, int mat, V3* where) {      // площадь (см²), где рисунок растянут втрое против обычного
    Vec<const PT*> k; Vec<double> dens;
    for (auto& p : X) { if (p.shader != mat || p.ar <= 1e-6) continue; double w = 0; for (int a = 0; a < 2; a++) w = std::max(w, (double)std::max({p.uv[0][a], p.uv[1][a], p.uv[2][a]}) - std::min({p.uv[0][a], p.uv[1][a], p.uv[2][a]})); if (w <= 1e-4) continue; double du = std::abs((double(p.uv[1][0]) - p.uv[0][0]) * (double(p.uv[2][1]) - p.uv[0][1]) - (double(p.uv[2][0]) - p.uv[0][0]) * (double(p.uv[1][1]) - p.uv[0][1])) / 2; k.push_back(&p); dens.push_back(std::sqrt(du / p.ar)); }
    if (k.empty()) return 0; double md = median(dens), sum = 0, big = 0;
    for (auto* p : k) { double eu = 0, ex = 0; for (int i = 0; i < 3; i++) { int j = (i + 1) % 3; eu = std::max(eu, std::hypot(double(p->uv[j][0]) - p->uv[i][0], double(p->uv[j][1]) - p->uv[i][1])); ex = std::max(ex, len(p->t.p[j] - p->t.p[i])); } if (eu / std::max(ex, 1e-6) > 3 * md) { sum += p->ar; if (p->ar > big) { big = p->ar; if (where) *where = p->mid; } } }
    return sum * 1e4;
}
void checkPaint(const Ctx& c, Out& R) {
    auto& b = c.b; auto* s = c.s; if (!s) return; auto& pr = *b.prof;
    for (int lv = 0; lv < 3; lv++) {
        if (!b.body(lv) || !s->body(lv)) continue; auto X = panelTris(b, lv), X0 = panelTris(*s, lv); int mat = b.paintMaterial(lv, 0), mat0 = s->paintMaterial(lv, 0); Str f = b.bodyStem(lv), al = modelAt(lv);
        for (int i : pr.paintPanels) {
            if (pr.panelGeneric.count(i)) continue; Vec<V3> own, any; for (auto& p : X0) if (p.panel == i) { any.push_back(p.mid); if (p.shader == mat0) own.push_back(p.mid); } if (any.empty()) continue;
            PointTree t(lv != Far && !own.empty() ? std::move(own) : std::move(any)); double a = 0, blk = 0, big = 0; V3 q;      // на дальней модели родная машина ставит номер краски и на другие материалы
            for (auto& p : X) if (p.panel == i && t.nearest(p.mid) > .30) { a += p.ar; if (p.shader != mat) blk += p.ar; if (p.ar > big) { big = p.ar; q = p.mid; } }
            if (a <= .05) continue; bool bl = blk > a / 2;
            lvl(at(stk(val(R.add(Sev::Error, Paint, fmt(L("%s несут номер панели «%s», хотя стоят в другом месте: схема покрасит их вместе с ней", "%s carry the number of panel \"%s\" but stand elsewhere: the livery will paint them with it"), bl ? L("чёрный пластик", "black plastic parts") : L("окрашенные детали", "painted parts"), pr.panel(i).c_str()), fmt(L("панель %d, ", "panel %d, "), i) + al, bl ? "paint.panel.black" : "paint.panel", f), a * 1e4, L("см²", "cm²")), 0), q), lv);
        }
        Vec<Str> bad; double sum = 0; int n = 0;
        for (int i : {0, 1, 2, 3, 5, 59, 60, 61, 62}) {
            double ar = 0; for (auto& p : X) if (p.panel == i && p.shader == mat) ar += p.ar; if (ar <= .02) continue; Vec<V3> pt; Vec<const PT*> rf; for (auto& p : X0) if (p.panel == i && p.shader == mat0) { pt.push_back(p.mid); rf.push_back(&p); } if (pt.empty()) continue;
            PointTree t(std::move(pt)); int all = 0, off = 0; for (auto& p : X) if (p.panel == i && p.shader == mat) { int j; t.nearest(p.mid, &j); int e = 0; for (int k = 0; k < 3; k++) e = std::max(e, std::abs((int)p.c[k] - (int)rf[j]->c[k])); all++; off += e > 24; }
            double v = double(off) / all; if (v > .6) { bad.push_back(pr.panel(i)); sum += v; n++; }
        }
        if (n) lvl(stk(val(R.add(Sev::Suspicion, Paint, fmt(L("каналы краски не как у родной машины (%s): бампер и кузов могут разойтись по цвету", "paint channels differ from the stock car (%s): bumper and body colours may not match"), join(bad, ", ").c_str()), Str(L("канал 25, ", "channel 25, ")) + al, "paint.channel", f), 100 * sum / n, L("% вершин", "% of vertices")), 0), lv);
        V3 q; double v = stretched(X, mat, &q), v0 = stretched(X0, mat0, nullptr); if (v > 60 + 2 * v0) lvl(at(stk(val(R.add(Sev::Suspicion, Paint, L("рисунок ливреи растянут больше чем втрое", "the livery drawing is stretched more than three times"), Str(L("кузов, ", "body, ")) + al, "paint.stretch", f), v, L("см²", "cm²")), v0), q), lv);
    }
}

// ---------------------------------------------------------------- удар
void checkCage(const Ctx& c, Out& R) {
    auto& b = c.b; auto* m = b.body(Far); Cage g, g0; if (!m || !readCage(*m, g)) return; if (c.s && c.s->body(Far)) readCage(*c.s->body(Far), g0); Vec<Str> list; int w = -1, n = 0;
    for (int i = 0; i < (int)g.gap.size(); i++) { double e0 = i < (int)g0.gap.size() ? g0.gap[i] : 0; if (g.gap[i] <= std::max(2., e0 + 2)) continue; if (n++ < 12) list.push_back(fmt("%d", g.first + i)); if (w < 0 || g.gap[i] > g.gap[w]) w = i; }
    if (w < 0) return; bool big = g.gap[w] > 8; int nd = g.first + w; auto nm = b.prof->cageName.find(nd);      // до 8 мм это остаток подгонки внутренних узлов
    auto& it = R.add(big ? Sev::Error : Sev::Suspicion, Cage_, Str(big ? L("узлы сетки повреждений помнят место от родной машины: первый же удар сдвинет крышку", "damage cage nodes remember their stock place: the first hit will shift the panel") : L("после удара узлы сетки сместятся на несколько миллиметров", "after a hit the cage nodes will move by a few millimetres")) + fmt(L(" (узлы %s)", " (nodes %s)"), join(list, ", ").c_str()), nm == b.prof->cageName.end() ? fmt(L("узел %d", "node %d"), nd) : nm->second, "cage.rebind", b.bodyStem(Far));
    lvl(at(val(it, g.gap[w], L("мм сдвига", "mm of shift")), g.node[nd]), Far); if (w < (int)g0.gap.size()) stk(it, g0.gap[w]);
}

// ---------------------------------------------------------------- гражданские
void checkCiv(const Ctx& c, Out& R) {
    auto& b = c.b; auto* st = c.s ? c.s->model(b.prof->kitStock) : nullptr; if (!st || b.prof->kit.empty()) return; std::unique_ptr<Model> ref; try { ref = Model::load(b.prof->kit); } catch (Bad&) { return; }
    Vec<V3> S, kit; for (auto* g : Build::good(st, 0)) for (auto& p : g->P()) S.push_back(p); PointTree T(std::move(S)); if (T.empty()) return; for (auto* g : Build::good(ref.get(), 0)) for (auto& p : g->P()) if (T.nearest(p) > .02) kit.push_back(p); if (kit.empty()) return;
    for (int lv = 0; lv < 2; lv++) {
        if (!b.body(lv)) continue; Vec<V3> V; for (auto& t : soup(b, lv, 0, solid).t) for (auto& p : t.p) V.push_back(p); PointTree q(std::move(V)); if (q.empty()) continue; int hit = 0; V3 w; for (auto& p : kit) if (q.nearest(p) < .0025) { hit++; w += p; } double v = 100. * hit / kit.size();
        if (v > 25) lvl(at(stk(val(R.add(Sev::Error, Civ, L("полицейское оборудование (таран, корпуса мигалок) вшито в общий кузов: будет и на гражданских", "police equipment is part of the shared body: civilian cars will have it too"), Str(L("кузов, ", "body, ")) + modelAt(lv), "civ.kit", b.bodyStem(lv)), v, L("% набора", "% of the kit")), 0), w * (1. / hit)), lv);
    }
}
}   // namespace

std::map<Str, LampTris> lampTris(const Build& b, int lv, int lod) { std::map<Str, LampTris> r; auto* m = b.body(lv); if (m) for (auto* g : b.geoms(lv, lod)) if (b.kind(*m, *g) == Kind::Lamp) for (u32 i = 0; i < g->triCount(); i++) { auto& x = r[m->boneName(g->triBone(i))]; x.t.push_back(g->tri(i)); for (int k = 0; k < 3; k++) x.u.push_back(g->uv(31, g->T()[i * 3 + k])[0]); } return r; }
double areaOf(const Vec<Tri>& t) { double s = 0; for (auto& x : t) s += x.area(); return s; }

Vec<Str> inGamePlan() {
    if (g_ru) return {"вызвать каждую версию машины: вылетов по неизвестной причине программа не видит", "яркость ДХО и фар днём и ночью, блики на краске и стёклах", "рисунок трещин: выстрел в лобовое, боковое и заднее стекло", "вмятины: падение с 1,5 м и удар сзади", "темп мигания сирены и поворотников", "надписи на крыше и боках вблизи и с 11 м"};
    return {"spawn every version of the car: crashes of unknown cause cannot be seen here", "DRL and headlight brightness by day and night, reflections on paint and glass", "crack pattern: shoot the windscreen, a side and the rear window", "dents: a drop from 1.5 m and a hit from behind", "siren and indicator flash rate", "lettering on the roof and sides, up close and from 11 m"};
}

Report runChecks(Build& b, Build* s) {
    auto t0 = std::chrono::steady_clock::now(); using F = void (*)(const Ctx&, Out&); static const F all[] = {checkCrash, checkGlass, checkFloat, checkLight, checkMount, checkPaint, checkCage, checkCiv}; Out o[8]; Ctx c{b, s};
    parallel(8, [&](int i) { try { all[i](c, o[i]); } catch (std::exception& e) { o[i].add(Sev::Suspicion, Internal, Str(L("проверка не выполнилась: ", "the check failed: ")) + groupName(i) + ", " + e.what(), "", "internal"); } });
    Report r; r.name = b.name; r.car = b.car; r.folder = utf8(b.folder); for (auto& x : o) r.items.insert(r.items.end(), x.v.begin(), x.v.end());
    if (!s) for (auto& x : r.items) x.hasStock = false;
    if (!s) r.notes.push_back(fmt(L("Родных файлов %s нет: сравнения с ними пропущены (размеры стёкол, места окон, краска, часть проверок на вылет)", "No stock files of %s: comparisons with them were skipped (glass sizes, window places, paint, some crash checks)"), b.car.c_str()));
    std::stable_sort(r.items.begin(), r.items.end(), [](auto& x, auto& y) { return x.sev != y.sev ? x.sev < y.sev : x.group != y.group ? x.group < y.group : std::abs(x.value) > std::abs(y.value); });
    for (auto& x : r.items) (x.sev == Sev::Error ? r.errors : x.sev == Sev::Suspicion ? r.suspicions : r.game)++; r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); return r;
}
Str valueText(const Item& x) { Str r; if (x.hasValue) r = num(x.value) + (x.unit.empty() ? "" : " " + x.unit); if (x.hasStock) r += Str(r.empty() ? "" : " · ") + L("у родной ", "stock ") + num(x.stock); return r; }
Str Report::text() const {
    Str o = fmt(L("Сборка %s: ошибок %d, подозрений %d\n", "Build %s: errors %d, suspicions %d\n"), name.c_str(), errors, suspicions); for (auto& n : notes) o += n + "\n";
    for (auto& x : items) { Str s = sevName(x.sev), v = valueText(x); o += "[" + s + "] " + groupName(x.group) + ": " + x.what + " | " + x.where + (v.empty() ? "" : " | " + v) + "\n"; }
    o += Str("\n") + L("Проверить в игре одним запуском:", "Check in game in one run:") + "\n"; int i = 0; for (auto& p : inGamePlan()) o += fmt("  %d. ", ++i) + p + "\n"; return o;
}
Json Report::json() const {
    Json j = Json::dict(); j.set("name", name); j.set("folder", folder); j.set("car", car); j.set("errors", errors); j.set("suspicions", suspicions); j.set("game", game); Json l = Json::list();
    for (auto& x : items) { Json o = Json::dict(); o.set("level", x.sev == Sev::Error ? "error" : x.sev == Sev::Suspicion ? "suspicion" : "in-game"); o.set("group", groupName(x.group)); o.set("code", x.code); o.set("what", x.what); o.set("where", x.where); o.set("value", x.hasValue ? Json(x.value) : Json()); o.set("unit", x.unit); o.set("stock", x.hasStock ? Json(x.stock) : Json()); if (x.hasAt) { Json a = Json::list(); for (int k = 0; k < 3; k++) a.push(std::round(x.at[k] * 1e4) / 1e4); o.set("at", a); } else o.set("at", Json()); o.set("file", x.file); l.push(o); }
    j.set("items", l); j.set("notes", Json::list(notes)); j.set("plan", Json::list(inGamePlan())); j.set("seconds", std::round(seconds * 100) / 100); return j;
}

// ------------------------------------------------------------------ сравнение двух сборок
static Str mm3(V3 v) { return fmt(L("%+.0f, %+.0f, %+.0f мм", "%+.0f, %+.0f, %+.0f mm"), v.x * 1000, v.y * 1000, v.z * 1000); }
DiffResult compareBuilds(Build& a, Build& b, Build* stock) {
    DiffResult D; Json& J = D.json = Json::dict(); Str o = a.name + " → " + b.name + "\n"; J.set("a", a.name); J.set("b", b.name); auto same = [&](size_t n) { if (o.size() == n) o += L("  без изменений\n", "  no changes\n"); };
    if (!a.stock && !b.stock) {
        std::map<Str, WStr> A, B; for (auto& f : listDir(a.folder)) if (!f.dir) A[utf8(f.name)] = a.folder + L"\\" + f.name; for (auto& f : listDir(b.folder)) if (!f.dir) B[utf8(f.name)] = b.folder + L"\\" + f.name; Vec<Str> add, rem, chg;
        for (auto& [n, p] : B) if (!A.count(n)) add.push_back(n); for (auto& [n, p] : A) { auto i = B.find(n); if (i == B.end()) { rem.push_back(n); continue; } Vec<u8> x, y; if (!readFile(p, x) || !readFile(i->second, y) || x != y) chg.push_back(n); }
        o += fmt(L("\nФайлы: добавлено %d, убрано %d, изменено %d\n", "\nFiles: %d added, %d removed, %d changed\n"), (int)add.size(), (int)rem.size(), (int)chg.size()); for (auto& n : add) o += "  + " + shortName(a, n) + "\n"; for (auto& n : rem) o += "  − " + shortName(a, n) + "\n"; for (auto& n : chg) o += "  ~ " + shortName(a, n) + "\n";
        Json f = Json::dict(); f.set("added", Json::list(add)); f.set("removed", Json::list(rem)); f.set("changed", Json::list(chg)); J.set("files", f);
    }
    o += L("\nГеометрия\n", "\nGeometry\n"); size_t n0 = o.size(); Json geo = Json::list(); Vec<Str> list{a.bodyStem(0), a.bodyStem(1), a.bodyStem(2)}; auto pb = b.parts(); for (auto& p : a.parts()) if (std::find(pb.begin(), pb.end(), p) != pb.end()) for (auto* s : kSuffix) list.push_back(p + s);
    for (auto& n : list) {
        auto *x = a.model(n), *y = b.model(n); if (!x || !y) { if (a.has(n) && b.has(n)) o += "  " + n + L(": не читается\n", ": cannot be read\n"); continue; }
        for (int l = 0; l < 4; l++) {
            std::map<std::pair<int, int>, std::pair<const Geom*, const Geom*>> k; for (auto& g : x->lod(l)) k[{g.model, g.index}].first = &g; for (auto& g : y->lod(l)) k[{g.model, g.index}].second = &g;
            for (auto& [id, pq] : k) {
                auto [p, q] = pq; Str s; if (!p) s = L("часть появилась", "part added"); else if (!q) s = L("части больше нет", "part removed"); else if (p->broken() || q->broken()) s = L("не читается", "cannot be read");
                else if (p->count != q->count || p->tris != q->tris) s = fmt(L("вершин %u → %u, треугольников %u → %u", "vertices %u → %u, triangles %u → %u"), p->count, q->count, p->tris, q->tris);
                else { double mx = 0; int c = 0; for (u32 i = 0; i < p->count; i++) { double d = len(V3(p->P()[i]) - V3(q->P()[i])); c += d > 5e-4; mx = std::max(mx, d); } if (mx < 5e-4) continue; s = fmt(L("сдвинуто точек %d, больше всего %.1f мм", "%d points moved, at most %.1f mm"), c, mx * 1000); }
                o += fmt(L("  %s, уровень %d, часть %d.%d: ", "  %s, level %d, part %d.%d: "), n == a.car ? L("дальний кузов", "far body") : shortName(a, n).c_str(), l, id.first, id.second) + s + "\n"; Json g = Json::dict(); g.set("file", n); g.set("lod", l); g.set("part", Json::list(Vec<int>{id.first, id.second})); g.set("what", s); geo.push(g);
            }
        }
    }
    same(n0); J.set("geometry", geo); o += L("\nКости\n", "\nBones\n"); n0 = o.size(); Json bo = Json::list();
    for (int lv = 0; lv < 3; lv++) {
        auto *x = a.body(lv), *y = b.body(lv); if (!x || !y) continue; auto rec = [&](const Str& n, const char* w, V3 d, bool t) { Json g = Json::dict(); g.set("level", lv); g.set("bone", n); if (w) g.set("what", w); else { g.set("mm", Json::list(Vec<double>{std::round(d.x * 1e4) / 10, std::round(d.y * 1e4) / 10, std::round(d.z * 1e4) / 10})); g.set("turned", t); } bo.push(g); };
        for (auto& q : x->bones) if (y->bone(q.name) < 0) { o += fmt(L("  %s: кости %s больше нет\n", "  %s: bone %s removed\n"), levelName(lv), q.name.c_str()); rec(q.name, "removed", {}, false); } for (auto& q : y->bones) if (x->bone(q.name) < 0) { o += fmt(L("  %s: появилась кость %s\n", "  %s: bone %s added\n"), levelName(lv), q.name.c_str()); rec(q.name, "added", {}, false); }
        for (auto& q : x->bones) { int i = y->bone(q.name); if (i < 0) continue; auto& w = y->bones[i]; V3 d = w.pos - q.pos; bool t = std::abs(std::abs(q.rot.x * w.rot.x + q.rot.y * w.rot.y + q.rot.z * w.rot.z + q.rot.w * w.rot.w) - 1) > 1e-5; if (len(d) > 5e-4 || t) { o += fmt("  %s: %s ", levelName(lv), q.name.c_str()) + mm3(d) + (t ? L(", повёрнута", ", turned") : "") + "\n"; rec(q.name, nullptr, d, t); } }
    }
    same(n0); J.set("bones", bo); o += L("\nСвет\n", "\nLights\n"); n0 = o.size(); Json li = Json::list();
    if (a.lights.empty() || b.lights.empty()) o += Str(L("  точек света нет: ", "  no light points: ")) + (a.lights.empty() ? a.name : "") + (a.lights.empty() && b.lights.empty() ? ", " : "") + (b.lights.empty() ? b.name : "") + "\n";
    else { std::set<Str> k; for (auto& x : a.lights) k.insert(x.first); for (auto& x : b.lights) k.insert(x.first); for (auto& n : k) { auto p = a.lights.find(n), q = b.lights.find(n); Str s; if (p == a.lights.end()) s = L("группа появилась", "group added"); else if (q == b.lights.end()) s = L("группы больше нет", "group removed"); else if (p->second.p.size() != q->second.p.size()) s = fmt(L("точек %d → %d", "points %d → %d"), (int)p->second.p.size(), (int)q->second.p.size()); else { int c = 0; V3 m; for (size_t i = 0; i < p->second.p.size(); i++) { auto &u = p->second.p[i], &w = q->second.p[i]; V3 d{double(w[0]) - u[0], double(w[1]) - u[1], double(w[2]) - u[2]}; c += len(d) > 5e-4; m += d; } if (!c) continue; s = fmt(L("сдвинуто точек %d из %d, в среднем ", "%d of %d points moved, on average "), c, (int)p->second.p.size()) + mm3(m * (1. / p->second.p.size())); } o += fmt(L("  точки %s: ", "  points %s: "), n.c_str()) + s + "\n"; Json g = Json::dict(); g.set("group", n); g.set("what", s); li.push(g); } }
    auto LA = lampTris(a), LB = lampTris(b); std::set<Str> k; for (auto& x : LA) k.insert(x.first); for (auto& x : LB) k.insert(x.first); for (auto& n : k) { double x = LA.count(n) ? areaOf(LA[n].t) * 1e4 : 0, y = LB.count(n) ? areaOf(LB[n].t) * 1e4 : 0; if (std::abs(x - y) > .5) { o += fmt(L("  лампа %s: площадь %.0f → %.0f см²\n", "  lamp %s: area %.0f → %.0f cm²\n"), n.c_str(), x, y); Json g = Json::dict(); g.set("lamp", n); g.set("cm2", Json::list(Vec<double>{std::round(x * 10) / 10, std::round(y * 10) / 10})); li.push(g); } }
    same(n0); J.set("lights", li);
    if (!a.stock && !b.stock) {
        auto ra = runChecks(a, stock), rb = runChecks(b, stock); auto key = [](const Item& x) { return x.code + "|" + x.where.substr(0, x.where.find(" (")); }; std::map<Str, const Item*> A, B; for (auto& x : ra.items) A[key(x)] = &x; for (auto& x : rb.items) B[key(x)] = &x; Vec<Str> gone, come;
        auto t = [](const Item& x) { return Str(sevName(x.sev)) + ", " + groupName(x.group) + ": " + x.what + " (" + x.where + ")"; }; for (auto& [i, x] : A) if (!B.count(i)) gone.push_back(t(*x)); for (auto& [i, x] : B) if (!A.count(i)) come.push_back(t(*x));
        o += fmt(L("\nПроверки: ушло %d, появилось %d\n", "\nChecks: %d gone, %d new\n"), (int)gone.size(), (int)come.size()); for (auto& s : gone) o += "  − " + s + "\n"; for (auto& s : come) o += "  + " + s + "\n"; Json c = Json::dict(); c.set("fixed", Json::list(gone)); c.set("new", Json::list(come)); J.set("checks", c);
    }
    D.text = o; return D;
}
