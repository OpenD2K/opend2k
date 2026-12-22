#pragma once
// The joint palettes of recently drawn poses (ModelRenderer::paletteFor), without SDL or game data (tests/game_test.cpp).
//
// Soldiers and rigged machines are posed in 1/8 frame steps, so a long battle keeps meeting new combinations of model,
// clip and time. Until 0.0.8 every palette ever made was kept until the game ended (a few KB each, some 100 MB in a long
// Enhanced game). Now a palette goes when nobody has drawn it for kKeepFrames, sooner when the cache is larger than
// kSoftBytes. The sweep looks at a small share of the table per frame, so it costs the same small amount in every frame,
// and a pose that comes back later is simply made again, as a new one is.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace d2k::render3d {

class PoseCache {
public:
    static constexpr std::uint32_t kKeepFrames = 600;             // 5 to 10 seconds on a computer
    static constexpr std::size_t kSoftBytes = 16u << 20;          // above it poses go sooner
    static constexpr std::size_t kSweepParts = 128;               // frames for one pass over the table

    // Once per drawn frame. keep: measurements only (D2K_POSE_KEEP=1, the old behaviour).
    void beginFrame(bool keep = false) {
        ++frame_;
        if (keep || map_.empty()) return;
        const double full = bytes_ <= kSoftBytes ? 1.0 : double(kSoftBytes) / double(bytes_);
        const std::uint32_t age = std::uint32_t(double(kKeepFrames) * full * full) + 1;
        const std::size_t n = map_.bucket_count();
        for (std::size_t i = 0; i < n / kSweepParts + 1; ++i) {
            if (bucket_ >= n) bucket_ = 0;
            for (auto it = map_.begin(bucket_); it != map_.end(bucket_); ++it)
                if (frame_ - it->second.used > age) old_.push_back(it->first);
            ++bucket_;
        }
        for (const std::uint64_t key : old_) {
            const auto it = map_.find(key);
            bytes_ -= size(it->second.palette);
            map_.erase(it);
        }
        old_.clear();
    }
    const std::vector<float>* find(std::uint64_t key) {
        const auto it = map_.find(key);
        if (it == map_.end()) return nullptr;
        it->second.used = frame_;
        return &it->second.palette;
    }
    const std::vector<float>& put(std::uint64_t key, std::vector<float> palette) {
        ++made_;
        bytes_ += size(palette);
        return map_.insert_or_assign(key, Entry{std::move(palette), frame_}).first->second.palette;
    }
    void clear() {
        map_.clear();
        bytes_ = bucket_ = 0;
    }
    std::size_t size() const { return map_.size(); }
    std::size_t bytes() const { return bytes_; }
    std::uint64_t made() const { return made_; }

private:
    struct Entry {
        std::vector<float> palette;
        std::uint32_t used = 0;
    };
    // (with the hash node and the vector's own block, roughly)
    static std::size_t size(const std::vector<float>& p) { return p.capacity() * sizeof(float) + sizeof(Entry) + 48; }
    std::unordered_map<std::uint64_t, Entry> map_;
    std::vector<std::uint64_t> old_;
    std::size_t bytes_ = 0, bucket_ = 0;
    std::uint64_t made_ = 0;
    std::uint32_t frame_ = 0;
};

}  // namespace d2k::render3d
