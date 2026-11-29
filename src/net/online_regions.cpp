// Online regions: the region list, room resolution, pings and the merged public list
// (net/online_regions.hpp, docs/online-play.md "Regions").

#include "net/online_regions.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace d2k::net {

using opend2k::RvType;

namespace {
constexpr int kSamples = 3;                 // status queries per ping
constexpr std::uint64_t kSampleGapMs = 200;
constexpr std::uint64_t kAnswerTimeoutMs = 1500;
constexpr std::uint64_t kListRetryMs = 700;
constexpr int kListTries = 4;

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string defaultName(const std::string& id) {
    for (const OnlineRegion& r : defaultRegions())
        if (r.id == id) return r.name;
    return {};
}
}  // namespace

const std::vector<OnlineRegion>& defaultRegions() {
    static const std::vector<OnlineRegion> k = {
        {"US", "America", "us.play.opend2k.com:47200"},
        {"EU", "Europe", "eu.play.opend2k.com:47200"},
        {"AS", "Asia", "asia.play.opend2k.com:47200"},
    };
    return k;
}

std::vector<OnlineRegion> parseRegionList(const std::string& text) {
    std::vector<OnlineRegion> out;
    std::size_t p = 0;
    while (p <= text.size()) {
        const std::size_t q = std::min(text.find(',', p), text.size());
        const std::string item = trim(text.substr(p, q - p));
        p = q + 1;
        if (item.empty()) continue;
        OnlineRegion r;
        const auto eq = item.find('=');
        if (eq != std::string::npos) {
            r.id = opend2k::normalizeRegion(trim(item.substr(0, eq)));
            r.server = trim(item.substr(eq + 1));
        } else {
            r.server = item;
        }
        r.name = defaultName(r.id);
        if (!r.server.empty()) out.push_back(r);
    }
    if (out.empty()) return defaultRegions();
    return out;
}

std::string formatRegionList(const std::vector<OnlineRegion>& regions) {
    std::string s;
    for (const OnlineRegion& r : regions) s += (s.empty() ? "" : ",") + (r.id.empty() ? r.server : r.id + "=" + r.server);
    return s;
}

std::string regionLabel(const OnlineRegion& r) {
    if (!r.name.empty()) return r.name;
    if (!r.id.empty()) return r.id;
    return r.server;
}

bool resolveRoom(const std::string& text, const std::vector<OnlineRegion>& regions, const std::string& fallbackRegion, std::string& server,
                 std::string& code, std::string& regionId, std::string& error) {
    std::string region, linkServer;
    if (!opend2k::parseInvite(text, region, code, linkServer)) {
        error = "Not a room code or invite link: \"" + text + "\" (e.g. EU-K7QZ3M)";
        return false;
    }
    regionId = region;
    if (!linkServer.empty()) {  // the link names its server
        server = linkServer;
        return true;
    }
    const std::string want = region.empty() ? fallbackRegion : region;
    for (const OnlineRegion& r : regions)
        if (!want.empty() && r.id == want) {
            server = r.server;
            regionId = r.id;
            return true;
        }
    if (!region.empty()) {
        error = "Unknown region \"" + region + "\" in the room code (this game knows: ";
        for (std::size_t i = 0; i < regions.size(); ++i) error += (i ? ", " : "") + (regions[i].id.empty() ? regions[i].server : regions[i].id);
        error += ")";
        return false;
    }
    if (regions.empty()) {
        error = "No online server is set";
        return false;
    }
    server = regions.front().server;  // a bare code: the first (or the chosen) region
    regionId = regions.front().id;
    return true;
}

std::string inviteLinkFor(const std::string& regionId, const std::string& code, const std::string& server,
                          const std::vector<OnlineRegion>& regions) {
    bool known = false;
    for (const OnlineRegion& r : regions)
        if (!regionId.empty() && r.id == regionId && r.server == server) known = true;
    return opend2k::makeInviteLink(opend2k::displayRoomCode(regionId, code), known ? std::string() : server);
}

// --- RegionDirectory -------------------------------------------------------------------------

bool RegionDirectory::start(const std::vector<OnlineRegion>& regions, std::uint32_t gameProtocol, std::uint64_t now) {
    protocol_ = gameProtocol;
    regions_.clear();
    std::string err;
    if (!sock_.isOpen() && !sock_.open(0, err)) return false;
    for (const OnlineRegion& o : regions) {
        Region r;
        r.region = o;
        if (!opend2k::resolveEndpoint(o.server, opend2k::kDefaultServerPort, r.ep, err)) r.status = Status::Offline;
        regions_.push_back(std::move(r));
    }
    started_ = true;
    lastRefresh_ = now;
    for (Region& r : regions_)
        if (r.status != Status::Offline) sendStatus(r, now);
    return true;
}

void RegionDirectory::sendStatus(Region& r, std::uint64_t now) {
    sock_.sendTo(r.ep, opend2k::encodeStatusQuery());
    r.sent.push_back(now);
    r.lastQuery = now;
}

void RegionDirectory::askList(Region& r, std::uint64_t now) {
    if (!r.listing) {
        r.listing = true;
        r.listWant = 0;
        r.pending.clear();
        r.listTries = 0;
    }
    opend2k::ListMsg m;
    m.gameProtocol = protocol_;
    m.offset = r.listWant;
    sock_.sendTo(r.ep, opend2k::encode(m));
    r.listAsked = now;
    ++r.listTries;
}

void RegionDirectory::refresh(std::uint64_t now) {
    lastRefresh_ = now;
    for (Region& r : regions_) {
        if (!r.ep.valid()) continue;
        sendStatus(r, now);
        if (r.status == Status::Online || r.status == Status::Full) {
            r.listing = false;
            askList(r, now);
        }
    }
}

void RegionDirectory::poll(std::uint64_t now) {
    if (!started_) return;
    opend2k::Endpoint from;
    std::vector<std::uint8_t> d;
    while (sock_.receiveFrom(from, d)) {
        Region* r = nullptr;
        for (Region& x : regions_)
            if (x.ep == from) r = &x;
        const auto type = opend2k::rvType(d);
        if (!r || !type) continue;
        try {
            if (*type == RvType::StatusReply) {
                if (r->sent.empty()) continue;
                const int rtt = static_cast<int>(now - r->sent.front());
                r->sent.erase(r->sent.begin());
                ++r->samples;
                r->failedSends = 0;
                r->pingMs = r->pingMs < 0 ? rtt : std::min(r->pingMs, rtt);
                const std::string text = opend2k::decodeStatusReply(d);
                auto value = [&text](const std::string& key) {
                    const auto at = text.find("\n" + key + "=");
                    if (at == std::string::npos) return std::string();
                    const auto b = at + key.size() + 2;
                    return text.substr(b, text.find('\n', b) - b);
                };
                if (r->region.id.empty()) {
                    r->region.id = opend2k::normalizeRegion(value("region"));
                    if (r->region.name.empty()) r->region.name = defaultName(r->region.id);
                }
                r->rooms = std::atoi(value("rooms").c_str());
                const Status was = r->status;
                r->status = value("full") == "1" ? Status::Full : Status::Online;
                if (was == Status::Probing || was == Status::Offline) askList(*r, now);
            } else if (*type == RvType::ListReply && r->listing) {
                const opend2k::ListReplyMsg m = opend2k::decodeListReply(d);
                if (m.offset != r->listWant) continue;
                if (r->region.id.empty()) r->region.id = opend2k::normalizeRegion(m.region);
                r->pending.insert(r->pending.end(), m.rooms.begin(), m.rooms.end());
                r->listTries = 0;
                if (m.rooms.empty() || r->pending.size() >= m.total || r->pending.size() >= 400) {
                    r->games = std::move(r->pending);
                    r->pending.clear();
                    r->listing = false;
                    r->listed = true;
                } else {
                    r->listWant = static_cast<std::uint16_t>(r->pending.size());
                    askList(*r, now);
                }
            }
        } catch (const opend2k::DecodeError&) {
        }
    }
    for (Region& r : regions_) {
        if (!r.ep.valid()) continue;
        // Lost status queries.
        while (!r.sent.empty() && now - r.sent.front() > kAnswerTimeoutMs) {
            r.sent.erase(r.sent.begin());
            ++r.failedSends;
        }
        if (r.samples + static_cast<int>(r.sent.size()) + r.failedSends < kSamples && now - r.lastQuery >= kSampleGapMs) sendStatus(r, now);
        if (r.failedSends >= 2 || (r.status == Status::Probing && r.samples == 0 && r.failedSends >= kSamples)) {
            r.status = Status::Offline;
            r.listing = false;
        }
        if (r.listing && now - r.listAsked >= kListRetryMs) {
            if (r.listTries >= kListTries) r.listing = false;
            else askList(r, now);
        }
    }
}

bool RegionDirectory::settled() const {
    for (const Region& r : regions_)
        if (r.status == Status::Probing) return false;
    return started_;
}

bool RegionDirectory::anyOnline() const {
    for (const Region& r : regions_)
        if (r.status == Status::Online || r.status == Status::Full) return true;
    return false;
}

int RegionDirectory::best() const {
    int b = -1;
    for (std::size_t i = 0; i < regions_.size(); ++i) {
        const Region& r = regions_[i];
        if (r.status != Status::Online) continue;
        if (b < 0 || r.pingMs < regions_[static_cast<std::size_t>(b)].pingMs) b = static_cast<int>(i);
    }
    return b;
}

int RegionDirectory::find(const std::string& id) const {
    for (std::size_t i = 0; i < regions_.size(); ++i)
        if (!id.empty() && regions_[i].region.id == id) return static_cast<int>(i);
    return -1;
}

std::vector<RegionDirectory::Game> RegionDirectory::games() const {
    std::vector<Game> out;
    for (std::size_t i = 0; i < regions_.size(); ++i) {
        const Region& r = regions_[i];
        if (r.status == Status::Offline) continue;
        for (const opend2k::RoomListing& g : r.games) out.push_back({g, static_cast<int>(i)});
    }
    std::stable_sort(out.begin(), out.end(), [this](const Game& a, const Game& b) {
        return regions_[static_cast<std::size_t>(a.region)].pingMs < regions_[static_cast<std::size_t>(b.region)].pingMs;
    });
    return out;
}

}  // namespace d2k::net
