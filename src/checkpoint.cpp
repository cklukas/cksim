// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/checkpoint.hpp"

#if !defined(__unix__) && !defined(__APPLE__)
#error "cksim checkpoints need a POSIX system"
#endif

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <limits>
#include <utility>

#include "cksim/hash.hpp"

namespace cksim {

namespace {
constexpr std::array<char, 8> file_magic{'C', 'K', 'S', 'I', 'M', 'C', 'P', '\n'};
constexpr std::uint32_t format_version = 1, byte_order = 0x01020304, section_mark = 0x54434553 /* SECT */, end_mark = 0x20444e45 /* END */;
constexpr std::size_t header_bytes = 40, section_head_bytes = 24, trailer_bytes = 24;

[[noreturn]] void fail_io(const std::string& what, const std::filesystem::path& p) { throw Error(Errc::io, what + " " + p.string() + ": " + std::strerror(errno)); }
}  // namespace

namespace detail {
class File {
public:
    File() = default;
    File(const std::filesystem::path& path, int flags) : path_(path), fd_(::open(path.c_str(), flags | O_CLOEXEC, 0644)) {
        if (fd_ < 0) fail_io("cannot open", path);
    }
    ~File() { close(); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&& o) noexcept : path_(std::move(o.path_)), fd_(std::exchange(o.fd_, -1)) {}

    int fd() const noexcept { return fd_; }
    void close() noexcept {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
    }
    struct stat info() const {
        struct stat st {};
        if (::fstat(fd_, &st) != 0) fail_io("cannot inspect", path_);
        return st;
    }
    void write(const void* data, std::size_t n) const {
        const auto* p = static_cast<const char*>(data);
        while (n > 0) {
            const ssize_t k = ::write(fd_, p, std::min<std::size_t>(n, std::size_t{1} << 30));
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) fail_io("cannot write", path_);
            p += k;
            n -= static_cast<std::size_t>(k);
        }
    }
    void read(void* data, std::size_t n, std::uint64_t offset) const {
        auto* p = static_cast<char*>(data);
        while (n > 0) {
            const ssize_t k = ::pread(fd_, p, std::min<std::size_t>(n, std::size_t{1} << 30), static_cast<off_t>(offset));
            if (k < 0 && errno == EINTR) continue;
            if (k < 0) fail_io("cannot read", path_);
            if (k == 0) throw Error(Errc::truncated, "checkpoint " + path_.string() + " ends too early");
            p += k;
            offset += static_cast<std::uint64_t>(k);
            n -= static_cast<std::size_t>(k);
        }
    }
    void flush_to_disk() const {
#if defined(__APPLE__)
        if (::fcntl(fd_, F_FULLFSYNC) == 0) return;   // not supported on every file system
#endif
        if (::fsync(fd_) != 0) fail_io("cannot flush", path_);
    }

private:
    std::filesystem::path path_;
    int fd_ = -1;
};
}  // namespace detail

namespace {
using detail::File;

template <class T>
void append(std::string& s, const T& v) { s.append(reinterpret_cast<const char*>(&v), sizeof v); }
template <class T>
T take(const char* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

// Opens the partial file and locks it. The lock belongs to the inode, so check that the name still leads to it:
// another process may have finished its save and renamed the file between our open and our lock.
File open_partial(const std::filesystem::path& path) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        File f(path, O_RDWR | O_CREAT);
        if (::flock(f.fd(), LOCK_EX | LOCK_NB) != 0) {
            if (errno == EWOULDBLOCK) throw Error(Errc::io, "another process is saving " + path.string());
            fail_io("cannot lock", path);
        }
        struct stat named {};
        const struct stat held = f.info();
        if (::stat(path.c_str(), &named) != 0 || named.st_ino != held.st_ino || named.st_dev != held.st_dev) continue;
        if (::ftruncate(f.fd(), 0) != 0) fail_io("cannot empty", path);
        return f;
    }
    throw Error(Errc::io, "cannot get hold of " + path.string());
}

struct Parsed {
    Identity identity;
    std::int64_t step = 0;
    double time = 0;
    std::uint64_t bytes = 0;
    std::vector<SectionInfo> sections;
};

// Checks length and checksum of the whole file before interpreting anything beyond the fixed header.
Parsed validate(const File& f, const std::string& name) {
    Parsed out;
    const auto bad = [&](Errc code, const std::string& why) { return Error(code, "checkpoint " + name + ": " + why); };
    out.bytes = static_cast<std::uint64_t>(f.info().st_size);
    if (out.bytes < header_bytes + trailer_bytes) throw bad(Errc::truncated, "too short");
    std::array<char, header_bytes> head{};
    f.read(head.data(), head.size(), 0);
    if (!std::equal(file_magic.begin(), file_magic.end(), head.begin())) throw bad(Errc::format, "not a cksim checkpoint");
    if (take<std::uint32_t>(head.data() + 12) != byte_order) throw bad(Errc::format, "written with another byte order");
    if (const auto v = take<std::uint32_t>(head.data() + 8); v != format_version) throw bad(Errc::format, "format version " + std::to_string(v) + " is not supported");
    out.step = take<std::int64_t>(head.data() + 16);
    out.time = take<double>(head.data() + 24);
    const auto identity_bytes = take<std::uint64_t>(head.data() + 32);

    std::array<char, trailer_bytes> tail{};
    f.read(tail.data(), tail.size(), out.bytes - trailer_bytes);
    if (take<std::uint32_t>(tail.data()) != end_mark || take<std::uint64_t>(tail.data() + 8) != out.bytes) throw bad(Errc::truncated, "the length does not match its end record");
    Checksum sum;
    std::vector<char> buffer(std::size_t{1} << 20);
    for (std::uint64_t at = 0, end = out.bytes - 8; at < end;) {
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), end - at));
        f.read(buffer.data(), n, at);
        sum.update(buffer.data(), n);
        at += n;
    }
    if (sum.value() != take<std::uint64_t>(tail.data() + 16)) throw bad(Errc::checksum, "damaged contents");

    // The contents are what was written. The bounds below only guard against a defective writer.
    std::uint64_t at = header_bytes;
    const std::uint64_t end = out.bytes - trailer_bytes;
    const auto need = [&](std::uint64_t n) {
        if (n > end - at) throw bad(Errc::format, "inconsistent section table");
    };
    need(identity_bytes);
    std::string text(static_cast<std::size_t>(identity_bytes), '\0');
    f.read(text.data(), text.size(), at);
    at += identity_bytes;
    out.identity = Identity::parse(text);
    const auto count = take<std::uint32_t>(tail.data() + 4);
    for (std::uint32_t q = 0; q < count; ++q) {
        need(section_head_bytes);
        std::array<char, section_head_bytes> h{};
        f.read(h.data(), h.size(), at);
        at += section_head_bytes;
        SectionInfo s;
        s.type = static_cast<ElementType>(take<std::uint32_t>(h.data() + 4));
        s.count = take<std::uint64_t>(h.data() + 16);
        const auto name_bytes = take<std::uint32_t>(h.data() + 8), size = take<std::uint32_t>(h.data() + 12);
        if (take<std::uint32_t>(h.data()) != section_mark || size == 0 || s.count > std::numeric_limits<std::uint64_t>::max() / size) throw bad(Errc::format, "inconsistent section table");
        need(name_bytes);
        s.name.resize(name_bytes);
        f.read(s.name.data(), name_bytes, at);
        at += name_bytes;
        s.offset = at;
        need(s.count * size);
        at += s.count * size;
        out.sections.push_back(std::move(s));
    }
    if (at != end) throw bad(Errc::format, "inconsistent section table");
    return out;
}
}  // namespace

namespace detail {
class Sink {
public:
    Sink(const File& file, const SaveOptions& options) : file_(file), options_(options) {}
    void write(const void* data, std::size_t n) {
        sum_.update(data, n);
        file_.write(data, n);
        bytes_ += n;
    }
    void probe(std::string_view stage) const {
        if (options_.probe) options_.probe(stage);
    }
    std::uint64_t bytes() const noexcept { return bytes_; }
    std::uint64_t sum() const noexcept { return sum_.value(); }

private:
    const File& file_;
    const SaveOptions& options_;
    Checksum sum_;
    std::uint64_t bytes_ = 0;
};
}  // namespace detail

struct CheckpointAccess {
    static CheckpointWriter writer(detail::Sink& s) { return CheckpointWriter(s); }
    static std::uint32_t sections(const CheckpointWriter& w) { return static_cast<std::uint32_t>(w.names_.size()); }
};

void CheckpointWriter::put_bytes(std::string_view name, ElementType type, std::size_t element_size, std::size_t count, const void* data) {
    if (name.empty() || name.size() > 4096) throw Error(Errc::invalid_argument, "checkpoint: a section needs a name");
    if (std::find(names_.begin(), names_.end(), name) != names_.end()) throw Error(Errc::invalid_argument, "checkpoint: section '" + std::string(name) + "' is written twice");
    names_.emplace_back(name);
    std::string head;
    append(head, section_mark);
    append(head, static_cast<std::uint32_t>(type));
    append(head, static_cast<std::uint32_t>(name.size()));
    append(head, static_cast<std::uint32_t>(element_size));
    append(head, static_cast<std::uint64_t>(count));
    head += name;
    sink_.write(head.data(), head.size());
    sink_.write(data, count * element_size);
    sink_.probe("section " + std::string(name));
}

namespace {
void save(const std::filesystem::path& path, const Identity& identity, std::int64_t step, double time, const std::function<void(CheckpointWriter&)>& contents, const SaveOptions& options) {
    if (step < 0) throw Error(Errc::invalid_argument, "checkpoint: the count must not be negative");
    if (path.filename().empty()) throw Error(Errc::invalid_argument, "checkpoint: the path needs a file name");
    std::filesystem::path partial = path;
    partial += ".partial";
    File file = open_partial(partial);
    try {
        detail::Sink sink(file, options);
        sink.probe("open");
        const std::string text = identity.text();
        std::string head(file_magic.begin(), file_magic.end());
        append(head, format_version);
        append(head, byte_order);
        append(head, step);
        append(head, time);
        append(head, static_cast<std::uint64_t>(text.size()));
        head += text;
        sink.write(head.data(), head.size());
        sink.probe("header");
        CheckpointWriter writer = CheckpointAccess::writer(sink);
        if (contents) contents(writer);
        std::string tail;
        append(tail, end_mark);
        append(tail, CheckpointAccess::sections(writer));
        append(tail, static_cast<std::uint64_t>(sink.bytes() + trailer_bytes));
        sink.write(tail.data(), tail.size());
        const std::uint64_t sum = sink.sum();
        file.write(&sum, sizeof sum);
        sink.probe("written");
        if (options.durable) file.flush_to_disk();
        validate(file, partial.string());
        sink.probe("validated");
        if (::rename(partial.c_str(), path.c_str()) != 0) fail_io("cannot replace", path);
        if (options.durable) {   // the new name must survive a power failure too
            const auto directory = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
            const File d(directory, O_RDONLY);
            if (::fsync(d.fd()) != 0 && errno != EINVAL) fail_io("cannot flush", directory);
        }
    } catch (...) {
        // Remove the partial file while its lock is still held. After the rename the name is gone and this does nothing.
        struct stat named {};
        if (::stat(partial.c_str(), &named) == 0 && named.st_ino == file.info().st_ino) ::unlink(partial.c_str());
        throw;
    }
    if (options.probe) options.probe("replaced");
}
}  // namespace

void save_checkpoint(const std::filesystem::path& path, const Identity& identity, const StepClock& clock, const std::function<void(CheckpointWriter&)>& contents, const SaveOptions& options) {
    save(path, identity, clock.step(), clock.time(), contents, options);
}
void save_checkpoint(const std::filesystem::path& path, const Identity& identity, std::int64_t updates, const std::function<void(CheckpointWriter&)>& contents, const SaveOptions& options) {
    save(path, identity, updates, 0.0, contents, options);
}

Checkpoint Checkpoint::inspect(const std::filesystem::path& path) {
    auto f = std::make_shared<const File>(path, O_RDONLY);
    Parsed p = validate(*f, path.string());
    Checkpoint c;
    c.path_ = path;
    c.file_ = std::move(f);
    c.identity_ = std::move(p.identity);
    c.step_ = p.step;
    c.time_ = p.time;
    c.bytes_ = p.bytes;
    c.sections_ = std::move(p.sections);
    return c;
}

Checkpoint Checkpoint::open(const std::filesystem::path& path, const Identity& expected) {
    Checkpoint c = inspect(path);
    const auto diff = c.identity_.differences(expected);
    if (!diff.empty()) {
        std::string why = "checkpoint " + path.string() + " belongs to another run (stored against expected):";
        for (const auto& d : diff) why += "\n  " + d;
        throw Error(Errc::identity_mismatch, why);
    }
    return c;
}

const SectionInfo& Checkpoint::find(std::string_view name) const {
    const auto it = std::find_if(sections_.begin(), sections_.end(), [&](const SectionInfo& s) { return s.name == name; });
    if (it == sections_.end()) throw Error(Errc::missing_section, "checkpoint " + path_.string() + " has no section '" + std::string(name) + "'");
    return *it;
}

void Checkpoint::read_bytes(std::string_view name, ElementType type, std::size_t element_size, std::size_t count, void* out) const {
    const SectionInfo& s = find(name);
    if (s.type != type || s.count != count)
        throw Error(Errc::missing_section, "checkpoint " + path_.string() + ": section '" + std::string(name) + "' has another type or length than requested");
    file_->read(out, count * element_size, s.offset);
}

}  // namespace cksim
