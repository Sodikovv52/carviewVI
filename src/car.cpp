#include "car.h"
#include <atomic>
#include <thread>

const char* const kSuffix[3] = {"_hi", "_mid", ""};
const char* levelName(int l) { return l == 0 ? L("ближняя", "near") : l == 1 ? L("средняя", "mid") : L("дальняя", "far"); }
const char* kindName(Kind k) {
    switch (k) {
    case Kind::Glass: return L("стекло", "glass"); case Kind::Lens: return L("стекло фонаря", "lens"); case Kind::Lamp: return L("лампа", "lamp"); case Kind::SelfLit: return L("самосветящийся", "self-lit");
    case Kind::Decal: return L("наклейка", "decal"); case Kind::Sign: return L("надпись или цифры", "sign or digits"); case Kind::Wiper: return L("слой дворников", "wiper layer"); case Kind::TrimCut: return L("решётка с вырезом", "cut-out grille");
    default: return L("пластик и металл", "plastic and metal");
    }
}
void parallel(int n, const std::function<void(int)>& f) {
    int k = std::min({n, 4, std::max(1, (int)std::thread::hardware_concurrency() / 2)}); if (k <= 1) { for (int i = 0; i < n; i++) f(i); return; }
    std::atomic<int> next{0}; Vec<std::thread> t; for (int i = 0; i < k; i++) t.emplace_back([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (int q; (q = next++) < n;) f(q); }); for (auto& x : t) x.join();
}
WStr exeDir() { wchar_t b[1024]; DWORD n = GetModuleFileNameW(nullptr, b, 1024); return dirName(WStr(b, n)); }
Json resourceJson(const char* name) {
    HRSRC r = FindResourceA(nullptr, name, (LPCSTR)RT_RCDATA); Json j; if (!r) return j; HGLOBAL g = LoadResource(nullptr, r); Json::parse(Str((const char*)LockResource(g), SizeofResource(nullptr, r)), j); return j;
}
Str tr(const Json& j) { return j.kind == Json::Dict ? j[g_ru ? "ru" : "en"].str() : j.str(); }

// ------------------------------------------------------------------ настройки
Settings g_set;
void Settings::load() {
    file = exeDir() + L"\\carviewVI.json"; Json::load(file, j); auto path = [&](const char* k, const wchar_t* d) { Str s = j[k].str(); WStr w = s.empty() ? WStr(d) : wide(s); return w.find(L':') == WStr::npos && w.compare(0, 2, L"\\\\") ? exeDir() + L"\\" + w : w; };
    stock = path("stock", L"stock"); shots = path("shots", L"shots"); livery = path("livery", L"livery"); Str l = j["language"].str(); g_ru = l == "ru" || (l != "en" && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN);
}
void Settings::save() { Str s = j.dump(1); writeFile(file, s.data(), s.size()); }

static std::array<float, 3> rgb(const Json& j, std::array<float, 3> d) { if (j.size() < 3) return d; return {(float)j[size_t(0)].num(), (float)j[1].num(), (float)j[2].num()}; }
static bool cam6(const Str& s, std::array<double, 6>& c) { return sscanf_s(s.c_str(), "%lf,%lf,%lf,%lf,%lf,%lf", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) == 6; }

void Profile::read(const Str& name) {
    car = name; j = resourceJson("DEFAULT_JSON"); Json x; Str res = car + "_JSON"; for (char& c : res) c = (char)toupper(c);
    x = resourceJson(res.c_str()); Json f; if (Json::load(exeDir() + L"\\profiles\\" + wide(car) + L".json", f)) x = f;   // свой файл важнее встроенного
    own = (bool)x; for (auto& kv : x.o) j.set(kv.first, kv.second);
    title = tr(j["title"]); if (title.empty()) title = car;
    auto hex = [](const Str& s) { return strtoull(s.c_str(), nullptr, 16); }; static const std::pair<const char*, Kind> K[] = {{"glass", Kind::Glass}, {"lens", Kind::Lens}, {"lamp", Kind::Lamp}, {"selflit", Kind::SelfLit}, {"wiper", Kind::Wiper}, {"trimcut", Kind::TrimCut}};
    for (auto& [n, k] : K) for (auto& s : j["shaders"][n].texts()) shader[(u32)hex(s)] = k;
    for (auto& s : j["shaders"]["paint"].texts()) paintShader.insert((u32)hex(s)); for (auto& s : j["sheets"].texts()) sheets.insert(hex(s));
    for (auto& [k, v] : j["panels"].o) panelName[atoi(k.c_str())] = tr(v); for (auto& v : j["paint_panels"].a) paintPanels.insert((int)v.num()); for (auto& v : j["panel_generic"].a) panelGeneric.insert((int)v.num());
    for (auto& [k, v] : j["tones"].o) if (k == "*") toneAny = rgb(v, {}); else tone[atoi(k.c_str())] = rgb(v, {});
    for (auto& [k, v] : j["follow"].o) follow[k] = v.str(); panes = j["panes"].texts(); outsideGroups = j["lamp_groups_outside"].texts(); for (auto& [k, v] : j["attach"].o) attach[k] = v.str();
    for (auto& [k, v] : j["movers"].o) { Mover m; m.key = k; m.title = tr(v["title"]); m.bones = v["bones"].texts(); m.slide = v["move"].size() == 3; m.move = v["move"].vec(); m.axis = v["axis"].vec(); m.hi = v["max"].num(); m.lo = v["min"].num(); movers.push_back(m); }
    for (auto& [k, v] : j["lights"].o) { Lamp m; m.key = k; m.title = tr(v["title"]); m.note = tr(v["note"]); m.needs = v["needs"].str(); m.bones = v["bones"].texts(); m.color = rgb(v["color"], m.color); m.blink = v["blink"].flag(); lamps.push_back(m); if (v["alternate"].size() == 2) { sirenA = v["alternate"][size_t(0)].texts(); sirenB = v["alternate"][1].texts(); } }
    for (auto& [k, v] : j["variants"].o) {
        Variant m; m.key = k; m.title = tr(v["title"]); m.police = v["police"].flag(); m.parts = v["parts"].texts(); m.manual = v["manual"].texts(); for (auto& c : v["chance"].a) m.chance.push_back({c[size_t(0)].str(), (int)c[1].num()});
        m.paint = rgb(v["paint"], m.paint); m.tint = (float)v["tint"].num(.5); for (auto& s : v["unverified"].a) m.unverified.push_back(tr(s)); auto& l = v["livery"];
        if (l) { m.mask = l["mask"].str(); m.livery = m.mask.empty() ? 2 : l["plain"].flag() ? 3 : 1; m.a = rgb(l["a"], {}); m.b = rgb(l["b"], {}); for (auto& q : l["layers"].a) m.layers |= 1u << (int)q.num(); }
        variants.push_back(m);
    }
    for (auto& v : j["cams"].a) { Cam c; c.title = tr(v["title"]); c.fov = v["fov"].num(35); if (cam6(v["cam"].str(), c.c)) cams.push_back(c); }
    auto& d = j["distance"]; nearTo = d["near_to"].num(3.5); midTo = d["mid_to"].num(30); farFrom = d["far_from"].num(60); wheelR = j["wheel_radius"].num(.36);
    auto& s = j["siren_module"]; if (s) { sirenModule = true; sirenSize = s["size"].vec(); sirenBones = s["bones"].texts(); plateBones = s["plate_bones"].texts(); sirenL = rgb(s["left"], sirenL); sirenR = rgb(s["right"], sirenR); }
    auto& p = j["plate"]; if (p) { plate = true; plateLo = p["lo"].vec(); plateHi = p["hi"].vec(); digits = p["digits_half_width"].num(.125); } for (auto& [k, v] : j["cage_names"].o) cageName[atoi(k.c_str())] = tr(v);
    auto& k = g_set.j["kit"][car.c_str()]; kit = wide(k["file"].str()); kitStock = k["stock"].str();
}

// ------------------------------------------------------------------ сборка
static bool cut(Str& s, const char* e) { if (!ends(s, e)) return false; s.resize(s.size() - strlen(e)); return true; }
static Vec<Str> stems(const WStr& folder) { Vec<Str> r; for (auto& f : listDir(folder)) { Str n = lower(utf8(f.name)); if (!f.dir && cut(n, ".zft")) r.push_back(n); } return r; }

Vec<Str> Build::cars(const WStr& folder) {
    auto n = stems(folder); std::set<Str> all(n.begin(), n.end()), base; for (Str s : n) { cut(s, "_hi") || cut(s, "_mid"); base.insert(s); }
    Vec<Str> v(base.begin(), base.end()), r; std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
    for (auto& b : v) {
        bool part = false; for (auto& c : r) part |= starts(b, c + "_"); if (part) continue;
        for (int l = 2; l >= 0; l--) if (all.count(b + kSuffix[l])) { try { auto m = Model::load(folder + L"\\" + wide(b + kSuffix[l]) + L".zft"); if (m->bone("chassis") >= 0 && m->bones.size() > 40) r.push_back(b); } catch (Bad&) { if (l) continue; } break; }
    }
    return r;
}

bool Build::looksLike(const WStr& folder) {      // у кузова три файла: X, X_hi, X_mid; детали начинаются с X_
    auto n = stems(folder); std::set<Str> all(n.begin(), n.end()), first; int found = 0;
    for (auto& s : n) { if (ends(s, "_hi") || ends(s, "_mid") || !(all.count(s + "_hi") || all.count(s + "_mid"))) continue; bool part = false; for (size_t i = s.find('_'); i != Str::npos && !part; i = s.find('_', i + 1)) part = all.count(s.substr(0, i)) != 0; if (!part) { found++; first.insert(s.substr(0, s.find('_'))); } }
    return found == 1 ? true : first.size() > 1;   // несколько имён с одним началом: одни детали без кузова
}

std::shared_ptr<Build> Build::open(const WStr& dir, const Str& want, std::shared_ptr<Profile> prof) {
    auto b = std::make_shared<Build>(); b->folder = fullPath(dir); while (b->folder.size() > 3 && (b->folder.back() == '\\' || b->folder.back() == '/')) b->folder.pop_back();
    if (!isDir(b->folder)) throw Bad(Str(L("нет такой папки: ", "no such folder: ")) + utf8(dir));
    b->car = lower(want); if (b->car.empty()) { auto c = cars(b->folder); if (c.empty()) throw Bad(L("в папке нет кузова машины (.zft с костями кузова)", "no car body found in this folder (.zft with body bones)")); b->car = c[0]; }
    b->name = utf8(baseName(b->folder)); b->prof = prof; if (!prof) { b->prof = std::make_shared<Profile>(); b->prof->read(b->car); }
    Vec<WStr> zmt;
    for (auto& f : listDir(b->folder)) {
        if (f.dir) continue; Str n = lower(utf8(f.name)); if (ends(n, ".zmt")) zmt.push_back(f.name);
        if (cut(n, ".zft")) { if (n == b->car || starts(n, b->car + "_")) { auto& e = b->files[n]; e.path = b->folder + L"\\" + f.name; e.stem = n; } } else b->other.push_back(utf8(f.name));
    }
    Vec<Entry*> q; for (auto& [k, e] : b->files) q.push_back(&e);
    parallel((int)q.size(), [&](int i) { try { q[i]->m = Model::load(q[i]->path); } catch (std::exception& x) { q[i]->error = x.what(); } });
    if (!b->body(Near) && !b->body(Mid) && !b->body(Far)) throw Bad(Str(L("кузов не читается: ", "the body cannot be read: ")) + b->car);
    // листы наклеек сборки: их картинки называют материал наклеек
    { Vec<u8> d; if (readFile(b->folder + L"\\" + wide(b->car) + L".ctex", d) && d.size() > 12 && !memcmp(d.data(), "CZTX", 4)) { u32 n; memcpy(&n, &d[8], 4); for (u32 i = 0; i < n && i < 4096 && 28 + (size_t)i * 16 <= d.size(); i++) { u64 h; u32 z; memcpy(&h, &d[12 + i * 16], 8); memcpy(&z, &d[24 + i * 16], 4); if (z) b->sheets.insert(h); } } }
    std::set<Str> names; for (int l = 0; l < 3; l++) if (auto* m = b->body(l)) for (auto& x : m->bones) names.insert(x.name); for (auto& l : b->prof->lamps) names.insert(l.bones.begin(), l.bones.end());
    for (auto& z : zmt) { if (readLights(b->folder + L"\\" + z, b->car, Vec<Str>(names.begin(), names.end()), b->lights)) { b->lightsFile = utf8(z); b->hasLightsFile = true; break; } }
    if (b->lightsFile.empty() && !zmt.empty()) b->lightsFile = utf8(zmt[0]);
    return b;
}
std::shared_ptr<Build> Build::openStock(const Str& car, std::shared_ptr<Profile> prof) {
    for (auto& d : {g_set.stock + L"\\" + wide(car), g_set.stock}) { bool any = false; for (int l = 0; l < 3; l++) any |= isFile(d + L"\\" + wide(car + kSuffix[l]) + L".zft"); if (!any) continue; try { auto b = open(d, car, prof); b->stock = true; b->name = Str(L("родной ", "stock ")) + car; return b; } catch (Bad&) {} }
    return {};
}
void Build::decode() {
    Vec<const Geom*> g; for (auto& [k, e] : files) if (e.m) for (int l = 0; l < 4; l++) for (auto& x : e.m->lod(l)) g.push_back(&x);
    std::sort(g.begin(), g.end(), [](auto* a, auto* b) { return a->tris > b->tris; }); parallel((int)g.size(), [&](int i) { g[i]->decode(); });
}
void Build::drop() { for (auto& [k, e] : files) if (e.m) for (int l = 0; l < 4; l++) for (auto& x : e.m->lod(l)) x.drop(); }

Vec<Str> Build::parts() const { std::set<Str> r; for (auto& [n, e] : files) { if (n == car || n == car + "_hi" || n == car + "_mid") continue; Str s = n; cut(s, "_hi") || cut(s, "_mid"); r.insert(s); } return {r.begin(), r.end()}; }
bool Build::isMount(const Str& s) const { return !starts(s, car + "_int_") && (::has(s, "_mount") || ::has(s, "_mnt")) && (::has(s, "roof") || ::has(s, "aerial") || ::has(s, "plate_reader")); }
Str Build::attachBone(const Str& s) const {
    auto i = prof->attach.find(s); if (i != prof->attach.end()) return i->second;
    Str t = s.substr(std::min(s.size(), car.size())); bool sign = isSign(s);
    if (sign) for (auto* b : {"door_dside_f", "door_pside_f", "door_dside_r", "door_pside_r", "wing_lf", "wing_rf", "bumper_f", "bumper_r", "bonnet", "boot"}) if (::has(t, b)) return b;
    if (sign) return "bodyshell"; for (auto* b : {"_bonnet_", "_boot_"}) if (starts(t + "_", b)) return Str(b + 1, strlen(b) - 2); return "chassis";
}
V3 Build::offset(const Str& s, int lv) const { auto* m = body(lv); if (!m) m = body(Near); if (!m) return {}; int i = m->bone(attachBone(s)); return i < 0 ? V3{} : m->bones[i].pos; }
Vec<const Geom*> Build::good(const Model* m, int lod) { Vec<const Geom*> r; if (m) for (auto& g : m->lod(lod)) if (!g.stub() && !g.broken()) r.push_back(&g); return r; }
Vec<const Geom*> Build::geoms(int lv, int lod) const { return good(body(lv), lod); }
Kind Build::kind(const Model& m, const Geom& g) const {
    if (g.shader >= (int)m.mats.size()) return Kind::Trim; auto& x = m.mats[g.shader]; auto i = prof->shader.find(x.hash); if (i == prof->shader.end()) return Kind::Trim;
    if (i->second == Kind::Lens) for (auto& t : x.tex) if (isSheet(t.second)) return Kind::Decal; return i->second;
}
int Build::paintMaterial(int lv, int lod) const { int r = -1; auto* m = body(lv); if (m) for (auto& g : m->lod(lod)) if (g.shader < (int)m->mats.size() && prof->paintShader.count(m->mats[g.shader].hash) && (r < 0 || g.shader < r)) r = g.shader; return r; }
void Build::prepare(const Build* s) { followed.clear(); if (!stock) for (auto& [w, d] : prof->follow) { V3 v = follow(s, w, Near); if (len(v) > 0) followed[w] = v; } }
V3 Build::follow(const Build* s, const Str& bone, int lv) const {
    auto d = prof->follow.find(bone); auto *m = body(lv), *n = s ? s->body(lv) : nullptr; if (d == prof->follow.end() || !m || !n) return {};
    int a = m->bone(d->second), b = m->bone(bone), a0 = n->bone(d->second), b0 = n->bone(bone); if (a < 0 || b < 0 || a0 < 0 || b0 < 0) return {};
    return (m->bones[a].pos + n->bones[b0].pos - n->bones[a0].pos) - m->bones[b].pos;
}
std::array<V3, 8> lampBox(const Model& m, int i, V3 z) {
    auto& b = m.bones[i]; std::array<V3, 8> r; int n = 0; Quat q = b.rot; V3 s = b.scale, u{q.x, q.y, q.z}; for (int k = 0; k < 3; k++) if (std::abs(s[k]) < 1e-6) s[k] = 1;
    for (int x = -1; x < 2; x += 2) for (int y = 0; y < 2; y++) for (int h = -1; h < 2; h += 2) { V3 v{x * z.x / 2 * s.x, y * z.z * s.y, h * z.y / 2 * s.z}, t = cross(u, v) * 2; r[n++] = b.pos + v + t * q.w + cross(u, t); } return r;
}
