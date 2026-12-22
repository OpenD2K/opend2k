// `d2k --mcp` (docs/editor-mcp.md): the map editor's MCP server for AI assistants on stdin / stdout. Works headless
// on files in the user maps folder; after connect_game (the code the game's editor shows) every tool call is forwarded
// to the running game, whose editor applies it live (platform/editor_link.*). No window, nothing on stdout but the
// protocol (logs go to stderr).

#include "platform/mcp_main.hpp"

#include "editor/mcp/encode.hpp"
#include "editor/mcp/headless_host.hpp"
#include "editor/mcp/server.hpp"
#include "formats/io.hpp"
#include "game/world.hpp"
#include "net/local_link.hpp"
#include "platform/data_dir.hpp"
#include "platform/editor_screen.hpp"
#include "platform/user_data.hpp"
#include "platform/app_update.hpp"
#include "platform/settings.hpp"
#include "platform/options.hpp"
#include "game/map_policy.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

namespace d2k::platform {

std::string editorLinkFile() {
    const std::string p = prefPath();
    return p.empty() ? std::string() : p + "editor-link.txt";
}

namespace {

void logToStderr(void*, int, SDL_LogPriority, const char* message) { std::fprintf(stderr, "%s\n", message); }

// The game's port from <prefPath>/editor-link.txt ("port=47231"); 0 when no game listens.
std::uint16_t linkPort() {
    const std::string f = editorLinkFile();
    std::error_code ec;
    if (f.empty() || !std::filesystem::exists(f, ec)) return 0;
    const auto bytes = formats::readFile(f);
    const std::string t(bytes.begin(), bytes.end());
    const auto k = t.find("port=");
    return k == std::string::npos ? 0 : std::uint16_t(std::atoi(t.c_str() + k + 5));
}

struct Proxy {
    net::LinkClient link;
    bool on = false;
    std::string why;

    editor::mcp::ToolResult connect(const std::string& code) {
        link.close();
        on = false;
        std::string clean;
        for (char c : code)
            if (std::isdigit(static_cast<unsigned char>(c))) clean.push_back(c);
        if (clean.empty()) return {"Give the 6-digit code the player sees in the game: Editor, AI assistant.", true, {}};
        const std::uint16_t port = linkPort();
        std::string err;
        if (!port || !link.connect(port, err))
            return {"The game is not listening. The player starts OpenD2K, opens the Editor and switches on \"AI assistant\" (Options, "
                    "Editor, or the AI assistant button in the editor); then try again with the code shown there.",
                    true,
                    {}};
        link.sendLine("{\"hello\":\"" + clean + "\"}");
        std::string reply;
        if (!link.readLine(reply, 5000) || reply.find("\"ok\":true") == std::string::npos) {
            link.close();
            return {"The game refused the code (it changes when the connection is switched off and on). Ask the player for the code "
                    "shown in the editor now.",
                    true,
                    {}};
        }
        on = true;
        return {"Connected to the running game: from now on every change shows in the player's editor, and Ctrl+Z there undoes it. "
                "test_map starts a Test game in their window.",
                false,
                {}};
    }
    // A tools/call line forwarded; the game's answer (same id). "" when the link broke.
    std::string forward(const std::string& line) {
        if (!link.sendLine(line)) return {};
        std::string reply;
        // A Test game keeps the editor (and the link) waiting: a generous wait, then a clear message.
        if (!link.readLine(reply, 120000)) return {};
        return reply;
    }
};

}  // namespace

int runMcp(const Options& opt, const std::string& dataDir) {
    SDL_SetLogOutputFunction(logToStderr, nullptr);
    if (dataDir.empty()) SDL_Log("--mcp: no Dune 2000 data folder found (use --data DIR); only the live link can work");
    std::string userMaps = userMapsDir(opt.userMapsDir, true);
    const int maxSide = std::min(game::kFlatMapMax, game::playableMaxAt(game::MapLimits{}, game::kEnabledMapMax));
    editor::mcp::HeadlessHost host(dataDir, userMaps, maxSide);
    editor::mcp::EditorTools tools(host);
    editor::mcp::Server server(tools, true);
    server.version = appVersion();
    Proxy proxy;
    server.linkCall = [&](const std::string& name, const formats::json::Value& a) -> editor::mcp::ToolResult {
        if (name == "disconnect_game") {
            proxy.link.close();
            proxy.on = false;
            return {"Disconnected: the tools work on files in the user maps folder again.", false, {}};
        }
        return proxy.connect(formats::json::str(a, "code"));
    };
    if (!opt.mcpCode.empty()) {
        const auto r = proxy.connect(opt.mcpCode);
        SDL_Log("--mcp: %s", r.text.c_str());
    }
    SDL_Log("OpenD2K editor MCP server: data %s, user maps %s", dataDir.empty() ? "(none)" : dataDir.c_str(), userMaps.c_str());
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string out;
        // Tool calls go to the game while connected (not the link tools themselves).
        if (proxy.on && line.find("\"tools/call\"") != std::string::npos && line.find("\"connect_game\"") == std::string::npos &&
            line.find("\"disconnect_game\"") == std::string::npos) {
            out = proxy.forward(line);
            if (out.empty()) {
                proxy.on = false;
                proxy.link.close();
                formats::json::Value v;
                std::string e;
                std::string id = "null";
                if (formats::json::parse(line, v, e))
                    if (const auto* idv = formats::json::field(v, "id")) id = editor::mcp::dump(*idv);
                out = editor::mcp::Server::result(
                    id, editor::mcp::Server::toolResult({"The game did not answer (closed, or a Test game is running). The link is off: "
                                                         "when the player is back in the editor, connect_game again with the code shown.",
                                                         true,
                                                         {}}));
            }
        } else {
            out = server.handle(line);
        }
        if (!out.empty()) {
            std::fwrite(out.data(), 1, out.size(), stdout);
            std::fputc('\n', stdout);
            std::fflush(stdout);
        }
    }
    return 0;
}

}  // namespace d2k::platform
