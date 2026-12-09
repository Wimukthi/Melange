// src/core/sim_sparse.cpp - the sparse LU of sparse.h and the matrix pattern.
//
// The matrix keeps its pattern (Pattern::slot); factor() chooses a Markowitz pivot order once and reuses it.
// A 3x3 example worked out before the tests: A = [[2,-1,0],[-1,2,-1],[0,-1,2]], b = (1,0,1): the order is the
// identity, L carries the multipliers -1/2 and -2/3, U = [[2,-1,0],[0,3/2,-1],[0,0,4/3]], the solve gives
// x = (1,1,1) and fillIn() is 0.
//
// The factorisation lives in one flat value array (the Factor, in sim_sparse_factor.h): every entry the
// elimination ever creates - an original entry, a fill-in, or one consumed at its pivot step whose position then
// keeps the multiplier - has a fixed position in it.  The search records, per step, the rows it eliminates, the
// position of each multiplier and the positions its updates write to, as flat int arrays.  A refactor with the
// recorded order is then only arithmetic: zero the array, scatter values() into the slots' positions, replay the
// steps.  No merging, no allocation.  When a pivot becomes too small the order is chosen again and rebuilt.
#include "sparse.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ohm::sim {

// ---------------------------------------------------------------- Pattern

Pattern::Pattern(int n) : n_(n) {
    entries_.push_back(Entry{ -1, -1 });            // the trash slot
    rows_.resize(static_cast<size_t>(n));
}

int Pattern::slot(int row, int col) {
    if (row < -1 || row >= n_ || col < -1 || col >= n_) throw std::out_of_range("Pattern::slot");
    if (row < 0 || col < 0) return 0;
    auto& entries = rows_[static_cast<size_t>(row)];
    for (const auto& entry : entries)
        if (entry.first == col) return entry.second;
    const int s = static_cast<int>(entries_.size());
    entries_.push_back(Entry{ row, col });
    entries.push_back({ col, s });
    return s;
}

}  // namespace ohm::sim

// The Factor, with the flat value array, the search and the replay; it opens namespace ohm::sim itself.
#include "sim_sparse_factor.h"

namespace ohm::sim {

// ---------------------------------------------------------------- SparseLU

template <class T>
SparseLU<T>::SparseLU(const Pattern& p) : n_(p.n()), values_(static_cast<size_t>(p.size())) {
    f_ = std::make_unique<Factor>(n_, p.size());
    f_->buildInit(p);
}

template <class T>
void SparseLU<T>::clear() {
    std::fill(values_.begin(), values_.end(), T{});
}

template <class T>
bool SparseLU<T>::factor() {
    Factor& f = *f_;
    if (f.recorded) {
        // The recorded order: zero the flat array, scatter the values into the slots' positions and eliminate
        // in the recorded order.  Arithmetic only, no allocation.
        std::fill(f.vals.begin(), f.vals.end(), T{});
        for (int s = 1; s < f.patternSize; ++s)
            f.vals[s - 1] = values_[s];
        for (int k = 0; k < n_; ++k)
            if (!f.replay(k)) {
                f.recorded = false;       // a pivot became too small: choose the order again
                break;
            }
        if (f.recorded) return true;
    }
    // Choose the pivot order: from the values, step by step, recording the order and the whole structure.
    ++orderings_;
    f.resetFrom(values_);
    f.prepareSearch();
    for (int k = 0; k < n_; ++k) {
        int rp = -1, cp = -1;
        if (!f.choosePivot(rp, cp)) {
            for (int r = 0; r < n_; ++r)
                if (!f.usedRow[r]) { singular_ = r; break; }
            f.recorded = false;
            return false;
        }
        f.stepSearch(k, rp, cp);
    }
    f.recMark.push_back(static_cast<int>(f.recUpd.size()));   // the end of the last record's update list
    f.flatten();
    fillIn_ = f.nextPos - (f.patternSize - 1);
    singular_ = -1;
    f.recorded = true;
    return true;
}

template <class T>
void SparseLU<T>::solve(std::vector<T>& b) const {
    Factor& f = *f_;
    const int n = n_;
    std::vector<T>& work = f.work;
    // Forward with L: b'[k] = b[rowPerm[k]], then subtract the multipliers of the steps that eliminated the row.
    for (int k = 0; k < n; ++k) {
        const int r = f.rowPerm[k];
        T y = b[r];
        for (int i = f.lsOff[r]; i < f.lsOff[r + 1]; ++i)
            y -= f.vals[f.lsPos[i]] * work[f.lsStep[i]];
        work[k] = y;
    }
    // Backward with U: the rows of U are the pivot rows, their final entries read from the flat array.
    for (int k = n - 1; k >= 0; --k) {
        const int r = f.rowPerm[k];
        const int diagCol = f.colPerm[k];
        T s = work[k], diag{};
        for (int i = f.finOff[r]; i < f.finOff[r + 1]; ++i) {
            if (f.finCol[i] == diagCol) diag = f.vals[f.finPos[i]];
            else s -= f.vals[f.finPos[i]] * work[f.colPos[f.finCol[i]]];
        }
        work[k] = s / diag;
    }
    for (int k = 0; k < n; ++k)
        b[f.colPerm[k]] = work[k];
}

template <class T>
SparseLU<T>::~SparseLU() = default;
template <class T>
SparseLU<T>::SparseLU(SparseLU&&) noexcept = default;
template <class T>
SparseLU<T>& SparseLU<T>::operator=(SparseLU&&) noexcept = default;

template class SparseLU<double>;
template class SparseLU<std::complex<double>>;

}  // namespace ohm::sim