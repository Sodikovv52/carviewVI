// Машина целиком: какие файлы есть, где стоят детали, что у неё за материалы.
#pragma once
#include "geo.h"
#include "json.h"
#include "zft.h"

enum Level { Near, Mid, Far };
extern const char* const kSuffix[3];           // _hi, _mid, пусто
const char* levelName(int lv);                 // ближняя, средняя, дальняя
enum class Kind : u8 { Trim, Paint, Glass, Lens, Lamp, SelfLit, Decal, Sign, Wiper, TrimCut };
const char* kindName(Kind k);

void parallel(int n, const std::function<void(int)>& f);      // не больше 4 потоков с низким приоритетом: рядом может идти игра

Str tr(const Json& j);                          // {"ru": .., "en": ..} или просто строка

struct Mover { Str key, title; Vec<Str> bones; V3 axis, move; double lo = 0, hi = 0; bool slide = false; };
struct Lamp { Str key, title, note, needs; Vec<Str> bones; std::array<float, 3> color{1, 1, 1}; bool blink = false; };
struct Variant { Str key, title; bool police = false; Vec<Str> parts, manual; Vec<std::pair<Str, int>> chance; std::array<float, 3> paint{.55f, .56f, .58f}, a{}, b{}; float tint = .5f; int livery = 0; /* 0 нет, 1 маска, 2 не найдена, 3 готовый рисунок */ Str mask; u32 layers = 0; Vec<Str> unverified; };
struct Cam { Str title; std::array<double, 6> c; double fov; };

struct Profile {        // общие правила для всех машин + поправки для одной
    Json j; Str car, title; bool own = false;
    std::unordered_map<u32, Kind> shader; std::set<u32> paintShader; std::set<u64> sheets;
    std::map<int, Str> panelName; std::set<int> paintPanels, panelGeneric; std::map<int, std::array<float, 3>> tone; std::array<float, 3> toneAny{};
    std::map<Str, Str> follow; Vec<Str> panes; Vec<Mover> movers; Vec<Lamp> lamps; Vec<Variant> variants; Vec<Cam> cams; Vec<Str> sirenA, sirenB;
    std::map<Str, Str> attach; Vec<Str> outsideGroups;
    double nearTo = 3.5, midTo = 30, farFrom = 60, wheelR = .36;
    bool sirenModule = false; V3 sirenSize; Vec<Str> sirenBones, plateBones; bool plate = false; V3 plateLo, plateHi; double digits = .125; std::map<int, Str> cageName; WStr kit; Str kitStock;
    std::array<float, 3> sirenL{.1f, .25f, 1}, sirenR{1, .06f, .05f};
    void read(const Str& car);
    Str panel(int i) const { auto x = panelName.find(i); return x == panelName.end() ? fmt("%d", i) : x->second; }
};

struct Settings {        // carviewVI.json рядом с программой; содержит только пути и вид окна
    Json j; WStr file; WStr stock, shots, livery;
    void load(); void save();
};
extern Settings g_set;
WStr exeDir();
Json resourceJson(const char* name);

struct Entry { WStr path; Str stem; std::unique_ptr<Model> m; Str error; };

class Build {
public:
    WStr folder; Str car, name; bool stock = false; std::shared_ptr<Profile> prof;
    LightPoints lights; Str lightsFile; bool hasLightsFile = false;
    std::map<Str, Entry> files;                     // .zft по имени без расширения
    Vec<Str> other;                                 // остальные файлы
    std::set<u64> sheets; bool isSheet(u64 t) const { return sheets.count(t) || prof->sheets.count(t); }   // картинки, которые сборка несёт с собой

    static std::shared_ptr<Build> open(const WStr& folder, const Str& car = {}, std::shared_ptr<Profile> prof = {});   // бросает Bad с понятным текстом
    static std::shared_ptr<Build> openStock(const Str& car, std::shared_ptr<Profile> prof);                            // пусто, если родных файлов нет
    static Vec<Str> cars(const WStr& folder);
    static bool looksLike(const WStr& folder);                 // похоже на сборку: быстро, по именам файлов
    void decode();                                  // разобрать точки и треугольники всех частей (параллельно)
    void drop();                                    // отпустить разобранное

    const Model* model(const Str& stem) const { auto i = files.find(stem); return i == files.end() ? nullptr : i->second.m.get(); }
    bool has(const Str& stem) const { return files.count(stem) != 0; }
    Str bodyStem(int lv) const { return car + kSuffix[lv]; }
    const Model* body(int lv) const { return model(bodyStem(lv)); }
    Vec<Str> parts() const;                         // отдельные детали без _hi/_mid
    Str attachBone(const Str& stem) const;
    V3 offset(const Str& stem, int lv) const;       // где стоит кость детали в этой сборке
    Vec<const Geom*> geoms(int lv, int lod = 0) const;   // исправные непустые части кузова
    static Vec<const Geom*> good(const Model* m, int lod);
    Kind kind(const Model& m, const Geom& g) const;
    int paintMaterial(int lv, int lod) const;       // материал краски кузова на этом уровне
    std::map<Str, V3> followed; void prepare(const Build* s);  // то же для всех стёкол ближней модели: чтобы дальше обходиться без родной
    V3 follow(const Build* s, const Str& bone, int lv) const;   // куда игра сдвинет стекло, которому даёт родное место у двери
    bool isSign(const Str& stem) const { return ::has(stem, "sign_mesh"); }
    bool isMount(const Str& stem) const;
};
std::array<V3, 8> lampBox(const Model& m, int bone, V3 size);
