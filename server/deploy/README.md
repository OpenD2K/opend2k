# Running the OpenD2K online server

`opend2k-server` gives the game its Internet tab: the public game list, private rooms joined by a
6-letter code or an invite link (optional password), NAT punch-through so most games go player to
player, and a UDP relay for the rest. Design, privacy and limits: [docs/online-play.md](../../docs/online-play.md).

Nothing here runs by itself: you run each step.

## Going live: three regions (about 15 minutes each)

The game knows three regions out of the box (`net::defaultRegions()` in `src/net/online_regions.cpp`):

| region | id | DNS name (built-in) | where to rent |
|---|---|---|---|
| America | `US` | `us.play.opend2k.com` | a US data centre (e.g. Ashburn / New York / Chicago) |
| Europe | `EU` | `eu.play.opend2k.com` | Germany (Falkenstein / Nuremberg / Frankfurt) |
| Asia | `AS` | `asia.play.opend2k.com` | Korea (Seoul) or Japan (Tokyo) |

Each server is the same program with its own `region`; they do not talk to each other. Players ping all
three, host on the nearest (or the one they pick), and see the public games of every region in one list.
Room codes carry the region (`EU-K7QZ3M`), so a code or invite link finds the right server.

For each region:
1. **Rent a small VPS** with Debian 12 (or Ubuntu 22.04 / 24.04): 1 vCPU, 1 GB RAM, a public IPv4 address and
   1 TB+ monthly traffic is plenty (€4-6/month). Add your SSH key when creating it. Note its IP, e.g. `203.0.113.10`.
2. **Point its DNS name at it**: an `A` record `eu.play` → `203.0.113.10` (and `us.play`, `asia.play` for the
   others) at the registrar of the domain. Check with `dig +short eu.play.opend2k.com`.
3. **Install** - from the repository on your computer, one command:
   ```
   server/deploy/deploy.sh root@203.0.113.10 --region EU
   ```
   (a non-root user with sudo: add `--sudo`). It copies `server/` over SSH and runs `setup-debian.sh` there:
   installs the compiler, builds and unit-tests the server, creates the `opend2k` system user, installs
   `/usr/local/bin/opend2k-server`, `/etc/opend2k-server.conf` (with `region = EU`) and the systemd service,
   opens the firewall (ufw: SSH stays allowed, UDP 47200 opened), starts it and prints its status. Running it
   again updates the server (the config file is kept; `--region` still sets the region in it). If the provider
   has a firewall in its web panel, allow **UDP 47200** inbound there too.
4. **Check from your computer**:
   ```
   build/server/opend2k-server --query eu.play.opend2k.com          # status=ok, region=EU, counters
   python3 tools/mp/online_test.py build/d2k --server-exe build/server/opend2k-server \
       --external-server eu.play.opend2k.com:47200 --cases relay,punch,refusals
   ```
   The second plays two short games through the real server (relay and punch-through) from this machine.

Then: Multiplayer → Internet in the game shows the three regions with their ping. With only some regions up,
the others show "offline" and everything works with the rest.

## Other names or more regions

The built-in list is `net::defaultRegions()` (`src/net/online_regions.cpp`): change it for a release. Until
then players can type a list into the Internet tab's *Servers* field, or start the game with
`--server "US=us.example.org:47200,EU=eu.example.org,AS=203.0.113.30"` (an entry without `ID=` learns its
region from the server). Invite links name the server only when it is not in the player's list
(`opend2k://join/EU-K7QZ3M?server=host:port`).

## Day to day

| what | command (on the VPS) |
|---|---|
| status / counters | `opend2k-server --query 127.0.0.1` |
| log (codes and counts, no IPs) | `journalctl -u opend2k-server -f` |
| restart / stop | `systemctl restart opend2k-server` / `systemctl stop opend2k-server` |
| settings | edit `/etc/opend2k-server.conf`, then restart |
| update | run `deploy.sh` again from your computer |
| remove | `systemctl disable --now opend2k-server; rm /etc/systemd/system/opend2k-server.service /usr/local/bin/opend2k-server /etc/opend2k-server.conf; userdel opend2k` |

Every 10 minutes the log gets one line: rooms, players, relay KB/s, dropped and rate-limited packets.
journald keeps that log on disk; it has no IP addresses unless you set `log_ips = true`.

## Docker instead of systemd

```
docker build -f server/deploy/Dockerfile -t opend2k-server server
docker run -d --name opend2k-server --restart unless-stopped -p 47200:47200/udp opend2k-server --set region=EU
docker exec opend2k-server opend2k-server --query 127.0.0.1:47200
```
The image is Debian slim with the one binary (the build stage runs the unit tests); it runs as `nobody` and
has a health check. Own settings: `-v /path/opend2k-server.conf:/etc/opend2k-server.conf:ro`. On Linux,
`--network host` avoids Docker's NAT (slightly less latency on relayed games).

## Resources

Per region server, measured (docs/online-play.md "Resources"): ~1.5 MB of memory idle, ~2-4 KB per room; 50 games entirely on
the relay (100 players, 6000 packets/s) used ~6 % of one fast core. Games that punch through cost the server
almost nothing (two small keepalives per player every 2 s). If many games need the relay, the monthly traffic
is the limit: a relayed 2-player game uses about 30-40 MB per hour. `relay_total_kbps` caps it.
