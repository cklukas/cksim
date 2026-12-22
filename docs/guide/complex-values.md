---
title: Complex values
description: Hold complex numbers in fields, advance them with Runge-Kutta, save them, and keep inner loops fast.
---
# Complex values

A `Field` holds `std::complex<double>` like any other type. `ComplexRk4` advances such a state:

<<< @/examples/guide/main.cpp#complex{cpp}

The result has the same bits as real and imaginary parts that you store side by side and advance with `Rk4`.

## Restart files

<<< @/examples/guide/main.cpp#complex-restart{cpp}

A complex section is stored as twice as many real numbers, real part first. The file format is unchanged.

## As real numbers

`as_real` shows the same memory as real numbers, for code that knows nothing of complex ones:

<<< @/examples/guide/main.cpp#as-real{cpp}

There is no function for the other direction, because C++ does not allow it. Allocate the storage as complex.

## Speed

> [!TIP]
> In an inner loop, write products of two complex numbers in real and imaginary parts. The `*` of `std::complex` also has to handle infinite values, and that costs time.

Measured with a simulation of two-component waves that couples each site to its 26 neighbours, on an Apple M1 Max with one worker:

| State | Products | CPU time |
|---|---|---:|
| real and imaginary parts as separate components | written in parts | 3.4 s |
| complex field | written in parts | 2.7 s |
| complex field | `std::complex` | 4.3 s |

The first two give the same bits. The third adds in another order and differs in the last digits.
