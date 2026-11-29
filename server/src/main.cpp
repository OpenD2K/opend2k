// opend2k-server: the OpenD2K online server (rendezvous / room list, NAT punch-through help, UDP
// relay). One UDP port, one thread. docs/online-play.md; deployment: server/deploy/README.md.
//
//   opend2k-server [--config FILE] [--port N] [--set key=value]...   run the server
//   opend2k-server --query HOST[:PORT]                                 ask a server for its status
//                                                                      (exit 0 = it answered)

#include "../common/rendezvous.hpp"
#include "../common/udp_socket.hpp"
#include "config.hpp"
#include "server_core.hpp"
#include "stats.hpp"
#include "version.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

using namespace opend2k;

namespace {

std::atomic<bool> gStop{false};
void onSignal(int) { gStop = true; }

std::uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

void logLine(const std::string& s) {
    std::fprintf(stderr, "opend2k-server: %s\n", s.c_str());
    std::fflush(stderr);
}

int query(const std::string& address) {
    Endpoint server;
    std::string err;
    if (!resolveEndpoint(address, kDefaultServerPort, server, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    UdpSocket s;
    if (!s.open(0, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        s.sendTo(server, encodeStatusQuery());
        const std::uint64_t until = nowMs() + 1000;
        while (nowMs() < until) {
            if (!s.waitReadable(100)) continue;
            Endpoint from;
            std::vector<std::uint8_t> d;
            while (s.receiveFrom(from, d)) {
                if (from != server || rvType(d) != RvType::StatusReply) continue;
                try {
                    std::fputs(decodeStatusReply(d).c_str(), stdout);
                    return 0;
                } catch (const DecodeError&) {
                }
            }
        }
    }
    std::fprintf(stderr, "no answer from %s\n", server.str().c_str());
    return 1;
}

void usage() {
    std::puts(
        "opend2k-server - the OpenD2K online server (room list, NAT punch-through, UDP relay)\n"
        "  --config FILE        settings file (key = value; see opend2k-server.conf)\n"
        "  --port N             UDP port (default 47200)\n"
        "  --set KEY=VALUE      one setting (after the file)\n"
        "  --query HOST[:PORT]  print a running server's status and exit\n"
        "  --version");
}

}  // namespace

int main(int argc, char** argv) {
    ServerConfig cfg;
    std::vector<std::string> overrides;
    std::string configPath;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--config") configPath = next();
        else if (a == "--port") overrides.push_back("port=" + next());
        else if (a == "--set") overrides.push_back(next());
        else if (a == "--query") return query(next());
        else if (a == "--version") {
            std::puts("opend2k-server " OPEND2K_SERVER_VERSION_STR);
            return 0;
        } else if (a == "--help" || a == "-h") {
            usage();
            return 0;
        } else {
            std::fprintf(stderr, "unknown option %s (--help)\n", a.c_str());
            return 1;
        }
    }
    std::string err;
    if (!configPath.empty() && !loadConfig(configPath, cfg, err)) {
        logLine(err);
        return 1;
    }
    for (const std::string& o : overrides) {
        const auto eq = o.find('=');
        if (eq == std::string::npos || !applyConfigValue(cfg, o.substr(0, eq), o.substr(eq + 1), err)) {
            logLine("bad setting \"" + o + "\" " + err);
            return 1;
        }
    }
    Endpoint bindEp;
    if (cfg.bind != "0.0.0.0" && !cfg.bind.empty() && !resolveEndpoint(cfg.bind, cfg.port, bindEp, err)) {
        logLine("bind: " + err);
        return 1;
    }
    UdpSocket sock;
    if (!sock.open(cfg.port, err, bindEp.ip)) {
        logLine(err);
        return 1;
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    ServerCore core(cfg);
    core.log = logLine;
    if (!cfg.statsFile.empty()) {
        std::string text;
        GameStats g;
        if (readFile(cfg.statsFile, text)) {
            if (GameStats::fromJson(text, g)) {
                core.setGameStats(std::move(g));
                logLine("statistics loaded from " + cfg.statsFile);
            } else {
                logLine("statistics file " + cfg.statsFile + " is not readable: starting from zero (the file is overwritten)");
            }
        }
    }
    auto saveStats = [&]() {
        if (cfg.statsFile.empty() || !core.statsDirty()) return;
        if (writeFileAtomic(cfg.statsFile, core.gameStats().toJson())) core.statsSaved();
        else logLine("cannot write " + cfg.statsFile);
    };
    logLine(std::string("version ") + OPEND2K_SERVER_VERSION_STR + " listening on UDP " + std::to_string(sock.localPort()) + " (" + configSummary(cfg) + ")");
    std::vector<Outgoing> out;
    std::deque<std::pair<std::uint64_t, Outgoing>> delayed;  // simulate_latency_ms (tests)
    std::vector<std::uint8_t> d;
    std::uint64_t lastTick = nowMs(), lastReport = lastTick, lastSave = lastTick;
    ServerStats lastStats{};
    while (!gStop) {
        sock.waitReadable(delayed.empty() ? 200 : 2);
        const std::uint64_t now = nowMs();
        while (!delayed.empty() && delayed.front().first <= now) {
            sock.sendTo(delayed.front().second.to, delayed.front().second.data);
            delayed.pop_front();
        }
        Endpoint from;
        int budget = 4096;  // datagrams per wake-up before the timers get a turn
        while (budget-- > 0 && sock.receiveFrom(from, d)) {
            out.clear();
            core.handle(from, d, now, out);
            for (Outgoing& o : out) {
                if (cfg.simulateLatencyMs > 0) delayed.emplace_back(now + static_cast<std::uint64_t>(cfg.simulateLatencyMs), std::move(o));
                else sock.sendTo(o.to, o.data);
            }
        }
        if (now - lastTick >= 1000) {
            core.tick(now);
            lastTick = now;
        }
        if (now - lastSave >= 60000) {  // every minute (when something changed)
            saveStats();
            lastSave = now;
        }
        if (now - lastReport >= 600000) {  // every 10 minutes: counts only
            const ServerStats s = core.stats(now);
            const double kbps = double(s.relayBytes - lastStats.relayBytes) / 1024.0 / (double(now - lastReport) / 1000.0);
            char line[256];
            std::snprintf(line, sizeof line, "rooms %d (public %d), players %d, relay %.1f KB/s, dropped %llu, rate-limited %llu", s.rooms,
                          s.publicRooms, s.clients, kbps, static_cast<unsigned long long>(s.relayDropped - lastStats.relayDropped),
                          static_cast<unsigned long long>(s.rateLimited - lastStats.rateLimited));
            logLine(line);
            lastStats = s;
            lastReport = now;
        }
    }
    saveStats();
    logLine("stopping");
    return 0;
}
