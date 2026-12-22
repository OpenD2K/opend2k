// "Receive files over Wi-Fi" server (platform/wifi_receive.hpp, docs/wifi-receive.md).

#include "platform/wifi_receive.hpp"
#include "formats/subtitles.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
using SocketHandle = SOCKET;
static constexpr SocketHandle kNoSocket = INVALID_SOCKET;
static void closeSocket(SocketHandle s) { closesocket(s); }
static constexpr int kSendFlags = 0;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
using SocketHandle = int;
static constexpr SocketHandle kNoSocket = -1;
static void closeSocket(SocketHandle s) { close(s); }
#ifdef MSG_NOSIGNAL
static constexpr int kSendFlags = MSG_NOSIGNAL;
#else
static constexpr int kSendFlags = 0;  // Apple: SO_NOSIGPIPE on the socket
#endif
#endif

// After <winsock2.h>: safe_fs.hpp brings <windows.h>, which would otherwise pull in the old winsock.h.
#include "platform/safe_fs.hpp"
#include "platform/wifi_send.hpp"

namespace d2k::platform::wifi {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
bool startNetworking() {
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
}
#else
bool startNetworking() { return true; }
#endif

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }

bool equalsNoCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (lowerAscii(a[i]) != lowerAscii(b[i])) return false;
    return true;
}

bool startsWith(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(0, p.size()) == p; }

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

bool parseUint(std::string_view s, std::uint64_t& v) {
    s = trim(s);
    if (s.empty() || s.size() > 19) return false;
    v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + std::uint64_t(c - '0');
    }
    return true;
}

std::string htmlEscape(std::string_view s) {
    std::string o;
    for (char c : s) {
        switch (c) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        default: o += c;
        }
    }
    return o;
}

void replaceAll(std::string& s, std::string_view what, std::string_view with) {
    for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + with.size())) s.replace(at, what.size(), with);
}

// The ip's first octets as a number.
bool ipv4(const std::string& ip, unsigned& a, unsigned& b) {
    unsigned x[4] = {};
    if (std::sscanf(ip.c_str(), "%u.%u.%u.%u", &x[0], &x[1], &x[2], &x[3]) != 4) return false;
    a = x[0];
    b = x[1];
    return a < 256 && b < 256;
}

}  // namespace

// ---------------------------------------------------------------- pure helpers

std::string HttpRequest::header(std::string_view name) const {
    for (const auto& [k, v] : headers)
        if (equalsNoCase(k, name)) return v;
    return {};
}

bool parseRequestHead(std::string_view head, HttpRequest& out) {
    out = HttpRequest{};
    std::size_t eol = head.find('\n');
    std::string_view line = trim(head.substr(0, eol));
    const std::size_t s1 = line.find(' ');
    if (s1 == std::string_view::npos || s1 == 0) return false;
    const std::size_t s2 = line.find(' ', s1 + 1);
    if (s2 == std::string_view::npos || s2 == s1 + 1) return false;
    out.method = std::string(line.substr(0, s1));
    out.target = std::string(line.substr(s1 + 1, s2 - s1 - 1));
    out.version = std::string(trim(line.substr(s2 + 1)));
    if (out.version != "HTTP/1.1" && out.version != "HTTP/1.0") return false;
    for (char c : out.method)
        if (c < 'A' || c > 'Z') return false;
    if (out.target.empty() || out.target[0] != '/') return false;
    while (eol != std::string_view::npos) {
        const std::size_t start = eol + 1;
        eol = head.find('\n', start);
        std::string_view h = trim(head.substr(start, eol == std::string_view::npos ? std::string_view::npos : eol - start));
        if (h.empty()) continue;
        const std::size_t colon = h.find(':');
        if (colon == std::string_view::npos || colon == 0) return false;
        out.headers.emplace_back(std::string(trim(h.substr(0, colon))), std::string(trim(h.substr(colon + 1))));
        if (out.headers.size() > 64) return false;
    }
    return true;
}

std::string makeToken(std::size_t n) {
    static constexpr char kChars[] = "abcdefghjkmnpqrstuvwxyz23456789";  // 31 characters: no 0/o, 1/l/i
    constexpr unsigned kCount = sizeof kChars - 1;
    std::random_device rd;  // the OS CSPRNG (arc4random / /dev/urandom / rand_s)
    std::string t;
    while (t.size() < n) {
        const unsigned v = rd();
        // Rejection sampling: no modulo bias.
        if (v >= (0xFFFFFFFFu / kCount) * kCount) continue;
        t += kChars[v % kCount];
    }
    return t;
}

bool matchToken(std::string_view target, std::string_view token, std::string& rest, std::string& query) {
    rest.clear();
    query.clear();
    if (token.empty()) return false;
    if (const std::size_t q = target.find('?'); q != std::string_view::npos) {
        query = std::string(target.substr(q + 1));
        target = target.substr(0, q);
    }
    if (!startsWith(target, "/t/")) return false;
    std::string_view t = target.substr(3);
    const std::size_t slash = t.find('/');
    const std::string_view got = t.substr(0, slash);
    // Constant time over the token's length.
    unsigned diff = unsigned(got.size() ^ token.size());
    for (std::size_t i = 0; i < token.size(); ++i) diff |= unsigned(char(i < got.size() ? got[i] : 0) ^ token[i]);
    if (diff != 0) return false;
    if (slash != std::string_view::npos) rest = std::string(t.substr(slash + 1));
    return true;
}

bool urlDecode(std::string_view in, std::string& out) {
    out.clear();
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        c = lowerAscii(c);
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') out += ' ';
        else if (in[i] == '%') {
            if (i + 2 >= in.size()) return false;
            const int h = hex(in[i + 1]), l = hex(in[i + 2]);
            if (h < 0 || l < 0) return false;
            out += char(h * 16 + l);
            i += 2;
        } else out += in[i];
    }
    return true;
}

std::string queryValue(std::string_view query, std::string_view key) {
    while (!query.empty()) {
        const std::size_t amp = query.find('&');
        const std::string_view part = query.substr(0, amp);
        const std::size_t eq = part.find('=');
        if (part.substr(0, eq) == key) {
            std::string v;
            if (eq == std::string_view::npos || !urlDecode(part.substr(eq + 1), v)) return {};
            return v;
        }
        if (amp == std::string_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return {};
}

FileKind kindOf(std::string_view name) {
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos) return FileKind::None;
    const std::string_view ext = name.substr(dot + 1);
    if (equalsNoCase(ext, "exe")) return FileKind::Installer;
    if (equalsNoCase(ext, "iso")) return FileKind::CdImage;
    if (equalsNoCase(ext, "cue")) return FileKind::CueSheet;
    if (equalsNoCase(ext, "bin")) return FileKind::DiscBin;
    if (equalsNoCase(ext, "vqa")) return FileKind::Movie;
    if (equalsNoCase(ext, "srt")) return FileKind::Subtitle;
    if (equalsNoCase(ext, "sav")) return FileKind::Save;
    return FileKind::None;
}

bool isDataFileExtension(std::string_view name) {
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0) return false;
    const std::string_view ext = name.substr(dot + 1);
    for (const char* e : {"r16", "r8", "bin", "map", "mis", "aud", "uib", "uil", "tga", "bmp", "ini", "fnt", "pal", "fpl", "rs", "res", "vqa"})
        if (equalsNoCase(ext, e)) return true;
    return false;
}

std::string sanitizeDataPath(std::string_view raw) {
    std::string out;
    int parts = 0;
    while (true) {
        const std::size_t sep = raw.find_first_of("/\\");
        const std::string_view part = raw.substr(0, sep);
        if (part.empty() || part == "." || part == ".." || part.front() == '.' || part.size() > 120 || ++parts > 4) return {};
        for (char c : part) {
            const unsigned char u = static_cast<unsigned char>(c);
            const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || c == ' ' || c == '.' ||
                            c == '_' || c == '-' || c == '(' || c == ')' || c == '+';
            if (!ok) return {};
        }
        if (part.back() == ' ' || part.back() == '.') return {};  // Windows drops them: two names for one file
        std::string stem(part.substr(0, part.find('.')));
        for (char& c : stem) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (const char* dev : {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3"})
            if (stem == dev) return {};
        if (!out.empty()) out += '/';
        out += part;
        if (sep == std::string_view::npos) break;
        raw.remove_prefix(sep + 1);
    }
    return isDataFileExtension(out.substr(out.rfind('/') == std::string::npos ? 0 : out.rfind('/') + 1)) ? out : std::string();
}

const char* kindName(FileKind k) {
    switch (k) {
    case FileKind::Installer: return "installer";
    case FileKind::CdImage: return "cd-image";
    case FileKind::CueSheet: return "cue";
    case FileKind::DiscBin: return "bin";
    case FileKind::Movie: return "movie";
    case FileKind::Subtitle: return "subtitle";
    case FileKind::Save: return "save";
    case FileKind::DataFolder: return "data-folder";
    case FileKind::None: break;
    }
    return "none";
}

std::string sanitizeFileName(std::string_view raw) {
    if (const std::size_t at = raw.find_last_of("/\\"); at != std::string_view::npos) raw = raw.substr(at + 1);
    std::string o;
    for (char c : raw) {
        const unsigned char u = static_cast<unsigned char>(c);
        const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || c == ' ' || c == '.' ||
                        c == '_' || c == '-' || c == '(' || c == ')' || c == '+';
        o += ok ? c : '_';
    }
    while (!o.empty() && (o.front() == '.' || o.front() == ' ')) o.erase(o.begin());
    while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back();
    if (o.size() > 120) {  // keep the extension
        const std::size_t dot = o.rfind('.');
        const std::string ext = dot != std::string::npos && o.size() - dot <= 8 ? o.substr(dot) : std::string();
        o = o.substr(0, 120 - ext.size()) + ext;
    }
    const std::size_t dot = o.rfind('.');
    if (o.empty() || dot == 0 || dot == std::string::npos || dot + 1 == o.size()) return {};  // no stem or no extension
    // Windows device names (CON, NUL, COM1...) as the stem.
    std::string stem = o.substr(0, std::min(dot, o.size()));
    for (char& c : stem) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const char* dev : {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3"})
        if (stem == dev) return "_" + o;
    return o;
}

std::string pickLanAddress(const std::vector<LocalAddress>& addrs) {
    static const char* const kBadPrefixes[] = {"utun", "tun", "tap", "ppp", "ipsec", "gif", "stf", "bridge", "vmnet", "vboxnet",
                                               "docker", "veth", "virbr", "awdl", "llw", "anpi", "rmnet", "ccmni", "pdp_ip",
                                               "wg", "zt", "tailscale", "br-", "lo", "vEthernet", "VirtualBox", "VMware",
                                               "Hyper-V", "Bluetooth", "radio", "clat", "dummy", "p2p"};
    static const char* const kGoodPrefixes[] = {"en", "wlan", "wl", "eth", "wifi", "Wi-Fi", "Ethernet", "WLAN"};
    int best = 0;
    std::string pick;
    for (const LocalAddress& a : addrs) {
        unsigned o1 = 0, o2 = 0;
        if (!ipv4(a.ip, o1, o2)) continue;
        if (o1 == 127 || o1 == 0 || (o1 == 169 && o2 == 254) || o1 >= 224) continue;
        bool bad = false;
        for (const char* p : kBadPrefixes) bad = bad || startsWith(a.ifName, p);
        if (bad) continue;
        int score = 0;
        if (o1 == 192 && o2 == 168) score = 30;
        else if (o1 == 10 || (o1 == 172 && o2 >= 16 && o2 <= 31)) score = 20;
        else if (o1 == 100 && o2 >= 64 && o2 <= 127) score = 1;  // carrier-grade NAT / Tailscale
        else score = 5;                                          // a public address on the LAN interface
        for (const char* p : kGoodPrefixes)
            if (startsWith(a.ifName, p)) {
                score += 10;
                break;
            }
        if (a.wireless) score += 2;
        if (score > best && score >= 5) {
            best = score;
            pick = a.ip;
        }
    }
    return pick;
}

std::vector<LocalAddress> localAddresses() {
    std::vector<LocalAddress> out;
#ifdef _WIN32
    if (!startNetworking()) return out;
    ULONG size = 16384;
    std::vector<std::uint8_t> buf(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    if (r == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    }
    if (r != NO_ERROR) return out;
    for (auto* a = list; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        // Wi-Fi / Ethernet adapters only (no VPN / tunnel / PPP types).
        if (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211) continue;
        std::string name;
        if (a->FriendlyName) {
            const int n = WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nullptr, 0, nullptr, nullptr);
            if (n > 1) {
                name.resize(std::size_t(n - 1));
                WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, name.data(), n, nullptr, nullptr);
            }
        }
        if (a->Description) {  // "Hyper-V Virtual Ethernet Adapter", "VirtualBox Host-Only ...", "TAP-Windows ..."
            const std::wstring d = a->Description;
            if (d.find(L"Virtual") != std::wstring::npos || d.find(L"VPN") != std::wstring::npos || d.find(L"TAP-") != std::wstring::npos)
                continue;
        }
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* sa = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            char ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip);
            out.push_back({name.empty() ? std::string(a->IfType == IF_TYPE_IEEE80211 ? "Wi-Fi" : "Ethernet") : name, ip,
                           a->IfType == IF_TYPE_IEEE80211});
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return out;
    for (ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
        if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
        const auto* sa = reinterpret_cast<const sockaddr_in*>(a->ifa_addr);
        char ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip);
        const std::string name = a->ifa_name ? a->ifa_name : "";
        out.push_back({name, ip, startsWith(name, "wlan") || startsWith(name, "wl")});
    }
    freeifaddrs(list);
#endif
    return out;
}

std::string jsonEscape(std::string_view s) {
    std::string o;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        case '<': o += "\\u003c"; break;  // never "</script>" inside the page
        case '>': o += "\\u003e"; break;
        case '&': o += "\\u0026"; break;
        default:
            if (u < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", u);
                o += b;
            } else o += c;
        }
    }
    return o;
}

const char* stateName(Status::State s) {
    switch (s) {
    case Status::Waiting: return "waiting";
    case Status::Receiving: return "receiving";
    case Status::Received: return "received";
    case Status::Unpacking: return "unpacking";
    case Status::Done: return "done";
    case Status::Error: return "error";
    }
    return "waiting";
}

// ---------------------------------------------------------------- the page

namespace {

// The page: one self-contained HTML document (no external resources), the strings filled in at request time.
// Raw string pieces stay well under 16 KB each (MSVC C2026; tools/check_msvc_literals.py).
const char* const kPageHead = R"HTML(<!doctype html>
<html lang="@LANG@"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="referrer" content="no-referrer">
<title>@TITLE@</title>
<style>
:root{--bg:#1b120b;--panel:#2a1c12;--edge:#966634;--text:#eee0c4;--dim:#b09c7c;--accent:#f0b454;--bad:#f06e5a;--ok:#96dc78}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);background-image:radial-gradient(circle at 50% 0,#3a2614 0,var(--bg) 70%);color:var(--text);
font:16px/1.45 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;min-height:100vh}
main{max-width:640px;margin:0 auto;padding:20px 16px 40px}
h1{font-size:24px;color:#ffd68c;margin:8px 0 12px;letter-spacing:.5px}
h2{font-size:18px;color:#ffd68c;margin:0 0 8px}
p{margin:0 0 10px}
.dim{color:var(--dim);font-size:14px}
.card{background:var(--panel);border:1px solid var(--edge);border-radius:10px;padding:16px;margin:14px 0;box-shadow:0 4px 18px #0008}
.pick{display:block;position:relative;border:2px dashed var(--edge);border-radius:10px;padding:22px 12px;text-align:center;
cursor:pointer;font-weight:600;color:var(--accent)}
.pick input{position:absolute;inset:0;opacity:0;cursor:pointer;width:100%}
#names{margin-top:8px;font-size:14px;color:var(--dim);word-break:break-all}
button{width:100%;margin-top:12px;min-height:48px;border-radius:8px;border:1px solid #c8913f;background:linear-gradient(#b87a2c,#7a4c18);
color:#fff3dc;font-size:17px;font-weight:700;cursor:pointer}
button:disabled{opacity:.45;cursor:default}
.bar{height:14px;background:#0009;border:1px solid var(--edge);border-radius:7px;overflow:hidden;margin:12px 0 6px}
.bar i{display:block;height:100%;width:0;background:linear-gradient(90deg,#c8913f,var(--accent));transition:width .2s}
#line{min-height:22px;font-size:15px}
ul{list-style:none;padding:0;margin:8px 0 0}
li{padding:6px 0;border-top:1px solid #96663444;font-size:15px;word-break:break-word}
li.err{color:var(--bad)}li.ok{color:var(--ok)}
a{color:var(--accent);font-weight:600}
.save{display:flex;justify-content:space-between;gap:10px;align-items:center}
.save span{flex:1;min-width:0;overflow-wrap:anywhere}
.save a{white-space:nowrap;padding:8px 12px;border:1px solid var(--edge);border-radius:6px;text-decoration:none}
</style></head><body><main>
)HTML";

const char* const kPageBody = R"HTML(<h1>@TITLE@</h1>
<p>@INTRO@</p>
<p class="dim">@ACCEPTED@</p>
<div class="card">
<label class="pick">@CHOOSE@<input id="f" type="file" multiple></label>
<div id="names"></div>
<button id="go" disabled>@SEND@</button>
<div class="bar"><i id="bar"></i></div>
<div id="line"></div>
<ul id="log"></ul>
</div>
<div class="card"><h2>@SAVES@</h2><p class="dim">@SAVESNOTE@</p><ul id="saves"></ul></div>
<p class="dim">@KEEPOPEN@</p>
</main>
)HTML";

const char* const kPageScript = R"HTML(<script>
"use strict";
const T=@STRINGS@,MAX=@MAX@,EXT=["exe","iso","cue","bin","vqa","sav","srt"];
const $=i=>document.getElementById(i),sleep=ms=>new Promise(r=>setTimeout(r,ms));
const fmt=(s,a)=>s.replace("%s",a);
let busy=false;
function bar(f){$("bar").style.width=Math.max(0,Math.min(1,f))*100+"%"}
function line(t){$("line").textContent=t}
function log(t,cls){const li=document.createElement("li");li.textContent=t;if(cls)li.className=cls;$("log").prepend(li)}
function ext(n){const i=n.lastIndexOf(".");return i<0?"":n.slice(i+1).toLowerCase()}
$("f").addEventListener("change",()=>{const fs=[...$("f").files];$("names").textContent=fs.map(f=>f.name).join(", ");$("go").disabled=busy||!fs.length});
$("go").addEventListener("click",async()=>{
 const fs=[...$("f").files].sort((a,b)=>(ext(a.name)==="bin")-(ext(b.name)==="bin"));
 if(!fs.length||busy)return;busy=true;$("go").disabled=true;
 for(const f of fs){if(!await sendOne(f))break}
 busy=false;$("go").disabled=false;line("");loadSaves();
});
function sendOne(f){return new Promise(res=>{
 if(!EXT.includes(ext(f.name))){log(fmt(T.notAccepted,f.name),"err");return res(true)}
 if(f.size>MAX){log(f.name+": "+T.tooLarge,"err");return res(true)}
 const x=new XMLHttpRequest();
 x.open("PUT","upload?name="+encodeURIComponent(f.name));
 bar(0);line(fmt(T.sending,f.name));
 x.upload.onprogress=e=>{if(e.lengthComputable){bar(e.loaded/e.total);line(fmt(T.sending,f.name)+"  "+Math.floor(e.loaded*100/e.total)+"%")}};
 x.onload=()=>{let j={};try{j=JSON.parse(x.responseText)}catch(e){}
  if(x.status===200)waitDevice(j.id,f.name).then(res);
  else if(x.status===404){log(T.expired,"err");res(false)}
  else{log(f.name+": "+(j.message||T.lost),"err");res(x.status===415||x.status===413)}};
 x.onerror=()=>{log(f.name+": "+T.lost,"err");res(false)};
 x.send(f);
})}
async function waitDevice(id,name){
 line(T.waitingDevice);bar(0);
 for(let miss=0;;){
  await sleep(600);let s;
  try{const r=await fetch("status",{cache:"no-store"});if(r.status===404){log(T.expired,"err");return false}s=await r.json();miss=0}
  catch(e){if(++miss>20){log(name+": "+T.lost,"err");return false}continue}
  if(s.id!==id)continue;
  if(s.state==="unpacking"){bar(s.pct/100);line(T.waitingDevice+"  "+s.pct+"%")}
  if(s.state==="done"){bar(1);log(name+": "+(s.msg||T.done),"ok");return true}
  if(s.state==="error"){log(name+": "+s.msg,"err");return false}
 }
}
async function loadSaves(){
 try{const r=await fetch("saves",{cache:"no-store"});if(!r.ok)return;const l=await r.json();const u=$("saves");u.textContent="";
  if(!l.length){const li=document.createElement("li");li.className="dim";li.textContent=T.noSaves;u.append(li);return}
  for(const s of l){const li=document.createElement("li");li.className="save";const sp=document.createElement("span");sp.textContent=s.label;
   const a=document.createElement("a");a.href="save/"+encodeURIComponent(s.name);a.download=s.name;a.textContent=s.name;li.append(sp,a);u.append(li)}
 }catch(e){}
}
loadSaves();
</script></body></html>
)HTML";

}  // namespace

std::string pageHtml(const PageText& t, std::uint64_t maxBytes) {
    std::string html = std::string(kPageHead) + kPageBody + kPageScript;
    std::string strings = "{";
    const std::pair<const char*, const std::string*> js[] = {
        {"sending", &t.sending},   {"waitingDevice", &t.waitingDevice}, {"done", &t.done},       {"notAccepted", &t.notAccepted},
        {"tooLarge", &t.tooLarge}, {"expired", &t.expired},             {"lost", &t.lost},       {"noSaves", &t.noSaves}};
    for (const auto& [k, v] : js) strings += std::string(strings.size() > 1 ? "," : "") + "\"" + k + "\":\"" + jsonEscape(*v) + "\"";
    strings += "}";
    replaceAll(html, "@STRINGS@", strings);
    replaceAll(html, "@MAX@", std::to_string(maxBytes));
    replaceAll(html, "@LANG@", htmlEscape(t.lang));
    replaceAll(html, "@TITLE@", htmlEscape(t.title));
    replaceAll(html, "@INTRO@", htmlEscape(t.intro));
    replaceAll(html, "@ACCEPTED@", htmlEscape(t.accepted));
    replaceAll(html, "@CHOOSE@", htmlEscape(t.choose));
    replaceAll(html, "@SEND@", htmlEscape(t.send));
    replaceAll(html, "@SAVESNOTE@", htmlEscape(t.savesNote));
    replaceAll(html, "@SAVES@", htmlEscape(t.saves));
    replaceAll(html, "@KEEPOPEN@", htmlEscape(t.keepOpen));
    return html;
}

// ---------------------------------------------------------------- the server

struct Server::Impl {
    SocketHandle listen = kNoSocket;
};

namespace {

void setTimeouts(SocketHandle s, int ms) {
#ifdef _WIN32
    DWORD t = DWORD(ms);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
#else
    timeval t{ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
#endif
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

bool sendAll(SocketHandle s, const char* data, std::size_t n, const std::atomic<bool>& stop) {
    int stalls = 0;
    while (n > 0) {
        const int chunk = int(std::min<std::size_t>(n, 1 << 16));
        const auto sent = ::send(s, data, chunk, kSendFlags);
        if (sent <= 0) {
            // A timeout (1 s): retry for a while, unless the server stops.
            if (stop || ++stalls > 30) return false;
#ifdef _WIN32
            if (WSAGetLastError() != WSAETIMEDOUT && WSAGetLastError() != WSAEWOULDBLOCK) return false;
#else
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
#endif
            continue;
        }
        stalls = 0;
        data += sent;
        n -= std::size_t(sent);
    }
    return true;
}

// recv with the socket's 1 s timeout: >0 bytes, 0 closed, -1 error, -2 timeout.
int recvSome(SocketHandle s, char* buf, int n) {
    const auto got = ::recv(s, buf, n, 0);
    if (got > 0) return int(got);
    if (got == 0) return 0;
#ifdef _WIN32
    const int e = WSAGetLastError();
    return (e == WSAETIMEDOUT || e == WSAEWOULDBLOCK) ? -2 : -1;
#else
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? -2 : -1;
#endif
}

const char* reason(int code) {
    switch (code) {
    case 100: return "Continue";
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 415: return "Unsupported Media Type";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    case 507: return "Insufficient Storage";
    }
    return "Error";
}

std::string responseHead(int code, const std::string& type, std::uint64_t length, const std::string& extra = {}) {
    return "HTTP/1.1 " + std::to_string(code) + " " + reason(code) + "\r\nContent-Type: " + type +
           "\r\nContent-Length: " + std::to_string(length) +
           "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n" +
           extra + "\r\n";
}

}  // namespace

Server::Server() : impl_(std::make_unique<Impl>()) {}

Server::~Server() { stop(); }

std::string Server::url(const std::string& ip) const {
    return "http://" + ip + ":" + std::to_string(port_) + "/t/" + cfg_.token + "/";
}

bool Server::start(const Config& cfg, std::string& error) {
    stop();
    cfg_ = cfg;
    discDir_.clear();
    if (cfg_.token.empty()) cfg_.token = makeToken();
    if (!startNetworking()) {
        error = "network start-up failed (WSAStartup)";
        return false;
    }
    std::error_code ec;
    fs::create_directories(safefs::u8(cfg_.receivedDir), ec);
    if (!fs::is_directory(safefs::u8(cfg_.receivedDir), ec)) {
        error = "cannot create " + cfg_.receivedDir;
        return false;
    }
    // Half-received files of an earlier page (the app was closed during an upload).
    for (fs::directory_iterator it(safefs::u8(cfg_.receivedDir), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".part") fs::remove(it->path(), ec);
    ec.clear();
    // A data folder half sent to an earlier page.
    if (!cfg_.dataStageDir.empty()) fs::remove_all(safefs::u8(cfg_.dataStageDir), ec);
    ec.clear();
    std::vector<std::uint16_t> ports = cfg_.ports;
    ports.push_back(0);  // any free port
    for (std::uint16_t p : ports) {
        SocketHandle s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kNoSocket) {
            error = "cannot create a socket";
            return false;
        }
#ifndef _WIN32
        int one = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);  // a port in TIME_WAIT from the last page
#endif
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(p);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        if (!cfg_.bindAddress.empty()) inet_pton(AF_INET, cfg_.bindAddress.c_str(), &a.sin_addr);
        if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0 && ::listen(s, 16) == 0) {
            sockaddr_in got{};
            socklen_t n = sizeof got;
            getsockname(s, reinterpret_cast<sockaddr*>(&got), &n);
            port_ = ntohs(got.sin_port);
            impl_->listen = s;
            break;
        }
        closeSocket(s);
    }
    if (impl_->listen == kNoSocket) {
        error = "no free TCP port";
        return false;
    }
    {
        std::lock_guard lock(mutex_);
        status_ = Status{};
        queue_.clear();
        handling_ = uploading_ = false;
    }
    stop_ = false;
    running_ = true;
    acceptThread_ = std::thread([this] { acceptLoop(); });
    if (cfg_.log) cfg_.log("Wi-Fi receive: listening on port " + std::to_string(port_));
    return true;
}

void Server::stop() {
    if (!running_ && !acceptThread_.joinable()) return;
    stop_ = true;
    if (acceptThread_.joinable()) acceptThread_.join();
    std::vector<Worker> workers;
    {
        std::lock_guard lock(mutex_);
        workers.swap(workers_);
    }
    for (Worker& w : workers)
        if (w.thread.joinable()) w.thread.join();
    if (impl_->listen != kNoSocket) closeSocket(impl_->listen);
    impl_->listen = kNoSocket;
    running_ = false;
    // A half-received file is removed by its worker; finished ones stay for the main thread (or the next page).
    if (cfg_.log) cfg_.log("Wi-Fi receive: stopped after " + std::to_string(requests_.load()) + " requests");
}

void Server::acceptLoop() {
    while (!stop_) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(impl_->listen, &set);
        timeval tv{0, 200000};
        const int r = ::select(int(impl_->listen) + 1, &set, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        sockaddr_in from{};
        socklen_t n = sizeof from;
        SocketHandle c = ::accept(impl_->listen, reinterpret_cast<sockaddr*>(&from), &n);
        if (c == kNoSocket) continue;
        setTimeouts(c, 1000);
        if (active_ >= 8) {  // a flood: answer and close
            const std::string body = "busy";
            const std::string head = responseHead(503, "text/plain", body.size());
            sendAll(c, head.data(), head.size(), stop_);
            closeSocket(c);
            continue;
        }
        ++active_;
        auto done = std::make_shared<std::atomic<bool>>(false);
        std::lock_guard lock(mutex_);
        // Join the workers that have finished (a long upload keeps running beside them).
        for (auto it = workers_.begin(); it != workers_.end();) {
            if (it->done->load()) {
                if (it->thread.joinable()) it->thread.join();
                it = workers_.erase(it);
            } else ++it;
        }
        workers_.push_back({std::thread([this, c, done] {
                                serve(std::intptr_t(c));
                                closeSocket(c);
                                --active_;
                                *done = true;
                            }),
                            done});
    }
}

void Server::setPageText(const PageText& t) {
    std::lock_guard lock(mutex_);
    text_ = t;
}

void Server::setSaves(const std::vector<SaveFile>& s) {
    std::lock_guard lock(mutex_);
    saves_ = s;
}

Status Server::status() const {
    std::lock_guard lock(mutex_);
    return status_;
}

bool Server::busy() const {
    std::lock_guard lock(mutex_);
    return handling_ || uploading_;
}

bool Server::takeReceived(Received& out) {
    std::lock_guard lock(mutex_);
    if (queue_.empty()) return false;
    out = queue_.front();
    queue_.pop_front();
    return true;
}

void Server::setUnpacking(int id, float fraction) {
    std::lock_guard lock(mutex_);
    if (status_.id != id) return;
    status_.state = Status::Unpacking;
    status_.fraction = std::clamp(fraction, 0.f, 1.f);
}

void Server::setResult(int id, bool ok, const std::string& message) {
    std::lock_guard lock(mutex_);
    if (status_.id == id) {
        status_.state = ok ? Status::Done : Status::Error;
        status_.message = message;
        status_.fraction = ok ? 1.f : status_.fraction;
        ++status_.filesDone;
    }
    handling_ = !queue_.empty();
}

void Server::serve(std::intptr_t sockValue) {
    const SocketHandle s = SocketHandle(sockValue);
    ++requests_;
    // The head: up to 16 KB, within 15 s.
    std::string buf;
    std::size_t headEnd = std::string::npos;
    char tmp[4096];
    for (int waited = 0; headEnd == std::string::npos;) {
        if (stop_ || buf.size() > 16384) break;
        const int got = recvSome(s, tmp, sizeof tmp);
        if (got == -2) {
            if (++waited > 15) return;
            continue;
        }
        if (got <= 0) return;
        buf.append(tmp, std::size_t(got));
        headEnd = buf.find("\r\n\r\n");
    }
    auto reply = [&](int code, const std::string& type, const std::string& body, const std::string& extra = {}) {
        const std::string head = responseHead(code, type, body.size(), extra);
        sendAll(s, head.data(), head.size(), stop_);
        if (!body.empty()) sendAll(s, body.data(), body.size(), stop_);
    };
    auto replyJsonError = [&](int code, const char* errorCode, const std::string& message) {
        reply(code, "application/json; charset=utf-8",
              std::string("{\"ok\":false,\"error\":\"") + errorCode + "\",\"message\":\"" + jsonEscape(message) + "\"}");
    };
    if (headEnd == std::string::npos) {
        if (buf.size() > 16384) reply(431, "text/plain", "header too large");
        return;
    }
    HttpRequest req;
    if (!parseRequestHead(std::string_view(buf).substr(0, headEnd), req)) {
        reply(400, "text/plain", "bad request");
        return;
    }
    std::string rest, query;
    if (!matchToken(req.target, cfg_.token, rest, query)) {
        reply(404, "text/plain", "not found");
        return;
    }
    PageText text;
    {
        std::lock_guard lock(mutex_);
        text = text_;
    }
    if (req.method == "GET" || req.method == "HEAD") {
        const bool head = req.method == "HEAD";
        auto send = [&](const std::string& type, const std::string& body) {
            const std::string h = responseHead(200, type, body.size());
            sendAll(s, h.data(), h.size(), stop_);
            if (!head) sendAll(s, body.data(), body.size(), stop_);
        };
        if (rest.empty()) {
            send("text/html; charset=utf-8", pageHtml(text, cfg_.maxBytes));
            return;
        }
        if (rest == "status") {
            const Status st = status();
            int pct = 0;
            if (st.state == Status::Receiving && st.total) pct = int(st.got * 100 / st.total);
            else if (st.state == Status::Unpacking) pct = int(st.fraction * 100 + 0.5f);
            else if (st.state == Status::Done) pct = 100;
            send("application/json; charset=utf-8",
                 std::string("{\"state\":\"") + stateName(st.state) + "\",\"id\":" + std::to_string(st.id) + ",\"file\":\"" +
                     jsonEscape(st.file) + "\",\"pct\":" + std::to_string(pct) + ",\"msg\":\"" + jsonEscape(st.message) +
                     "\",\"done\":" + std::to_string(st.filesDone) + ",\"dataFiles\":" + std::to_string(st.dataFiles) + "}");
            return;
        }
        if (rest == "hello") {  // the in-app sender checks it talks to an OpenD2K receive page (wifi_send.hpp)
            send("application/json; charset=utf-8", std::string("{\"app\":\"OpenD2K\",\"proto\":") + std::to_string(kReceiveProtocol) +
                                                        ",\"data\":" + (cfg_.dataStageDir.empty() ? "false" : "true") +
                                                        ",\"maxBytes\":" + std::to_string(cfg_.maxBytes) + "}");
            return;
        }
        if (rest == "saves") {
            std::vector<SaveFile> saves;
            {
                std::lock_guard lock(mutex_);
                saves = saves_;
            }
            std::string j = "[";
            for (const SaveFile& f : saves)
                j += std::string(j.size() > 1 ? "," : "") + "{\"name\":\"" + jsonEscape(f.fileName) + "\",\"label\":\"" + jsonEscape(f.label) + "\"}";
            send("application/json; charset=utf-8", j + "]");
            return;
        }
        if (startsWith(rest, "save/")) {
            std::string name;
            if (!urlDecode(rest.substr(5), name)) name.clear();
            bool listed = false;
            {
                std::lock_guard lock(mutex_);
                for (const SaveFile& f : saves_) listed = listed || (!name.empty() && f.fileName == name);
            }
            // Only a listed slot file, by its exact name (never a path).
            if (!listed || name.find_first_of("/\\") != std::string::npos) {
                reply(404, "text/plain", "not found");
                return;
            }
            std::vector<std::uint8_t> bytes;
            if (!safefs::readAll(safefs::u8((fs::path(safefs::u8(cfg_.savesDir)) / name).string()), bytes, nullptr)) {
                reply(404, "text/plain", "not found");
                return;
            }
            const std::string h = responseHead(200, "application/octet-stream", bytes.size(),
                                               "Content-Disposition: attachment; filename=\"" + name + "\"\r\n");
            sendAll(s, h.data(), h.size(), stop_);
            if (!head) sendAll(s, reinterpret_cast<const char*>(bytes.data()), bytes.size(), stop_);
            if (cfg_.log) cfg_.log("Wi-Fi receive: sent save " + name);
            return;
        }
        if (rest == "favicon.ico") {
            reply(404, "text/plain", "");
            return;
        }
        reply(404, "text/plain", "not found");
        return;
    }
    if (req.method != "PUT" && req.method != "POST") {
        reply(405, "text/plain", "method not allowed", "Allow: GET, PUT, POST\r\n");
        return;
    }
    // The request body into `part` (the bytes that came with the head first); status_.got follows it.
    auto receiveBody = [&](const fs::path& part, std::uint64_t length, std::string& failure) {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) {
            failure = "cannot write " + safefs::toUtf8(part);
            return false;
        }
        std::uint64_t got = 0;
        const std::size_t extra = buf.size() - (headEnd + 4);
        if (extra) {
            const std::size_t use = std::size_t(std::min<std::uint64_t>(extra, length));
            out.write(buf.data() + headEnd + 4, std::streamsize(use));
            got += use;
        }
        std::vector<char> chunk(256 * 1024);
        int idle = 0;
        while (out && got < length && !stop_) {
            const int want = int(std::min<std::uint64_t>(chunk.size(), length - got));
            const int n = recvSome(s, chunk.data(), want);
            if (n == -2) {
                if (++idle > 30) break;  // 30 s without a byte
                continue;
            }
            if (n <= 0) break;
            idle = 0;
            out.write(chunk.data(), n);
            got += std::uint64_t(n);
            std::lock_guard lock(mutex_);
            status_.got = got;
        }
        out.close();
        if (!out.good()) failure = text.noSpace;
        return out.good() && got == length && !stop_;
    };
    auto readLength = [&](std::uint64_t& length) {
        if (!req.header("Transfer-Encoding").empty() || !parseUint(req.header("Content-Length"), length)) {
            replyJsonError(411, "length", text.lost);
            return false;
        }
        return true;
    };
    auto enoughSpace = [&](const std::string& dir, std::uint64_t length) {
        std::error_code ec;
        const fs::space_info sp = fs::space(safefs::u8(dir), ec);
        return ec || sp.available >= length + cfg_.spaceMargin;
    };

    // ---- data folder files from another OpenD2K (the in-app sender, wifi_send.hpp; docs/wifi-receive.md):
    //   POST data-begin           empty the staging folder
    //   PUT  data?path=<rel path> one file of the data folder, the raw bytes as the body (sanitizeDataPath)
    //   POST data-done            hand the folder to the main thread (checked, then used as the game data)
    if (rest == "data-begin" || rest == "data-done" || rest == "data") {
        if (cfg_.dataStageDir.empty()) {
            reply(404, "text/plain", "not found");
            return;
        }
        const fs::path stage = safefs::u8(cfg_.dataStageDir);
        const fs::path dataRoot = stage / "Dune 2000" / "data";
        if (rest == "data-begin") {
            {
                std::lock_guard lock(mutex_);
                if (uploading_ || handling_) {
                    replyJsonError(409, "busy", text.busy);
                    return;
                }
                uploading_ = true;
            }
            std::error_code ec;
            fs::remove_all(stage, ec);
            fs::create_directories(dataRoot, ec);
            {
                std::lock_guard lock(mutex_);
                uploading_ = false;
                status_.dataFiles = 0;
                status_.dataBytes = 0;
            }
            if (cfg_.log) cfg_.log("Wi-Fi receive: data folder started");
            reply(200, "application/json; charset=utf-8", ec ? "{\"ok\":false}" : "{\"ok\":true}");
            return;
        }
        if (rest == "data-done") {
            int id = 0, files = 0;
            {
                std::lock_guard lock(mutex_);
                if (uploading_ || handling_) {
                    id = -1;
                } else {
                    id = nextId_++;
                    files = status_.dataFiles;
                    handling_ = true;
                    status_.state = Status::Received;
                    status_.id = id;
                    status_.file = "Dune 2000/data";
                    status_.fraction = 0;
                    status_.message.clear();
                    Received r;
                    r.id = id;
                    r.path = safefs::toUtf8(stage);
                    r.fileName = "Dune 2000/data";
                    r.kind = FileKind::DataFolder;
                    r.bytes = status_.dataBytes;
                    queue_.push_back(r);
                }
            }
            if (id < 0) {
                replyJsonError(409, "busy", text.busy);
                return;
            }
            if (cfg_.log) cfg_.log("Wi-Fi receive: data folder complete (" + std::to_string(files) + " files)");
            reply(200, "application/json; charset=utf-8", "{\"ok\":true,\"id\":" + std::to_string(id) + "}");
            return;
        }
        if (req.method != "PUT") {
            reply(405, "text/plain", "method not allowed", "Allow: PUT\r\n");
            return;
        }
        const std::string rawPath = queryValue(query, "path");
        const std::string rel = sanitizeDataPath(rawPath);
        if (rel.empty()) {
            std::string m = text.notAccepted;
            if (const auto at = m.find("%s"); at != std::string::npos) m.replace(at, 2, rawPath.substr(0, 200));
            replyJsonError(415, "type", m);
            return;
        }
        std::uint64_t length = 0;
        if (!readLength(length)) return;
        if (length > kMaxDataFileBytes) {
            replyJsonError(413, "size", text.tooLarge);
            return;
        }
        if (!enoughSpace(cfg_.receivedDir, length)) {
            replyJsonError(507, "space", text.noSpace);
            return;
        }
        {
            std::lock_guard lock(mutex_);
            if (uploading_ || handling_) {
                replyJsonError(409, "busy", text.busy);
                return;
            }
            if (status_.dataFiles >= kMaxDataFiles) {
                replyJsonError(413, "count", text.tooLarge);
                return;
            }
            uploading_ = true;
            status_.state = Status::Receiving;
            status_.file = rel;
            status_.got = 0;
            status_.total = length;
            status_.message.clear();
        }
        if (equalsNoCase(req.header("Expect"), "100-continue")) {
            const std::string c = "HTTP/1.1 100 Continue\r\n\r\n";
            sendAll(s, c.data(), c.size(), stop_);
        }
        // sanitizeDataPath allows no "..", absolute or drive parts; the lexical check below is a second guard.
        const fs::path dest = (dataRoot / fs::path(safefs::u8(rel))).lexically_normal();
        const fs::path rootNorm = dataRoot.lexically_normal();
        const std::string d = dest.generic_string(), r0 = rootNorm.generic_string();
        bool ok = d.size() > r0.size() + 1 && d.compare(0, r0.size(), r0) == 0 && d[r0.size()] == '/';
        std::string failure = text.lost;
        std::error_code ec;
        fs::path part = dest;
        part += ".part";
        if (ok) {
            fs::create_directories(dest.parent_path(), ec);
            ok = receiveBody(part, length, failure);
            if (ok) {
                fs::remove(dest, ec);
                fs::rename(part, dest, ec);
                ok = !ec;
                if (ec) failure = "cannot rename " + safefs::toUtf8(part);
            }
        }
        if (!ok) fs::remove(part, ec);
        int files = 0;
        {
            std::lock_guard lock(mutex_);
            uploading_ = false;
            if (ok) {
                files = ++status_.dataFiles;
                status_.dataBytes += length;
            } else {
                status_.state = Status::Error;
                status_.message = failure;
            }
        }
        if (!ok) {
            if (cfg_.log) cfg_.log("Wi-Fi receive: data file " + rel + " failed: " + failure);
            replyJsonError(500, "io", failure);
            return;
        }
        reply(200, "application/json; charset=utf-8", "{\"ok\":true,\"files\":" + std::to_string(files) + "}");
        return;
    }

    if (rest != "upload") {
        reply(404, "text/plain", "not found");
        return;
    }
    // ---- an upload: PUT/POST <token>/upload?name=<file name>, the raw file as the body
    const std::string rawName = queryValue(query, "name");
    const std::string name = sanitizeFileName(rawName);
    const FileKind kind = kindOf(name);
    if (name.empty()) {
        replyJsonError(400, "name", text.notAccepted.find("%s") != std::string::npos
                                        ? text.notAccepted.substr(0, text.notAccepted.find("%s")) + rawName
                                        : text.notAccepted);
        return;
    }
    auto notAccepted = [&] {
        std::string m = text.notAccepted;
        if (const auto at = m.find("%s"); at != std::string::npos) m.replace(at, 2, name);
        return m;
    };
    if (kind == FileKind::None) {
        replyJsonError(415, "type", notAccepted());
        return;
    }
    std::uint64_t length = 0;
    if (!readLength(length)) return;
    if (length == 0) {
        replyJsonError(400, "empty", notAccepted());
        return;
    }
    if (length > cfg_.maxBytes || (kind == FileKind::Subtitle && length > formats::subtitles::kMaxFile)) {
        replyJsonError(413, "size", text.tooLarge);
        return;
    }
    if (!enoughSpace(cfg_.receivedDir, length)) {
        replyJsonError(507, "space", text.noSpace);
        return;
    }
    int id = 0;
    {
        std::lock_guard lock(mutex_);
        if (uploading_ || handling_) {
            id = -1;
        } else {
            uploading_ = true;
            id = nextId_++;
            const int doneCount = status_.filesDone;
            status_ = Status{};
            status_.state = Status::Receiving;
            status_.id = id;
            status_.file = name;
            status_.total = length;
            status_.filesDone = doneCount;
        }
    }
    if (id < 0) {
        replyJsonError(409, "busy", text.busy);
        return;
    }
    if (cfg_.log) cfg_.log("Wi-Fi receive: receiving " + name + " (" + std::to_string(length) + " bytes)");
    if (equalsNoCase(req.header("Expect"), "100-continue")) {
        const std::string c = "HTTP/1.1 100 Continue\r\n\r\n";
        sendAll(s, c.data(), c.size(), stop_);
    }
    fs::path dir = safefs::u8(cfg_.receivedDir);
    std::error_code ec;
    // The main thread can only validate a disc after receiving its tracks. Give it a new
    // folder on the first file or a repeated name. A BIN sent before its CUE still works.
    // uploading_ stays set until this worker finishes, so no other upload can change discDir_.
    const bool preserve = cfg_.preserveDiscs && (kind == FileKind::CueSheet || kind == FileKind::DiscBin);
    if (preserve) {
        const auto previous = safefs::u8(discDir_);
        if (previous.empty() || !fs::is_directory(previous, ec) || fs::exists(previous / name, ec) || ec) {
            const fs::path fresh = dir / ("PS1-" + makeToken(10));
            if (fs::create_directory(fresh, ec)) discDir_ = safefs::toUtf8(fresh);
            else discDir_.clear();
        }
        dir = safefs::u8(discDir_);
    }
    const fs::path part = dir / (name + ".part"), dest = dir / name;
    std::string failure = text.lost;
    bool ok = !dir.empty() && receiveBody(part, length, failure);
    if (ok) {
        if (!preserve) fs::remove(dest, ec);
        fs::rename(part, dest, ec);
        ok = !ec;
        if (ec) failure = "cannot rename " + safefs::toUtf8(part);
    }
    if (!ok) {
        if (!dir.empty()) fs::remove(part, ec);
        {
            std::lock_guard lock(mutex_);
            uploading_ = false;
            status_.state = Status::Error;
            status_.message = failure;
        }
        if (cfg_.log) cfg_.log("Wi-Fi receive: " + name + " failed: " + failure);
        replyJsonError(500, "io", failure);
        return;
    }
    {
        std::lock_guard lock(mutex_);
        uploading_ = false;
        handling_ = true;
        status_.state = Status::Received;
        status_.got = length;
        Received r;
        r.id = id;
        r.path = safefs::toUtf8(dest);
        r.fileName = name;
        r.kind = kind;
        r.bytes = length;
        queue_.push_back(r);
    }
    if (cfg_.log) cfg_.log("Wi-Fi receive: received " + name + " (" + kindName(kind) + ")");
    reply(200, "application/json; charset=utf-8", "{\"ok\":true,\"id\":" + std::to_string(id) + "}");
}

// ---------------------------------------------------------------- the client

std::string urlEncode(std::string_view in) {
    static const char* const kHex = "0123456789ABCDEF";
    std::string o;
    for (char c : in) {
        const unsigned char u = static_cast<unsigned char>(c);
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || c == '-' || c == '.' || c == '_' || c == '~') {
            o += c;
        } else {
            o += '%';
            o += kHex[u >> 4];
            o += kHex[u & 15];
        }
    }
    return o;
}

namespace {

bool setBlocking(SocketHandle s, bool blocking) {
#ifdef _WIN32
    u_long mode = blocking ? 0 : 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(s, F_SETFL, blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK)) == 0;
#endif
}

}  // namespace

HttpReply httpRequest(const std::string& ip, std::uint16_t port, const std::string& method, const std::string& target,
                      std::uint64_t bodyBytes, const std::function<std::size_t(char*, std::size_t)>& source,
                      const std::atomic<bool>* cancel, int idleSeconds) {
    HttpReply out;
    static const std::atomic<bool> never{false};
    const std::atomic<bool>& stop = cancel ? *cancel : never;
    if (!startNetworking()) {
        out.error = "network start-up failed";
        return out;
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) {  // a literal address only: no name lookup
        out.error = "not an IPv4 address: " + ip;
        return out;
    }
    SocketHandle s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNoSocket) {
        out.error = "cannot create a socket";
        return out;
    }
    // Connect with a 5 s limit (non-blocking connect + select).
    bool connected = false;
    if (setBlocking(s, false)) {
        if (::connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0) {
            connected = true;
        } else {
            for (int waited = 0; waited < 25 && !stop && !connected; ++waited) {
                fd_set w, e;
                FD_ZERO(&w);
                FD_ZERO(&e);
                FD_SET(s, &w);
                FD_SET(s, &e);
                timeval tv{0, 200000};
                const int r = ::select(int(s) + 1, nullptr, &w, &e, &tv);
                if (r < 0) break;
                if (r == 0) continue;
                int err = 0;
                socklen_t n = sizeof err;
                getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &n);
                if (err != 0) break;
                connected = FD_ISSET(s, &w) != 0;
                if (!connected) break;
            }
        }
        setBlocking(s, true);
    }
    if (!connected) {
        closeSocket(s);
        out.error = stop ? "cancelled" : "could not connect to " + ip + ":" + std::to_string(port);
        return out;
    }
    setTimeouts(s, 1000);
    std::string head = method + " " + target + " HTTP/1.1\r\nHost: " + ip + ":" + std::to_string(port) +
                       "\r\nConnection: close\r\nUser-Agent: OpenD2K\r\n";
    if (method == "PUT" || method == "POST" || bodyBytes) head += "Content-Length: " + std::to_string(bodyBytes) + "\r\n";
    head += "\r\n";
    bool sent = sendAll(s, head.data(), head.size(), stop);
    if (sent && bodyBytes) {
        std::vector<char> chunk(256 * 1024);
        for (std::uint64_t left = bodyBytes; left > 0 && sent;) {
            if (stop) {
                sent = false;
                break;
            }
            const std::size_t want = std::size_t(std::min<std::uint64_t>(left, chunk.size()));
            const std::size_t got = source ? source(chunk.data(), want) : 0;
            if (got == 0 || got > want) {
                out.error = "cannot read the file";
                closeSocket(s);
                return out;
            }
            sent = sendAll(s, chunk.data(), got, stop);
            left -= got;
        }
    }
    // The answer (also after a failed send: the server may refuse early and close).
    std::string resp;
    char tmp[8192];
    for (int idle = 0; idle < idleSeconds && !stop && resp.size() < (1u << 20);) {
        const int n = recvSome(s, tmp, sizeof tmp);
        if (n == -2) {
            ++idle;
            continue;
        }
        if (n <= 0) break;
        idle = 0;
        resp.append(tmp, std::size_t(n));
    }
    closeSocket(s);
    // Skip interim answers (100 Continue).
    while (startsWith(resp, "HTTP/1.1 100") || startsWith(resp, "HTTP/1.0 100")) {
        const auto at = resp.find("\r\n\r\n");
        if (at == std::string::npos) break;
        resp.erase(0, at + 4);
    }
    if (resp.size() > 12 && (startsWith(resp, "HTTP/1.1 ") || startsWith(resp, "HTTP/1.0 "))) out.status = std::atoi(resp.c_str() + 9);
    if (const auto at = resp.find("\r\n\r\n"); at != std::string::npos) out.body = resp.substr(at + 4);
    if (out.status == 0) out.error = stop ? "cancelled" : sent ? "no answer" : "connection lost";
    return out;
}

// ---------------------------------------------------------------- self-test

namespace {

using ClientReply = HttpReply;

// One HTTP request over a fresh connection to 127.0.0.1:port.
ClientReply request(std::uint16_t port, const std::string& method, const std::string& target, const std::string& body = {}) {
    std::size_t at = 0;
    return httpRequest("127.0.0.1", port, method, target, body.size(), [&](char* dst, std::size_t n) {
        const std::size_t k = std::min(n, body.size() - at);
        std::memcpy(dst, body.data() + at, k);
        at += k;
        return k;
    }, nullptr, 10);
}

}  // namespace

int runSelfTest() {
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / ("opend2k-wifi-selftest-" + makeToken(6));
    fs::create_directories(root / "saves", ec);
    Server srv;
    Server::Config cfg;
    cfg.receivedDir = safefs::toUtf8(root / "Received");
    cfg.preserveDiscs = true;
    cfg.savesDir = safefs::toUtf8(root / "saves");
    cfg.bindAddress = "127.0.0.1";
    cfg.ports = {18765, 18766, 18767};
    cfg.log = [](const std::string& m) { std::printf("  log: %s\n", m.c_str()); };
    std::string err;
    check(srv.start(cfg, err), "server starts on 127.0.0.1 (" + err + ")");
    if (!srv.running()) return 1;
    const std::uint16_t port = srv.port();
    const std::string tok = srv.token();
    std::printf("  url: %s\n", srv.url("127.0.0.1").c_str());
    check(tok.size() >= 8, "token has " + std::to_string(tok.size()) + " characters");

    ClientReply r = request(port, "GET", "/t/" + tok + "/");
    check(r.status == 200 && r.body.find("<html") != std::string::npos && r.body.find("upload?name=") != std::string::npos,
          "GET page with the token: " + std::to_string(r.status));
    r = request(port, "GET", "/");
    check(r.status == 404, "GET / without a token: " + std::to_string(r.status));
    r = request(port, "GET", "/t/" + makeToken(10) + "/");
    check(r.status == 404, "GET page with a wrong token: " + std::to_string(r.status));
    r = request(port, "GET", "/t/" + tok.substr(0, tok.size() - 1) + "/");
    check(r.status == 404, "GET page with a shortened token: " + std::to_string(r.status));

    // A wrong token's upload: 404 and nothing arrives.
    r = request(port, "PUT", "/t/" + makeToken(10) + "/upload?name=SAVE1.SAV", "D2KSAVE-dummy");
    check(r.status == 404, "PUT with a wrong token: " + std::to_string(r.status));
    Received got;
    check(!srv.takeReceived(got), "nothing received from the wrong token");
    check(!fs::exists(root / "Received" / "SAVE1.SAV", ec), "no file written for the wrong token");

    // Not an accepted type.
    r = request(port, "PUT", "/t/" + tok + "/upload?name=notes.txt", "hello");
    check(r.status == 415, "PUT notes.txt refused: " + std::to_string(r.status));

    // A good upload (a path in the name is reduced to the base name), ~3 MB so it takes many reads.
    std::string body(3 * 1024 * 1024 + 17, '\0');
    for (std::size_t i = 0; i < body.size(); ++i) body[i] = char((i * 131 + 7) & 0xFF);
    r = request(port, "PUT", "/t/" + tok + "/upload?name=..%2F..%2Fevil%2FTEST%20save.SAV", body);
    check(r.status == 200 && r.body.find("\"ok\":true") != std::string::npos, "PUT a 3 MB save: " + std::to_string(r.status) + " " + r.body);
    bool arrived = false;
    for (int i = 0; i < 50 && !(arrived = srv.takeReceived(got)); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    check(arrived && got.fileName == "TEST save.SAV" && got.kind == FileKind::Save, "received as \"" + got.fileName + "\"");
    std::vector<std::uint8_t> onDisk;
    safefs::readAll(safefs::u8(got.path), onDisk, nullptr);
    check(onDisk.size() == body.size() && std::equal(onDisk.begin(), onDisk.end(), body.begin(),
                                                     [](std::uint8_t a, char b) { return a == static_cast<std::uint8_t>(b); }),
          "the file arrived intact (" + std::to_string(onDisk.size()) + " bytes) in " + safefs::toUtf8(root / "Received"));
    check(fs::path(safefs::u8(got.path)).parent_path() == root / "Received", "it stayed in the Received folder");

    // Busy while the main thread has not answered, then the result shows in the status.
    r = request(port, "PUT", "/t/" + tok + "/upload?name=X.VQA", "abc");
    check(r.status == 409, "a second upload while the first is handled: " + std::to_string(r.status));
    srv.setResult(got.id, true, "Saved game added");
    r = request(port, "GET", "/t/" + tok + "/status");
    check(r.status == 200 && r.body.find("\"state\":\"done\"") != std::string::npos &&
              r.body.find("Saved game added") != std::string::npos,
          "status: " + r.body);

    // A disc replacement can have the same name as the one in use. CUE and BIN must
    // arrive together, but a rejected later upload must leave the working pair intact.
    auto receivePart = [&](const std::string& file, const std::string& bytes) {
        const auto upload = request(port, "PUT", "/t/" + tok + "/upload?name=" + file, bytes);
        Received item;
        check(upload.status == 200 && srv.takeReceived(item), "received " + file);
        return item;
    };
    const auto subtitle = receivePart("pc-sample-0123456789abcdefabcd.en.srt", "1\n00:00:00,500 --> 00:00:01,300\nReady\n");
    check(subtitle.kind == FileKind::Subtitle && subtitle.fileName == "pc-sample-0123456789abcdefabcd.en.srt",
          "receive an explicitly selected local SRT");
    srv.setResult(subtitle.id, true, "subtitle saved");
    const auto cue = receivePart("disc.cue", "FILE \"disc.bin\" BINARY\n");
    srv.setResult(cue.id, true, "waiting for track");
    const auto bin = receivePart("disc.bin", "working track");
    check(safefs::u8(cue.path).parent_path() == safefs::u8(bin.path).parent_path(), "disc files share a folder");
    srv.setResult(bin.id, true, "disc accepted");
    const auto bad = receivePart("disc.bin", "bad");
    srv.setResult(bad.id, false, "disc rejected");
    std::vector<std::uint8_t> track;
    check(bad.path != bin.path && safefs::readAll(safefs::u8(bin.path), track, nullptr) &&
              std::string(track.begin(), track.end()) == "working track", "a bad disc replacement preserves the previous track");

    // Save download: listed names only.
    {
        std::ofstream(root / "saves" / "SAVE0.SAV", std::ios::binary) << "D2KSAVE test bytes";
        srv.setSaves({{"SAVE0.SAV", "1. Test"}});
        r = request(port, "GET", "/t/" + tok + "/save/SAVE0.SAV");
        check(r.status == 200 && r.body == "D2KSAVE test bytes", "download a listed save: " + std::to_string(r.status));
        r = request(port, "GET", "/t/" + tok + "/save/SAVE5.SAV");
        check(r.status == 404, "an unlisted save: " + std::to_string(r.status));
        r = request(port, "GET", "/t/" + tok + "/save/..%2Fsaves%2FSAVE0.SAV");
        check(r.status == 404, "a path as the save name: " + std::to_string(r.status));
        r = request(port, "GET", "/t/" + tok + "/saves");
        check(r.status == 200 && r.body.find("SAVE0.SAV") != std::string::npos, "saves list: " + r.body);
    }
    srv.stop();
    check(!srv.running(), "server stopped");
    r = request(port, "GET", "/t/" + tok + "/");
    check(r.status == 0, "no answer after stop");
    fs::remove_all(root, ec);
    // The in-app sender against a receiver, end to end (wifi_send.cpp).
    failures += runSendSelfTest();
    std::printf("Wi-Fi receive self-test: %s (%d failures)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}

}  // namespace d2k::platform::wifi
