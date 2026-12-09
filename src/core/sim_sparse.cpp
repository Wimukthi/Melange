// src/core/sim_sparse.cpp - the sparse LU of sparse.h and the matrix pattern.
//
// The matrix keeps its pattern (Pattern::slot); factor() chooses a Markowitz pivot order once and reuses it.
// A 3x3 example worked out before the tests: A = [[2,-1,0],[-1,2,-1],[0,-1,2]], b = (1,0,1): the order is the
// identity, L carries the multipliers -1/2 and -2/3, U = [[2,-1,0],[0,3/2,-1],[0,0,4/3]], the solve gives
// x = (1,1,1) and fillIn() is 0.
//
// Factorisation keeps the matrix as rows of (column, value), each row sorted by column, plus the list of the
// remaining rows of every column.  One step picks a pivot, consumes its column in every row that has an entry
// there and merges the pivot row into those rows: the columns only the pivot row has are the fill-in.  Entries
// that become exactly zero stay, so the structure depends on the order only and a later factor() can replay the
// recorded order on new values without searching or allocating.
#include "sparse.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ohm::sim {
namespace {
/// A pivot must be at least kThreshold times the largest entry of its column, and above kTiny to count at all.
constexpr double kThreshold = 1e-3;
constexpr double kTiny = 1e-18;
}  // namespace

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

// ---------------------------------------------------------------- Factor

template <class T>
struct SparseLU<T>::Factor {
    explicit Factor(int size, int patternSize)
        : n(size), patternSize(patternSize), work(size), scratch(size + 1),
          rowPerm(size), colPerm(size), pivPos(size), colPos(size),
          usedRow(size, 0), usedCol(size, 0) {
        rows.resize(static_cast<size_t>(size));
        colRows.resize(static_cast<size_t>(size));
        lSteps.resize(static_cast<size_t>(size));
        lVals.resize(static_cast<size_t>(size));
        elim.resize(static_cast<size_t>(size));
        initCol.resize(static_cast<size_t>(size));
        initSlot.resize(static_cast<size_t>(size));
    }

    int n = 0;
    int patternSize = 0;                ///< pattern.size(), for fillIn()
    bool recorded = false;              ///< a usable pivot order and structure is recorded

    std::vector<T> work;                ///< solve()'s scratch, size n, allocated once
    std::vector<std::pair<int, T>> scratch;   ///< the merge buffer of one elimination, size n + 1

    std::vector<int> rowPerm, colPerm, pivPos;   ///< step k: the original row, column and pivot-value position
    std::vector<int> colPos;                      ///< the inverse of colPerm
    struct Elim { int row, colPos, lIdx; };
    std::vector<std::vector<Elim>> elim;          ///< step k: the rows it eliminates, with the positions they need
    std::vector<std::vector<int>> lSteps;         ///< row r: the steps that eliminated it; lVals the multipliers
    std::vector<std::vector<T>> lVals;

    std::vector<std::vector<std::pair<int, T>>> rows;   ///< the working matrix, each row sorted by column
    std::vector<std::vector<int>> colRows;              ///< colRows[c]: the remaining rows with an entry at column c
    std::vector<unsigned char> usedRow, usedCol;        ///< 1 once the row / column has a pivot
    std::vector<int> cols;                             ///< the remaining columns of the search, fewest entries first
    std::vector<std::pair<int, double>> scan;          ///< the candidates of one column during the search

    std::vector<std::vector<int>> initCol, initSlot;   ///< the original entries of each row, sorted by column

    /// The original entries of every row from the pattern, sorted by column: initCol[r], initSlot[r].
    void buildInit(const Pattern& p) {
        for (int s = 1; s < p.size(); ++s) {
            const auto& e = p.entries()[static_cast<size_t>(s)];
            initCol[e.row].push_back(e.col);
            initSlot[e.row].push_back(s);
        }
        for (int r = 0; r < n; ++r) {
            auto& initCols = initCol[static_cast<size_t>(r)];
            auto& initSlots = initSlot[static_cast<size_t>(r)];
            for (size_t i = 1; i < initCols.size(); ++i)        // insertion sort: the lists are short
                for (size_t j = i; j > 0 && initCols[j] < initCols[j - 1]; --j) {
                    std::swap(initCols[j], initCols[j - 1]);
                    std::swap(initSlots[j], initSlots[j - 1]);
                }
        }
    }

    /// The original entries of every row with the present values: the "copy into the recorded structure" step.
    void resetFrom(const std::vector<T>& values) {
        for (int r = 0; r < n; ++r) {
            auto& row = rows[static_cast<size_t>(r)];
            const auto& initCols = initCol[static_cast<size_t>(r)];
            const auto& initSlots = initSlot[static_cast<size_t>(r)];
            row.resize(initCols.size());
            for (size_t i = 0; i < initCols.size(); ++i)
                row[i] = std::pair<int, T>{ initCols[i], values[static_cast<size_t>(initSlots[i])] };
        }
    }

    /// The position of column c in the sorted row r, or -1.
    int findPos(int r, int c) const {
        const auto& row = rows[static_cast<size_t>(r)];
        int lo = 0, hi = static_cast<int>(row.size()) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (row[static_cast<size_t>(mid)].first == c) return mid;
            if (row[static_cast<size_t>(mid)].first < c) lo = mid + 1; else hi = mid - 1;
        }
        return -1;
    }

    /// The value of entry (r, c) of the working matrix; (r, c) is always present.
    const T& valueAt(int r, int c) const {
        return rows[static_cast<size_t>(r)][static_cast<size_t>(findPos(r, c))].second;
    }

    void removeFromColRows(int c, int r) {
        auto& list = colRows[static_cast<size_t>(c)];
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == r) { list[i] = list.back(); list.pop_back(); return; }
    }

    /// Clears everything the search-based factorisation builds: the used flags, the L structure, the column lists.
    void prepareSearch() {
        for (int r = 0; r < n; ++r) {
            usedRow[static_cast<size_t>(r)] = 0;
            lSteps[static_cast<size_t>(r)].clear();
            lVals[static_cast<size_t>(r)].clear();
        }
        for (int c = 0; c < n; ++c) {
            usedCol[static_cast<size_t>(c)] = 0;
            colRows[static_cast<size_t>(c)].clear();
        }
        for (int r = 0; r < n; ++r)
            for (const auto& e : rows[static_cast<size_t>(r)])
                colRows[static_cast<size_t>(e.first)].push_back(r);
        for (int k = 0; k < n; ++k) elim[static_cast<size_t>(k)].clear();
    }

    /// The Markowitz candidate of the next step: the smallest (r_count - 1) * (c_count - 1) among the entries with
    /// |a| >= 1e-3 times the largest in their column and |a| > 1e-18, ties to the larger magnitude.  The columns
    /// with the fewest entries are looked at first and the search stops at the first cost of 0.  False: no entry
    /// can be a pivot, the matrix is singular.
    bool choosePivot(int& rp, int& cp) {
        cols.clear();
        for (int c = 0; c < n; ++c)
            if (!usedCol[static_cast<size_t>(c)] && !colRows[static_cast<size_t>(c)].empty())
                cols.push_back(c);
        std::sort(cols.begin(), cols.end(), [this](int a, int b) {
            const size_t ca = colRows[static_cast<size_t>(a)].size();
            const size_t cb = colRows[static_cast<size_t>(b)].size();
            return ca != cb ? ca < cb : a < b;
        });
        int bestRow = -1, bestCol = -1, bestCost = 0;
        double bestAbs = 0;
        for (int c : cols) {
            const auto& targets = colRows[static_cast<size_t>(c)];
            scan.clear();
            double colMax = 0;
            for (int r : targets) {
                const double a = std::abs(valueAt(r, c));
                scan.push_back({ r, a });
                if (a > colMax) colMax = a;
            }
            for (const auto& cand : scan) {
                const double a = cand.second;
                if (a <= kTiny || a < kThreshold * colMax) continue;
                const int rCount = static_cast<int>(rows[static_cast<size_t>(cand.first)].size());
                const int cost = (rCount - 1) * (static_cast<int>(targets.size()) - 1);
                if (bestRow < 0 || cost < bestCost || (cost == bestCost && a > bestAbs)) {
                    bestRow = cand.first; bestCol = c; bestCost = cost; bestAbs = a;
                }
            }
            if (bestRow >= 0 && bestCost == 0) break;
        }
        if (bestRow < 0) return false;
        rp = bestRow; cp = bestCol;
        return true;
    }

    /// Eliminates row rNew by the pivot row rp at the pivot column c: every entry of rNew at a column of the pivot
    /// row is updated, the pivot column is consumed and the columns only the pivot row has become fill-in.
    /// keepColRows: during the search the column lists follow the fill-in; a replay leaves them alone.
    void mergeRow(int rNew, int rp, int c, const T& m, bool keepColRows) {
        auto& rowR = rows[static_cast<size_t>(rNew)];
        const auto& rowP = rows[static_cast<size_t>(rp)];
        size_t si = 0, i = 0, j = 0;
        const size_t nR = rowR.size(), nP = rowP.size();
        while (i < nR || j < nP) {
            int col;
            T v;
            if (j >= nP || (i < nR && rowR[i].first < rowP[j].first)) {
                col = rowR[i].first; v = rowR[i].second; ++i;
            } else if (i >= nR || rowP[j].first < rowR[i].first) {
                col = rowP[j].first; v = -m * rowP[j].second; ++j;
                if (keepColRows) colRows[static_cast<size_t>(col)].push_back(rNew);
            } else {
                col = rowR[i].first; v = rowR[i].second - m * rowP[j].second; ++i; ++j;
            }
            if (col != c) scratch[si++] = std::pair<int, T>{ col, v };
        }
        rowR.assign(scratch.begin(), scratch.begin() + static_cast<std::ptrdiff_t>(si));
    }

    /// One elimination step of the search: the pivot (rp, c) is already chosen.  Records it, finalises the pivot
    /// row as a row of U and eliminates every remaining row that has an entry at column c.
    void stepSearch(int k, int rp, int c) {
        const int pPos = findPos(rp, c);
        const T piv = rows[static_cast<size_t>(rp)][static_cast<size_t>(pPos)].second;
        rowPerm[static_cast<size_t>(k)] = rp;
        colPerm[static_cast<size_t>(k)] = c;
        pivPos[static_cast<size_t>(k)] = pPos;
        usedRow[static_cast<size_t>(rp)] = 1;
        usedCol[static_cast<size_t>(c)] = 1;
        for (const auto& e : rows[static_cast<size_t>(rp)])       // the pivot row leaves the column lists
            removeFromColRows(e.first, rp);
        auto& list = elim[static_cast<size_t>(k)];
        const auto& targets = colRows[static_cast<size_t>(c)];
        list.reserve(targets.size());
        for (int r : targets) {
            const int posC = findPos(r, c);
            const T m = rows[static_cast<size_t>(r)][static_cast<size_t>(posC)].second / piv;
            lSteps[static_cast<size_t>(r)].push_back(k);
            const int lIdx = static_cast<int>(lSteps[static_cast<size_t>(r)].size()) - 1;
            lVals[static_cast<size_t>(r)].push_back(m);
            list.push_back(Elim{ r, posC, lIdx });
        }
        for (const Elim& e : list) {
            const T& m = lVals[static_cast<size_t>(e.row)][static_cast<size_t>(e.lIdx)];
            mergeRow(e.row, rp, c, m, true);
        }
        colRows[static_cast<size_t>(c)].clear();
    }

    /// Replays the recorded order for step k.  False when the pivot has become too small and the order must be
    /// chosen again.  Allocates nothing.
    bool replay(int k, int rp, int c) {
        const int pPos = pivPos[static_cast<size_t>(k)];
        const T piv = rows[static_cast<size_t>(rp)][static_cast<size_t>(pPos)].second;
        const double aPiv = std::abs(piv);
        double colMax = aPiv;
        const auto& list = elim[static_cast<size_t>(k)];
        for (const Elim& e : list) {
            const double a = std::abs(rows[static_cast<size_t>(e.row)][static_cast<size_t>(e.colPos)].second);
            if (a > colMax) colMax = a;
        }
        if (aPiv <= kTiny || aPiv < kThreshold * colMax) return false;
        for (const Elim& e : list) {
            const T m = rows[static_cast<size_t>(e.row)][static_cast<size_t>(e.colPos)].second / piv;
            lVals[static_cast<size_t>(e.row)][static_cast<size_t>(e.lIdx)] = m;
            mergeRow(e.row, rp, c, m, false);
        }
        return true;
    }
};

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
        // The recorded order: copy the values into the structure and eliminate in the recorded order.
        f.resetFrom(values_);
        for (int k = 0; k < n_; ++k)
            if (!f.replay(k, f.rowPerm[static_cast<size_t>(k)], f.colPerm[static_cast<size_t>(k)])) {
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
                if (!f.usedRow[static_cast<size_t>(r)]) { singular_ = r; break; }
            f.recorded = false;
            return false;
        }
        f.stepSearch(k, rp, cp);
    }
    int nnz = 0;
    for (int k = 0; k < n_; ++k) {
        nnz += static_cast<int>(f.rows[static_cast<size_t>(f.rowPerm[static_cast<size_t>(k)])].size());
        f.colPos[static_cast<size_t>(f.colPerm[static_cast<size_t>(k)])] = k;
    }
    for (int r = 0; r < n_; ++r) nnz += static_cast<int>(f.lSteps[static_cast<size_t>(r)].size());
    fillIn_ = nnz - (f.patternSize - 1);
    singular_ = -1;
    f.recorded = true;
    return true;
}

template <class T>
void SparseLU<T>::solve(std::vector<T>& b) const {
    Factor& f = *f_;
    const int n = n_;
    std::vector<T>& work = f.work;
    // Forward with L: b'[k] = b[rowPerm[k]], then subtract the multipliers of the rows eliminated before k.
    for (int k = 0; k < n; ++k) {
        const int r = f.rowPerm[static_cast<size_t>(k)];
        T y = b[static_cast<size_t>(r)];
        const auto& steps = f.lSteps[static_cast<size_t>(r)];
        const auto& vals = f.lVals[static_cast<size_t>(r)];
        for (size_t i = 0; i < steps.size(); ++i)
            y -= vals[i] * work[static_cast<size_t>(steps[i])];
        work[static_cast<size_t>(k)] = y;
    }
    // Backward with U: the rows of U are the pivot rows, their diagonal at colPerm[k].
    for (int k = n - 1; k >= 0; --k) {
        const int r = f.rowPerm[static_cast<size_t>(k)];
        const auto& urow = f.rows[static_cast<size_t>(r)];
        const int diagCol = f.colPerm[static_cast<size_t>(k)];
        T s = work[static_cast<size_t>(k)], diag{};
        for (const auto& e : urow) {
            if (e.first == diagCol) diag = e.second;
            else s -= e.second * work[static_cast<size_t>(f.colPos[static_cast<size_t>(e.first)])];
        }
        work[static_cast<size_t>(k)] = s / diag;
    }
    for (int k = 0; k < n; ++k)
        b[static_cast<size_t>(f.colPerm[static_cast<size_t>(k)])] = work[static_cast<size_t>(k)];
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