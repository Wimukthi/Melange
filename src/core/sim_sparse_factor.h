// src/core/sim_sparse_factor.h - the Factor of the sparse LU: the flat value array, the Markowitz search that
// records the structure and the replay that refactors with it.  Private to sim_sparse.cpp, the only file that
// includes it.
#pragma once
#include "sparse.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <utility>
#include <vector>

namespace ohm::sim {
namespace {
/// A pivot must be at least kThreshold times the largest entry of its column, and above kTiny to count at all.
constexpr double kThreshold = 1e-3;
constexpr double kTiny = 1e-18;
}  // namespace

// ---------------------------------------------------------------- Factor

template <class T>
struct SparseLU<T>::Factor {
    explicit Factor(int size, int patternSize)
        : n(size), patternSize(patternSize), work(size), scratch(size + 1),
          rowPerm(size), colPerm(size), pivPos(size), colPos(size),
          usedRow(size, 0), usedCol(size, 0) {
        vals.resize(static_cast<size_t>(patternSize) - 1);
        structs.resize(static_cast<size_t>(size));
        colRows.resize(static_cast<size_t>(size));
        elim.resize(static_cast<size_t>(size));
        initCol.resize(static_cast<size_t>(size));
        initSlot.resize(static_cast<size_t>(size));
    }

    int n = 0;
    int patternSize = 0;                ///< pattern.size(), for fillIn() and the slot positions
    bool recorded = false;              ///< a usable pivot order and structure is recorded

    std::vector<T> vals;                ///< one value per position: the L and U entries and the multipliers
    std::vector<std::vector<std::pair<int, int>>> structs;   ///< row r: its live entries as (column, position), sorted
    int nextPos = 0;                    ///< the next free position of the flat value array

    std::vector<T> work;                ///< solve()'s scratch, size n, allocated once
    std::vector<std::pair<int, int>> scratch;   ///< the merge buffer of one elimination, at least as long as both rows

    std::vector<int> rowPerm, colPerm, pivPos;   ///< step k: the original row, column and the pivot entry's position
    std::vector<int> colPos;                      ///< the inverse of colPerm
    std::vector<std::vector<int>> colRows;              ///< colRows[c]: the remaining rows with an entry at column c
    std::vector<unsigned char> usedRow, usedCol;        ///< 1 once the row / column has a pivot
    struct Elim { int row = 0, multPos = 0; };
    std::vector<std::vector<Elim>> elim;          ///< step k: the rows it eliminates and the multiplier positions
    std::vector<int> recUpd;                      ///< the updates recorded during the search, (target, source) pairs
    std::vector<int> recMark;                     ///< the start of the update list of every recorded (step, row)
    std::vector<std::vector<int>> initCol, initSlot;   ///< the original entries of each row, sorted by column

    /// The recorded structure, flat: the elimination steps with their rows and multiplier positions, the update
    /// lists with their offsets, the per-row multiplier lists for the forward solve and the final entries of
    /// every row for the backward one.
    std::vector<int> stepOff, stepRow, stepMult;      ///< step k: stepOff[k] .. stepOff[k+1] elimination records
    std::vector<int> updOff, updTgt, updSrc;          ///< record i: updOff[i] .. updOff[i+1] (target, source) pairs
    std::vector<int> lsOff, lsStep, lsPos;            ///< row r: lsOff[r] .. lsOff[r+1] the steps that eliminated it
    std::vector<int> finOff, finCol, finPos;          ///< row r: finOff[r] .. finOff[r+1] its final entries
    std::vector<int> ubOff, ubPos, ubWork, ubDiag;    ///< step k of the backward solve: the entries off the pivot (value
                                                      ///< position, work index) and the pivot's position

    std::vector<int> cols;                             ///< the remaining columns of the search, fewest entries first
    std::vector<std::pair<int, double>> scan;          ///< the candidates of one column during the search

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

    /// The original entries of every row with the present values, at their slot positions: the start of a
    /// factorisation or a re-search.  Pattern slot s lives at position s - 1.
    void resetFrom(const std::vector<T>& values) {
        nextPos = patternSize - 1;
        for (int r = 0; r < n; ++r) {
            auto& row = structs[r];
            row.clear();
            const auto& initCols = initCol[r];
            const auto& initSlots = initSlot[r];
            for (size_t i = 0; i < initCols.size(); ++i) {
                const int s = initSlots[i];
                row.push_back({ initCols[i], s - 1 });
                vals[s - 1] = values[s];
            }
        }
    }

    /// The index of column c in the sorted row r, or -1.
    int findPos(int r, int c) const {
        const auto& row = structs[r];
        int lo = 0, hi = static_cast<int>(row.size()) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (row[mid].first == c) return mid;
            if (row[mid].first < c) lo = mid + 1; else hi = mid - 1;
        }
        return -1;
    }

    /// The value of entry (r, c) of the matrix; (r, c) is always present.
    const T& valueAt(int r, int c) const {
        return vals[structs[r][findPos(r, c)].second];
    }

    void removeFromColRows(int c, int r) {
        auto& list = colRows[c];
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == r) { list[i] = list.back(); list.pop_back(); return; }
    }

    /// Clears everything a search builds: the used flags, the column lists and the recordings, then lists the
    /// original entries of every row under their columns.  resetFrom() has already rebuilt structs from the values.
    void prepareSearch() {
        for (int r = 0; r < n; ++r)
            usedRow[r] = 0;
        for (int c = 0; c < n; ++c) {
            usedCol[c] = 0;
            colRows[c].clear();
        }
        for (int r = 0; r < n; ++r)
            for (const auto& e : structs[r])
                colRows[e.first].push_back(r);
        for (int k = 0; k < n; ++k)
            elim[k].clear();
        recUpd.clear();
        recMark.clear();
    }

    /// The Markowitz candidate of the next step: the smallest (r_count - 1) * (c_count - 1) among the entries with
    /// |a| >= 1e-3 times the largest in their column and |a| > 1e-18, ties to the larger magnitude.  The columns
    /// with the fewest entries are looked at first and the search stops at the first cost of 0.  False: no entry
    /// can be a pivot, the matrix is singular.
    bool choosePivot(int& rp, int& cp) {
        cols.clear();
        for (int c = 0; c < n; ++c)
            if (!usedCol[c] && !colRows[c].empty())
                cols.push_back(c);
        std::sort(cols.begin(), cols.end(), [this](int a, int b) {
            const size_t ca = colRows[a].size();
            const size_t cb = colRows[b].size();
            return ca != cb ? ca < cb : a < b;
        });
        int bestRow = -1, bestCol = -1, bestCost = 0;
        double bestAbs = 0;
        for (int c : cols) {
            const auto& targets = colRows[c];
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
                const int rCount = static_cast<int>(structs[cand.first].size());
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

    /// One elimination step of the search: the pivot (rp, c) is already chosen.  Records the step, finalises the
    /// pivot row as a row of U and eliminates every remaining row that has an entry at column c, doing the
    /// arithmetic on the flat value array and recording every position it writes to.  The entry at the pivot
    /// column is consumed: its position keeps the multiplier the step stores there.
    void stepSearch(int k, int rp, int c) {
        const int pPos = findPos(rp, c);
        pivPos[k] = structs[rp][pPos].second;
        rowPerm[k] = rp;
        colPerm[k] = c;
        const T piv = vals[pivPos[k]];
        usedRow[rp] = 1;
        usedCol[c] = 1;
        for (const auto& e : structs[rp])       // the pivot row leaves the column lists
            removeFromColRows(e.first, rp);
        auto& list = elim[k];
        const auto& targets = colRows[c];
        list.reserve(targets.size());
        for (int r : targets) {
            const int posC = findPos(r, c);
            list.push_back(Elim{ r, structs[r][posC].second });
        }
        for (const Elim& e : list) {                                 // the multipliers, from the values before any merge
            const T m = vals[e.multPos] / piv;
            vals[e.multPos] = m;
        }
        for (const Elim& e : list) {
            recMark.push_back(static_cast<int>(recUpd.size()));
            const T m = vals[e.multPos];        // stored by the loop above
            mergeRow(e.row, rp, c, m);
        }
        colRows[c].clear();
    }

    /// Eliminates row rNew by the pivot row rp at the pivot column c: updates the shared columns, creates the
    /// fill-in entries at new positions, keeps the column lists and records every position the elimination writes
    /// to.  The entry at the pivot column is consumed: its position keeps the multiplier, so the shared column c
    /// is neither updated nor recorded.
    void mergeRow(int rNew, int rp, int c, const T& m) {
        auto& rowR = structs[rNew];
        const auto& rowP = structs[rp];
        size_t si = 0, i = 0, j = 0;
        const size_t nR = rowR.size(), nP = rowP.size();
        if (scratch.size() < nR + nP) scratch.resize(nR + nP);     // written by index below; the search may allocate
        while (i < nR || j < nP) {
            int col;
            if (j >= nP || (i < nR && rowR[i].first < rowP[j].first)) {
                col = rowR[i].first; ++i;
                if (col != c) scratch[si++] = { col, rowR[i - 1].second };
            } else if (i >= nR || rowP[j].first < rowR[i].first) {
                col = rowP[j].first;
                const int src = rowP[j].second;
                ++j;
                if (col == c) continue;                // the pivot entry itself: it stays in the pivot row
                const int tgt = nextPos++;
                if (static_cast<size_t>(tgt) >= vals.size())
                    vals.resize(static_cast<size_t>(tgt) + 1);
                vals[tgt] = T{};
                vals[tgt] -= m * vals[src];
                colRows[col].push_back(rNew);
                scratch[si++] = { col, tgt };
                recUpd.push_back(tgt);
                recUpd.push_back(src);
            } else {
                col = rowR[i].first; ++i; ++j;
                if (col == c) continue;                // consumed: its position keeps the multiplier
                const int posR = rowR[i - 1].second;
                const int posP = rowP[j - 1].second;
                vals[posR] -= m * vals[posP];
                scratch[si++] = { col, posR };
                recUpd.push_back(posR);
                recUpd.push_back(posP);
            }
        }
        rowR.assign(scratch.begin(), scratch.begin() + static_cast<std::ptrdiff_t>(si));
    }

    /// Turns the search's recordings into the flat structure the refactor replays: the elimination steps with
    /// their rows and multiplier positions, the update lists with their offsets, the per-row multiplier lists for
    /// the forward solve and the final entries of every row for the backward one.
    void flatten() {
        stepOff.assign(static_cast<size_t>(n) + 1, 0);
        int E = 0;
        for (int k = 0; k < n; ++k)
            E += static_cast<int>(elim[k].size());
        stepRow.resize(static_cast<size_t>(E));
        stepMult.resize(static_cast<size_t>(E));
        int e = 0;
        for (int k = 0; k < n; ++k) {
            stepOff[k] = e;
            for (const Elim& x : elim[k]) {
                stepRow[e] = x.row;
                stepMult[e] = x.multPos;
                ++e;
            }
        }
        stepOff[n] = e;
        for (int k = 0; k < n; ++k)
            colPos[colPerm[k]] = k;
        // The update lists: the pairs of every recorded (step, row), in the order they were recorded.
        int P = 0;
        for (int i = 0; i < E; ++i)
            P += (recMark[i + 1] - recMark[i]) / 2;
        updOff.assign(static_cast<size_t>(E) + 1, 0);
        updTgt.resize(static_cast<size_t>(P));
        updSrc.resize(static_cast<size_t>(P));
        int w = 0;
        for (int i = 0; i < E; ++i) {
            updOff[i] = w;
            for (int q = recMark[i]; q < recMark[i + 1]; q += 2) {
                updTgt[w] = recUpd[q];
                updSrc[w] = recUpd[q + 1];
                ++w;
            }
        }
        updOff[E] = w;
        // The per-row multiplier lists for the forward solve, in ascending step order.
        lsOff.assign(static_cast<size_t>(n) + 1, 0);
        for (int i = 0; i < E; ++i)
            lsOff[stepRow[i] + 1] += 1;
        for (int r = 0; r < n; ++r)
            lsOff[r + 1] += lsOff[r];
        lsStep.resize(static_cast<size_t>(E));
        lsPos.resize(static_cast<size_t>(E));
        std::vector<int> cur(n);
        for (int k = 0; k < n; ++k)
            for (int i = stepOff[k]; i < stepOff[k + 1]; ++i) {
                const int r = stepRow[i];
                const int at = lsOff[r] + cur[r]++;
                lsStep[at] = k;
                lsPos[at] = stepMult[i];
            }
        // The final entries of every row for the backward solve.
        finOff.assign(static_cast<size_t>(n) + 1, 0);
        int F = 0;
        for (int r = 0; r < n; ++r)
            F += static_cast<int>(structs[r].size());
        finCol.resize(static_cast<size_t>(F));
        finPos.resize(static_cast<size_t>(F));
        int f = 0;
        for (int r = 0; r < n; ++r) {
            finOff[r] = f;
            for (const auto& x : structs[r]) {
                finCol[f] = x.first;
                finPos[f] = x.second;
                ++f;
            }
        }
        finOff[n] = f;
        // The same per step for the backward solve, without the pivot and with the work index of every column.
        ubOff.assign(static_cast<size_t>(n) + 1, 0);
        ubPos.clear();
        ubWork.clear();
        ubDiag.assign(static_cast<size_t>(n), 0);
        for (int k = 0; k < n; ++k) {
            ubOff[k] = static_cast<int>(ubPos.size());
            const int r = rowPerm[k];
            for (int i = finOff[r]; i < finOff[r + 1]; ++i) {
                if (finCol[i] == colPerm[k]) {
                    ubDiag[k] = finPos[i];
                } else {
                    ubPos.push_back(finPos[i]);
                    ubWork.push_back(colPos[finCol[i]]);
                }
            }
        }
        ubOff[n] = static_cast<int>(ubPos.size());
    }

    /// One elimination step of the refactor: the recorded arithmetic only.  False when the pivot has become too
    /// small and the order must be chosen again.  Allocates nothing.
    bool replay(int k) {
        const T piv = vals[pivPos[k]];
        const double aPiv = std::abs(piv);
        double colMax = aPiv;
        for (int i = stepOff[k]; i < stepOff[k + 1]; ++i) {
            const double a = std::abs(vals[stepMult[i]]);
            if (a > colMax) colMax = a;
        }
        if (aPiv <= kTiny || aPiv < kThreshold * colMax) return false;
        for (int i = stepOff[k]; i < stepOff[k + 1]; ++i) {
            const size_t mp = static_cast<size_t>(stepMult[i]);
            vals[mp] = vals[mp] / piv;
        }
        for (int i = stepOff[k]; i < stepOff[k + 1]; ++i) {
            const T m = vals[stepMult[i]];
            for (int j = updOff[i]; j < updOff[i + 1]; ++j)
                vals[updTgt[j]] -= m * vals[updSrc[j]];
        }
        return true;
    }
};

}  // namespace ohm::sim