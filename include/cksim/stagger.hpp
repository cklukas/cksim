// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Difference operators on a staggered 3D grid with one spacing for all axes.
//   primal: differences point up,   (i + 1) - i. Edge field -> face field, face field -> cell value.
//   dual:   differences point down, i - (i - 1). Face field -> edge field, edge field -> node value.
// The divergence of a curl of the same kind vanishes up to rounding, because every term appears twice with opposite sign.
// No equation, sign convention or damping law is built in. A cell brings its own neighbour indices.
#pragma once
#include <array>

#include "cksim/boundary.hpp"
#include "cksim/field.hpp"
#include "cksim/parallel.hpp"

namespace cksim {

using Curl = std::array<double, 3>;

// Curl of an edge field on the faces of the cell.
template <class T>
inline Curl curl_primal_at(const FieldView<T, 3>& e, const Cell3& c, double inv_h) noexcept {
    const auto [i, j, k, im, jm, km, ip, jp, kp] = c;
    return {((e(2, i, jp, k) - e(2, i, j, k)) - (e(1, i, j, kp) - e(1, i, j, k))) * inv_h,
            ((e(0, i, j, kp) - e(0, i, j, k)) - (e(2, ip, j, k) - e(2, i, j, k))) * inv_h,
            ((e(1, ip, j, k) - e(1, i, j, k)) - (e(0, i, jp, k) - e(0, i, j, k))) * inv_h};
}
// Curl of a face field on the edges of the cell.
template <class T>
inline Curl curl_dual_at(const FieldView<T, 3>& f, const Cell3& c, double inv_h) noexcept {
    const auto [i, j, k, im, jm, km, ip, jp, kp] = c;
    return {((f(2, i, j, k) - f(2, i, jm, k)) - (f(1, i, j, k) - f(1, i, j, km))) * inv_h,
            ((f(0, i, j, k) - f(0, i, j, km)) - (f(2, i, j, k) - f(2, im, j, k))) * inv_h,
            ((f(1, i, j, k) - f(1, im, j, k)) - (f(0, i, j, k) - f(0, i, jm, k))) * inv_h};
}
// Divergence of a face field in the cell.
template <class T>
inline double divergence_primal_at(const FieldView<T, 3>& f, const Cell3& c, double inv_h) noexcept {
    const auto [i, j, k, im, jm, km, ip, jp, kp] = c;
    return ((f(0, ip, j, k) - f(0, i, j, k)) + (f(1, i, jp, k) - f(1, i, j, k)) + (f(2, i, j, kp) - f(2, i, j, k))) * inv_h;
}
// Divergence of an edge field at the node of the cell.
template <class T>
inline double divergence_dual_at(const FieldView<T, 3>& e, const Cell3& c, double inv_h) noexcept {
    const auto [i, j, k, im, jm, km, ip, jp, kp] = c;
    return ((e(0, i, j, k) - e(0, im, j, k)) + (e(1, i, j, k) - e(1, i, jm, k)) + (e(2, i, j, k) - e(2, i, j, km))) * inv_h;
}

namespace detail {
template <class A, class B>
void require_same_vector_shape(const FieldView<A, 3>& a, const FieldView<B, 3>& b) {
    if (a.layout().extents() != b.layout().extents() || a.layout().components() != 3 || b.layout().components() != 3)
        throw Error(Errc::invalid_argument, "stagger: two three-component fields with equal extents are needed");
}
}  // namespace detail

// The one spacing these operators accept. Unequal spacings are refused, not averaged.
inline double uniform_spacing(const Grid<3>& g) {
    if (g.spacing(0) != g.spacing(1) || g.spacing(0) != g.spacing(2)) throw Error(Errc::invalid_argument, "stagger: the grid needs one spacing for all axes");
    return g.spacing(0);
}

// Whole-field versions over the interior, one plane k per chunk. Input and output must not overlap.
template <class T>
void curl_primal(WorkerPool& pool, Boundary rule, double spacing, const FieldView<T, 3>& edge, const FieldView<double, 3>& face) {
    detail::require_same_vector_shape(edge, face);
    pool.run(edge.extent(2), [&, inv_h = 1.0 / spacing](index_t plane, int) {
        for_each_in_plane(rule, edge.layout().extents(), plane, [&](const Cell3& c) {
            const Curl v = curl_primal_at(edge, c, inv_h);
            for (int a = 0; a < 3; ++a) face(a, c.i, c.j, c.k) = v[static_cast<std::size_t>(a)];
        });
    });
}
template <class T>
void curl_dual(WorkerPool& pool, Boundary rule, double spacing, const FieldView<T, 3>& face, const FieldView<double, 3>& edge) {
    detail::require_same_vector_shape(face, edge);
    pool.run(face.extent(2), [&, inv_h = 1.0 / spacing](index_t plane, int) {
        for_each_in_plane(rule, face.layout().extents(), plane, [&](const Cell3& c) {
            const Curl v = curl_dual_at(face, c, inv_h);
            for (int a = 0; a < 3; ++a) edge(a, c.i, c.j, c.k) = v[static_cast<std::size_t>(a)];
        });
    });
}

}  // namespace cksim
