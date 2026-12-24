---
title: API overview
description: Every public header with its main names, and all error codes.
---
# API overview

`#include <cksim/cksim.hpp>` brings in everything, in namespace `cksim`. The comments in each header are the full description.

| Header | Names | Guide |
|---|---|---|
| [grid.hpp](../../include/cksim/grid.hpp) | `Grid`, `Box`, `Index`, `index_t`, `Placement`, `edge_placement`, `face_placement`, `node_placement`, `cell_placement` | [Grids and fields](../guide/fields.md) |
| [complex.hpp](../../include/cksim/complex.hpp) | `as_real`, `is_complex` | [Complex values](../guide/complex-values.md) |
| [field.hpp](../../include/cksim/field.hpp) | `Field`, `FieldView`, `Layout` | [Grids and fields](../guide/fields.md) |
| [iterate.hpp](../../include/cksim/iterate.hpp) | `for_each`, `halo_boxes` | [Grids and fields](../guide/fields.md) |
| [boundary.hpp](../../include/cksim/boundary.hpp) | `Boundary`, `wrap_index`, `map_index`, `for_each_with_neighbours`, `for_each_in_plane`, `Cell3`, `cell_in_halo_field`, `fill_halo` | [Grids and fields](../guide/fields.md#boundaries) |
| [parallel.hpp](../../include/cksim/parallel.hpp) | `WorkerPool`, `Range`, `parallel_for`, `parallel_reduce`, `ReduceScratch`, `CancelFlag`, `chunk_count`, `chunk_range` | [Workers](../guide/workers.md) |
| [vector_ops.hpp](../../include/cksim/vector_ops.hpp) | `inner`, `add_scaled`, `scale`, `copy` | [Workers](../guide/workers.md#vectors) |
| [step.hpp](../../include/cksim/step.hpp) | `StepClock`, `TimeRule`, `Observer`, `run_until`, `RunOptions`, `RunEnd`, `kick_drift_kick`, `Rk4`, `ComplexRk4` | [Time stepping](../guide/time-stepping.md) |
| [stagger.hpp](../../include/cksim/stagger.hpp) | `curl_primal`, `curl_dual`, `curl_primal_at`, `curl_dual_at`, `divergence_primal_at`, `divergence_dual_at`, `uniform_spacing` | [Staggered fields](../guide/staggered-fields.md) |
| [sites.hpp](../../include/cksim/sites.hpp) | `PeriodicSites` | [Periodic lattices](../guide/periodic-lattices.md) |
| [random.hpp](../../include/cksim/random.hpp) | `SiteRandom`, `RandomSequence`, `philox4x32`, `unit_interval` | [Random numbers](../guide/random-numbers.md) |
| [points.hpp](../../include/cksim/points.hpp) | `RandomPoints` | [Random points](../guide/random-points.md) |
| [identity.hpp](../../include/cksim/identity.hpp) | `Identity` | [Restart files](../guide/restart-files.md) |
| [checkpoint.hpp](../../include/cksim/checkpoint.hpp) | `save_checkpoint`, `Checkpoint`, `CheckpointWriter`, `SaveOptions`, `SectionInfo`, `ElementType` | [Restart files](../guide/restart-files.md) |
| [hash.hpp](../../include/cksim/hash.hpp) | `Checksum`, `checksum`, `hex` | |
| [resources.hpp](../../include/cksim/resources.hpp) | `peak_resident_bytes` | |
| [version.hpp](../../include/cksim/version.hpp) | `version`, `source_revision` | |
| [error.hpp](../../include/cksim/error.hpp) | `Error`, `Errc`, `to_string` | below |

## Errors

Every error is a `cksim::Error`. `code()` returns one of these:

| Code | Cause |
|---|---|
| `invalid_argument` | a value outside its documented range |
| `overflow` | a size does not fit the index type |
| `storage_too_small` | memory passed by the caller is shorter than the layout needs |
| `nested_parallel` | a pool with several workers was entered from inside a chunk |
| `cancelled` | the caller asked to stop, and the output of the current call is incomplete |
| `io` | the operating system refused a file operation |
| `format` | the file is not a restart file of a supported version |
| `truncated` | the file is shorter or longer than it claims |
| `checksum` | the length is right and the contents are not |
| `identity_mismatch` | the restart file belongs to another run |
| `missing_section` | a section is absent, or has another type or length |
