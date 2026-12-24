// Чтение моделей (.zft) и таблиц точек света (.zmt). Написано по описанию формата из проекта vicerpf (MIT).
#pragma once
#include "base.h"

struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };   // файл испорчен или не того вида

u32 joaat(const Str& s);
u64 name64(const Str& s);

struct Bone { Str name; int parent; V3 pos; Quat rot; V3 scale; };
struct Material { u32 hash = 0; Vec<std::pair<u32, u64>> tex; };   // имя параметра, имя картинки

struct Model;
struct Geom {
    const Model* m = nullptr; int model = 0, index = 0, shader = 0, lod = 0;
    u32 count = 0;                       // вершин
    u32 clusters = 0, tris = 0, refs = 0; // кусков, треугольников, ссылок
    struct Slot { u32 off = 0; u8 size = 0, fmt = 0; } slot[52];
    size_t vd = 0, md = 0;               // начало данных вершин и кусков в файле

    bool hasSlot(int s) const { return slot[s].size != 0; }
    bool stub() const { return tris < 2; }          // часть, оставленная пустой
    const Vec<F3>& P() const;                        // точки
    const Vec<u32>& T() const;                       // вершины треугольников подряд
    const Vec<u16>& B() const;                       // главная кость вершины (0xFFFF: неизвестна)
    void normals(Vec<F3>& out) const;
    std::array<float, 2> uv(int s, u32 v) const;
    std::array<u8, 4> col(int s, u32 v) const;
    u32 triCount() const { return (u32)T().size() / 3; }
    Tri tri(u32 t) const { auto& p = P(); auto* i = &T()[t * 3]; return {{p[i[0]], p[i[1]], p[i[2]]}}; }
    int triBone(u32 t) const { return B()[T()[t * 3]]; }
    void decode() const;                              // разобрать всё сразу; ошибку запомнить, а не бросить
    Geom fresh() const { Geom g; g.m = m; g.model = model; g.index = index; g.shader = shader; g.lod = lod; g.count = count; g.clusters = clusters; g.tris = tris; g.refs = refs; g.vd = vd; g.md = md; memcpy(g.slot, slot, sizeof slot); return g; }   // копия без разобранного: ею можно пользоваться, пока оригинал проверяют в другом потоке
    void drop() const { Vec<F3>().swap(p_); Vec<u32>().swap(t_); Vec<u16>().swap(b_); }
    bool broken() const { return !error.empty() || badIndex >= 0; }
    mutable Str error; mutable int badIndex = -1;     // несуществующая вершина, на которую ссылается треугольник
private:
    mutable Vec<F3> p_; mutable Vec<u32> t_; mutable Vec<u16> b_;
};

struct Model {
    Vec<u8> d;                 // данные без заголовка
    u32 virt = 0, phys = 0;    // размеры двух блоков
    bool header = false; u32 u0 = 0, u1 = 0;
    size_t dr = 0;             // начало описания модели
    Vec<Bone> bones; Vec<Material> mats;
    std::map<Str, int> boneIx;
    float lodDist[4]{};
    int geomCount[4]{};

    static std::unique_ptr<Model> load(const WStr& path);    // бросает Bad
    const Vec<Geom>& lod(int l) const;                       // пусто, если уровня нет или он не читается
    Vec<int> lods() const;
    int bone(const Str& n) const { auto i = boneIx.find(n); return i == boneIx.end() ? -1 : i->second; }
    Str boneName(int i) const { return i >= 0 && i < (int)bones.size() ? bones[i].name : "?"; }

    // чтение с проверкой границ
    template <class T> T at(size_t o) const { if (o + sizeof(T) > d.size() || o > d.size()) throw Bad(L("адрес за концом файла", "an address past the end of the file")); T v; memcpy(&v, d.data() + o, sizeof(T)); return v; }
    const u8* span(size_t o, size_t n) const { if (o > d.size() || n > d.size() - o) throw Bad(L("данные за концом файла", "data past the end of the file")); return d.data() + o; }
    size_t ptr(size_t o) const;                              // SIZE_MAX: пустой адрес
    static constexpr size_t none = SIZE_MAX;
private:
    mutable Vec<Geom> lod_[4]; mutable bool got_[4]{};
    void parse(); void readGeoms(int l, Vec<Geom>& out) const;
};

// ---- сетка повреждений (лежит в дальней модели)
struct Cage { Vec<V3> node; Vec<V3> held; Vec<double> gap; int first = 72; };   // gap: насколько узел уедет после удара, мм
bool readCage(const Model& m, Cage& c);

// ---- точки света
struct LightGroup { Vec<std::array<float, 4>> p; u32 flags = 0; };   // x, y, z, номер диода
using LightPoints = std::map<Str, LightGroup>;                       // по имени кости
bool readLights(const WStr& zmt, const Str& car, const Vec<Str>& names, LightPoints& out);
bool lightsChecksum(const Vec<u8>& d);
