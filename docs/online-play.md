# Internet play (0.0.5 step 7): design and operation

Status: **built and tested locally; the servers are not deployed yet** (the built-in regions
`us.play.opend2k.com`, `eu.play.opend2k.com`, `asia.play.opend2k.com` are placeholders until the owner runs
`server/deploy` on three VPSes, see [server/deploy/README.md](../server/deploy/README.md)). LAN and direct-IP play (docs/multiplayer.md)
work without any server.

## 1. Pieces

```
   game A (host)                         opend2k-server (VPS, UDP 47200)                game B (joiner)
   InternetTransport --HostRegister-->   rooms, public list, codes        <--Join(code, pw)-- InternetTransport
        one UDP socket <--RoomState---   addresses as seen from outside   ---JoinState-->   one UDP socket
              |                          UDP relay (fallback)                                    |
              +------------- Punch probes / acks, then the game's own datagrams ----------------+
                          (direct when the routers let them through; else via RelaySend/RelayData)
```

- **`server/`** (new top-level folder): `opend2k-server`, portable C++20, no dependencies (no SDL, no
  libraries beyond the C++ standard library and BSD sockets / Winsock). Why C++ and not Go / Rust / Python:
  the same toolchain and CI as the game, the protocol codec is shared with the client and unit-tested in the
  same ctest run, a ~170 KB static binary that needs nothing on the VPS, and it builds on its own
  (`cmake -S server`) for the Docker image and the setup script.
  - `server/common/` — `rendezvous.*` (the wire protocol, room codes, password hash, invite links) and
    `udp_socket.*` (a small non-blocking IPv4 socket). Linked into the game's `d2k_net` too.
  - `server/src/server_core.*` — the room logic, pure (datagrams in, datagrams out, the caller's clock);
    `config.*` — the settings file; `main.cpp` — the socket loop, `--query`, signals.
  - `server/tests/server_test.cpp` — unit tests of the codec and the room logic (ctest `server_test`).
  - `server/deploy/` — Dockerfile, systemd unit, Debian setup script, one-step `deploy.sh`, the example
    config and the owner's README.
- **Client** (`src/net/internet_transport.*`, no SDL): `InternetTransport` implements the existing
  `Transport` interface, so `LobbyHost` / `LobbyClient` / `NetSession` (lockstep) run unchanged over it.
  `OnlineBrowser` asks for the public list. `src/platform/net_online.cpp` has the `NetConnect` side
  (`hostOnline` / `joinOnline`, the command-line routing); `src/platform/menu_internet.cpp` the UI.

## 1b. Regions

The owner runs three servers: America (`US`), Europe (`EU`, Germany), Asia (`AS`, Korea). It is the same binary
with `region = EU` in its config; **no server-to-server sync**: each region keeps its own rooms, the client
aggregates (`src/net/online_regions.*`).
- **Region list**: built-in `net::defaultRegions()`; only the official servers are used by players (no Servers field in the UI, `mpServers` in settings.ini is ignored);
  the command line `--server` (`US=host:port,EU=...`) overrides it for tests and development; an entry without `ID=` learns its id from the server's status reply.
- **Ping**: when the Internet tab opens, `RegionDirectory` sends 3 status queries to every region (UDP round
  trip, the best sample counts) and shows each region with its ping and state (online / full / offline), again
  every 15 s. Hosting goes to the **lowest-latency region that is not full** (`mpRegion` "" = automatic); the
  player can pick another (Region row). The command line does the same (`--region ID` or the lowest ping).
- **Game list**: the public games of every reachable region in one list, with the region and the ping to its
  server, sorted by ping, filtered by region (Show row). A room lives on the host's chosen region.
- **Codes carry the region**: servers answer with their region, so codes read `EU-K7QZ3M` and links
  `opend2k://join/EU-K7QZ3M`; the region picks the server from the player's list (`resolveRoom`). A bare
  6-letter code goes to the selected region; an unknown region is refused readably. Servers accept a code with
  or without its prefix.
- **Relay distance**: once punched, the server no longer matters. A relayed game goes through the room's
  region, so a cross-continent relay adds that latency; the tab shows a hint when the ping to a typed code's
  region is high (≥ 150 ms), and the lobby says "(relayed far away: expect more delay)" for a slow relayed player.

## 1c. Players without a public address (CGNAT, mobile, symmetric NAT)

- **The host never needs a reachable port**: it registers over an outbound datagram and keeps that NAT mapping
  open with keepalives; joiners reach it only through the server (rendezvous), a punched path, or the relay.
- **Relay first**: the game's datagrams go through the relay from the first packet; a punch that answers moves a
  player to direct, otherwise the relay simply stays (4 s window). A direct path that goes silent mid-game falls
  back to the relay in 5 s, and relayed players keep being probed, so a recovered path goes direct again.
- **"Connection: Auto / Relay only"** (Internet tab; settings.ini `mpRelayOnly`, `--mp-no-punch`) for players
  whose routers misbehave with punching.
- **Path per player**: the lobby lists every connection as `Name: direct 34 ms` / `relayed 120 ms` (round trips
  measured by probes once a second over the current path, through the relay too); headless runs report
  `path=` and the waiting screen `Connection: ...`.
- Tested: the `relay` case of `mp_online` and the regions case play whole games with both peers behind simulated
  NATs that drop every direct datagram (`--mp-no-punch`), with matching hashes.

## 2. The rendezvous protocol (`server/common/rendezvous.hpp`)

Datagrams start with `"D2KR"`, a type byte and the protocol version (1); the game's lockstep datagrams start
with `"D2KN"`, so one socket carries both. Little-endian. Every request is idempotent and resent on a timer;
the server answers with full states (the lobby protocol's style): a lost datagram never matters.

| type | direction | content |
|---|---|---|
| HostRegister | game → server | session key, game protocol, flags (public / password / open), password hash, mode, players / max, room name, map, version, LAN addresses. Creates the room the first time, refreshes it after (keepalive every 2 s, at once on a change). |
| RoomState | server → host | error, the server's region, room code, room nonce, the host's public address, the joiners (id, public address, LAN addresses) |
| Join | game → server | session key, game protocol, room code, password hash, LAN addresses (keepalive every 2 s) |
| JoinState | server → joiner | region, error (no such room, wrong password, full, started, version, rate limited ...), code, member id, nonce, own public address, the host's addresses |
| Leave | game → server | session key (host: closes the room) |
| List / ListReply | game ↔ server | public open rooms, newest first, 16 per datagram (`offset` pages) |
| RelaySend / RelayData | game ↔ server | session key + target member / source member + a game datagram |
| Punch | game ↔ game | room nonce, from, to, probe / ack, the prober's clock (round-trip time); also sent wrapped in RelaySend to time the relay |
| Status / StatusReply | anyone ↔ server | `key=value` text: region, full, rooms, players, relay counters (the health query and the ping) |

- **Room code**: 6 letters from A–Z without I and O (24^6 ≈ 191 million). Typed codes are case- and
  dash-insensitive (`abc-def`).
- **Password**: the game sends a salted 64-bit hash, the server compares hashes and never sees the text. It is
  a casual lock for a room, not a secret: nothing is encrypted (the game sends only orders and chat).
- **Invite link**: `opend2k://join/EU-CODE`, plus `?server=host:port` for a server not in the player's list;
  `https://<anything>/join/CODE` links (a web page later) parse the same way. The game takes a link pasted
  into the code field (Paste button), as `--join-room LINK`, `--join LINK`, or as a bare argument
  (`d2k opend2k://join/CODE`). Registering `opend2k://` with the OS (macOS `CFBundleURLTypes` + an Apple-event
  handler, Windows registry, Linux .desktop) is a follow-up.

## 3. Connecting: punch-through, then relay

1. The host registers; the server answers with the code and the nonce. A joiner joins with the code (+ hash);
   the server answers with the host's public and LAN addresses and tells the host about the joiner at once.
2. As soon as a side knows the other's addresses it sends **Punch probes** every 150 ms to the public address
   and every LAN address (same-network players behind one router connect over the LAN). A probe with the room's
   nonce is answered with an ack to the address it came from; **an ack = a working path both ways → Direct**.
3. Until then the game's datagrams already flow **through the relay** (nothing waits for the punch). After the
   **punch window (4 s)** without an ack the peer stays on the relay for good. A direct path that goes silent
   for 5 s (the NAT mapping expired, a route changed, or the peer was busy loading the game) falls back to the
   relay; relayed peers keep being probed once a second, so an answering path goes back to direct. Silence is
   only judged after the socket's queue is read (a peer that was loading finds its datagrams waiting). The
   lockstep's redundant resends cover every switch (it tolerates loss, duplicates and reordering).
4. Lockstep never knows: `InternetTransport::send` picks direct or relay per peer, `receive` returns the game
   datagrams from both. The server's keepalives continue during the game (the relay must stay ready).
5. **The mesh** (docs/multiplayer.md section 12 "Internet games"): every player links to every player, not only to
   the host. JoinState also lists the other joiners (a trailing field), so joiners punch to each other the same way and
   fall back to the relay, which forwards between any two members of the room. The START mesh table names machines by
   room member id (`member#N`, `InternetTransport::meshAddress`); the joiner's resolver maps them to peers
   (`meshResolver`). When the game has started the host's Leave (or silence) no longer closes the room while other
   players remain: the server marks the host gone and keeps relaying between the rest (a lobby still closes).

Who ends up on the relay: players whose NATs both map per destination ("symmetric", common on mobile carriers
and some corporate networks), or that drop unsolicited datagrams entirely. Most home routers punch fine.

## 4. Abuse protection and limits (`server/deploy/opend2k-server.conf`)

- Per IP: a request budget (20/s, burst 60) for everything but known members' relay traffic; **new or failed
  joins limited to 20/min** (room-code and password guessing: ~29 000 guesses a day per IP against 191 million
  codes; with 1000 rooms open that finds about one room per week per IP). A code is a hard-to-guess invite,
  not a lock: the host sees and can remove anyone in the lobby, and a password closes the room for real. At
  most 3 rooms and 16 players per IP (a LAN party behind one router).
- Relay: per link (one player → one other player; a host with 3 clients gets 3×) 48 KB/s, 120 packets/s,
  datagrams ≤ 16 KB; optional total budget. Only members of the same room can relay to each other, and every
  relay datagram must carry the sender's random 64-bit session key (a spoofed source address alone is not enough).
- Rooms: at most 8 players (and the map's maximum); a room in the lobby closes 60 s after its host goes silent (a
  started game goes on without it until its last player leaves), a joiner
  leaves after 60 s of silence (long enough for a slow device to load the game), no room lives longer than 12 h; at most 2000 rooms per server.
- Malformed datagrams are dropped; decoding is bounds-checked; strings are clipped to 40 characters.

## 5. Online play and privacy

What an online server sees, and keeps (each region's server separately; the ping only sends a status query):
- **IP addresses and ports** of the players in a room (needed to connect them and to relay). They are held
  **in memory only, while the room exists**, and dropped when it closes (at most 60 s after the last packet).
  They are not written to disk: the log has room codes and counts, never IPs (unless the operator turns on
  `log_ips` to investigate abuse) and never player or game names.
- **The room's name, map, mode, player count and game version**, shown in the public list while the room is
  open (private rooms are never listed).
- When a game goes **through the relay**, the game's datagrams (orders, chat lines, sync hashes) pass through
  it. They are forwarded, not stored or read. With a direct connection nothing of the game passes the server.
- Nothing else: no accounts, no player names (those travel between the players only), no statistics per player,
  no cookies, no analytics. The traffic is not encrypted.
- The Internet tab says this in one line; LAN and direct-IP games never contact the server.

## 6. The game side

- **Multiplayer page → Internet tab** (Enhanced front end): the regions with ping / state, the merged public list
  (name, map, region + ping, mode, players, "(password)"; Show filter; Refresh; a double click joins), *Join with
  a room code* (`EU-K7QZ3M` or a pasted invite link, Paste button, password, the high-ping hint), *Host a game*
  (Region: Auto / a region, Public / Private, optional password; the map / mission and the mode are the *Host a
  game* tab's), a *Servers: America · Europe · Asia* status line with pings, *Connection* (Auto / Relay only) and
  the privacy line. When no region answers: **"Online server not available"** in red over the list with a hint
  that LAN / direct IP still work; joining / hosting a dead server gives the same message as a notice.
- **Lobby** (the same page as LAN): the subtitle shows `Room code ABCDEF (private), password   Connection:
  direct` and the host gets **Copy invite link**. A failed server during the lobby returns to the Multiplayer page.
- Settings (settings.ini): `mpRegion` ("" = automatic),
  `mpOnlinePublic`, `mpRoomCode`, `mpRelayOnly`.
- Command line: `--server HOST[:PORT]` or `--server "US=h:p,EU=h:p,..."` (also the Internet tab's list for that run),
  `--host --room public|private [--region ID] [--room-password X] [--room-name X]`, `--join-room CODE|LINK [--room-password X]`,
  `--mp-no-punch` (or `D2K_NET_NO_PUNCH=1`: never punch, as behind a strict NAT). Headless runs print
  `MP-ROOM role=host code=EU-ABCDEF region=EU server=...` and add `path=direct|relay relayed=N direct=N` to `MP-RESULT`.
- Screenshots: `--menu-page multiplayer-internet --server HOST:PORT` (the list fetched first) and
  `--menu-page lobby-online --server HOST:PORT` (a private room, host + joiner in one process).

## 7. Tests

- `server_test` (ctest): codec round trips and truncation, codes / links / password hash, config parsing,
  room registration + refresh + list paging + started rooms leaving the list, join refusals (no room, wrong
  password, version, full, started), ids not reused, host leave closes the room, relay forwarding + wrong key /
  stranger / unknown target / oversize drops + the bandwidth bucket, per-IP room / server limits, join-guess
  rate limit, control flood, member / host / age expiry, relay traffic as keepalive.
- `online_test` (ctest, no game data): the real `InternetTransport` against an in-process server core over
  127.0.0.1 with one test clock: private room not listed, join by lower-case dashed code + password, datagrams
  relayed at once then **direct after the punch**, a direct path going silent → **relay**, punching blocked →
  relay after the window with 100 + 100 datagrams delivered, a started room refusing joiners, wrong password,
  "Online server not available" for both the transport and the list.
- Regions (`online_test`): three in-process servers as US / EU (+30 ms) / AS (+80 ms) plus a full one and a
  missing one: pings in order, the automatic choice skips the full region, the merged list sorted by ping with
  regions, `AS-` codes resolved to the AS server, unknown regions refused, invite links with / without
  `?server=`, a relayed exchange through AS with a measured round trip ≥ 160 ms. `mp_online`'s `regions` case:
  three server processes, the host picks US automatically, then a 2000-tick private game hosted on AS and joined
  by its `AS-` code, both peers non-punchable: same hashes, only the AS server relayed.
- `mp_online` (ctest when the game data is there; `tools/mp/online_test.py`, ~65 s): starts `opend2k-server`,
  then headless games through it: (1) **private room + password, punching blocked, 2000 ticks through the
  relay**: same final hash on both, `path=relay`, the server's relay counter grew; (2) **public room joined by
  invite link, punching allowed**: `path=direct`, same hash; (3) wrong password, unknown code and a missing
  server refused with readable errors; the server log contains no IP address. `--external-server HOST:PORT`
  runs the same against a running server (the Docker container; the VPS after deployment).
- The mesh: server_test `testMesh` (JoinState peers + the old format, joiner-to-joiner relay, host leave in a lobby vs a
  started game, a silent host); game_test `testOnlineMesh` (three real transports against an in-process server, one
  relay-only, the host leaves at tick 900, the joiners finish 2400 ticks with equal hashes through the relay); the
  `mesh` case of `mp_online` (three processes on 4PLAY1, joiner 2 `--mp-no-punch`, the host `--mp-leave`s at a third:
  the joiners agree, joiner 2 `path=relay`).
- Docker (done locally 2026-11-27): image built from `server/deploy/Dockerfile` (its build runs `server_test`),
  container healthy, `online_test.py --external-server 127.0.0.1:47220` passed all cases (direct via the LAN
  candidates through Docker Desktop's NAT).

## 8. Resources (measured)

- `opend2k-server` binary ~170 KB; idle RSS ~1.5 MB (macOS, Release); container memory 0.8 MB idle.
- Load test (50 rooms, 100 players, every player relaying 60 datagrams/s of 150 bytes = 6000 datagrams/s,
  ~0.9 MB/s): RSS 1.7 MB (≈ 2–4 KB per room), CPU ~6 % of one Apple-silicon core; expect ~10–20 % of a small VPS
  vCPU for that load. Rooms that punch through cost only their keepalives (~0.5 datagram/s per player).
- A real 2-player game at GameSpeed 100 (60 ticks/s): up to 60 datagrams/s per direction of ~40–150 bytes,
  ~2–5 KB/s per player when relayed; an 8-player game fully relayed ~100–200 KB/s. A €4–6 VPS (1 vCPU, 1–2 GB,
  1+ TB traffic) carries hundreds of simultaneous games; traffic, not CPU or RAM, is the limit if many games
  need the relay (a relayed 2-player hour ≈ 30–40 MB).

## 9. Later

IPv6 (the socket and the protocol are IPv4; a v6 candidate list would help mobile networks), the OS URL handler
for `opend2k://`, an https invite page, the Graphics: Original front end's network pages, reconnecting after a
drop, a second server region.

## Stats (aggregate counters, 0.0.4)

Each region server counts games for the website's stats table (`server/src/stats.*`; no per-player records at all):
players online now, lobbies open, games running; games started today / this week (UTC day, ISO week) / all time; per
mode (versus, co-op skirmish, co-op campaign), per map (top 10), co-op missions (top 10), house picks (Atreides /
Harkonnen / Ordos / other) and the average game length (start to the room closing; games under 30 s ignored).
A game counts when its room leaves the lobby (the host's registration clears `kRoomOpen`). The host's registration has
an optional tail (the humans' houses); the protocol version and `kMpProtocol` are unchanged: old clients still play
and are counted, without houses; old servers ignore the tail. Counters live in `stats_file` (JSON, written atomically
every minute and on shutdown; the systemd unit sets `/var/lib/opend2k-server/stats.json`). They are appended to the
status reply (`--query`) as `games_total=`, `games_today=`, `top_map_N=COUNT:NAME`, ... and the website sums the regions.

## In-lobby file transfers over the relay (0.0.5, `kMpProtocol` 7)
The lobby's community-content transfer (docs/multiplayer.md section 14) uses the same room links: its datagrams
(XferRequest / Offer / Chunk / Ack / Cancel / Done) are opaque to the server, which relays them like any other game
datagram and stores nothing. A relayed peer (`Transport::relayed`) gets 24 KB/s and 16 chunks in flight, well inside the
per-link relay budget (`relay_kbps = 48`, `relay_packets_per_s = 120`); `kRendezvousVersion` is unchanged.
