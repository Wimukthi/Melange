// src/core/sparse.h - sparse LU factorisation for the circuit equations.  Internal to the simulator core.  FIXED DESIGN: do not edit.
//
// A circuit matrix has a few entries per row, and the same entries in every Newton iteration and every time step:
// only their values change.  So the work is split the way SPICE splits it:
//   1. During setup the devices ask for the entries they will write (Pattern::slot) and keep the slot numbers.
//   2. Every iteration they add their values into SparseLU::values() by slot, which is a plain array: no search.
//   3. factor() chooses a pivot order the first time (Markowitz order with threshold pivoting) and reuses it
//      afterwards, so a refactorisation only does arithmetic on a fixed structure and allocates nothing.
//      When a reused pivot has become too small for the new values, it chooses the order again.
#pragma once
#include <complex>
#include <memory>
#include <utility>
#include <vector>

namespace ohm::sim {

/// The positions of the entries of an n x n matrix.  Slot 0 is the trash slot: entries in a row or column of
/// ground (-1) land there, so a device can add to every slot it holds without checking for ground.
class Pattern {
public:
    explicit Pattern(int n);
    int n() const { return n_; }
    /// The slot of entry (row, col), created on first use.  The same entry always gives the same slot.  row or col -1: 0.
    /// Throws std::out_of_range for an index outside -1 .. n-1.
    int slot(int row, int col);
    struct Entry { int row = -1, col = -1; };
    /// Indexed by slot; entries()[0] is the trash slot {-1, -1}.
    const std::vector<Entry>& entries() const { return entries_; }
    int size() const { return static_cast<int>(entries_.size()); }
private:
    int n_;
    std::vector<Entry> entries_;
    std::vector<std::vector<std::pair<int, int>>> rows_;     ///< per row: (col, slot), for slot()
};

/// T is double (DC and transient) or std::complex<double> (AC builds a complex one from the same pattern).
template <class T> class SparseLU {
public:
    explicit SparseLU(const Pattern& p);

    int n() const { return n_; }
    /// One value per slot of the pattern.  The caller fills these; factor() does not change them.
    std::vector<T>& values() { return values_; }
    const std::vector<T>& values() const { return values_; }
    /// Sets every value (trash slot included) to zero.
    void clear();

    /// Factors the matrix in values().  False when it is singular: no pivot of magnitude above 1e-18 can be found
    /// for some column even after choosing the pivot order again.  After the first successful call with a given
    /// structure, further calls allocate nothing unless the pivot order has to be chosen again.
    /// Pivot choice: among the candidates of magnitude >= 1e-3 times the largest in their column, the one with the
    /// smallest Markowitz cost (row count - 1) * (column count - 1); ties go to the larger magnitude.
    bool factor();
    /// Solves A x = b with the last successful factorisation; b becomes x.  b has n() entries.  Allocates nothing.
    void solve(std::vector<T>& b) const;

    /// After factor() returned false: an unknown that could not be given a pivot (for the error message), else -1.
    int singularUnknown() const { return singular_; }
    /// Entries in L and U that are not in the pattern (fill-in) with the present pivot order.
    int fillIn() const { return fillIn_; }
    /// How often the pivot order was chosen, the first time included (a kept order used again does not count).
    int orderings() const { return orderings_; }

    ~SparseLU();
    SparseLU(SparseLU&&) noexcept;
    SparseLU& operator=(SparseLU&&) noexcept;
    SparseLU(const SparseLU&) = delete;
    SparseLU& operator=(const SparseLU&) = delete;

private:
    struct Factor;                  ///< the factorisation's own storage, defined by the implementation
    /// Pivot orders kept: a switching circuit goes to and fro between a few states, and each may need its own order.
    static constexpr size_t kOrders = 4;
    bool replayWith(Factor& f);     ///< refactors with f's recorded order; false when a pivot became too small
    int n_ = 0, singular_ = -1, fillIn_ = 0, orderings_ = 0;
    std::vector<T> values_;
    std::vector<T> factored_;       ///< the values of the factorisation in use: the same again needs no work
    bool valid_ = false;            ///< factors_[0] holds the factorisation of factored_
    std::vector<std::unique_ptr<Factor>> factors_;   ///< the pivot orders, the one in use first, then by last use
};

extern template class SparseLU<double>;
extern template class SparseLU<std::complex<double>>;

}  // namespace ohm::sim
