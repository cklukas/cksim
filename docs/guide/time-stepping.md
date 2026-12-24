---
title: Time stepping
description: Advance a state with a fixed step, observe it, stop between steps, and choose between kick-drift-kick and Runge-Kutta.
---
# Time stepping

`StepClock` counts completed steps. `run_until` calls your function once per step until a given step count is reached.

## Observe a run

<<< @/examples/wave1d/main.cpp#observer{cpp} [examples/wave1d/main.cpp]

An observer is called at the start and whenever the step count is a multiple of its first number. It receives the state as `const`: it can measure but not change the run.

## Stop early

<<< @/examples/guide/main.cpp#cancel{cpp}

The flag is tested between steps, so the state always belongs to a complete step and can be saved.

## Choose a step

`kick_drift_kick`
: Second order, for equations of the form $\ddot u = f(u)$. It needs one force evaluation per step and keeps the energy error bounded. On entry the force must belong to the current state, and it does again on exit. The [wave example](../getting-started.md#run-the-first-example) uses it.

`Rk4`
: The classical fourth-order Runge–Kutta method on one flat vector. All work arrays are allocated once.

<<< @/examples/guide/main.cpp#rk4{cpp}

Several fields can share the flat vector through [views](fields.md#views-of-existing-storage). `ComplexRk4` does the same for [complex values](complex-values.md). Methods with error control belong to CKMath.

## Runge-Kutta plane by plane

`step` runs through memory twice per stage: once for the slopes, once for the update. `step_by_plane` updates each plane while its slopes are still in the cache:

<<< @/examples/guide/main.cpp#by-plane{cpp}

The result has the same bits as `step`. The function you pass is different:

- It fills one plane, the cells with the same last index. `slope` has one axis less than the state.
- It may read the whole state, but runs inside a chunk. It must not use the pool itself.
- The state is a field without halo. Use the [mapped neighbours](fields.md#boundaries).
- With many components, write one loop for each group of them, such as one per curl. If a loop reads and writes 12 components at once, they push each other out of the cache on grids with 64 or 128 cells per axis. With 64 on a Linux server, that made `step_by_plane` 2.5 times as slow as `step`.

It pays off with several workers and a cheap slope. Measured with two curls per stage, one loop each, 24 to 144 cells per axis, on a busy Apple M1 Max:

| Workers | Time of `step` divided by time of `step_by_plane` |
|---:|---:|
| 1 | 1.1 to 1.3 |
| 2 or 4 | 1.2 to 1.7 |

With an expensive slope, such as one that couples 26 neighbours, there is little to gain.

## Runge-Kutta and waves

`Rk4` does not conserve the norm of a wave. With the frequency $\omega$ and the step $\Delta t$ it changes these amounts per step:

| Quantity | Change per step |
|---|---|
| squared norm | falls by the fraction $(\omega\,\Delta t)^6/72$ |
| phase | lags by $(\omega\,\Delta t)^5/120$ |

Over a time $T$ the squared norm loses the fraction $T\omega^6\Delta t^5/72$. Choose the step from the loss you accept:

<<< @/examples/guide/main.cpp#norm{cpp}

Half the step loses 32 times less. Above $\omega\,\Delta t = 2\sqrt 2$ the wave grows without limit. That bound holds for the largest frequency the grid can carry, even if your waves are slower.

For $\ddot u = f(u)$, `kick_drift_kick` avoids the steady loss.

## Two ways to count time

| Rule | Time after n steps | Use |
|---|---|---|
| `TimeRule::product` | start + n · dt | the default, one rounding |
| `TimeRule::sum` | dt added n times | only to reproduce a program that already counts this way |
