---
title: Design
description: The rules for what belongs in CKSim, and for each public part its origin, assumptions, users and test.
---
# Design

CKSim was extracted from the simulation programs of a research project. Those programs repeat the same infrastructure in up to 21 copies. This document says for each public part where it comes from, what it assumes, who uses it and which test must pass.

"52C" is a 1D two-field simulation in a moving interval. "Stage 3" is a 3D staggered field simulation with a fourth-order Runge-Kutta step. "Stage 19C" is a Monte Carlo simulation on a 4D periodic lattice. "Stage 20E" moves two-component waves on a 3D periodic lattice. It was written directly on CKSim and led to `Cell3::x`, `ComplexRk4`, `SiteRandom` and complex values in restart files. Later programs are described by what they compute.

## Rules

1. **An API needs two consumers or one consumer and a test with a known answer.** Nothing is added because it might be useful.
2. **Physics stays out.** No sign convention, material law, damping profile or acceptance criterion.
3. **CKMath first.** If CKMath has it, use it there. If it is general mathematics and CKMath lacks it, request it there.
4. **The arithmetic is part of the interface.** Changing the order of operations changes results of long runs. Such a change needs a version note and a new comparison with the consumers.
5. **An independent check stays independent.** A second implementation that exists to verify a first one must not be moved onto the same library.
6. **Errors are exceptions of one type with a code.** Inner loops are unchecked in release builds and asserted in debug builds. `at()` always checks.

## Public parts

| Part | Taken from | Assumptions | Used by | Acceptance test |
|---|---|---|---|---|
| `Grid`, `Box`, `Placement` (`grid.hpp`) | index and coordinate formulas in every solver | uniform spacing per axis, one to four axes, 64-bit indices | 52C, Stage 3 | `test_grid`: coordinates of nodes, edges and faces, rectangular shapes, invalid extents, overflow |
| `Layout`, `FieldView`, `Field` (`field.hpp`) | plain vectors in 1D, component-major vectors in 3D | the first axis is contiguous, components follow one another | 52C, Stage 3 | `test_grid`: same address as the original index formula, undersized storage refused, no copy |
| `for_each`, `halo_boxes` (`iterate.hpp`) | nested loops, halo loops | the first axis runs fastest | `fill_halo` | `test_grid`: every halo cell exactly once |
| `Boundary`, `map_index`, `for_each_with_neighbours`, `for_each_in_plane`, `Cell3`, `fill_halo` (`boundary.hpp`) | wrap and clamp helpers, triple loops with six neighbour indices | index rules only, no physical condition | wave example, curls, Stage 3 | `test_grid`: wrap in both directions, more than one period, every cell once with its neighbours, corners |
| `Cell3::x`, `y`, `z` | three small arrays per cell in Stage 20E | offsets -1, 0 and 1 | rewritten Stage 20E, same bits | `test_grid`: 26 neighbours of a plane wave against its exact factor |
| `as_real` (`complex.hpp`) | pairs of real numbers in Stage 20E | storage is allocated as complex | `ComplexRk4`, checkpoints | `test_step`, `test_checkpoint`: same bits as pairs |
| `PeriodicSites` (`sites.hpp`) | neighbour table and site order of Stage 19C | periodic along every axis, the first axis fastest, 32-bit site numbers. Neighbours up along every axis first, then down | Stage 19C | `test_sites`: all tables on unequal extents, colours, odd extent refused for two colours, overflow |
| `WorkerPool`, `parallel_for`, `parallel_reduce`, `ReduceScratch`, `CancelFlag` (`parallel.hpp`) | 16 thread helpers in 8 variants, none of which handles an exception in a worker | chunks write disjoint cells | Stage 3, Stage 19C | `test_parallel`: 1, 2 and 4 workers give the same bits, uneven sizes, cancellation, failure in a worker, nested use refused |
| `StepClock`, `TimeRule`, `Observer`, `run_until` (`step.hpp`) | time loops of all solvers | fixed step. Observers read | 52C, Stage 3 | `test_step`: cadence, cancellation leaves a complete step, both time rules |
| `kick_drift_kick` | 52C and other wave solvers | on entry the force belongs to the current position | 52C, wave example | `test_step`: second order, reversed wave fails |
| `Rk4`, `ComplexRk4` | at least 8 separate Runge-Kutta loops | one flat state vector | Stage 3, Stage 20E | `test_step`: fourth order in both components, complex state equals pairs of real numbers, loss of norm and phase of a wave against the formula |
| `BasicRk4::step_by_plane` | the step above, whose vector updates took half the time of a Maxwell field | a field without halo. The slope reads the state only | benchmark, copy of Stage 20E, same output | `test_step`: the bits of `step` for two to four axes, real and complex, one to four workers. Other layouts refused |
| `SiteRandom`, `RandomSequence` (`random.hpp`) | separate generators in several programs | sites and streams below 2^48, not for cryptography | four programs | `test_random`: published values of Philox 4x32-10, distribution, no correlation between neighbours, same field for every order and number of workers |
| `SiteRandom::fill_uniform`, `fill_normal` | one call per site in a lattice program, a hand-written version for four sites in another | consecutive sites, at most two numbers each | copy of the first program, same output | `test_random`: the bits of `at` for all lengths, sites beyond 2^32 and the last site |
| `RandomPoints` (`points.hpp`) | two programs that scatter points without a grid | 1 to 4 axes, at most 500 points per cell on average | copies of both programs, same output as drawing by hand in the same order | `test_points`: every number of one box recomputed from `SiteRandom`, Poisson distribution for means from 0.05 to 500, pairs within a distance against the formula, same points for every number of workers and every box, no point outside its cell |
| `inner`, `add_scaled`, `scale`, `copy` (`vector_ops.hpp`) | the same four loops in an eigenvalue solver with vectors of 8 million complex numbers | contiguous vectors of `double` or `std::complex<double>` | requested by that solver | `test_vector_ops`: against plain loops, lengths around the chunk size, same bits for one to four workers |
| `curl_*`, `divergence_*` (`stagger.hpp`) | Stage 3 | equal spacing along all axes | Stage 3 | `test_stagger`: order, divergence of a curl near rounding, a shifted component must fail |
| `Identity` (`identity.hpp`) | parameter comparison in two solvers | single-line keys and values | 52C, Stage 3, Stage 19C | `test_checkpoint`: round trip, every difference named |
| `save_checkpoint`, `Checkpoint` (`checkpoint.hpp`) | two checkpoint implementations | POSIX, one writer per path | 52C, Stage 3, Stage 19C | `test_checkpoint`: split run equals whole run, damage and truncation at every part refused, interruption at every stage keeps the previous file |
| `Checksum` (`hash.hpp`) | FNV and XXH variants | accidental damage only | checkpoints | `test_checkpoint`: published XXH64 values |
| `peak_resident_bytes` (`resources.hpp`) | run reports | the whole process, only grows | benchmark, Stage 3 | reported in the benchmark |

## Decisions

**Chunks instead of one block per thread.** With one block per thread, a floating-point sum changes with the number of threads. Chunks depend on the problem alone. The price is a few atomic operations per loop.

**A pool that refuses nested use.** Nested pools multiply threads without notice. Code that runs inside a chunk gets a pool of one, which runs in place and may be nested.

**Runge-Kutta on a flat vector.** Both fields of Stage 3 fit into one vector with two views. The integrator then needs no knowledge of components. It allocates its three work vectors once.

**Two time rules.** `start + step * dt` is the better rule. `time + dt` is what Stage 3 does. Using the other rule would change its results in the last digits, and the comparison would no longer be exact.

**Curl evaluated per cell.** A caller such as Stage 3 combines a curl with damping, a material law and its own neighbour rule in one pass over memory. The whole-field versions are built from the same functions.

**Forced inlining of cell bodies.** A traversal calls the body for the first, the inner and the last cell. With a large body, clang then stopped inlining, and Stage 3 ran at 60 percent of its speed. The calls carry an attribute that changes no result. GCC has no such attribute for a call, so there the traversal itself asks for it. At `-O2` that halves the time of a curl, at `-O3` GCC inlines anyway.

**One file per chain.** An ensemble is a set of chains that know nothing of each other. A chain saves its random generator, its unfinished block and its number of updates into its own file, so any worker can continue it. The update count is no time, and a restart file of a chain stores time 0. The generator, the update and the measured channels stay with the experiment.

**Two colours need even extents.** With an odd periodic extent two sites of the same colour touch across the boundary. `two_colour_order` refuses that instead of returning an order that breaks the update.

**Random numbers from a counter.** A generator with a state gives other numbers when the order of the sites changes. That would break the promise about workers. Philox computes them from seed, site and stream, so there is no state to share or to save. CKMath leaves random numbers to its callers on purpose, so they are here. Stage 19C keeps its own generator, because its results depend on it.

**Many random numbers in the compiled part.** The loop over 64 sites is fast only if the compiler uses vector instructions, and small changes of its form decide that. It is therefore compiled once with the library and not again in every program. `normal()` shares its last step with `fill_normal`, so both give the same bits.

**Two forms of the Runge-Kutta step.** `step` accepts any state and any slope. `step_by_plane` is faster with several workers, but needs a field and a slope that works on one plane. Both do the same arithmetic in the same order for every number.

**Points without a search.** `RandomPoints` draws and orders the points. Both programs behind it look for the best earlier point in their own way and skip cells by their own rule, so a common search would serve neither. The first random number of a cell gives the number of its points. All places are then known before a point is drawn, and several workers can fill them.

**A sum with eight lanes.** `inner` adds every eighth product into the same partial sum. That order is part of the definition, so vector instructions do not change the result.

**Complex numbers stay complex.** C++ allows a complex array to be read as real numbers, but not the reverse. `ComplexRk4` therefore owns complex work arrays and updates them as real numbers, which keeps the arithmetic of `Rk4`.

**No adaptive steps, no FFT, no statistics.** CKMath has them.

## Not included yet

| Need | Condition for adding it |
|---|---|
| Weighted grids and radial coordinates | a second radial evolution that needs them |
| Hand-written vector instructions, GPU | a benchmark that shows the need |
| Pairs of states that differ in one bit | a second user |
| Motion of a few bodies with error control | nothing here: CKMath has solvers for ordinary differential equations |
