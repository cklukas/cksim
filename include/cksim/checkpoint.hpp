// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Restart records of complete accepted steps. Format: docs/reference/checkpoint-format.md.
// Saving writes <path>.partial, reads it back, and only then replaces <path> in one step. Whatever interrupts
// a save, <path> holds either the previous complete record or the new one.
// Loading checks length, checksum and identity before it hands out any data, so a refused file changes nothing.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "cksim/complex.hpp"
#include "cksim/error.hpp"
#include "cksim/identity.hpp"
#include "cksim/step.hpp"

namespace cksim {

enum class ElementType : std::uint32_t { f64 = 1, f32 = 2, i64 = 3, u64 = 4, i32 = 5, u32 = 6, u8 = 7 };

namespace detail {
template <class T>
constexpr ElementType element_type() {
    using U = std::remove_cv_t<T>;
    if constexpr (std::is_same_v<U, double>) return ElementType::f64;
    else if constexpr (std::is_same_v<U, float>) return ElementType::f32;
    else if constexpr (std::is_integral_v<U> && !std::is_same_v<U, bool> && sizeof(U) == 8) return std::is_signed_v<U> ? ElementType::i64 : ElementType::u64;
    else if constexpr (std::is_integral_v<U> && sizeof(U) == 4) return std::is_signed_v<U> ? ElementType::i32 : ElementType::u32;
    else if constexpr (std::is_same_v<U, unsigned char> || std::is_same_v<U, char> || std::is_same_v<U, std::byte>) return ElementType::u8;
    else static_assert(!sizeof(U), "checkpoint sections hold double, float, complex values of these, 32- or 64-bit integers, or bytes");
}
class File;
class Sink;
}  // namespace detail

// Handed to the caller's callback while a record is written. Section names must be unique.
// Complex values are stored as twice as many real ones, real part first.
class CheckpointWriter {
public:
    template <class T>
    void put(std::string_view name, std::span<T> values) {
        if constexpr (is_complex<std::remove_cv_t<T>>) put(name, as_real(values));
        else put_bytes(name, detail::element_type<T>(), sizeof(T), values.size(), values.data());
    }
    template <class T>
    void put(std::string_view name, const std::vector<T>& values) { put(name, std::span<const T>(values)); }
    template <class T>
        requires(std::is_arithmetic_v<T> || is_complex<T>)
    void put(std::string_view name, const T& value) { put(name, std::span<const T>(&value, 1)); }

private:
    friend struct CheckpointAccess;
    explicit CheckpointWriter(detail::Sink& sink) : sink_(sink) {}
    void put_bytes(std::string_view name, ElementType type, std::size_t element_size, std::size_t count, const void* data);
    detail::Sink& sink_;
    std::vector<std::string> names_;
};

struct SaveOptions {
    bool durable = true;   // wait until the disk has the data. Turn off for scratch runs that may lose the last record
    // Test hook, called after each stage: "open", "header", "section <name>", "written", "validated", "replaced".
    std::function<void(std::string_view)> probe = {};
};

// Writes one record. `contents` adds the model's sections. The caller must not change the state meanwhile.
// Only one process may save to a path at a time. A second one gets Error{io}.
void save_checkpoint(const std::filesystem::path& path, const Identity& identity, const StepClock& clock,
                     const std::function<void(CheckpointWriter&)>& contents, const SaveOptions& options = {});

// For runs that count updates instead of time, such as the chains of an ensemble. The stored time is 0.
void save_checkpoint(const std::filesystem::path& path, const Identity& identity, std::int64_t updates,
                     const std::function<void(CheckpointWriter&)>& contents, const SaveOptions& options = {});

struct SectionInfo {
    std::string name;
    ElementType type = ElementType::u8;
    std::uint64_t count = 0;
    std::uint64_t offset = 0;   // of the data, from the start of the file
};

// Keeps the validated file open. A later save to the same path does not change what this object reads.
class Checkpoint {
public:
    // Validates the whole file, then compares the identity. Errors: io, format, truncated, checksum, identity_mismatch.
    static Checkpoint open(const std::filesystem::path& path, const Identity& expected);
    // Same checks without an identity. For tools that show what a file contains. Do not restart from it.
    static Checkpoint inspect(const std::filesystem::path& path);

    const Identity& identity() const noexcept { return identity_; }
    std::int64_t step() const noexcept { return step_; }
    double time() const noexcept { return time_; }
    std::uint64_t file_bytes() const noexcept { return bytes_; }
    const std::vector<SectionInfo>& sections() const noexcept { return sections_; }
    void restore(StepClock& clock) const { clock.restore(step_, time_); }

    // Reads a section into existing storage of exactly its length, without a second copy in memory.
    template <class T>
    void get(std::string_view name, std::span<T> out) const {
        static_assert(!std::is_const_v<T>);
        if constexpr (is_complex<T>) get(name, as_real(out));
        else read_bytes(name, detail::element_type<T>(), sizeof(T), out.size(), out.data());
    }
    // The vector must have the right length already. It is not resized, because views may point into it.
    template <class T>
    void get(std::string_view name, std::vector<T>& out) const { get(name, std::span<T>(out)); }
    template <class T>
    T value(std::string_view name) const {
        T v{};
        get(name, std::span<T>(&v, 1));
        return v;
    }
    template <class T>
    std::vector<T> vector(std::string_view name) const {
        std::vector<T> v(static_cast<std::size_t>(find(name).count) / (is_complex<T> ? 2 : 1));
        get(name, std::span<T>(v));
        return v;
    }

private:
    Checkpoint() = default;
    const SectionInfo& find(std::string_view name) const;
    void read_bytes(std::string_view name, ElementType type, std::size_t element_size, std::size_t count, void* out) const;

    std::filesystem::path path_;
    std::shared_ptr<const detail::File> file_;
    Identity identity_;
    std::int64_t step_ = 0;
    double time_ = 0;
    std::uint64_t bytes_ = 0;
    std::vector<SectionInfo> sections_;
};

}  // namespace cksim
