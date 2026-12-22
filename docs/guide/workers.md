---
title: Workers
description: Run loops and sums on several threads so that the result does not depend on their number.
---
# Workers

A `WorkerPool` keeps a fixed number of threads, and the calling thread works too. `parallel_for` splits a loop into chunks. The third argument is the number of items per chunk.

<<< @/examples/guide/main.cpp#parallel{cpp}

## Why the result stays the same

Chunks depend on the problem size and the grain, never on the number of workers. `parallel_reduce` adds the partial sums in the order of the chunks. A floating-point sum therefore has the same bits with one worker or with four. It does depend on the grain, so treat the grain as part of the method.

This holds as long as a chunk writes only to its own cells.

## Errors and stopping

- **An exception in a chunk** stops the distribution of further chunks and leaves the call. If several chunks fail, the one with the lowest number is reported. The pool stays usable.
- **A `CancelFlag`** passed as the last argument is tested between chunks and ends the call with `Errc::cancelled`. The output of that call is incomplete. To stop a time loop at a complete step, pass the flag to [`run_until`](time-stepping.md#stop-early) instead.
- **Nested use** of a pool with several workers is refused with `Errc::nested_parallel`. Give code that runs inside a chunk a pool of one.
