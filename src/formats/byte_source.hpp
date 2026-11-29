#pragma once
// Random-access byte sources for the CD import (formats/iso9660.*, formats/is3.*): a plain file,
// or a window into another source (a file inside a disc image). No SDL; plain file I/O.

#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>

namespace d2k::formats {

class ByteSource {
public:
    virtual ~ByteSource() = default;
    virtual std::uint64_t size() const = 0;
    // Reads exactly `n` bytes at `offset`; false when that range is not readable.
    virtual bool read(std::uint64_t offset, void* dst, std::size_t n) = 0;
};

class FileSource final : public ByteSource {
public:
    // False (and isOpen() false) when the file cannot be opened.
    explicit FileSource(const std::string& path) : in_(path, std::ios::binary) {
        if (in_) {
            in_.seekg(0, std::ios::end);
            size_ = static_cast<std::uint64_t>(in_.tellg());
        }
    }
    bool isOpen() const { return static_cast<bool>(in_); }
    std::uint64_t size() const override { return size_; }
    bool read(std::uint64_t offset, void* dst, std::size_t n) override {
        if (offset > size_ || n > size_ - offset) return false;
        std::lock_guard lock(mutex_);
        in_.clear();
        in_.seekg(static_cast<std::streamoff>(offset));
        in_.read(static_cast<char*>(dst), static_cast<std::streamsize>(n));
        return static_cast<std::size_t>(in_.gcount()) == n;
    }

private:
    std::ifstream in_;
    std::uint64_t size_ = 0;
    std::mutex mutex_;
};

// Bytes [base, base + size) of `parent` (which must outlive it).
class SubSource final : public ByteSource {
public:
    SubSource(ByteSource& parent, std::uint64_t base, std::uint64_t size) : parent_(parent), base_(base), size_(size) {}
    std::uint64_t size() const override { return size_; }
    bool read(std::uint64_t offset, void* dst, std::size_t n) override {
        if (offset > size_ || n > size_ - offset) return false;
        return parent_.read(base_ + offset, dst, n);
    }

private:
    ByteSource& parent_;
    std::uint64_t base_, size_;
};

}  // namespace d2k::formats
