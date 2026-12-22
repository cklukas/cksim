---
title: Random numbers
description: Random numbers that depend on a seed and a site, not on the order of traversal or the number of workers.
---
# Random numbers

An ordinary generator gives its numbers in the order of the calls. With several workers that order changes, and so does the result. `SiteRandom` computes them from the seed and the number of the site instead:

<<< @/examples/guide/main.cpp#random{cpp}

`at` returns the sequence of one site. Take as many numbers from it as you need:

| Call | Result |
|---|---|
| `uniform()` | between 0 and 1, never exactly 0 or 1 |
| `normal()` | mean 0, variance 1 |
| `r()` | 64 random bits, for `std::shuffle` and the like |

`Grid::number` counts the interior cells with the first axis fastest. `PeriodicSites` numbers its sites the same way.

## A new set for every step

The second argument of `at` is a stream. Use it for the step, the sweep, or to tell apart several uses of one seed:

<<< @/examples/guide/main.cpp#stream{cpp}

> [!WARNING]
> The same seed, site and stream always give the same numbers. Two uses that should be independent need different streams or different seeds.

## Restart

There is no generator state to save. The seed belongs into the [identity](restart-files.md#save) of the run, and the step is in the restart file anyway.

## Method and limits

The generator is Philox 4x32 with 10 rounds, by Salmon, Moraes, Dror and Shaw ([SC 2011](https://doi.org/10.1145/2063384.2063405)). The tests compare it with the values published by its authors and with the one that C++26 requires.

- Sites and streams are smaller than 2^48. One sequence has 2^33 numbers. Anything beyond is refused.
- Bits and uniform numbers are the same on every machine. `normal()` uses `log`, `sin` and `cos` of the system, which may round differently elsewhere.
- `normal()` never exceeds 8.6 in size. Exact normal numbers do so about once in 10^17.
- It is no protection against an attacker who wants to guess the numbers.
