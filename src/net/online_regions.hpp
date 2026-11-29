#pragma once
// Online regions (docs/online-play.md "Regions"): the game knows several OpenD2K online servers, one per
// region (America / Europe / Asia by default). Each region keeps its own rooms; there is no server-to-
// server sync. The client pings every region's status query, shows the latency and state, picks the
// lowest-latency region for hosting, and merges the public lists of all reachable regions. Room codes
// and invite links carry the region ("EU-K7QZ3M"), so a joiner contacts the right server.
// No SDL; one small UDP socket; the caller's clock.

#include "common/rendezvous.hpp"
#include "common/udp_socket.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace d2k::net {

struct OnlineRegion {
    std::string id;      // "EU" ("" = learn it from the server's status reply)
    std::string name;    // "Europe" (shown; "" = the id or the address)
    std::string server;  // "eu.play.opend2k.com:47200"
};

// The built-in list (placeholders until the owner deploys server/deploy; see its README).
const std::vector<OnlineRegion>& defaultRegions();
// "US=us.example:47200,EU=127.0.0.1:47201,host:port" -> regions (an entry without "ID=" gets its id from
// the server). "" -> the default list. Unknown default ids keep their names (US / EU / AS).
std::vector<OnlineRegion> parseRegionList(const std::string& text);
std::string formatRegionList(const std::vector<OnlineRegion>& regions);
std::string regionLabel(const OnlineRegion& r);  // "Europe", else the id, else the address

// A typed code / pasted link -> the server holding the room and the code to send. A code without a
// region goes to `fallbackRegion` (an id in `regions`; "" = the first region). False + `error`.
bool resolveRoom(const std::string& text, const std::vector<OnlineRegion>& regions, const std::string& fallbackRegion, std::string& server,
                 std::string& code, std::string& regionId, std::string& error);
// The invite link for a room: no ?server= when `regions` maps the region to `server`.
std::string inviteLinkFor(const std::string& regionId, const std::string& code, const std::string& server,
                          const std::vector<OnlineRegion>& regions);

class RegionDirectory {
public:
    enum class Status { Probing, Online, Full, Offline };
    struct Region {
        OnlineRegion region;
        opend2k::Endpoint ep;
        Status status = Status::Probing;
        int pingMs = -1;     // best of the samples (-1: none yet)
        int rooms = 0;       // from the status reply
        std::vector<opend2k::RoomListing> games;  // its public list
        bool listed = false; // the list arrived (at least once)
        // internals
        std::vector<std::uint64_t> sent;  // send times of unanswered status queries
        int samples = 0, failedSends = 0;
        std::uint64_t lastQuery = 0, listAsked = 0;
        std::uint16_t listWant = 0;
        std::vector<opend2k::RoomListing> pending;
        int listTries = 0;
        bool listing = false;
    };
    struct Game {
        opend2k::RoomListing room;
        int region = -1;  // index into regions()
    };

    // Starts pinging every region (3 samples) and then fetching their lists. False when no socket.
    bool start(const std::vector<OnlineRegion>& regions, std::uint32_t gameProtocol, std::uint64_t nowMs);
    void poll(std::uint64_t nowMs);
    void refresh(std::uint64_t nowMs);  // a new ping sample + the lists again
    bool started() const { return started_; }
    bool settled() const;                // every region answered or timed out (pings done)
    bool anyOnline() const;
    const std::vector<Region>& regions() const { return regions_; }
    // The lowest-latency region that takes rooms (-1: none online).
    int best() const;
    int find(const std::string& id) const;
    // Every reachable region's public games, by ping (then newest first as the server sent them).
    std::vector<Game> games() const;
    std::uint64_t lastRefresh() const { return lastRefresh_; }

private:
    void sendStatus(Region& r, std::uint64_t now);
    void askList(Region& r, std::uint64_t now);
    opend2k::UdpSocket sock_;
    std::vector<Region> regions_;
    std::uint32_t protocol_ = 0;
    bool started_ = false;
    std::uint64_t lastRefresh_ = 0;
};

}  // namespace d2k::net
