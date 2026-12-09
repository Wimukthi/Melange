Phase 0, task 5a: the sparse LU solver of the Melange simulator.  Check: `cmd /c check.cmd sparse`.

Read SPEC.md (section "Simulator method"), src/core/sparse.h (the contract, fixed; its comments are the specification) and tests/test_sparse.cpp. Read each once, in full.
Nothing else in the project changes in this task, and nothing else has to build: the rest of the core moves to the new design in task 5b. Do not touch any other file.

Write one new file, src/core/sim_sparse.cpp (split into sim_sparse_*.cpp if it would pass 18,000 bytes), complete in one go:

1. Pattern: the constructor puts the trash slot {-1, -1} at index 0 and sizes rows_ to n. slot() looks the column up in rows_[row] (a short vector) and appends a new entry when it is not there.
2. SparseLU<T>, explicitly instantiated at the end of the file for double and std::complex<double> (the header declares them extern).
   Define `struct SparseLU<T>::Factor` in the .cpp with whatever storage you choose. A design that works well:
   - Keep the matrix as rows of (column, value) during factorisation, with a dense work row of size n for the elimination (scatter, eliminate, gather), and a list of columns per row for the Markowitz counts.
   - First factor() (and whenever a reused pivot fails): choose pivots step by step. At step k, among the remaining entries, consider those with |a| >= 1e-3 * (largest |a| in their column among the remaining rows) and |a| > 1e-18; take the smallest (r_count - 1) * (c_count - 1), ties to the larger |a|. To stay fast, look at the columns with the fewest entries first and stop searching once a cost of 0 is found. Record the row and column order and the full structure of L and U including fill-in.
   - Later factor() calls: copy values() into the recorded structure (a precomputed slot -> position map), then eliminate in the recorded order with no searching and no allocation. If a pivot's magnitude is <= 1e-18, or below 1e-3 times the largest entry of its column at that step, choose the order again (orderings() grows) and return what that gives.
   - solve(): forward with L, backward with U, using the recorded permutations; a member work vector sized once, so no allocation.
   - singularUnknown(): the original row index of the unknown that found no pivot, -1 after a success. fillIn(): entries of L and U minus the pattern entries (not counting the trash slot).
   - Duplicate slots never happen (Pattern gives one slot per entry). Entries of the trash slot are ignored.
3. clear() sets every value to T(0). values() has exactly pattern.size() entries. The move operations are defaulted in the .cpp (Factor is complete there).

Work out a 3 x 3 example on paper before testing. Then run the check and fix what fails, one test at a time. The tests are right; a solve that differs from the dense one means a wrong permutation or a missed fill-in entry.
Finished means: `cmd /c check.cmd sparse` passes, no warnings, and the 3600-node mesh factors and solves in well under 15 ms.
