Phase 0, task 5a2: make the sparse LU's refactor fast.  Check: `cmd /c check.cmd sparse`.

Read src/core/sparse.h (the contract, fixed), src/core/sim_sparse.cpp (task 5a's solver, which you change) and tests/test_sparse.cpp. Read each once, in full.
Change only src/core/sim_sparse.cpp (split into sim_sparse_*.cpp if it would pass 18,000 bytes). Do not touch any other file, do not add experiment files, and leave no timing or debug output in the code.

Why: a live simulation refactors the matrix at every Newton iteration with the order it already has. Today that path (`replay`) still merges rows: it copies every row, rebuilds it with the fill-in and assigns it back. The new test `sparse_refactor_speed` needs one refactor and solve of a 1600-node mesh in under 0.8 ms (it takes about 2 ms now) and finds an allocation in that path.

What to build:
1. Keep the pivot search of the first factor() as it is: it chooses the order and finds the fill-in.
2. When the search finishes, record a fixed structure: for every row its final entries (original entries plus fill-in, including the entries of L), each at a fixed position in one flat value array. Record also:
   - where each pattern slot's value goes in that array (slot -> position), so a refactor starts by zeroing the array and adding values() in;
   - for every elimination step k and every row r it eliminates, the position of the multiplier (the entry of r at the pivot column) and, for every entry of the pivot row's U part, the position in row r that it updates. Store these as flat int arrays (offsets per step), not as vectors of vectors.
3. A refactor with the recorded order is then only arithmetic: zero, scatter values(), and for each step: check the pivot (|pivot| > 1e-18 and |pivot| >= 1e-3 times the largest entry of its column among the rows it eliminates, as now), m = a[multiplier] / pivot, store m, then a[target] -= m * a[source] over the recorded lists. No merging, no searching, no allocation, no std::vector growth of any kind.
   If a pivot fails, choose the order again as now (orderings() grows) and rebuild the recorded structure.
4. solve() reads L and U from the same flat arrays.
5. The search itself may stay as it is. It may allocate.

Everything else stays as it is: the threshold, the Markowitz rule, singularUnknown(), fillIn() (entries of L and U minus the pattern entries), the explicit instantiations, the move operations.

Finished means: `cmd /c check.cmd sparse` passes, all 10 tests, with no warnings, sparse_refactor_speed well under 0.8 ms, and no allocation while refactoring.
