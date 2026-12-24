---
title: Development
description: The builds and tests before a commit, what CI runs, how this site is written and how CKSim is published.
---
# Development

## Before a commit

Run all tests in three builds:

| Build | Options | Tests |
|---|---|---:|
| Release | `-DCMAKE_BUILD_TYPE=Release -DCKSIM_WERROR=ON` | 12 |
| Address and undefined behavior | the same and `-DCKSIM_SANITIZE=ON` | 11 |
| Threads | the same and `-DCKSIM_SANITIZE_THREAD=ON` | 11 |

A sanitizer build has no `installed_consumer` test. If it lists one, the option did not arrive.

| Test | Checks |
|---|---|
| `grid`, `parallel`, `step`, `stagger`, `checkpoint`, `sites`, `random`, `vector_ops`, `points` | the public parts, see [Design](design.md#public-parts) |
| `guide` | the code shown in the guide |
| `metadata` | license lines, and the same version in `CITATION.cff` |
| `installed_consumer` | an installed and moved CKSim in a separate project |

> [!IMPORTANT]
> Changing the order of floating-point operations in a header changes results of the programs that use it. Say so in the commit and rerun their comparisons.

## Continuous integration

Every push to `main` is built twice, on GitHub and on the owner's own Git server. Pull requests are built on GitHub only.

### GitHub

`.github/workflows/ci.yml`:

| Job | Runner | Does |
|---|---|---|
| `linux-x64-gcc`, `linux-x64-clang` | Ubuntu 24.04 on x64 | release build with GCC 13 and Clang 18, all tests, then the benchmark |
| `linux-arm64-gcc` | Ubuntu 24.04 on ARM | release build with GCC 13, all tests, then the benchmark |
| `address-sanitizer`, `thread-sanitizer` | Ubuntu 24.04 on x64 | all tests under each sanitizer |

The benchmark prints its numbers and has no limit to pass. The machines are shared, so compare only numbers of one run.

The same tests run on macOS 26 with Apple clang in `.github/workflows/macos.yml`, but only on demand, because GitHub's macOS machines are often not available:

```sh
gh workflow run macos
```

After `ci.yml` has passed, `.github/workflows/pages.yml` builds this site and publishes it to [GitHub Pages](https://cklukas.github.io/cksim/).

### The owner's Git server

`.ckgit/ci.yml`:

| Job | Runner | Does |
|---|---|---|
| `build-test` | Linux on ARM | release build, all tests |
| `build-test-x64` | Linux on x64 | the same |
| `address-sanitizer` | Linux on x64 | address and undefined-behavior sanitizer, all tests |
| `thread-sanitizer` | the Git server | thread sanitizer, all tests |
| `docs` | the Git server | this site, a broken link is an error |

All jobs must pass. The address sanitizer cannot run on the server, a Raspberry Pi whose 39-bit address space is too small for it. A run therefore waits until the x64 runner is free.

```sh
ckgit ci lint      # check the file before a push
ckgit ci watch     # follow the run after it
```

## Documentation

The pages are Markdown in `docs/`, built by `ckdocs`. New pages also go into `ckdocs.yml`.

```sh
ckdocs serve --root .    # preview, updates while you write
ckdocs check --root .    # fails on a broken link or a missing code region
```

Code in the guide is not typed into the pages. It comes from marked regions of `examples/`, which the tests compile and run. To show something new, add a region there and a check of its result.

Both servers publish the site after all their jobs have passed.

## License lines and version

Every source file starts with two lines, the copyright and `SPDX-License-Identifier: MIT`. A new version number goes into `CMakeLists.txt` and, with its date, into `CITATION.cff`. The test `metadata` fails if a file lacks its lines or the two numbers differ.

## Benchmark

`-DCKSIM_BUILD_BENCHMARKS=ON` builds `benchmarks/cksim_benchmark`. It prints one JSON object with the speed of time stepping, random numbers, vector operations and restart files.

```sh
build/benchmarks/cksim_benchmark 96 5 4    # cells per axis, repeats, most workers
```

## Publishing

CKSim is on [GitHub](https://github.com/cklukas/cksim) and on the owner's own Git server. Both get the same `main`:

```sh
ckgit publish --name cksim --branch main --no-tags --dry-run --verbose .
ckgit publish --name cksim --branch main --no-tags --yes .
git push origin main
```

A release gets a tag on GitHub, such as `v0.2.0`, and its notes list what changed for programs that use CKSim.
