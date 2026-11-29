#include "net/loopback.hpp"

#include <algorithm>
#include <tuple>

namespace d2k::net {

int LoopbackNetwork::addNode() {
    inbox_.emplace_back();
    return static_cast<int>(inbox_.size()) - 1;
}

std::uint32_t LoopbackNetwork::rand() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return rng_ >> 8;
}

void LoopbackNetwork::post(int from, int to, std::span<const std::uint8_t> data) {
    if (to < 0 || to >= static_cast<int>(inbox_.size()) || data.size() > kMaxDatagram) return;
    ++sent_;
    if (rand01() < cond_.loss) {
        ++dropped_;
        return;
    }
    const int copies = rand01() < cond_.duplicate ? 2 : 1;
    for (int c = 0; c < copies; ++c) {
        const std::uint32_t span = cond_.maxLatencyMs > cond_.minLatencyMs ? cond_.maxLatencyMs - cond_.minLatencyMs : 0;
        const std::uint64_t due = now_ + cond_.minLatencyMs + (span ? rand() % (span + 1) : 0);
        inbox_[static_cast<std::size_t>(to)].push_back({due, counter_++, from, {data.begin(), data.end()}});
    }
}

bool LoopbackNetwork::take(int node, int& from, std::vector<std::uint8_t>& data) {
    auto& box = inbox_[static_cast<std::size_t>(node)];
    auto best = box.end();
    for (auto it = box.begin(); it != box.end(); ++it)
        if (it->due <= now_ && (best == box.end() || std::tie(it->due, it->order) < std::tie(best->due, best->order))) best = it;
    if (best == box.end()) return false;
    from = best->from;
    data = std::move(best->data);
    box.erase(best);
    return true;
}

}  // namespace d2k::net
