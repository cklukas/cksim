---
title: Status
description: Which work packages are done, what was tested on which system, and what was not.
---
# Status

Version 0.1.0, 22 December 2026.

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
| SIM-09, SIM-10 | open | only when needed |

## Checked

| System | Compiler | Release, warnings as errors | Address and undefined behavior | Threads |
|---|---|---|---|---|
| macOS, Apple M1 Max | Apple clang 21.0.0 | 9 of 9 | 8 of 8 | 8 of 8 |
| macOS, Apple M1 Max | GCC 16 | 9 of 9 | | |
| Debian 13, ARM | GCC 14.2.0 | 9 of 9 | cannot run there | 8 of 8 |
| Debian 12, x64 | GCC 12.2.0 | 9 of 9 | 8 of 8 | |

The Linux rows are repeated by the [continuous integration](development.md#continuous-integration) on every push. `installed_consumer` is left out of sanitizer builds.

The comparisons below were made on macOS.

- Wave example, relative error at t = 0.25: 8.47e-4 with 64 cells, 2.12e-4 with 128, 5.29e-5 with 256. Order 2.00. A wave started in the wrong direction has an error of 2.
- 52C on CKSim against the original program in the same process: all 18 runs agree in every bit of five results and in every line of the traces, also after a stop and restart from a file. A change in the last bit of one starting value is detected.
- Stage 3 on CKSim against the original in lockstep, 40 and 48 cells per axis, Maxwell and Born-Infeld, absorbing and periodic boundary: every bit of both fields, of the energy outflow and of all extreme values agrees, also after a restart. Sums over the lattice agree to 4e-14, because planes are added separately. A curl shifted by one cell is detected.
- Stage 19C on CKSim against the original in the same process, on 8^3 x 8 and 6^3 x 8 sites with hot and ordered starts: every block and every measured series agrees in every bit. Four chains stopped at different counts, three of them inside a block, continue in a new process on other workers with the same bits. Another seed or coupling is refused.
- Time and memory against the originals are measured in the research repository and stored there with the commit they belong to (`results/cksim/benchmark.json`).

The full comparison, with larger grids and every saved run, belongs to the research repository too. It names the CKSim commit it used.

## Not checked

- Whether Linux gives the same bits as macOS. The tests pass there, but the mathematical functions of the system may round differently.
- Speed with GCC. The forced inlining of cell bodies is written for Clang.
- A power failure during a save. Interruption was tested by exceptions at every stage and by killing the process.
