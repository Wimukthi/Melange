// Acceptance tests of the sparse LU (src/core/sparse.h), checked against a dense solve.  Read-only.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <random>
#include <stdexcept>
#include "../src/core/sparse.h"
#include "alloc.h"
#include "check.h"
using namespace ohm::sim;
using cd = std::complex<double>;

namespace {
/// A matrix built from (row, col, value) triples: the sparse one through slots, and a dense copy for the reference.
template <class T> struct Mat {
    int n; Pattern p; std::vector<std::tuple<int, int, T>> e;
    explicit Mat(int size) : n(size), p(size) {}
    void add(int r, int c, T v) { p.slot(r, c); e.emplace_back(r, c, v); }
    void fill(SparseLU<T>& lu) const { lu.clear(); for (auto& [r, c, v] : e) lu.values()[(size_t) const_cast<Pattern&>(p).slot(r, c)] += v; }
    std::vector<T> dense() const { std::vector<T> a((size_t) n * n); for (auto& [r, c, v] : e) if (r >= 0 && c >= 0) a[(size_t) r * n + c] += v; return a; }
};
template <class T> std::vector<T> denseSolve(std::vector<T> a, std::vector<T> b, int n) {
    for (int k = 0; k < n; ++k) {
        int piv = k; for (int r = k + 1; r < n; ++r) if (std::abs(a[(size_t) r * n + k]) > std::abs(a[(size_t) piv * n + k])) piv = r;
        for (int c = 0; c < n; ++c) std::swap(a[(size_t) k * n + c], a[(size_t) piv * n + c]); std::swap(b[k], b[piv]);
        for (int r = k + 1; r < n; ++r) { const T f = a[(size_t) r * n + k] / a[(size_t) k * n + k]; for (int c = k; c < n; ++c) a[(size_t) r * n + c] -= f * a[(size_t) k * n + c]; b[r] -= f * b[k]; }
    }
    for (int r = n - 1; r >= 0; --r) { T s = b[r]; for (int c = r + 1; c < n; ++c) s -= a[(size_t) r * n + c] * b[c]; b[r] = s / a[(size_t) r * n + r]; }
    return b;
}
/// A random circuit matrix: nodes joined in a chain and at random (conductances 1e-3 .. 1e3 S, some to ground, written
/// with the -1 index), and voltage sources from distinct nodes to ground with their zero diagonal, like modified nodal analysis.
Mat<double> circuit(int nodes, int sources, int extra, std::mt19937& rng) {
    Mat<double> m(nodes + sources); std::uniform_real_distribution<double> lg(-3, 3); std::uniform_int_distribution<int> pick(-1, nodes - 1);
    auto g = [&](int a, int b, double v) { m.add(a, a, v); m.add(b, b, v); m.add(a, b, -v); m.add(b, a, -v); };
    for (int k = 0; k < nodes; ++k) g(k, k + 1 < nodes ? k + 1 : -1, std::pow(10.0, lg(rng)));
    for (int k = 0; k < extra; ++k) { const int a = pick(rng), b = pick(rng); if (a != b) g(a, b, std::pow(10.0, lg(rng))); }
    for (int s = 0; s < sources; ++s) { const int node = (s * 7919) % nodes, br = nodes + s; m.add(node, br, 1); m.add(br, node, 1); m.add(br, br, 0); }
    return m;
}
template <class T> double worst(const std::vector<T>& a, const std::vector<T>& b) { double w = 0; for (size_t k = 0; k < a.size(); ++k) w = std::max(w, std::abs(a[k] - b[k]) / (1e-9 + std::abs(b[k]))); return w; }
}  // namespace

TEST(sparse_pattern) {
    Pattern p(3); CHECK(p.size() == 1); CHECK(p.slot(-1, 2) == 0 && p.slot(1, -1) == 0 && p.slot(-1, -1) == 0); const int a = p.slot(0, 1); CHECK(a > 0); CHECK(p.slot(0, 1) == a); CHECK(p.slot(1, 0) != a); CHECK(p.size() == 3);
    CHECK(p.entries()[(size_t) a].row == 0 && p.entries()[(size_t) a].col == 1 && p.entries()[0].row == -1);
    bool threw = false; try { p.slot(3, 0); } catch (const std::out_of_range&) { threw = true; } CHECK(threw); threw = false; try { p.slot(0, -2); } catch (const std::out_of_range&) { threw = true; } CHECK(threw);
}
TEST(sparse_small) {
    Mat<double> m(3); m.add(0, 0, 2); m.add(0, 1, -1); m.add(1, 0, -1); m.add(1, 1, 2); m.add(1, 2, -1); m.add(2, 1, -1); m.add(2, 2, 2); m.add(-1, 0, 99); m.add(2, -1, 99);
    SparseLU<double> lu(m.p); CHECK(lu.n() == 3); CHECK(lu.values().size() == (size_t) m.p.size()); m.fill(lu); const auto before = lu.values(); CHECK(lu.factor()); CHECK(lu.values() == before);   // factor() leaves the values alone
    std::vector<double> b{1, 0, 1}; lu.solve(b); NEAR(b[0], 1, 1e-12); NEAR(b[1], 1, 1e-12); NEAR(b[2], 1, 1e-12); CHECK(lu.orderings() == 1);
    Mat<double> z(2); z.add(0, 1, 1); z.add(1, 0, 1); z.add(0, 0, 0); z.add(1, 1, 0); SparseLU<double> lz(z.p); z.fill(lz); CHECK(lz.factor()); std::vector<double> c{3, 4}; lz.solve(c); NEAR(c[0], 4, 1e-12); NEAR(c[1], 3, 1e-12);   // needs pivoting
}
TEST(sparse_matches_dense) {
    std::mt19937 rng(12345);
    for (int round = 0; round < 40; ++round) {
        const int nodes = 2 + round * 3, sources = round % 5, extra = nodes * (1 + round % 3); auto m = circuit(nodes, sources, extra, rng); const int n = m.n;
        SparseLU<double> lu(m.p); m.fill(lu); CHECK_MSG(lu.factor(), std::to_string(round)); std::vector<double> b(n); std::uniform_real_distribution<double> u(-1, 1); for (auto& v : b) v = u(rng);
        const auto want = denseSolve(m.dense(), b, n); lu.solve(b); CHECK_MSG(worst(b, want) < 1e-6, "round " + std::to_string(round) + ": " + std::to_string(worst(b, want)));
    }
}
TEST(sparse_refactor_reuses_order) {
    std::mt19937 rng(7); auto m = circuit(80, 4, 160, rng); SparseLU<double> lu(m.p); m.fill(lu); CHECK(lu.factor()); CHECK(lu.orderings() == 1);
    std::uniform_real_distribution<double> scale(0.5, 2); const auto base = m.e;
    for (int it = 0; it < 50; ++it) {                       // values change by up to a factor of 2, like Newton iterations: the order is kept
        m.e = base; for (auto& [r, c, v] : m.e) v *= scale(rng); m.fill(lu); CHECK(lu.factor()); std::vector<double> b(m.n, 1.0); const auto want = denseSolve(m.dense(), b, m.n); lu.solve(b); CHECK(worst(b, want) < 1e-6);
    }
    CHECK_MSG(lu.orderings() <= 10, std::to_string(lu.orderings()) + " orderings in 51 factorisations");
    Mat<double> t(2); t.add(0, 0, 5); t.add(0, 1, 1); t.add(1, 0, 1); t.add(1, 1, 0); SparseLU<double> lt(t.p); t.fill(lt); CHECK(lt.factor());
    std::get<2>(t.e[0]) = 0; t.fill(lt); CHECK(lt.factor()); std::vector<double> b{1, 5}; lt.solve(b); NEAR(b[0], 5, 1e-12); NEAR(b[1], 1, 1e-12); CHECK(lt.orderings() == 2);   // the first pivot (the 5) became 0
}
TEST(sparse_singular) {
    Mat<double> m(3); m.add(0, 0, 1); m.add(0, 1, -1); m.add(1, 0, -1); m.add(1, 1, 1); m.add(2, 2, 5);     // nodes 0 and 1 float together
    SparseLU<double> lu(m.p); m.fill(lu); CHECK(!lu.factor()); CHECK(lu.singularUnknown() == 0 || lu.singularUnknown() == 1);
    Mat<double> v(2); v.add(0, 1, 1); v.add(1, 0, 1); v.add(0, 0, 0); SparseLU<double> lv(v.p); v.fill(lv); CHECK(lv.factor()); lv.clear(); CHECK(!lv.factor());   // all zero
    m.add(0, 0, 1e-12); m.fill(lu); CHECK(lu.factor()); CHECK(lu.singularUnknown() == -1);   // gmin makes it solvable
}
TEST(sparse_complex) {
    std::mt19937 rng(99); auto r = circuit(60, 3, 100, rng); Mat<cd> m(r.n); std::uniform_real_distribution<double> lg(-9, -3);
    for (auto& [a, b, v] : r.e) m.add(a, b, v); for (int k = 0; k < 60; k += 3) m.add(k, k, cd(0, std::pow(10.0, lg(rng)) * 2 * 3.14159 * 1e4));   // capacitors to ground
    SparseLU<cd> lu(m.p); m.fill(lu); CHECK(lu.factor()); std::vector<cd> b(m.n, cd(0, 0)); b[5] = cd(1, 0); b[m.n - 1] = cd(0, 1); const auto want = denseSolve(m.dense(), b, m.n); lu.solve(b); CHECK(worst(b, want) < 1e-6);
}
TEST(sparse_ladder_no_fill) {
    const int n = 3000; Mat<double> m(n); for (int k = 0; k < n; ++k) { m.add(k, k, 2.001); if (k > 0) m.add(k, k - 1, -1); if (k + 1 < n) m.add(k, k + 1, -1); }
    SparseLU<double> lu(m.p); m.fill(lu); CHECK(lu.factor()); CHECK_MSG(lu.fillIn() == 0, std::to_string(lu.fillIn()) + " fill-in in a tridiagonal matrix");
}
TEST(sparse_grid_speed_and_no_allocation) {
    const int side = 60, n = side * side; Mat<double> m(n);                       // a resistor mesh of 3600 nodes, the corner grounded
    auto g = [&](int a, int b) { m.add(a, a, 1); if (b >= 0) { m.add(b, b, 1); m.add(a, b, -1); m.add(b, a, -1); } };
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) { const int k = y * side + x; if (x + 1 < side) g(k, k + 1); if (y + 1 < side) g(k, k + side); } g(0, -1);
    SparseLU<double> lu(m.p); m.fill(lu); CHECK(lu.factor()); CHECK_MSG(lu.fillIn() < 40 * (int) m.e.size(), std::to_string(lu.fillIn()) + " fill-in");
    std::vector<double> b(n, 0.0); b[(size_t) n - 1] = 1; const long long before = g_allocations.load();
    const auto t = std::chrono::steady_clock::now(); const int rounds = 20;
    for (int i = 0; i < rounds; ++i) { m.fill(lu); if (!lu.factor()) break; std::fill(b.begin(), b.end(), 0.0); b[(size_t) n - 1] = 1; lu.solve(b); }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / rounds;
    std::printf("  %.2f ms per factor and solve, %d fill-in\n", ms, lu.fillIn()); CHECK(ms < 15); CHECK_MSG(g_allocations.load() == before, std::to_string(g_allocations.load() - before) + " allocations while refactoring");
    CHECK(b[(size_t) n - 1] > b[(size_t) n / 2] && b[(size_t) n / 2] > 0);   // the voltage falls towards the grounded corner
}
TEST(sparse_refactor_speed) {    // the live-scope case: a 40 x 40 RC mesh (diagonal from the capacitors) refactored with new values every Newton step
    const int side = 40, n = side * side; Mat<double> m(n);
    auto g = [&](int a, int b, double v) { m.add(a, a, v); m.add(b, b, v); m.add(a, b, -v); m.add(b, a, -v); };
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) { const int k = y * side + x; m.add(k, k, 2e-3); if (x + 1 < side) g(k, k + 1, 0.01); if (y + 1 < side) g(k, k + side, 0.01); }
    SparseLU<double> lu(m.p); m.fill(lu); CHECK(lu.factor()); const int orderings = lu.orderings(); std::vector<double> b(n, 0.0);
    const long long before = g_allocations.load(); double ms = 1e9;   // the fastest round: other programs only make one slower
    for (int i = 0; i < 50; ++i) {
        const auto t = std::chrono::steady_clock::now(); m.fill(lu); lu.values()[1] *= 1.0 + 1e-3 * i; if (!lu.factor()) break; std::fill(b.begin(), b.end(), 0.0); b[0] = 1; lu.solve(b);
        ms = std::min(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    }
    const long long after = g_allocations.load();
    std::printf("  %.3f ms per refactor and solve, 1600 nodes\n", ms); CHECK_MSG(ms < 0.8, "a refactor with the recorded order must do only the arithmetic");
    CHECK_MSG(lu.orderings() == orderings, "the recorded order is kept"); CHECK(after == before); CHECK(b[0] > b[1] && b[1] > b[(size_t) n - 1] && b[(size_t) n - 1] > 0);
}
TEST(sparse_moves) { Pattern p(2); p.slot(0, 0); p.slot(1, 1); SparseLU<double> a(p); a.values()[1] = 2; a.values()[2] = 4; SparseLU<double> b(std::move(a)); CHECK(b.factor()); std::vector<double> x{2, 2}; b.solve(x); NEAR(x[0], 1, 1e-15); NEAR(x[1], 0.5, 1e-15); }
TEST(sparse_switching_keeps_orders) {   // two states whose pivots each break the other's order: two searches, then reuse
    Mat<double> t(2); t.add(0, 0, 5); t.add(0, 1, 1); t.add(1, 0, 1); t.add(1, 1, 0); SparseLU<double> lu(t.p);
    for (int k = 0; k < 20; ++k) {
        const bool on = k % 2 == 0;
        std::get<2>(t.e[0]) = on ? 5 : 0; std::get<2>(t.e[3]) = on ? 0 : 4; t.fill(lu); CHECK(lu.factor());
        std::vector<double> b{1, 5}; const auto want = denseSolve(t.dense(), b, 2); lu.solve(b); CHECK(worst(b, want) < 1e-12);
    }
    CHECK_MSG(lu.orderings() == 2, std::to_string(lu.orderings()) + " orderings");
    t.fill(lu); CHECK(lu.factor()); std::vector<double> b{1, 5}; const auto want = denseSolve(t.dense(), b, 2); lu.solve(b); CHECK(worst(b, want) < 1e-12);   // the same matrix again: no work, the same answer
}
