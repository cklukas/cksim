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

## Many sites at once

If every site needs one or two numbers, fill a whole row:

<<< @/examples/guide/main.cpp#fill-random{cpp}

`fill_uniform` and `fill_normal` give the bits of `at(site, stream).uniform()` and `.normal()` for consecutive sites. An optional second span receives the next number of each site. The two ways can be mixed freely.

Measured on an Apple M1 Max, one worker, in nanoseconds per site. The options are those of the program, CKSim itself was a release build:

| | Apple clang `-O2` | Apple clang `-O3` | GCC 16 `-O3` |
|---|---:|---:|---:|
| `at(site).uniform()` | 18 | 7.8 | 2.5 |
| `fill_uniform` | 3.5 | 3.5 | 3.5 |
| `at(site).normal()` | 44 | 38 | 43 |
| `fill_normal` | 18 | 18 | 24 |

A program that adds a random number to every site in every step became 1.6 to 2.1 times as fast as a whole, with the same output. With GCC, `at` is fast enough for uniform numbers.

On Linux servers, x64 and ARM, `fill_normal` was 1.2 to 2 times as fast as `at`, but `fill_uniform` was not faster and on ARM even slower. The [benchmark](../development.md#benchmark) shows it for your machine.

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
- Bits and uniform numbers are the same on every machine. Normal numbers use `log`, `sin` and `cos` of the system. Their last digit may differ on another system or with another compiler.
- `normal()` never exceeds 8.6 in size. Exact normal numbers do so about once in 10^17.
- It is no protection against an attacker who wants to guess the numbers.
