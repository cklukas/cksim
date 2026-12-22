// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Complex values as pairs of real ones. Field and FieldView hold std::complex like any other type. This is for code
// that works on real numbers, such as Rk4 and restart files.
#pragma once
#include <complex>
#include <span>

namespace cksim {

template <class T>
inline constexpr bool is_complex = false;
template <class R>
inline constexpr bool is_complex<std::complex<R>> = true;

// The same memory, twice as long: real part, imaginary part, real part, ... C++ allows this direction only, so
// storage for complex values must be allocated as complex.
template <class R>
std::span<R> as_real(std::span<std::complex<R>> v) noexcept { return {reinterpret_cast<R*>(v.data()), 2 * v.size()}; }
template <class R>
std::span<const R> as_real(std::span<const std::complex<R>> v) noexcept { return {reinterpret_cast<const R*>(v.data()), 2 * v.size()}; }

}  // namespace cksim
