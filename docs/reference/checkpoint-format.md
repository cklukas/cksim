---
title: Checkpoint format
description: The restart file byte by byte, the order of saving and loading, and what a model must put in.
---
# Checkpoint format, version 1

A file holds one complete accepted step. All numbers are little-endian. CKSim does not compile for other machines, and the byte-order entry lets any reader detect a mismatch.

| Part | Bytes | Contents |
|---|---:|---|
| Header | 8 | `CKSIMCP` and a line feed |
| | 4 | format version, `uint32`, 1 |
| | 4 | `uint32` 0x01020304, shows the byte order |
| | 8 | number of completed steps or updates, `int64` |
| | 8 | time, `double`, 0 if the run counts updates only |
| | 8 | length of the identity text, `uint64` |
| Identity | as stated | `key=value` lines sorted by key |
| Each section | 4 | `SECT` |
| | 4 | element type, `uint32`: 1 `double`, 2 `float`, 3 `int64`, 4 `uint64`, 5 `int32`, 6 `uint32`, 7 bytes |
| | 4 | length of the name, `uint32` |
| | 4 | bytes per element, `uint32` |
| | 8 | number of elements, `uint64` |
| | as stated | name, then the elements, without padding |
| End | 4 | `END ` |
| | 4 | number of sections, `uint32` |
| | 8 | length of the whole file, `uint64` |
| | 8 | XXH64 checksum, seed 0, of everything before it |

Complex values are stored as `double` or `float` with twice the number of elements, real part first.

## Saving

1. Open `<path>.partial` and lock it. A second process that saves to the same path gets an error.
2. Write header, identity, sections and end record.
3. With `durable`, wait until the disk has the data.
4. Read the file back and validate it as a reader would.
5. Rename it to `<path>`. This replaces the previous record in one step.

If anything fails before step 5, `<path>` still holds the previous record. A partial file left by a killed process is overwritten by the next save.

## Loading

Length, end record and checksum are tested first, then the identity, then the caller gets access to the sections. The comparison of identities names every differing key. A section is delivered only into storage of the same type and length.

The checksum detects accidents. It is not a protection against a deliberate forgery.

## What the model must put in

Everything that the next step or the final result depends on. Values that are recomputed from the state need not be saved, if recomputing gives the same bits. Commonly forgotten: running sums, the state of random number generators, moving windows, incomplete measurement blocks, reference values taken at the start.

The identity must name everything that changes the numbers: model and parameters, grid, boundary rule, method, time step, input digests, seed, output schema, and a build key that covers the CKSim sources, the program sources, the compiler and its flags.
