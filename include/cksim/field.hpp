// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Memory layout, non-owning views and owning fields.
// The first axis is contiguous. Components are stored one after the other. Both existing storage forms
// of the research programs, a plain 1D vector and a component-major 3D vector, are views without a copy.
#pragma once
#include <array>
#include <cassert>
#include <cstddef>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "cksim/grid.hpp"

namespace cksim {

template <int Rank>
class Layout {
public:
    static constexpr std::size_t R = static_cast<std::size_t>(Rank);

    // Dense storage of extents + 2 * halo per component.
    explicit Layout(const Index<Rank>& extents, const Index<Rank>& halo = {}, int components = 1)
        : Layout(extents, halo, components, dense_strides(extents, halo), 0) {}
    explicit Layout(const Grid<Rank>& grid, int components = 1) : Layout(grid.extents(), grid.halo(), components) {}

    // Explicit strides, for storage with padding between rows, planes or components. strides[0] must be 1.
    Layout(const Index<Rank>& extents, const Index<Rank>& halo, int components, const Index<Rank>& strides, index_t component_stride)
        : extents_(extents), halo_(halo), strides_(strides), components_(components) {
        if (components < 1) throw Error(Errc::invalid_argument, "Layout: at least one component is needed");
        if (strides[0] != 1) throw Error(Errc::invalid_argument, "Layout: the first axis must be contiguous");
        index_t span = 1;   // elements from the first to one past the last element of a component
        for (std::size_t a = 0; a < R; ++a) {
            if (extents[a] < 1 || halo[a] < 0) throw Error(Errc::invalid_argument, "Layout: extents must be at least 1 and halo widths not negative");
            if (strides[a] < span) throw Error(Errc::invalid_argument, "Layout: strides overlap");
            const index_t n = detail::checked_add(extents[a], detail::checked_mul(2, halo[a], "Layout"), "Layout");
            span = detail::checked_add(span, detail::checked_mul(n - 1, strides[a], "Layout"), "Layout");
            origin_ = detail::checked_add(origin_, detail::checked_mul(halo[a], strides[a], "Layout"), "Layout");
        }
        component_stride_ = component_stride == 0 ? span : component_stride;
        if (component_stride_ < span) throw Error(Errc::invalid_argument, "Layout: components overlap");
        required_ = detail::checked_add(span, detail::checked_mul(components - 1, component_stride_, "Layout"), "Layout");
    }

    const Index<Rank>& extents() const noexcept { return extents_; }
    const Index<Rank>& halo() const noexcept { return halo_; }
    const Index<Rank>& strides() const noexcept { return strides_; }
    index_t component_stride() const noexcept { return component_stride_; }
    int components() const noexcept { return components_; }
    index_t required_size() const noexcept { return required_; }   // elements of storage
    index_t origin_offset() const noexcept { return origin_; }     // element (0, ..., 0) of component 0

    bool contains(int c, const Index<Rank>& i) const noexcept {
        if (c < 0 || c >= components_) return false;
        for (std::size_t a = 0; a < R; ++a)
            if (i[a] < -halo_[a] || i[a] >= extents_[a] + halo_[a]) return false;
        return true;
    }
    index_t offset(int c, const Index<Rank>& i) const noexcept {
        index_t o = origin_ + c * component_stride_;
        for (std::size_t a = 0; a < R; ++a) o += i[a] * strides_[a];
        return o;
    }
    Layout single_component() const { return Layout(extents_, halo_, 1, strides_, component_stride_); }

private:
    static Index<Rank> dense_strides(const Index<Rank>& extents, const Index<Rank>& halo) {
        Index<Rank> s{};
        index_t n = 1;
        for (std::size_t a = 0; a < R; ++a) {
            s[a] = n;
            if (extents[a] < 1 || halo[a] < 0) throw Error(Errc::invalid_argument, "Layout: extents must be at least 1 and halo widths not negative");
            n = detail::checked_mul(n, detail::checked_add(extents[a], detail::checked_mul(2, halo[a], "Layout"), "Layout"), "Layout");
        }
        return s;
    }

    Index<Rank> extents_{}, halo_{}, strides_{};
    index_t component_stride_ = 0, required_ = 0, origin_ = 0;
    int components_ = 1;
};

// Non-owning view of caller-owned storage. Element access is unchecked in release builds; at() always checks.
template <class T, int Rank>
class FieldView {
    static constexpr std::size_t R = static_cast<std::size_t>(Rank);

public:
    FieldView(std::span<T> storage, const Layout<Rank>& layout) : layout_(layout) {
        if (static_cast<index_t>(storage.size()) < layout.required_size())
            throw Error(Errc::storage_too_small, "FieldView: storage has " + std::to_string(storage.size()) + " elements, the layout needs " + std::to_string(layout.required_size()));
        base_ = storage.data() + layout.origin_offset();
    }
    // Read-only view of a writable one.
    template <class U>
        requires(std::is_same_v<const U, T> && !std::is_same_v<U, T>)
    FieldView(const FieldView<U, Rank>& other) noexcept : layout_(other.layout()), base_(other.data()) {}

    // view(c, i, j, k). A one-component view also accepts view(i, j, k).
    template <class... I>
        requires(sizeof...(I) == R)
    T& operator()(int c, I... i) const noexcept { return at_offset(c, {static_cast<index_t>(i)...}); }
    template <class... I>
        requires(sizeof...(I) == R)
    T& operator()(I... i) const noexcept {
        assert(layout_.components() == 1);
        return at_offset(0, {static_cast<index_t>(i)...});
    }

    T& at(int c, const Index<Rank>& i) const {
        if (!layout_.contains(c, i)) throw Error(Errc::invalid_argument, "FieldView: index outside the padded field");
        return base_[layout_.offset(c, i) - layout_.origin_offset()];
    }

    // Pointer to element (0, rest...) of component c. Elements along the first axis are contiguous.
    template <class... I>
        requires(sizeof...(I) + 1 == R)
    T* row(int c, I... rest) const noexcept { return &at_offset(c, {index_t{0}, static_cast<index_t>(rest)...}); }

    FieldView component(int c) const {
        if (c < 0 || c >= layout_.components()) throw Error(Errc::invalid_argument, "FieldView: no such component");
        FieldView v = *this;
        v.layout_ = layout_.single_component();
        v.base_ = base_ + c * layout_.component_stride();
        return v;
    }

    const Layout<Rank>& layout() const noexcept { return layout_; }
    index_t extent(int axis) const { return layout_.extents().at(static_cast<std::size_t>(axis)); }
    T* data() const noexcept { return base_; }   // element (0, ..., 0) of component 0

private:
    T& at_offset(int c, const Index<Rank>& i) const noexcept {
        assert(layout_.contains(c, i));
        index_t o = c * layout_.component_stride() + i[0];
        for (std::size_t a = 1; a < R; ++a) o += i[a] * layout_.strides()[a];
        return base_[o];
    }

    Layout<Rank> layout_;
    T* base_ = nullptr;
};

// Owning field: a grid, one placement per component, and dense storage initialized to T{}.
template <class T, int Rank>
class Field {
public:
    Field(const Grid<Rank>& grid, std::vector<Placement<Rank>> placement)
        : grid_(grid), placement_(std::move(placement)), layout_(grid, static_cast<int>(placement_.size())), storage_(static_cast<std::size_t>(layout_.required_size())) {}
    template <std::size_t C>
    Field(const Grid<Rank>& grid, const std::array<Placement<Rank>, C>& placement)
        : Field(grid, std::vector<Placement<Rank>>(placement.begin(), placement.end())) {}
    explicit Field(const Grid<Rank>& grid) : Field(grid, std::vector<Placement<Rank>>(1)) {}

    FieldView<T, Rank> view() { return {std::span<T>(storage_), layout_}; }
    FieldView<const T, Rank> view() const { return {std::span<const T>(storage_), layout_}; }

    const Grid<Rank>& grid() const noexcept { return grid_; }
    const Layout<Rank>& layout() const noexcept { return layout_; }
    int components() const noexcept { return layout_.components(); }
    const Placement<Rank>& placement(int c) const { return placement_.at(static_cast<std::size_t>(c)); }
    typename Grid<Rank>::Real position(int c, const Index<Rank>& i) const { return grid_.position(i, placement(c)); }

    std::span<T> storage() noexcept { return storage_; }   // including the halo
    std::span<const T> storage() const noexcept { return storage_; }

private:
    Grid<Rank> grid_;
    std::vector<Placement<Rank>> placement_;
    Layout<Rank> layout_;
    std::vector<T> storage_;
};

}  // namespace cksim
