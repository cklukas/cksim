---
title: Status
description: Which work packages are done, what was tested on which system, and what was not.
---
# Status

Version 0.3.0, 24 December 2026.

| Package | State | Evidence |
|---|---|---|
| SIM-00 repository and baseline | done | baseline kept in the research repository |
| SIM-01 standalone build and package | done | `installed_consumer`: installed, prefix moved, built and run from outside |
| SIM-02 grids and views | done | `grid` |
| SIM-03 1D evolution | done | `step`, wave example, comparison with the research simulation 52C |
| SIM-04 workers and reductions | done | `parallel`, benchmark, Stage 3 with 1, 2 and 4 workers |
| SIM-05 checkpoints | done | `checkpoint`, restarts of 52C and Stage 3 |
| SIM-06 staggered fields | done | `stagger`, second consumer Stage 3 (Maxwell and Born-Infeld fields in 3D) |
| SIM-07 pinned integration | done | commit `409118b` passed all 17 checks of the research repository, which pins a full commit and records its comparisons |
| SIM-08 4D lattice, ensemble restart | done | `sites`, comparison with the research simulation Stage 19C |
| Requests from Stage 20E | done | `grid`, `step`, `checkpoint`, `random`: neighbours by offset, complex values, loading into vectors, random numbers by site |
| Speed and vectors | done | `random`, `step`, `vector_ops`, benchmark: many random numbers at once, Runge-Kutta by plane, vector operations, inlining with GCC |
| Random points | done | `points`, copies of two programs that scatter points |
| SIM-09, SIM-10 | open | only when needed |

## Checked

| System | Compiler | Release, warnings as errors | Address and undefined behavior | Threads | Run by |
|---|---|---|---|---|---|
| macOS, Apple M1 Max | Apple clang 21.0.0 | passed | passed | passed | hand |
| macOS, Apple M1 Max | GCC 16 | passed | | | hand |
| Debian 13, ARM | GCC 14.2.0 | passed | cannot run there | passed | own Git server |
| Debian 12, x64 | GCC 12.2.0 | passed | passed | | own Git server |
| Ubuntu 24.04, x64 | GCC 13.3.0 | passed | passed | passed | GitHub |
| Ubuntu 24.04, x64 | Clang 18.1.3 | passed | | | GitHub |
| Ubuntu 24.04, ARM | GCC 13.3.0 | passed | | | GitHub |
| macOS 26, ARM | Apple clang 21.0.0 | passed, version 0.1.0 | | | GitHub, on demand |

"Passed" means all tests: twelve in a release build, eleven with a sanitizer, where `installed_consumer` is left out. The [continuous integration](development.md#continuous-integration) repeats its rows on every push and publishes this page only if they pass, apart from the one on demand.

The comparisons below were made on macOS. Commit `5383b47` passed all 24 checks of the research repository, with the same results as `2828e16`, the commit pinned there.

- Wave example, relative error at t = 0.25: 8.47e-4 with 64 cells, 2.12e-4 with 128, 5.29e-5 with 256. Order 2.00. A wave started in the wrong direction has an error of 2.
- 52C on CKSim against the original program in the same process: all 18 runs agree in every bit of five results and in every line of the traces, also after a stop and restart from a file. A change in the last bit of one starting value is detected.
- Stage 3 on CKSim against the original in lockstep, 40 and 48 cells per axis, Maxwell and Born-Infeld, absorbing and periodic boundary: every bit of both fields, of the energy outflow and of all extreme values agrees, also after a restart. Sums over the lattice agree to 4e-14, because planes are added separately. A curl shifted by one cell is detected.
- Stage 19C on CKSim against the original in the same process, on 8^3 x 8 and 6^3 x 8 sites with hot and ordered starts: every block and every measured series agrees in every bit. Four chains stopped at different counts, three of them inside a block, continue in a new process on other workers with the same bits. Another seed or coupling is refused.
- Stage 20E, written directly on CKSim: one and four workers and a restarted run agree in every bit. Rewritten with complex fields, `ComplexRk4`, neighbours by offset and loading into a vector, it still gives the same bits. The same holds with `step_by_plane`.
- A lattice program with a random number for every site and step: rewritten with `fill_uniform`, it writes the same output in three settings.
- Two programs that scatter points: rewritten with `RandomPoints`, they write the same output as with points drawn by hand in the same order, in six settings. Against the unchanged programs, which use their random numbers in another order, 24 means and variances agree within 1.8 standard errors.
- Time and memory against the originals are measured in the research repository and stored there with the commit they belong to (`results/cksim/benchmark.json`).

The full comparison, with larger grids and every saved run, belongs to the research repository too. It names the CKSim commit it used.

## Not checked

- Whether Linux gives the same bits as macOS. The tests pass there, but the mathematical functions of the system may round differently.
- A power failure during a save. Interruption was tested by exceptions at every stage and by killing the process.
