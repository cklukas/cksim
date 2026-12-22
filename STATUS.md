# Status

Version 0.1.0, 22 December 2026.

| Package | State | Evidence |
|---|---|---|
| SIM-00 repository and baseline | done | baseline kept in the research repository |
| SIM-01 standalone build and package | done | `installed_consumer`: installed, prefix moved, built and run from outside |
| SIM-02 grids and views | done | `grid` |
| SIM-03 1D evolution | done | `step`, wave example, comparison with the research simulation 52C |
| SIM-04 workers and reductions | core done | `parallel`, benchmark |
| SIM-05 checkpoints | core done | `checkpoint` |
| SIM-06 staggered fields | operators done, second consumer open | `stagger` |
| SIM-07 pinned integration | open | |
| SIM-08 4D lattice, ensemble restart | open | waits for a frozen research baseline |
| SIM-09, SIM-10 | open | only when needed |

## Checked

Apple clang 21.0.0, CMake 4.5.1, Ninja, Apple M1 Max, macOS.

- Release with warnings as errors: 6 of 6 tests pass.
- Address and undefined-behavior sanitizers: 5 of 5 pass. Thread sanitizer: 5 of 5 pass. `installed_consumer` is left out of sanitizer builds.
- Wave example, relative error at t = 0.25: 8.47e-4 with 64 cells, 2.12e-4 with 128, 5.29e-5 with 256. Order 2.00. A wave started in the wrong direction has an error of 2.
- 52C on CKSim against the original program in the same process: all 18 runs agree in every bit of five results and in every line of the traces, also after a stop and restart from a file. A change in the last bit of one starting value is detected. Total time 61.7 s against 64.3 s, measured once.

## Not checked

- Linux and other compilers.
- A power failure during a save. Interruption was tested by exceptions at every stage and by killing the process.
