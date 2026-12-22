---
title: Get started
description: Build and test CKSim, link it to a program and run the travelling-wave example.
---
# Get started

You need CMake 3.21 or newer, a C++20 compiler and a POSIX system. There is no other dependency and nothing is downloaded.

## Build and test

```sh
git clone https://github.com/cklukas/cksim.git
cd cksim
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCKSIM_WERROR=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

| Option | Default | Effect |
|---|---|---|
| `CKSIM_BUILD_TESTS`, `CKSIM_BUILD_EXAMPLES`, `CKSIM_INSTALL` | on when CKSim is the top-level project | tests, examples, install rules |
| `CKSIM_WERROR` | off | warnings are errors in CKSim's own sources |
| `CKSIM_BUILD_BENCHMARKS` | off | builds `benchmarks/cksim_benchmark` |
| `CKSIM_SANITIZE` | off | address and undefined-behavior sanitizers |
| `CKSIM_SANITIZE_THREAD` | off | thread sanitizer, in a build of its own |
| `CKSIM_SOURCE_REVISION` | empty | text returned by `cksim::source_revision()` |

## Link your program

Install CKSim to any folder. The installed tree can be moved later.

```sh
cmake --install build --prefix /some/prefix
```

```cmake
find_package(cksim CONFIG REQUIRED)     # with CMAKE_PREFIX_PATH=/some/prefix
target_link_libraries(my_program PRIVATE cksim::cksim)
```

`add_subdirectory(cksim)` gives the same target without an installation.

> [!WARNING]
> Programs that link CKSim inherit `-ffp-contract=off -fno-fast-math`. Header templates are compiled in your program and must round there as they do in the tests. Do not add `-ffast-math` after them.

## Run the first example

```sh
./build/examples/wave1d/cksim_wave1d
```

It moves a sine wave across a periodic interval and compares it with the exact solution. Halving the spacing divides the error by four:

| Cells | Relative error at t = 0.25 | Order |
|---:|---:|---:|
| 64 | 0.000847 | |
| 128 | 0.000212 | 2.00 |
| 256 | 0.000053 | 2.00 |

The model owns its equation. CKSim supplies the grid, the storage, the neighbour rule and the order of the step:

<<< @/examples/wave1d/wave1d.hpp#step{cpp} [examples/wave1d/wave1d.hpp]

[examples/consumer](../examples/consumer/main.cpp) is a separate project that uses an installed CKSim, stops, and resumes from a file. The code on the guide pages comes from [examples/guide](../examples/guide/main.cpp), which the test suite runs.

## Next

- [Grids and fields](guide/fields.md) for the storage
- [Time stepping](guide/time-stepping.md) for the loop
- [Restart files](guide/restart-files.md) for long runs
