---
title: Periodic lattices
description: Neighbour tables and a two-colour order for lattice updates, and restart files for ensembles of chains.
---
# Periodic lattices

`PeriodicSites` numbers the sites of a periodic lattice and stores their nearest neighbours. It suits Monte Carlo updates that visit one site at a time.

<<< @/examples/guide/main.cpp#sites{cpp}

`neighbours(s)` lists the neighbours up along every axis first, then down. `up(s, axis)` and `down(s, axis)` return single ones.

## Coordinates

`position(s)` gives the coordinates of a site, and `site(x)` its number. Sums over planes need no nested loops:

<<< @/examples/guide/main.cpp#position{cpp}

## Two colours

In `two_colour_order` no site has a neighbour of its own colour, so all sites of one colour can be updated independently. This needs an even number of sites along every axis. With an odd number, two sites of one colour touch across the boundary, and the call is refused.

## Ensembles

An ensemble is a set of chains that know nothing of each other. Give each chain its own restart file, and any worker can continue it.

<<< @/examples/guide/main.cpp#chain{cpp}

The number of updates is not a time. This form of `save_checkpoint` stores the count and leaves the time at 0. Save the field, any unfinished measurement block and the state of the random generator. [`SiteRandom`](random-numbers.md) has no state to save. Everything else about [restart files](restart-files.md) applies unchanged.
