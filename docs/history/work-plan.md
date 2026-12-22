---
title: Work plan
description: The plan from which CKSim was built, with its work packages, tests and publishing rules.
---
# CKSim work plan for Claude

> [!NOTE]
> Written on 22 December 2026, before the first line of CKSim. It is kept as it was, except that local folders are replaced and links into the research repository are shown as paths. The [status page](../status.md) says what has been done since. One rule has changed: CKSim was to be published only to the owner's own Git server, and is now on GitHub too.

**Decision · 22 December 2026.** Build CKSim as a separate C++20 library in the sibling folder `cksim`, alongside `ckmath` and `schwingung`. Publish only the CKSim repository to **RPi4** using `ckgit publish`. This replaces the earlier suggestion to start inside schwingung. All packages below are proposed. This document records no completed implementation or publication.

**First milestone (SIM-03).** Check a 1D wave against its exact solution, then compare the moving-clock experiment with its original solver. **First usable release (SIM-07).** Add the 3D Maxwell comparison. Show that both research programs share field storage, iteration and sampling code, and that stopping and resuming produces the same result. Preserve the existing experiments until the comparisons pass.

Claude owns CKSim and the schwingung adapters. Antigravity owns CKMath. Codex reviews the design, independent checks and research implications. Start with **SIM-00 through SIM-03**. Keep long research runs on their original binaries and inputs. There is no need to wait for their completion to build the separate library.

## 1. Scope and ownership

| Where | Implement once here | Consumers |
|---|---|---|
| CKSim core | Checked grid geometry, owning arrays and non-owning views, field placement, boundary indexing, interior and halo iteration, work buffers, deterministic partitioning, step orchestration, observers and restart records | All grid-based experiments |
| CKSim optional modules | Shared spatial operators, field update schedules, ensemble bookkeeping and adapters to established numerical APIs | Only programs that need each feature |
| CKMath | General numerical integration, linear and nonlinear solves, boundary-value problems, continuation, spectra, interpolation and statistical fitting | CKSim adapters or research programs call its C++ API directly |
| schwingung | Maxwell, Born–Infeld, soliton and gauge equations, initial conditions, constitutive laws, units, physical diagnostics, acceptance criteria and interpretation | Thin experiment drivers and shared model modules |
| Existing research scripts, CKPlots and CK Office | Parameter sweeps, research manifests, plots, chapters and exports | Read stable results produced by the drivers |

Before adding a public API, record the existing implementation, its assumptions, intended users and an acceptance test. Prefer a small free function or view over a new framework. Keep a single-model feature in its research module until another consumer needs it. Preserve genuinely independent verification code even if it repeats arithmetic.

**Known overlap.** The [source review](library-review.md) found 21 definitions of `Vec3`, ten implementations named `parallel_for_z` and eight of `eval_bi_constitutive`. Check units, staggering, signs, precision, indexing and update order first. Reuse an adequate vector type or a fixed-size standard array. Extract the parallel traversal into CKSim. Consolidate only equivalent Born–Infeld laws in a shared schwingung physics module.

**CKMath boundary.** Check CKMath tasks (`reviews/CKMATH_TASKS.md`) and the toolchain register (`TOOLCHAIN_REQUESTS.md`) before duplicating a solver. File new general requirements there with a minimal example for Antigravity. Use a narrow adapter to existing research code until an accepted CKMath revision is available. The local `solve_bvp4` tolerance defect belongs in schwingung. Keep its incompatible-boundary regression separate from CKSim. CKMath already rejected that test.

## 2. Work packages

| ID | Depends on | Work and completion evidence |
|---|---|---|
| **SIM-00** | — | Check local and hosted identity using section 4. Create or reuse the sibling repository. Record the research commit, dirty state, toolchain pins and selected control inputs. Inventory duplicated code by behavior. Capture reference outputs before editing any driver. |
| **SIM-01** | 00 | Build a standalone CMake project. Export `cksim::cksim` for both in-tree and installed use. Include a README, tests, examples and a minimal external consumer. Build and run that consumer after relocating the install prefix. No sibling checkout or network access should be required for the core. |
| **SIM-02** | 01 | Provide rank-aware grids and views with explicit extents, strides, spacing, origin, halo width and per-component placement. Support a 1D contiguous field and a 3D component-major field without copying. Test rectangular shapes, face/edge offsets, periodic wrapping in both directions, invalid extents, integer overflow and undersized storage. |
| **SIM-03** | 02 | Deliver the first working example. Advance a 1D scalar wave with a fixed step, reusable buffers and read-only observers. Verify an analytic solution at three resolutions. Run the existing HSP-52C force law through an optional research adapter. Compare clock traces with the untouched original. Publish the tested initial commit to RPi4 using section 4. |
| **SIM-04** | 03 | Add deterministic chunk iteration, bounded workers and reproducible reductions. Compare one, two and four workers. Test non-divisible sizes, small grids, cancellation and injected worker failure. Avoid nested pools. Allocate reusable scratch space before the time loop and measure peak memory. |
| **SIM-05** | 03 | Define versioned checkpoints for complete accepted steps. Write a temporary file, validate length and checksum, then atomically replace the checkpoint. Include metadata and model-specific state via callbacks. Test split versus continuous runs, corruption, truncation, changed inputs and interruption during save. Preserve the previous usable checkpoint. |
| **SIM-06** | 04, 05 | Add staggered difference operators and a second real consumer using HSP-04. Verify discrete divergence of curl and the negative control below. Preserve the original time integrator. Compare field snapshots, core energy and boundary flux. Exercise a non-null HSP-05 case to verify the constitutive law stays outside CKSim. |
| **SIM-07** | 06 | Install and pin the validated revision in schwingung through an opt-in comparison build. Verify cache invalidation, the external consumer and the two research comparisons from a fresh build. Publish the validated CKSim commit. This closes the first usable release. |
| **SIM-08** | 07 | When HSP-47A has a frozen baseline, add 4D periodic neighbor access and ensemble restart support for HSP-47A/B. Keep the Monte Carlo update, physical channels and fitting decisions in the experiment. Compare fixed-seed trajectories and independent ensembles. |
| **SIM-09** | 07 | For HSP-37/43, evaluate stretched cylindrical coordinates and nested-grid transfers only when needed. Start with a manufactured smooth solution, conservative restriction and prolongation, and a wave crossing a refinement boundary. Quantify reflected energy and divergence errors. Preserve two independent physical schemes. |
| **SIM-10** | 07, then per consumer | Migrate additional experiments in small commits. Record old and new paths, test results, runtime, memory and removed duplication. Remove a redundant production path only after the replacement passes and a reproducible reference remains. |

SIM-04 and SIM-05 can proceed independently. SIM-08 and SIM-09 are separate extensions. GPU backends, distributed execution, a standalone CLI and application-specific libraries can wait for measured workloads.

## 3. Tests that decide whether the library is useful

### A. Small wave and moving clocks · SIM-03

- Use the periodic solution $u(x,t)=\sin(2\pi(x-t))$ on the unit interval at wave speed one. Initialize both displacement and velocity analytically. With centered second differences and kick–drift–kick updates, use 64, 128 and 256 cells, $\Delta t=0.5\Delta x$, and compare at $t=0.25$. Require relative $L^2$ displacement error below 0.001 on the coarsest grid and convergence order 1.8–2.2 on both refinements. Reverse the initial velocity deliberately and require the analytic comparison to fail.
- A standalone Python check of this test design gave errors of 0.00084726, 0.00021180 and 0.00005295. Reversing the velocity gave errors near 2 on every grid. These are reference values for testing the future C++ implementation.
- Adapt only the data and stepping interfaces of HSP-52C (`src/stage19a_speeds_52.cpp`), preserving its moving interval, update order and sampling phase. Compare both periods, speed, energy drift and the measured ratio on the existing grids. Preserve the predeclared criteria (`protocol-emergence.md`) and the existing hard-mirror discrepancy. A change to a scientific verdict requires investigation.

### B. Electromagnetic fields · SIM-06

- Stage 3 (`src/stage3_lattice.cpp`) uses spatially staggered Yee fields with **RK4 in time**. Preserve both features. Expose compatible primal and dual differences and explicit periodic or damping policies. Keep the equations and the damping law in schwingung. Test an off-axis field and deliberately shift one curl component by a cell to demonstrate that the constraint check catches it.
- Reuse the cases in `scripts/run_stage3.py`. The existing Stage 3 tests (`tests/test_stage3.py`) remain authoritative. They include spatial orders 1.7–2.3 on the reference sequence, both interior divergences below $10^{-12}$, short periodic relative energy drift below $10^{-4}$ and a core-fraction error below 0.005 on the designated fine run. Repeat the time-step and domain controls independently.
- Compare against the analytic Hopfion and saved reference independently. Run the new binary on its own outputs. A test that reads an old summary alone cannot validate a migration. Require bitwise equality after restart on the same deterministic build and a mismatch rejection when the domain or Born–Infeld parameter changes.

### C. Lattice ensembles · SIM-08

HSP-47A (`src/stage19c_photon_47a.cpp`) uses a four-dimensional statistical lattice. Its update count is not elapsed physical time. Keep ensemble sweeps separate from time integration. Preserve periodic neighbor order and even/odd traversal. Reject an incompatible odd periodic extent if using a two-color update. Save each chain's generator state, update count, starting condition, flux diagnostics and incomplete measurement block. Verify the same chain continues after restart, independent of which worker executes it. Pass raw blocks to MATH-16 when available. Keep the frozen fit rule and the independent implementation (`reviews/recheck_stage19.py`) intact.

### D. Reproducibility and cost · all migrations

- In the same build use exact comparisons for indexing, traversal and restart. For changed arithmetic first record the old numerical uncertainty and an observable-specific tolerance. Keep instrument and physics failures separate. Compare candidate outputs in an isolated directory before promoting any file.
- Benchmark release builds with identical flags, inputs and worker counts. Record compiler, CPU, median elapsed time over at least three repeats, steps per second, peak resident memory and checkpoint bytes. Start with one worker and use at most four for the initial comparisons on the 32 GB Mac. A proposed review trigger is over 10% more time or memory on repeatable small cases. Investigate noisy results on an idle machine.
- Run the fast suite under CTest, memory and undefined-behavior sanitizers, then check threaded code with a separate thread-sanitized build where supported. Test a clean install from outside both source trees.

## 4. Sibling repository and RPi4-only publishing · Claude

The local CLI checked for this plan was `ckgit 1.1.0+ge664ca174aab`. The client configuration selects RPi4 and the remote name `ckgit`. Sibling projects use `ckgit@rpi4:<name>.git`. At review time no local `cksim` directory existed. The hosted name is unverified because this session could not resolve `rpi4`.

### Check the checkout and project name

Inspect the exact local folder, existing Git root, branch, remote URLs and any pending changes. Check the configured target before connecting. Run `ckgit projects --filter cksim` and inspect the **exact** project name. If the hosted project exists and there is no local checkout, use `ckgit clone cksim /path/to/cksim`. Reuse an existing verified checkout. Preserve unexpected contents or unrelated history and investigate before publishing.

For a new project with an absent destination, initialize a separate repository. If RPi4 is temporarily unreachable, work locally and recheck the hosted name before publishing. If an existing remote is discovered later, reconcile through a clean clone and reviewed commits. Never overwrite remote history.

```sh
repo=/path/to/cksim
test ! -e "$repo" && test ! -L "$repo" && git init -b main "$repo"
```

### Review the commit and preview publication

Commit reviewed CKSim sources, build definitions, docs, tests and small fixtures only. Exclude research archives, raw runs, binaries, private configuration, credentials and build directories. Check the full history to be published. Keep research changes in separate schwingung commits.

Preview the **single repository** after each intended milestone. Explicit `--branch main --no-tags` limits this invocation. Use the actual verified branch throughout for a pre-existing project.

```sh
repo=/path/to/cksim
test "$(git -C "$repo" rev-parse --show-toplevel)" = "$repo" &&
git -C "$repo" status --short --branch &&
git -C "$repo" remote -v &&
ckgit publish --name cksim --branch main --no-tags --dry-run --verbose "$repo"
```

### Publish and verify the remote commit

Proceed only when the preview and client configuration together confirm this checkout, the intended main commit, project `cksim`, server `rpi4` and remote `ckgit`. Recheck after changes to local commits or configuration. Use no other host, GitHub mirror, folder-wide publish, force push or checkout replacement.

```sh
repo=/path/to/cksim
test "$(git -C "$repo" rev-parse --show-toplevel)" = "$repo" &&
ckgit publish --name cksim --branch main --no-tags --yes "$repo" &&
git -C "$repo" remote get-url --push ckgit &&
ckgit status --repo "$repo" --verbose &&
git -C "$repo" rev-parse refs/heads/main &&
git -C "$repo" ls-remote --exit-code ckgit refs/heads/main
```

Confirm that the sole remote resolves to `ckgit@rpi4:cksim.git` for fetch and push and that the two commit IDs match. Record the verified commit. Hosting on RPi4 does not require the simulations to execute there. If a check fails, report local and hosted status separately. Retain local work and retry only the intended project when connectivity returns.

## 5. Packaging and research integration

- **CKSim repository.** Use `include/cksim/`, `src/`, `tests/`, `examples/`, `benchmarks/` and `cmake/`. The core must compile with the C++20 standard library. Use a separate optional target for CKMath with `find_package(ckmath CONFIG REQUIRED)` and `ckmath::ckmath` when needed. Avoid implicit downloads and absolute machine paths in installed metadata. Provide an installed `find_package(cksim CONFIG REQUIRED)` example.
- **Research checkout.** `scripts/tools.py` maps exactly three existing tool names and hashes the entire toolchain file (`inputs/toolchain.json`). Simply adding a key would break the source mapping and change unrelated baseline paths. Use a separate proposed `inputs/cksim.json` with the full CKSim commit and a separate build key for opt-in consumers. Archive committed sources from the sibling checkout, following the existing local build pattern. Keep uncommitted changes out of production runs.
- **Invalidation.** Add distinct comparison targets to the `Makefile`, for example `make cksim-smoke` and `make cksim-compare`. Include CKSim and relevant CKMath revisions, source and header digests, compiler flags, model, input hash, mesh, numerical method, boundary settings, seed and output schema in the run identity. Check the compiled executable digest. Changing only a CKSim header must invalidate an affected checkpoint. Keep the previous path runnable without CKSim.
- **Handoff.** At SIM-03 and SIM-07 report the local commit, verified RPi4 commit or pending status, clean build and test commands, comparison table, any scientific discrepancies and the next package. Link reusable numerical gaps to the CKMath register. Keep the implementation status in CKSim and the scientific decisions in schwingung.
