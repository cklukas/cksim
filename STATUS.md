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
| SIM-07 pinned integration | in the research repository | it pins a full commit and records its comparisons with that commit |
| SIM-08 4D lattice, ensemble restart | open | waits for a frozen research baseline |
| SIM-09, SIM-10 | open | only when needed |

## Checked

Apple clang 21.0.0, CMake 4.5.1, Ninja, Apple M1 Max, macOS.

- Release with warnings as errors: 6 of 6 tests pass.
- Address and undefined-behavior sanitizers: 5 of 5 pass. Thread sanitizer: 5 of 5 pass. `installed_consumer` is left out of sanitizer builds.
- Wave example, relative error at t = 0.25: 8.47e-4 with 64 cells, 2.12e-4 with 128, 5.29e-5 with 256. Order 2.00. A wave started in the wrong direction has an error of 2.
- 52C on CKSim against the original program in the same process: all 18 runs agree in every bit of five results and in every line of the traces, also after a stop and restart from a file. A change in the last bit of one starting value is detected.
- Stage 3 on CKSim against the original in lockstep, 40 and 48 cells per axis, Maxwell and Born-Infeld, absorbing and periodic boundary: every bit of both fields, of the energy outflow and of all extreme values agrees, also after a restart. Sums over the lattice agree to 4e-14, because planes are added separately. A curl shifted by one cell is detected.
- Whole Stage 3 runs with 96 cells per axis on a busy machine, median of five, original and new in turn, before the inlining of cell bodies: 0.93 of the time for Maxwell and 1.04 for Born-Infeld with one worker, 0.62 and 0.76 with four. Memory 0.72 for Maxwell, 1.00 for Born-Infeld. Inlining then saved about a further 40 percent with one worker.

The full comparison, with larger grids and every saved run, belongs to the research repository. It names the CKSim commit it used.

## Not checked

- Linux and other compilers.
- A power failure during a save. Interruption was tested by exceptions at every stage and by killing the process.
