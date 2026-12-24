---
title: CKSim
description: What CKSim supplies for simulations on regular grids, what it leaves to other projects, and where to start.
layout: home
hero:
  name: CKSim
  text: The part of a grid simulation that is always the same
  tagline: >
    A small C++20 library with grids, fields, workers, time stepping and restart
    files. The equations stay in your program.
  actions:
    - text: Get started
      link: getting-started.md
      theme: brand
    - text: API overview
      link: reference/api.md
    - text: Status
      link: status.md
features:
  - title: Same result on any number of workers
    details: Work is divided by problem size, and sums are combined in a fixed order.
    link: guide/workers.md
  - title: Restarts that continue bit for bit
    details: A damaged file, or one from a run with other parameters, is refused.
    link: guide/restart-files.md
  - title: No copy of your data
    details: Field views read and write storage that your program already owns.
    link: guide/fields.md
---
## What belongs where

| Place | Contents |
|---|---|
| **CKSim** | grids, field views, index rules at boundaries, workers, fixed-step evolution, staggered differences, neighbour tables, random numbers keyed by site, points at random places, restart files |
| **Your program** | equations, material laws, initial data, damping, units, acceptance criteria |
| **CKMath** | Fourier transforms, ODE and boundary-value solvers, linear algebra, statistics, fits |

CKSim was extracted from the programs of a research project, which repeated this code in up to 21 copies. Every public part has either two users or a test with a known answer. The [design page](design.md) lists them.

Version 0.1 does not promise a stable interface. Pin a commit.

## License and citation

CKSim is on [GitHub](https://github.com/cklukas/cksim) under the MIT License. You may use it, change it and pass it on, also inside closed programs, as long as the copyright notice and the license text stay with it. An installation puts the text into `share/licenses/cksim`.

If CKSim contributed to published work, please cite it with these data from `CITATION.cff`, and name the commit you used:

<<< @/CITATION.cff{yaml}
