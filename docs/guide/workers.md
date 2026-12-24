---
title: Workers
description: Run loops, sums and vector operations on several threads so that the result does not depend on their number.
---
# Workers

A `WorkerPool` keeps a fixed number of threads, and the calling thread works too. `parallel_for` splits a loop into chunks. The third argument is the number of items per chunk.

<<< @/examples/guide/main.cpp#parallel{cpp}

## Why the result stays the same

Chunks depend on the problem size and the grain, never on the number of workers. `parallel_reduce` adds the partial sums in the order of the chunks. A floating-point sum therefore has the same bits with one worker or with four. It does depend on the grain, so treat the grain as part of the method.

This holds as long as a chunk writes only to its own cells.

## Vectors

Four operations work on long vectors of `double` or `std::complex<double>`:

| Call | Result |
|---|---|
| `inner(pool, x, y)` | sum of conj(x) · y |
| `add_scaled(pool, a, x, y)` | y += a · x |
| `scale(pool, a, y)` | y *= a |
| `copy(pool, x, y)` | y = x |

<<< @/examples/guide/main.cpp#vectors{cpp}

They accept everything contiguous, such as `std::vector`, `std::span` and `Field::storage()`. A real factor also works for complex vectors. Every result has the same bits for every number of workers. `inner` adds in an order of its own, so its last digits differ from those of a plain loop. In exchange it takes a fifth of the time, 0.2 instead of 1.0 ns per element on one worker of an Apple M1 Max, in a program built with `-O3`.

Solvers for equations and eigenvalues belong to CKMath.

## Errors and stopping

- **A single chunk** runs on the calling thread and wakes no other.
- **An exception in a chunk** stops the distribution of further chunks and leaves the call. If several chunks fail, the one with the lowest number is reported. The pool stays usable.
- **A `CancelFlag`** passed as the last argument is tested between chunks and ends the call with `Errc::cancelled`. The output of that call is incomplete. To stop a time loop at a complete step, pass the flag to [`run_until`](time-stepping.md#stop-early) instead.
- **Nested use** of a pool with several workers is refused with `Errc::nested_parallel`. Give code that runs inside a chunk a pool of one.
