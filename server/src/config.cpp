// opend2k-server settings (server/src/config.hpp).

#include "config.hpp"

#include "../common/rendezvous.hpp"

#include <cctype>
#include <fstream>
#include <sstream>

namespace opend2k {

namespace {

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool toInt(const std::string& v, int lo, int hi, int& out) {
    if (v.empty() || v.size() > 9) return false;
    int x = 0;
    for (char c : v) {
        if (c < '0' || c > '9') return false;
        x = x * 10 + (c - '0');
    }
    if (x < lo || x > hi) return false;
    out = x;
    return true;
}

bool toBool(const std::string& v, bool& out) {
    if (v == "1" || v == "true" || v == "yes" || v == "on") out = true;
    else if (v == "0" || v == "false" || v == "no" || v == "off") out = false;
    else return false;
    return true;
}

}  // namespace

bool applyConfigValue(ServerConfig& c, const std::string& key, const std::string& value, std::string& error) {
    struct IntKey {
        const char* name;
        int* field;
        int lo, hi;
    };
    int port = c.port;
    const IntKey ints[] = {
        {"port", &port, 1, 65535},
        {"max_rooms", &c.maxRooms, 1, 1000000},
        {"max_room_size", &c.maxRoomSize, 2, 16},
        {"max_rooms_per_ip", &c.maxRoomsPerIp, 1, 1000},
        {"max_clients_per_ip", &c.maxClientsPerIp, 1, 10000},
        {"room_idle_timeout", &c.roomIdleTimeoutS, 5, 3600},
        {"member_timeout", &c.memberTimeoutS, 5, 3600},
        {"room_max_age_hours", &c.roomMaxAgeH, 1, 168},
        {"relay_kbps", &c.relayKBps, 1, 100000},
        {"relay_burst_kb", &c.relayBurstKB, 1, 100000},
        {"relay_packets_per_s", &c.relayPacketsPerS, 1, 100000},
        {"relay_max_packet", &c.relayMaxPacket, 512, 65000},
        {"relay_total_kbps", &c.relayTotalKBps, 0, 10000000},
        {"control_per_s", &c.controlPerS, 1, 100000},
        {"control_burst", &c.controlBurst, 1, 100000},
        {"join_attempts_per_min", &c.joinAttemptsPerMin, 1, 100000},
        {"simulate_latency_ms", &c.simulateLatencyMs, 0, 5000},
    };
    for (const IntKey& k : ints) {
        if (key != k.name) continue;
        if (!toInt(value, k.lo, k.hi, *k.field)) {
            error = key + ": expected a number " + std::to_string(k.lo) + ".." + std::to_string(k.hi);
            return false;
        }
        c.port = static_cast<std::uint16_t>(port);
        return true;
    }
    if (key == "bind") {
        c.bind = value;
        return true;
    }
    if (key == "stats_file") {
        c.statsFile = value;
        return true;
    }
    if (key == "region") {
        c.region = normalizeRegion(value);
        if (c.region.empty() && !value.empty()) {
            error = "region: 1-8 letters / digits (e.g. EU)";
            return false;
        }
        return true;
    }
    if (key == "log_ips" || key == "verbose") {
        bool b = false;
        if (!toBool(value, b)) {
            error = key + ": expected true / false";
            return false;
        }
        (key == "log_ips" ? c.logIps : c.verbose) = b;
        return true;
    }
    error = "unknown setting \"" + key + "\"";
    return false;
}

bool loadConfig(const std::string& path, ServerConfig& c, std::string& error) {
    std::ifstream f(path);
    if (!f) {
        error = "cannot read " + path;
        return false;
    }
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
        ++n;
        if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            error = path + ":" + std::to_string(n) + ": expected key = value";
            return false;
        }
        std::string e;
        if (!applyConfigValue(c, trim(line.substr(0, eq)), trim(line.substr(eq + 1)), e)) {
            error = path + ":" + std::to_string(n) + ": " + e;
            return false;
        }
    }
    return true;
}

std::string configSummary(const ServerConfig& c) {
    std::ostringstream s;
    s << (c.region.empty() ? std::string() : "region " + c.region + ", ") << "port " << c.port << ", bind " << c.bind << ", rooms <= " << c.maxRooms << ", room size <= " << c.maxRoomSize << ", relay "
      << c.relayKBps << " KB/s per link" << (c.relayTotalKBps ? ", total " + std::to_string(c.relayTotalKBps) + " KB/s" : std::string())
      << ", IPs in log: " << (c.logIps ? "yes" : "no")
      << (c.simulateLatencyMs ? ", SIMULATED LATENCY " + std::to_string(c.simulateLatencyMs) + " ms" : std::string());
    return s.str();
}

}  // namespace opend2k
