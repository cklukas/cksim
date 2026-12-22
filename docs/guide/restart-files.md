---
title: Restart files
description: Save a complete step, continue it bit for bit, and have files of other runs refused.
---
# Restart files

A restart file holds one complete step and a description of the run. A resumed run gives the same bits as an uninterrupted one, provided your program saves everything the next step depends on.

## Save

<<< @/examples/guide/main.cpp#save{cpp}

The `Identity` must name everything that changes the numbers: model, parameters, grid, method, step, seed, and a build key for sources, compiler and flags.

## Continue

<<< @/examples/guide/main.cpp#load{cpp}

`get` reads into a span or a `std::vector` that already has the right length. `record.vector<double>("u")` returns a new vector instead.

`observe_start = false` keeps observers from measuring the saved step twice.

## What is refused

<<< @/examples/guide/main.cpp#refuse{cpp}

| Error | Meaning |
|---|---|
| `Errc::identity_mismatch` | the file belongs to a run with other parameters. The message names every differing key |
| `Errc::truncated`, `Errc::checksum`, `Errc::format` | the file is damaged, cut short or no restart file |
| `Errc::missing_section` | a section is absent, or has another type or length |
| `Errc::io` | the system refused the operation, or another process is saving to the same path |

All tests run before any data is handed out. A refused file changes nothing in your program.

## Interrupted saves

A save writes `<path>.partial`, reads it back and then replaces `<path>` in one step. If it is interrupted, the previous file is still there. By default it also waits until the disk has the data. `SaveOptions{.durable = false}` skips that for scratch runs.

> [!TIP]
> Easily forgotten: running sums, random generators with a state, moving windows, unfinished measurement blocks, and reference values taken at the start.

The [format](../reference/checkpoint-format.md) is documented byte by byte.
