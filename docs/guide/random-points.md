---
title: Random points
description: Scatter points at random places without a grid, find the near ones by cells and keep them the same in a larger box.
---
# Random points

Some models have no grid: stars in a box, defects in a crystal, events in space and time. `RandomPoints` scatters such points at random places with a given density. This is a Poisson process: the points know nothing of each other.

<<< @/examples/guide/main.cpp#points{cpp}

Space is divided into cells of size 1, and `draw` takes the average number of points per cell. For a density `rho` and cells of size `h`, pass `rho * h * h` in two dimensions and multiply the coordinates by `h`.

| Call | Result |
|---|---|
| `size()` | number of points |
| `x(axis)` | one coordinate of all points |
| `mark(number)` | a further uniform number of all points, for a time, a mass or a kind |
| `in_cell(cell)` | the points of one cell as a range of numbers |
| `cell({i, j})` | number of a cell, with the first axis fastest |

`RandomPoints<3, float>` stores single precision. A point never leaves its cell by rounding, so `std::floor(x)` always gives the right cell.

## Find the near points

The points are stored cell by cell. To find those within a distance, visit the cells within that distance. In a periodic box, `wrap_index` leads to the opposite side:

<<< @/examples/guide/main.cpp#near-points{cpp}

What counts as near, and in which order to search, depends on the model. CKSim has no search of its own.

## The same points in a larger box

The points of a cell depend on the seed, the stream and the position of the cell, not on the box. A larger box holds the same points and more, so you can test whether the size of the box matters without changing anything else. Coordinates of cells may be negative.

If only a part of the box is needed, name its cells. The others stay empty:

<<< @/examples/guide/main.cpp#keep-points{cpp}

## Limits

- The number of workers does not change the points. With four workers, drawing in three dimensions was about three times as fast as with one.
- The average per cell can be at most 500. Choose smaller cells for more.
- Along each axis, cells lie between -2^23 and 2^23 in two dimensions, 2^15 in three and 2^11 in four. In one dimension the limit is 2^47. With `float` it is never above 2^22.
- `draw` replaces all points. For new points in every step, count the [stream](random-numbers.md#a-new-set-for-every-step) up.
- The points use the numbers of `SiteRandom` at `RandomPoints<Rank>::site(cell)`. If you need more numbers for a cell, take another stream.
