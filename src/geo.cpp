#include "geo.h"
#include <numeric>

PointTree::PointTree(Vec<V3> pts) : p_(std::move(pts)), id_(p_.size()), ax_(p_.size()) { std::iota(id_.begin(), id_.end(), 0); build(0, (int)p_.size()); Vec<V3> q(p_.size()); for (size_t i = 0; i < q.size(); i++) q[i] = p_[id_[i]]; p_ = std::move(q); }
void PointTree::build(int a, int b) {
    if (a >= b) return; Box x; for (int i = a; i < b; i++) x.add(p_[id_[i]]);
    int m = (a + b) / 2, k = 0; V3 s = x.hi - x.lo; if (s.y > s[k]) k = 1; if (s.z > s[k]) k = 2; ax_[m] = (u8)k;
    std::nth_element(id_.begin() + a, id_.begin() + m, id_.begin() + b, [&](int i, int j) { return p_[i][k] < p_[j][k]; }); build(a, m); build(m + 1, b);
}
void PointTree::near_(int a, int b, V3 q, double& best, int& at) const {
    if (a >= b) return; int m = (a + b) / 2; V3 d = q - p_[m]; double e = dot(d, d); if (e < best) { best = e; at = m; } if (b - a == 1) return;
    double s = d[ax_[m]]; if (s < 0) { near_(a, m, q, best, at); if (s * s < best) near_(m + 1, b, q, best, at); } else { near_(m + 1, b, q, best, at); if (s * s < best) near_(a, m, q, best, at); }
}
double PointTree::nearest(V3 q, int* index) const { double b = 1e18; int at = -1; near_(0, (int)p_.size(), q, b, at); if (index) *index = at < 0 ? -1 : id_[at]; return std::sqrt(b); }

TriTree::TriTree(Vec<Tri> t) : t_(std::move(t)) { t_.erase(std::remove_if(t_.begin(), t_.end(), [](const Tri& x) { return x.area() < 1e-10; }), t_.end()); if (!t_.empty()) { node_.reserve(t_.size()); build(0, (int)t_.size()); } }
int TriTree::build(int a, int b) {
    int me = (int)node_.size(); node_.push_back({}); Box x, c; for (int i = a; i < b; i++) { for (auto& p : t_[i].p) x.add(p); c.add(t_[i].mid()); }
    node_[me] = {x, a, b - a, 0}; if (b - a <= 6) return me;
    int k = 0, m = (a + b) / 2; V3 s = c.hi - c.lo; if (s.y > s[k]) k = 1; if (s.z > s[k]) k = 2;
    std::nth_element(t_.begin() + a, t_.begin() + m, t_.begin() + b, [k](const Tri& u, const Tri& v) { return u.p[0][k] + u.p[1][k] + u.p[2][k] < v.p[0][k] + v.p[1][k] + v.p[2][k]; });
    node_[me].n = 0; build(a, m); int r = build(m, b); node_[me].right = r; return me;
}
static V3 closest(V3 p, const Tri& t) {
    V3 a = t.p[0], b = t.p[1], c = t.p[2], ab = b - a, ac = c - a, ap = p - a; double d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
    V3 bp = p - b; double d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b;
    double vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    V3 cp = p - c; double d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c;
    double vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    double va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    double k = 1 / (va + vb + vc); return a + ab * (vb * k) + ac * (vc * k);
}
double TriTree::nearest(V3 q, V3* at) const {
    double best = 1e18; if (t_.empty()) return 1e9; int st[96], n = 0; st[n++] = 0;
    auto dist = [&](const Box& b) { double s = 0; for (int i = 0; i < 3; i++) { double e = std::max({b.lo[i] - q[i], 0., q[i] - b.hi[i]}); s += e * e; } return s; };
    while (n) {
        const Node& x = node_[st[--n]]; if (dist(x.b) >= best) continue;
        if (x.n) { for (int i = x.a; i < x.a + x.n; i++) { V3 c = closest(q, t_[i]), d = c - q; double e = dot(d, d); if (e < best) { best = e; if (at) *at = c; } } continue; }
        int l = int(&x - node_.data()) + 1, r = x.right; if (dist(node_[l].b) < dist(node_[r].b)) std::swap(l, r); st[n++] = l; st[n++] = r;
    }
    return std::sqrt(best);
}
void TriTree::along(V3 q, int k, double sg, Vec<double>& out) const {
    out.clear(); if (t_.empty()) return; int u = k == 0 ? 1 : 0, w = k == 2 ? 1 : 2, st[96], n = 0; st[n++] = 0; double x = q[u], y = q[w];
    while (n) {
        int id = st[--n]; const Node& o = node_[id]; if (x < o.b.lo[u] - 1e-9 || x > o.b.hi[u] + 1e-9 || y < o.b.lo[w] - 1e-9 || y > o.b.hi[w] + 1e-9) continue;
        if (!o.n) { st[n++] = id + 1; st[n++] = o.right; continue; }
        for (int i = o.a; i < o.a + o.n; i++) {
            const V3 *p = t_[i].p; double ax = p[0][u], ay = p[0][w], bx = p[1][u] - ax, by = p[1][w] - ay, cx = p[2][u] - ax, cy = p[2][w] - ay, d = bx * cy - cx * by; if (std::abs(d) < 1e-10) continue;
            double s = ((x - ax) * cy - cx * (y - ay)) / d, t = (bx * (y - ay) - (x - ax) * by) / d; if (s < -1e-6 || t < -1e-6 || s + t > 1 + 1e-6) continue;
            out.push_back((p[0][k] + s * (p[1][k] - p[0][k]) + t * (p[2][k] - p[0][k])) * sg);
        }
    }
}

static int root(Vec<int>& u, int a) { while (u[a] != a) a = u[a] = u[u[a]]; return a; }
Pieces pieces(const Vec<F3>& P, const Vec<u32>& T) {
    // вершины, совпавшие с точностью 0,02 мм, считаются одной
    size_t cap = 16; while (cap < P.size() * 2) cap *= 2; Vec<int> tab(cap, -1), same(P.size()); Vec<std::array<int, 3>> key(P.size());
    for (size_t i = 0; i < P.size(); i++) {
        key[i] = {(int)std::nearbyint(P[i].x / 2e-5), (int)std::nearbyint(P[i].y / 2e-5), (int)std::nearbyint(P[i].z / 2e-5)};
        size_t h = (u32(key[i][0]) * 73856093u ^ u32(key[i][1]) * 19349663u ^ u32(key[i][2]) * 83492791u) & (cap - 1);
        while (tab[h] >= 0 && key[tab[h]] != key[i]) h = (h + 1) & (cap - 1);
        if (tab[h] < 0) tab[h] = (int)i; same[i] = tab[h];
    }
    Vec<int> u(P.size()); std::iota(u.begin(), u.end(), 0);
    for (size_t i = 0; i + 2 < T.size(); i += 3) { int a = root(u, same[T[i]]); for (int k = 1; k < 3; k++) { int b = root(u, same[T[i + k]]); if (a != b) u[b] = a; } }
    Pieces r; r.of.resize(T.size() / 3); Vec<int> no(P.size(), -1); for (size_t t = 0; t < r.of.size(); t++) { int a = root(u, same[T[t * 3]]); if (no[a] < 0) no[a] = r.count++; r.of[t] = no[a]; } return r;
}
Vec<int> cluster(const Vec<V3>& p, double d) {
    Vec<int> u(p.size()), no(p.size(), -1), out; std::iota(u.begin(), u.end(), 0);
    for (size_t i = 0; i < p.size(); i++) for (size_t j = 0; j < i; j++) if (len(p[i] - p[j]) <= d) { int a = root(u, (int)i), b = root(u, (int)j); if (a != b) u[a] = b; }
    int n = 0; for (size_t i = 0; i < p.size(); i++) { int a = root(u, (int)i); if (no[a] < 0) no[a] = n++; out.push_back(no[a]); } return out;
}
double percentile(Vec<double> v, double q) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); double x = q / 100 * (v.size() - 1); size_t i = (size_t)x; return i + 1 < v.size() ? v[i] + (v[i + 1] - v[i]) * (x - i) : v[i]; }
double median(Vec<double> v) { return percentile(std::move(v), 50); }
