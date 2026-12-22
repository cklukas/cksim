---
title: Grids and fields
description: Describe a uniform grid, place components on cell edges or faces, view existing storage and fill a halo.
---
# Grids and fields

A `Grid` has one to four axes, each with its own number of cells, spacing and origin. A `Field` adds storage and says where in the cell each component lives.

<<< @/examples/guide/main.cpp#field{cpp}

`for_each` visits every index of a box. The first axis runs fastest, which matches the order in memory.

## Placement

| Constant | Values live |
|---|---|
| `node_placement<Rank>()` | at the integer index |
| `cell_placement<Rank>()` | half a cell up along every axis |
| `edge_placement` | component `c` on the edge along axis `c` |
| `face_placement` | component `c` on the face normal to axis `c` |

`Field::position` includes the half-cell shift. `Grid::coordinate` takes it as an argument.

## Views of existing storage

A `FieldView` reads and writes memory that your program owns. Nothing is copied.

<<< @/examples/guide/main.cpp#view{cpp}

Components follow one another, and the first axis is contiguous. `Layout` also accepts explicit strides, for storage with padding between rows, planes or components. Storage that is too short is refused with `Errc::storage_too_small`.

> [!NOTE]
> `view(...)` is unchecked in release builds and asserted in debug builds. `view.at(c, {i, j, k})` always checks.

## Boundaries

`Boundary::periodic` reads the cell on the other side. `Boundary::clamp` reads the nearest cell inside. Both are index rules. A physical boundary condition such as damping belongs to your program.

There are two ways to use them:

1. **With a halo.** Give the grid extra cells and fill them before each evaluation.

   <<< @/examples/guide/main.cpp#halo{cpp}

2. **Without a halo.** `for_each_with_neighbours` (1D) and `for_each_in_plane` (3D) hand every cell the mapped indices of its neighbours. The [staggered fields](staggered-fields.md) use this form.

### Neighbours by offset

`for_each_in_plane` hands out a `Cell3` with the indices `i`, `j`, `k` of the cell and `im` to `kp` of its neighbours. If your stencil is a list of offsets, ask for them by number. `cell.x(-1)` is `im`, `cell.x(0)` is `i` and `cell.x(1)` is `ip`:

<<< @/examples/guide/main.cpp#offsets{cpp}

Offsets reach one cell. A wider stencil needs a halo.
