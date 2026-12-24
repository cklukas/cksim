# CKSim

CKSim is a small C++20 library for simulations on regular grids. It supplies what such programs keep rewriting: grids and field views, boundary index rules, a worker pool, fixed-step evolution with observers, staggered difference operators, neighbour tables of periodic lattices, random numbers keyed by site, points at random places, operations on long vectors, and restart files that can be trusted.

It contains no physics. Equations, material laws, initial data, damping and acceptance criteria stay in the program that uses it. General numerics such as Fourier transforms, ODE and boundary-value solvers, statistics and linear algebra belong to CKMath.

## Build and test

CMake 3.21 or newer, a C++20 compiler and a POSIX system. No other dependency, no network, no sibling checkout.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCKSIM_WERROR=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

```sh
git clone https://github.com/cklukas/cksim.git
```

The [documentation](https://cklukas.github.io/cksim/) is written in [docs](docs/index.md) and starts with [Get started](docs/getting-started.md), which also lists the build options. `ckdocs serve --root .` shows it as a website.

## Use

From an installation:

```sh
cmake --install build --prefix /some/prefix
```

```cmake
find_package(cksim CONFIG REQUIRED)     # with CMAKE_PREFIX_PATH=/some/prefix
target_link_libraries(my_program PRIVATE cksim::cksim)
```

The installed tree can be moved. In the same build, `add_subdirectory(cksim)` gives the same target. Consumers inherit `-ffp-contract=off -fno-fast-math`, because header templates are compiled in the consumer and must round there as they do in the tests. Do not add `-ffast-math` after them.

```cpp
#include <cksim/cksim.hpp>

cksim::StepClock clock(0.01);
cksim::Observer<State> report{100, [](const cksim::StepClock& c, const State& s) { /* read only */ }};
cksim::run_until<State>(clock, 5000, state,
    [](State& s, const cksim::StepClock& c) { s.step(c.dt()); }, std::span(&report, 1));

const auto id = cksim::Identity().set("model", "my model").set("cells", 128).set("build", build_key);
cksim::save_checkpoint("run.ckpt", id, clock, [&](cksim::CheckpointWriter& w) { w.put("u", state.u); });
```

[examples/wave1d](examples/wave1d) is a complete travelling wave with its convergence test. [examples/consumer](examples/consumer) is a separate project that uses an installed CKSim and restarts from a file.

## What it promises

- Results do not depend on the number of workers. Work is divided by problem size and grain, and reductions combine in a fixed order.
- A restarted run continues bit for bit, provided the model saves all of its state.
- A restart file is refused if it is damaged, cut short, or belongs to a run with any other parameter. The previous file survives an interrupted save.
- Field views take existing storage without copying it.

It does not promise a stable interface yet. Version 0.1 packages match only their exact version. Pin a commit.

[Design](docs/design.md) lists every public part with its origin, assumptions, users and acceptance test. [Checkpoint format](docs/reference/checkpoint-format.md) describes the restart file. [Status](docs/status.md) says what has been checked, and [Development](docs/development.md) how to test, document and publish a change.

## License and citation

[MIT](LICENSE). Copyright (c) 2026 Dr. Christian Klukas.

If CKSim contributed to published work, please cite it with the data in [CITATION.cff](CITATION.cff) and name the commit you used.
