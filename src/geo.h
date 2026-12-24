// Поиск ближайших точек и поверхностей, связные куски.
#pragma once
#include "base.h"

struct Box { V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9}; void add(V3 p) { for (int i = 0; i < 3; i++) { lo[i] = std::min(lo[i], p[i]); hi[i] = std::max(hi[i], p[i]); } } };

class PointTree {      // дерево точек: ближайшая и все в радиусе
public:
    explicit PointTree(Vec<V3> pts);
    bool empty() const { return p_.empty(); }
    double nearest(V3 q, int* index = nullptr) const;
    template <class F> void within(V3 q, double r, F f) const { if (!p_.empty()) walk(0, (int)p_.size(), q, r * r, f); }
private:
    Vec<V3> p_; Vec<int> id_; Vec<u8> ax_;
    void build(int a, int b);
    void near_(int a, int b, V3 q, double& best, int& at) const;
    template <class F> void walk(int a, int b, V3 q, double r2, F& f) const {
        if (a >= b) return; int m = (a + b) / 2; V3 d = q - p_[m]; if (dot(d, d) <= r2) f(id_[m]); if (b - a == 1) return;
        double s = d[ax_[m]]; if (s <= 0 || s * s <= r2) walk(a, m, q, r2, f); if (s >= 0 || s * s <= r2) walk(m + 1, b, q, r2, f);
    }
};

class TriTree {        // дерево треугольников: ближайшая точка поверхности и все высоты вдоль оси
public:
    explicit TriTree(Vec<Tri> t);
    bool empty() const { return t_.empty(); }
    double nearest(V3 q, V3* at = nullptr) const;
    void along(V3 q, int axis, double sign, Vec<double>& out) const;   // координаты поверхности на прямой через q, умноженные на sign
private:
    struct Node { Box b; int a, n, right; }; Vec<Tri> t_; Vec<Node> node_;
    int build(int a, int b);
};

struct Pieces { Vec<int> of; int count = 0; };          // номер связного куска у каждого треугольника
Pieces pieces(const Vec<F3>& P, const Vec<u32>& T);
Vec<int> cluster(const Vec<V3>& p, double r);           // точки, связанные цепочкой расстояний меньше r
double median(Vec<double> v);
double percentile(Vec<double> v, double q);
