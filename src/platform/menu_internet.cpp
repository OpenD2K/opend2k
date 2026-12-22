// The Multiplayer page's Internet tab (docs/online-play.md): the online regions (America / Europe / Asia
// by default) with their ping and state, the public games of every reachable region in one list (region
// + ping column, sorted by ping, a region filter), joining a room by its code ("EU-K7QZ3M") or invite
// link (+ password), hosting a public or private room on a region (automatic = the lowest ping; the map
// and mode come from the "Host a game" tab), "Connection: Automatic / Always use server relay", the
// server list and the privacy note. The connection is a NetConnect over net::InternetTransport; from the
// lobby on it is the same as LAN.

#include "platform/menu.hpp"
#include "platform/map_labels.hpp"

#include "common/rendezvous.hpp"
#include "net/internet_transport.hpp"
#include "net/online_regions.hpp"
#include "net/protocol.hpp"
#include "platform/mp_start.hpp"
#include "platform/net_game.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>

namespace d2k::platform {

namespace {

using render::tr;
using render::trf;
using RD = net::RegionDirectory;

constexpr int kHighPingMs = 150;  // a relayed game through a region this far away plays with noticeable delay

const char* onlineModeName(int m) {
    switch (m) {
    case 0: return "Versus";
    case 1: return "Co-op skirmish";
    case 2: return "Co-op mission";
    }
    return "";
}

std::string regionState(const RD::Region& r) {
    switch (r.status) {
    case RD::Status::Probing: return tr("...");
    case RD::Status::Offline: return tr("offline");
    case RD::Status::Full: return r.pingMs >= 0 ? trf("%d ms, full", r.pingMs) : std::string(tr("full"));
    case RD::Status::Online: return r.pingMs >= 0 ? trf("%d ms", r.pingMs) : std::string(tr("online"));
    }
    return {};
}

}  // namespace

std::string Menu::onlineHighPingHint(int region) const {
    if (!regions_ || region < 0 || region >= static_cast<int>(regions_->regions().size())) return {};
    const RD::Region& r = regions_->regions()[static_cast<std::size_t>(region)];
    if (r.pingMs < kHighPingMs) return {};
    return trf("Your ping to %s is %d ms. Players connect directly when their routers allow it; if not, the game is relayed through "
               "that server and plays with more delay.",
               trRegion(r.region).c_str(), r.pingMs);
}

MenuResult Menu::pageMultiplayerInternet() {
    MenuResult res;
    scanner_.reset();
    const float s = ui_.textScale;
    const std::uint64_t now = SDL_GetTicks();
    const bool connecting = net_ && !net_->isHost();
    const std::vector<net::OnlineRegion> regionList = onlineRegionsOf(settings_);

    // Ping every region and fetch their lists (again every 15 s while the tab is open, and on Refresh).
    if (!regions_ || regionsFor_ != settings_.mpServers) {
        regions_ = std::make_unique<RD>();
        regionsFor_ = settings_.mpServers;
        regions_->start(regionList, net::kNetProtocol, now);
    } else if (now - regions_->lastRefresh() > 15000) {
        regions_->refresh(now);
    }
    regions_->poll(now);
    const auto& regs = regions_->regions();

    // The regions with their ping / state.
    {
        float x = st_.r(28, 0, 0, 0).x;
        const float y = st_.r(0, 78, 0, 0).y;
        ui_.text(tr("Regions:"), x, y, theme::kDim, ts_);
        x += ui_.textWidth(tr("Regions:"), ts_) + 8 * s;
        for (const RD::Region& r : regs) {
            const std::string t = trRegion(r.region) + " " + regionState(r);
            const Colour c = r.status == RD::Status::Offline ? theme::kBad : r.status == RD::Status::Online ? theme::kText : theme::kDim;
            ui_.text(t, x, y, c, ts_);
            x += ui_.textWidth(t, ts_) + 14 * s;
        }
    }

    // The merged list: region filter, rows with region + ping, sorted by ping.
    std::vector<std::string> filterNames = {tr("All regions")};
    for (const RD::Region& r : regs) filterNames.push_back(trRegion(r.region));
    regionFilter_ = std::clamp(regionFilter_, 0, static_cast<int>(regs.size()));
    ui_.choice(st_.r(28, 92, 220, 18), tr("Show"), regionFilter_, filterNames);
    std::vector<RD::Game> games;
    for (const RD::Game& g : regions_->games())
        if (regionFilter_ == 0 || g.region == regionFilter_ - 1) games.push_back(g);
    std::vector<ListRow> rows;
    for (const RD::Game& g : games) {
        const RD::Region& r = regs[static_cast<std::size_t>(g.region)];
        std::string detail = (r.region.id.empty() ? trRegion(r.region) : r.region.id) + " " + (r.pingMs >= 0 ? std::to_string(r.pingMs) + " ms" : "?") +
                             "   " + tr(onlineModeName(g.room.mode)) + "  " + std::to_string(g.room.players) + "/" + std::to_string(g.room.maxPlayers);
        if (g.room.flags & opend2k::kRoomPassword) detail += "  " + std::string(tr("(password)"));
        rows.push_back({uiUtf8(g.room.name) + "  -  " + uiUtf8(g.room.map), detail, g.room.gameProtocol == net::kNetProtocol});
    }
    const SDL_FRect listR = st_.r(28, 114, 400, 184);
    int activated = -1;
    onlineSel_ = std::clamp(onlineSel_, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    if (rows.empty()) {
        ui_.panel(listR);
        const SDL_FRect in{listR.x + 10 * s, listR.y + 10 * s, listR.w - 20 * s, listR.h - 20 * s};
        if (regions_->settled() && !regions_->anyOnline()) {
            ui_.text(tr("Online server not available"), in.x, in.y, theme::kBad, ui_.textScale);
            ui_.wrapped(tr("No region answers. Check the server list below, or play over LAN / direct IP on the other tabs."),
                        {in.x, in.y + ui_.textHeight(ui_.textScale) + 8 * s, in.w, in.h}, theme::kDim, ts_);
        } else if (!regions_->settled()) {
            ui_.wrapped(tr("Asking the online servers for games..."), in, theme::kDim, ts_);
        } else {
            ui_.wrapped(tr("No public games right now. Host one, or join a friend's private game with its room code."), in, theme::kDim, ts_);
        }
    } else {
        activated = ui_.list(listR, rows, onlineSel_, onlineScroll_);
        if (ui_.clicked() && ui_.mouseX() >= listR.x && ui_.mouseX() < listR.x + listR.w && ui_.mouseY() >= listR.y &&
            ui_.mouseY() < listR.y + listR.h && onlineSel_ < static_cast<int>(games.size())) {
            const RD::Game& g = games[static_cast<std::size_t>(onlineSel_)];
            settings_.mpRoomCode = opend2k::displayRoomCode(regs[static_cast<std::size_t>(g.region)].region.id, g.room.code);
        }
    }
    if (ui_.button(st_.r(28, 303, 90, 20), tr("Refresh"), ButtonStyle::Normal, regions_->settled())) regions_->refresh(now);

    // Right column: name, join by code, host.
    textField(st_.r(440, 76, 172, 20), tr("Name"), settings_.playerName, 1, 24, false, TextFieldLimit::LocalizedBytes, 32);
    ui_.text(tr("Join with a room code"), st_.r(440, 100, 0, 0).x, st_.r(0, 100, 0, 0).y, theme::kAccent, ts_);
    bool doJoin = textField(st_.r(440, 112, 122, 20), tr("Code"), settings_.mpRoomCode, 4, 120);
    if (ui_.button(st_.r(566, 112, 46, 20), tr("Paste"), ButtonStyle::Normal, !connecting)) {
        if (char* clip = SDL_GetClipboardText()) {
            std::string region, code, linkServer;
            const std::string text = clip;
            SDL_free(clip);
            if (opend2k::parseInvite(text, region, code, linkServer)) settings_.mpRoomCode = text.find("/join/") != std::string::npos ? text : opend2k::displayRoomCode(region, code);
            else showNotice(tr("The clipboard holds no room code or invite link"));
        }
    }
    doJoin = textField(st_.r(440, 136, 172, 20), tr("Password"), onlineJoinPassword_, 5, 40, false,
                       TextFieldLimit::Characters) || doJoin;
    if (activated >= 0 && activated < static_cast<int>(games.size())) {
        const RD::Game& g = games[static_cast<std::size_t>(activated)];
        settings_.mpRoomCode = opend2k::displayRoomCode(regs[static_cast<std::size_t>(g.region)].region.id, g.room.code);
        if ((g.room.flags & opend2k::kRoomPassword) && onlineJoinPassword_.empty()) showNotice(tr("This game needs a password: type it, then press Join"));
        else doJoin = true;
    }
    // The hosting region: automatic = the lowest ping, or the player's choice.
    // (A region whose id is not known yet - no reply from its server - is chosen by its server address.)
    auto regionKey = [](const RD::Region& r) { return r.region.id.empty() ? r.region.server : r.region.id; };
    auto regionIndexOf = [&](const std::string& saved) {
        if (saved.empty()) return -1;
        const std::string norm = opend2k::normalizeRegion(saved);
        for (std::size_t i = 0; i < regs.size(); ++i)
            if (regionKey(regs[i]) == saved || (!norm.empty() && regs[i].region.id == norm)) return static_cast<int>(i);
        return -1;
    };
    int hostRegion = regionIndexOf(settings_.mpRegion);
    if (hostRegion < 0) hostRegion = regions_->best();
    {  // the region a typed code goes to, for the ping hint
        std::string region, code, linkServer;
        if (opend2k::parseInvite(settings_.mpRoomCode, region, code, linkServer) && !region.empty()) {
            const std::string hint = onlineHighPingHint(regions_->find(region));
            if (!hint.empty()) ui_.wrapped(hint, st_.r(124, 301, 304, 26), theme::kAccent, ts_);
        }
    }
    if (connecting) {
        ui_.wrapped(trf("Connecting to %s...", net_->address().c_str()), st_.r(440, 160, 172, 20), theme::kAccent, ts_);
        if (ui_.button(st_.r(440, 178, 172, 20), tr("Cancel"))) {
            net_->leave();
            net_.reset();
        }
    } else {
        doJoin = ui_.button(st_.r(440, 160, 172, 20), tr("Join game"), ButtonStyle::Primary, !settings_.mpRoomCode.empty()) || doJoin;
        if (doJoin && !settings_.mpRoomCode.empty() && !net_) {
            stopTextInput();
            if (settings_.playerName.empty()) settings_.playerName = "Player";
            wantSave = true;
            std::string server, code, regionId, err;
            const std::string fallback = hostRegion >= 0 ? regs[static_cast<std::size_t>(hostRegion)].region.id : std::string();
            if (!net::resolveRoom(settings_.mpRoomCode, regionList, fallback, server, code, regionId, err)) {
                showNotice(trNet(err));
            } else {
                net_ = NetConnect::joinOnline(server, opend2k::displayRoomCode(regionId, code), onlineJoinPassword_, localFieldText(1, settings_.playerName),
                                              mpRulesInfo(dataDir_), now, err, settings_.mpRelayOnly);
                if (!net_) showNotice(trNet(err));
                else net_->attachContent(dataDir_);
            }
        }
    }

    ui_.text(tr("Host a game"), st_.r(440, 190, 0, 0).x, st_.r(0, 190, 0, 0).y, theme::kAccent, ts_);
    {
        std::vector<std::string> names;
        const int best = regions_->best();
        names.push_back(best >= 0 ? trf("Auto: %s", trRegion(regs[static_cast<std::size_t>(best)].region).c_str()) : std::string(tr("Auto")));
        for (const RD::Region& r : regs) names.push_back(trRegion(r.region));
        int pick = regionIndexOf(settings_.mpRegion) + 1;  // 0 = Auto
        if (ui_.choice(st_.r(440, 201, 172, 20), tr("Region"), pick, names)) {
            settings_.mpRegion = pick == 0 ? std::string() : regionKey(regs[static_cast<std::size_t>(pick - 1)]);
            wantSave = true;
        }
    }
    int vis = settings_.mpOnlinePublic ? 0 : 1;
    // (Clear names: MrChaser and strategyfun looked for their Private game in the public list.)
    if (ui_.choice(st_.r(440, 222, 172, 20), tr("Room"), vis, {tr("In the list"), tr("Code only")})) {
        settings_.mpOnlinePublic = vis == 0;
        wantSave = true;
    }
    textField(st_.r(440, 243, 172, 20), tr("Password"), onlineHostPassword_, 6, 40, false, TextFieldLimit::Characters);
    // The mode (Versus / Co-op skirmish / Co-op mission) and the map or mission: the same chooser as the LAN
    // "Host on LAN" tab (it keeps the choice; "Choose map..." opens it).
    int mode = std::clamp(settings_.mpMode, 0, 2);
    if (ui_.choice(st_.r(440, 264, 172, 20), tr("Mode"), mode, {tr("Versus"), tr("Co-op skirmish"), tr("Co-op mission")})) {
        settings_.mpMode = mode;
        mpListScroll_ = 0;
        wantSave = true;
    }
    const bool mission = mode == 2;
    static const std::vector<MpMission> kNoMissions;
    const std::vector<MpMission>& missions = mission ? mpMissions() : kNoMissions;
    const std::vector<MpMap>& maps = mpMaps();
    std::string what;
    bool playable = true;
    mpRestoreChoice(mode);  // (the host's last map / mission of this mode)
    if (mission && !missions.empty()) what = missions[static_cast<std::size_t>(std::clamp(mpMissionSel_, 0, static_cast<int>(missions.size()) - 1))].title;
    else if (!mission && !maps.empty()) {
        const auto& choice = maps[static_cast<std::size_t>(std::clamp(mpMapSel_, 0, static_cast<int>(maps.size()) - 1))];
        playable = mapIssue(choice.info, settings_.threeD()).empty();
        what = playable ? choice.name : mapLimitHint(settings_.threeD());
    }
    ui_.text(ui_.ellipsize(what, st_.r(0, 0, 172, 0).w, ts_), st_.r(440, 0, 0, 0).x, st_.r(0, 287, 0, 0).y, theme::kDim, ts_);
    if (ui_.button(st_.r(440, 299, 172, 18), mission ? tr("Choose mission...") : tr("Choose map..."), ButtonStyle::Normal, !connecting)) {
        stopTextInput();
        mpHostInternet_ = true;
        mpTab_ = 0;
        mpListScroll_ = 0;
        return res;
    }
    const bool canHost = !connecting && playable && hostRegion >= 0 && (mission ? !missions.empty() : !maps.empty());
    if (ui_.button(st_.r(440, 320, 172, 20), settings_.mpOnlinePublic ? tr("Host public game") : tr("Host private game"), ButtonStyle::Primary,
                   canHost) &&
        !net_) {
        stopTextInput();
        if (settings_.playerName.empty()) settings_.playerName = "Player";
        wantSave = true;
        net::LobbySettings set;
        net::LobbyPlayer me;
        if (mpHostSettings(set, me)) {  // the "Host a game" tab's settings (menu_multiplayer.cpp)
            NetConnect::OnlineHost oh;
            oh.server = regs[static_cast<std::size_t>(hostRegion)].region.server;
            oh.isPublic = settings_.mpOnlinePublic;
            oh.password = onlineHostPassword_;
            oh.relayOnly = settings_.mpRelayOnly;
            oh.regions = regionList;
            std::string err;
            net_ = NetConnect::hostOnline(set, me, oh, mpRulesInfo(dataDir_), err);
            if (!net_) showNotice(trNet(err));
            else {
                net_->attachContent(dataDir_, library_.hosted());
                mpOpenHostedLobby();
            }
        }
    }

    // Servers, connection, privacy.
    {  // the official OpenD2K servers (the built-in list; --server overrides it for development): name + ping
        std::string line = tr("Servers") + std::string(": ");
        for (std::size_t i = 0; i < regs.size(); ++i) {
            const RD::Region& r = regs[i];
            line += (i ? "  \xC2\xB7  " : "") + trRegion(r.region) + " " + regionState(r);
        }
        ui_.text(ui_.ellipsize(line, st_.r(0, 0, 210, 0).w, ts_), st_.r(28, 0, 0, 0).x, st_.r(0, 334, 0, 0).y, theme::kDim, ts_);
    }
    int conn = settings_.mpRelayOnly ? 1 : 0;
    if (ui_.choice(st_.r(244, 330, 184, 20), tr("Connection"), conn, {tr("Auto"), tr("Relay only")})) {
        settings_.mpRelayOnly = conn == 1;
        wantSave = true;
    }
    ui_.wrapped(tr("Online play goes through the OpenD2K servers: they see your IP address and the game's name, and store nothing. "
                   "Players connect directly when their routers allow it, else through the server's relay."),
                st_.r(28, 352, 584, 14), theme::kDim, ts_);
    const bool back = ui_.button(st_.r(84, 367, 82, 22), tr("Back"));
    if (back || (ui_.takeBack() && editField_ < 0)) {
        stopTextInput();
        if (net_) {
            net_->leave();
            net_.reset();
        }
        regions_.reset();
        if (mpFromOriginal_ && !settings_.enhancedMenus()) {  // back to the original MULTIPLAYERTYPE page (Original menus)
            mpFromOriginal_ = false;
            openOriginal({"MAINMENU", "MULTIPLAYERTYPE"});
        } else {
            open(MenuPage::Main);
        }
    }
    return res;
}

std::string Menu::lobbyOnlineLine() const {
    const net::InternetTransport* t = net_ ? net_->online() : nullptr;
    if (!t) return {};
    if (t->status() != net::InternetTransport::Status::Ready) return tr("Registering the room with the online server...");
    std::string s = trf("Room code %s", t->displayCode().c_str());
    s += t->roomPublic() ? std::string("  (") + tr("public") + ")" : std::string("  (") + tr("private") + ")";
    if (t->roomHasPassword()) s += std::string(", ") + tr("password");
    // Per player: direct / relayed and the round trip.
    std::string links;
    bool slowRelay = false;
    const net::LobbyState& L = net_->lobby();
    auto add = [&](const std::string& who, int peer) {
        links += (links.empty() ? "" : ",  ") + uiUtf8(who) + ": " + onlinePeerLink(*t, peer);
        slowRelay = slowRelay || (t->path(peer) == net::InternetTransport::Path::Relay && t->rttMs(peer) >= kHighPingMs);
    };
    if (t->isHost()) {
        for (const net::LobbyPlayer& p : L.players)
            if (p.human && p.peer >= 0) add(p.name, p.peer);
    } else if (!L.players.empty()) {
        add(L.players[0].name, 0);
    }
    if (!links.empty()) s += "    " + links;
    if (slowRelay) s += "   " + std::string(tr("(relayed far away: expect more delay)"));
    return s;
}

void Menu::lobbyOnlineButton(const SDL_FRect& r) {
    const net::InternetTransport* t = net_ ? net_->online() : nullptr;
    if (!t || !t->isHost()) return;
    const std::string link = net_->inviteLink();
    if (ui_.button(r, tr("Copy invite link"), ButtonStyle::Normal, !link.empty())) {
        SDL_SetClipboardText(link.c_str());
        showNotice(trf("Copied: %s", link.c_str()));
    }
}

bool Menu::openOnlineLobbyPreview() {
    net::LobbySettings set;
    int idx = 0;
    for (std::size_t i = 0; i < mpMaps().size(); ++i)
        if (mpMaps()[i].stem == "2PLAY1") idx = static_cast<int>(i);
    mpMapInto(set, idx);
    net::LobbyPlayer me;
    me.name = "Desert Fox";
    std::string err;
    const auto rules = mpRulesInfo(dataDir_);
    const auto regionList = onlineRegionsOf(settings_);
    NetConnect::OnlineHost oh;
    oh.server = regionList.front().server;
    oh.isPublic = false;
    oh.password = "spice";
    oh.regions = regionList;
    auto hostConn = NetConnect::hostOnline(set, me, oh, rules, err);
    if (!hostConn) return false;
    hostConn->attachContent(dataDir_, library_.hosted());
    std::unique_ptr<NetConnect> joinConn;
    for (int i = 0; i < 700; ++i) {
        const std::uint64_t now = SDL_GetTicks();
        hostConn->poll(now);
        if (joinConn) joinConn->poll(now);
        if (hostConn->failed()) break;
        if (!joinConn && hostConn->online()->status() == net::InternetTransport::Status::Ready) {
            joinConn = NetConnect::joinOnline(oh.server, hostConn->online()->displayCode(), "spice", "Sandrider", rules, now, err);
            if (joinConn) joinConn->attachContent(dataDir_);
        }
        if (joinConn && joinConn->inLobby() && i > 400) break;  // (~2 s: the round-trip probes have answered)
        SDL_Delay(5);
    }
    net_ = std::move(hostConn);
    previewNet_[0] = std::move(joinConn);
    open(MenuPage::Lobby);
    return true;
}

void Menu::prefetchOnlineList() {
    regions_ = std::make_unique<RD>();
    regionsFor_ = settings_.mpServers;
    const std::uint64_t t0 = SDL_GetTicks();
    regions_->start(onlineRegionsOf(settings_), net::kNetProtocol, t0);
    for (;;) {
        SDL_Delay(10);
        regions_->poll(SDL_GetTicks());
        bool lists = true;
        for (const RD::Region& r : regions_->regions()) lists = lists && (r.status == RD::Status::Offline || r.listed);
        if ((regions_->settled() && lists) || SDL_GetTicks() - t0 > 4000) break;
    }
}

}  // namespace d2k::platform
