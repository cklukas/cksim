---
title: Staggered fields
description: Curl and divergence on a staggered 3D grid whose divergence of a curl vanishes up to rounding.
---
# Staggered fields

On a staggered grid one vector field lives on the cell edges and another on the faces. Differences between them are centred, and the divergence of a curl vanishes up to rounding.

<<< @/examples/guide/main.cpp#stagger{cpp}

| Kind | Difference | Maps |
|---|---|---|
| `curl_primal`, `divergence_primal_at` | upward, (i + 1) − i | edges to faces, faces to cell centres |
| `curl_dual`, `divergence_dual_at` | downward, i − (i − 1) | faces to edges, edges to nodes |

All axes need the same spacing. `uniform_spacing(grid)` returns it, or refuses the grid.

## Combine several operations in one pass

`curl_primal_at` and `curl_dual_at` give the curl of a single cell. A program that also applies damping or a material law can do everything in one pass over memory:

```cpp
cksim::for_each_in_plane(rule, grid.extents(), k, [&](const cksim::Cell3& cell) {
    const auto curl = cksim::curl_dual_at(b, cell, 1 / h);
    // your equation for this cell
});
```

The whole-field functions are built from the same parts. No sign convention, equation or damping is built in.
