---
title: Library review
description: The review of the research code that led to CKSim, with the division of work between CKMath and CKSim.
---
# Which simulation code belongs in CKMath?

> [!NOTE]
> A review of the research repository from 22 December 2026, before CKSim existed. It is kept as it was, except that local folders are replaced and links into the research repository are shown as paths. Its commands run in that repository, not here. CKSim is now on GitHub too, not only on RPi4.

22 December 2026 · Design review of schwingung `14b93f1`, research pin `ba3b5d69`, and the local CKMath development headers at HEAD `e300e58f` with uncommitted changes. This is a proposal. All solver and build sources are unchanged.

**Use CKMath for reusable numerical algorithms and CKSim for shared simulation code.** The [CKSim work plan for Claude](work-plan.md) supersedes the earlier suggestion to start inside schwingung. CKSim will have a repository in the sibling folder `cksim`, published only to RPi4. The research programs can call both libraries.

| Owner | Examples | First step |
|---|---|---|
| CKMath | Numerical integration, matrix solvers, fitting, error analysis, boundary-value problems | Benchmark the current shooting solver on MATH-11 before adding an alternative based on collocation. |
| CKSim | Field arrays, grid indexing, boundary handling, stepping through time, sampling, parallel loops and checkpoint data | Start with a 1D scalar wave and a 3D electromagnetic wave using the same grid API. Keep the equations, boundary choices and stability limits explicit at the call site. |
| Research models and experiments | Born–Infeld constitutive law, knot generators, spinor and gauge equations, observables and acceptance rules | Preserve old runs as references and independent implementations as controls. |

The source tree has 21 separate `Vec3` definitions, 10 files defining `parallel_for_z` and eight files defining `eval_bi_constitutive`. The last belongs in a shared physics module. These counts establish repetition, not equivalent behavior. Compare conventions, signs, units and rounding before replacing any implementation. Keep the CLI at the experiment level and use direct C++ calls inside time loops.

## CKMath priorities

1. **Boundary-value problems.** The local shared solver (`src/stage16_common.hpp`) uses fourth-order Hermite–Simpson collocation with a banded linear solve. Five files call it at eight sites. CKMath already offers multiple shooting and the current development API includes adaptive refinement. Compare accuracy, runtime, memory and failure reporting for the same problems before deciding whether to add a banded collocation backend. The existing developer requests (`TOOLCHAIN_REQUESTS.md`) cover mesh choice (MATH-11) and following branches around turning points (MATH-13).
2. **Statistical fits.** For MATH-16, reuse current nonlinear fitting and resampling facilities where possible. Add a general way to repeat a fit while omitting one data block at a time and report covariance between fitted quantities. Keep photon-specific fit windows, physical thresholds and model selection in HSP-47A.
3. **Migration.** Compare against an exact wave, a deliberately wrong boundary condition, three grid spacings and a separate domain-size change. Measure energy balance, constraint error, memory and wall time. Record compiler flags, input hashes and library revisions. Keep at least one independent numerical check outside the shared implementation.

## Confirmed local solver issue

`s16::solve_bvp4` requests a residual tolerance of `1e-11` by default, then returns `ok` whenever the residual is below `max(tol, 1e-8)`, even after the linear solve fails. This concerns the HSP implementation. CKMath's own solver was not called by this probe.

With zero derivatives the first variable is constant. Imposing 0 at the left endpoint and `1e-9` at the right is inconsistent. The solver returned success at iteration zero with a residual 100 times the requested tolerance. The compatible control has a linear solution and reached a residual of `1.65e-24`.

**Recommended fix before reuse.** Track termination reason separately from the achieved residual. Require the caller's tolerance for success. Return explicit failure on singular linear solves, exhausted budgets, nonfinite values or a stalled search. Expose a looser target only by explicit request. Preserve both cases below as regression tests.

| Mesh intervals | Soler residual, target 1e−11 | Dyon residual, target 1e−10 |
|---:|---:|---:|
| 400 | 8.13e−14 | 1.32e−11 |
| 800 | 2.15e−13 | 6.56e−12 |
| 1600 | 3.96e−13 | 3.94e−11 |

All six spot checks met their requested tolerances. The 66 stored negative-energy Dirac–Maxwell branch residuals in Stage 16 (`results/stage16/hsp39_42_summary.json`) also met the requested `1e-10` target, with a maximum of `9.43e-11`. Other summaries omit individual solver residuals. Record them on replay before drawing broader conclusions. A small algebraic residual alone does not establish accuracy on a finer grid.

## Reproduce the spot checks

Run from the research repository root with a C++20 compiler. The test only builds a temporary executable.

```sh
set -eu
d=$(mktemp -d ${TMPDIR:-/tmp}/hsp-lib-check.XXXXXXXX)
trap 'rm -f "$d/check"; rmdir "$d"' EXIT
TMPDIR="$d" clang++ -std=c++20 -O2 -ffp-contract=off -fno-fast-math -Isrc -x c++ - -o "$d/check" <<'CPP'
#include "stage16a_core.hpp"
#include "stage16b_core.hpp"
int main() {
    const double tol = 1e-11;
    for (bool valid : {true, false}) {
        auto p = s16::solve_bvp4(2, 1, {0., 0.5, 1.}, std::vector<double>(6, 0.),
            [valid](double, const double* y, double* f) {
                f[0] = valid ? y[1] : 0.;
                f[1] = 0.;
            },
            [](const double* y, double* b) { b[0] = y[0]; },
            [valid](const double* y, double* b) { b[0] = y[0] - (valid ? 1. : 1e-9); },
            tol);
        std::cout << (valid ? "regular" : "incompatible")
                  << " ok=" << p.ok << " residual=" << p.residual
                  << " tol=" << tol << " iterations=" << p.iterations << '\n';
    }
    for (int n : {400, 800, 1600}) {
        auto s = s16a::soler(0.5, 0, n);
        auto m = s16b::dyon(0, 0, n);
        for (double beta : {0.5, 1.0}) m = s16b::dyon(beta, 0, n, &m);
        auto d = s16b::dyon(1, 0.6, n, &m);
        std::cout << n << " Soler=" << s.P.residual << " dyon=" << d.P.residual
                  << " models_ok=" << (s.ok && d.ok) << '\n';
    }
}
CPP
"$d/check"
```
