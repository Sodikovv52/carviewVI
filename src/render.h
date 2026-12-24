// Отрисовка машины через Direct3D 11.
#pragma once
#include "car.h"
#include "image.h"
#include <d3d11.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

struct M34 { double m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}; V3 dir(V3 v) const; V3 pt(V3 v) const; V3 back(V3 v) const; };   // поворот и сдвиг
M34 operator*(const M34& a, const M34& b); M34 shift(V3 v); M34 rotation(V3 axis, double deg);
using Cam6 = std::array<double, 6>;
struct Basis { V3 e, f, r, u; }; Basis basis(const Cam6& c);

struct ViewState {
    Str variant; int level = -1, mode = 0; bool wire = false, night = false, points = false; std::set<Str> lights, on, off; std::map<Str, double> mov; double spin = 0; Cam6 cam{4.2, 5.2, 1.7, 0, .2, .35}; double fov = 35; int phase = -1; bool hasSel = false; V3 sel;
    bool blinks() const { return phase < 0 && (lights.count("siren") || lights.count("ind_l") || lights.count("ind_r")); }
};
struct Mesh { Str file, part; int model, index, shader; u32 hash; u64 tex; bool sheet; Kind kind; u32 i0, ni; int v0; };
struct LevelData { ComPtr<ID3D11Buffer> vb, ib; Vec<Mesh> mesh; };
struct Hit { Str file, part, bone, kind, panel, tex; int shader; u32 hash; int model, index, panelNo; V3 at; double dist; };

class Gpu {
public:
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx;
    bool init(Str& error);
    struct Prog; std::shared_ptr<Prog> p;
};

class Scene {
public:
    std::shared_ptr<Build> b; std::map<Str, Str> brokenParts;
    Scene(Gpu& g, std::shared_ptr<Build> b);        // до этого вызвать b->prepare(родная)
    Vec<int> levels() const;                              // дальность*4 + уровень
    static Str levelKey(int l); static Str levelTitle(int l);
    int levelOf(const ViewState& s) const;
    const Variant& variant(const ViewState& s) const;
    bool partOn(const ViewState& s, const Str& stem) const; bool partOf(const Variant& v, const Str& stem) const;
    void draw(const ViewState& s, ID3D11RenderTargetView* rt, ID3D11DepthStencilView* ds, int x, int y, int w, int h, double ms);
    bool pick(const ViewState& s, double nx, double ny, double aspect, Hit& hit);     // nx, ny: -1..1
    bool showsUnknown(const ViewState& s) const { return unknown_; }
private:
    struct Bn { Str name; int parent; V3 pos; }; Vec<Bn> bone_; std::unordered_map<Str, int> ix_; std::map<int, LevelData> level_; Vec<M34> D_; Vec<std::array<float, 3>> lit_; Vec<bool> lights_; float drl_ = 0; bool unknown_ = false;
    std::map<Str, std::array<V3, 8>> siren_; Vec<Str> altA_, altB_; std::map<Str, PointTree> near_;
    Gpu& g_; ComPtr<ID3D11Buffer> bones_, tones_; ComPtr<ID3D11ShaderResourceView> bonesV_, tonesV_, sheet_, mask_; Str maskName_; bool maskOk_ = false;
    int id(const Str& n) const { auto i = ix_.find(n); return i == ix_.end() ? -1 : i->second; }
    LevelData& need(int l); void pose(const ViewState& s, double ms); bool visible(const ViewState& s, const Mesh& m) const { return m.part.empty() || partOn(s, m.part); }
    void loadMask(const Variant& v);
};
bool renderImage(Gpu& g, Scene& s, const ViewState& v, int w, int h, Image& im);      // картинка без окна
bool parseCam(const Str& s, Cam6& c);
