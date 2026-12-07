#pragma once
// "Receive files over Wi-Fi" (docs/wifi-receive.md; ROADMAP 0.0.6, owner 2026-12-06): while the data page's Wi-Fi
// page is open, a tiny HTTP/1.1 server on the local network lets the player's phone or computer send files of their
// OWN copy of Dune 2000 (installers, CD image, PS1 disc, cutscenes, saves) to this device - the way to get the game
// data onto an Apple TV / Android TV that has no file manager. The device shows a QR code of the page's address.
//
// Security: the server runs only while the page is open; every request must carry the page's random one-time token
// in its path (/t/<token>/...), anything else gets 404; uploads are limited to known file types by extension, a size
// limit and the free space; file names are reduced to a safe base name. One upload at a time.
//
// Platform-neutral: plain BSD sockets / Winsock, std::thread. No SDL, no game rules: received files are handed to the
// caller (the menu, on the main thread) which runs the existing importers and reports back with setResult().

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace d2k::platform::wifi {

// ---- Pure helpers (tested by game_test: testWifiReceive) ----

struct HttpRequest {
    std::string method, target, version;
    std::vector<std::pair<std::string, std::string>> headers;  // names as sent
    // The header's value (name compared without case), "" when absent.
    std::string header(std::string_view name) const;
};
// Parses a request head (the request line and the header lines, up to and without the empty line). False on a
// malformed head (bad request line, a header line without ':', an unknown HTTP version).
bool parseRequestHead(std::string_view head, HttpRequest& out);

// A random token from the OS's CSPRNG (std::random_device): `n` characters of [a-z2-9] without the look-alikes
// (no 0/o, 1/l/i), so it can be typed from the TV.
std::string makeToken(std::size_t n = 10);
// "/t/<token>/<rest>[?query]" -> true, `rest` = the part after the token's slash, `query` = after '?'. The token is
// compared in constant time. "/t/<token>" (no slash) also matches with rest "".
bool matchToken(std::string_view target, std::string_view token, std::string& rest, std::string& query);
// %XX and '+' decoding (query values). False on a bad escape.
bool urlDecode(std::string_view in, std::string& out);
// One value of a query string ("name=a%20b&x=1", "name" -> "a b"); "" when absent.
std::string queryValue(std::string_view query, std::string_view key);

enum class FileKind { None, Installer, CdImage, CueSheet, DiscBin, Movie, Save };
// By extension (any case): .exe Installer, .iso CdImage, .cue CueSheet, .bin DiscBin, .vqa Movie, .sav Save.
FileKind kindOf(std::string_view fileName);
const char* kindName(FileKind k);
// A safe base name: the part after the last '/' or '\', characters outside [A-Za-z0-9 ._()+-] become '_', no leading
// dots / spaces, at most 120 characters (the extension kept). "" when no stem or no extension is left.
std::string sanitizeFileName(std::string_view raw);

// The device's IPv4 addresses with their interface names (getifaddrs / GetAdaptersAddresses), loopback left out.
struct LocalAddress {
    std::string ifName, ip;
    bool wireless = false;  // Windows: IF_TYPE_IEEE80211 (elsewhere guessed from the name)
};
std::vector<LocalAddress> localAddresses();
// The address to show: a private-range IPv4 (192.168/16, 10/8, 172.16/12) on a Wi-Fi / Ethernet interface first;
// VPN / tunnel / bridge / mobile-data interfaces, link-local (169.254/16) and loopback never. "" when none fits.
std::string pickLanAddress(const std::vector<LocalAddress>& addrs);

// JSON string escaping (the status and saves answers).
std::string jsonEscape(std::string_view s);

// ---- The server ----

// The page's text in the player's language (the menu fills it with render::tr; English defaults).
struct PageText {
    std::string lang = "en";
    std::string title = "Send files to OpenD2K";
    std::string intro = "Choose files from your own copy of Dune 2000. They go straight to OpenD2K on your device over your Wi-Fi.";
    std::string accepted = "Accepted: game or cutscene installer (.exe), original CD image (.iso), PS1 disc (.cue + .bin), "
                           "cutscenes (.vqa), saved games (.sav).";
    std::string choose = "Choose files";
    std::string send = "Send";
    std::string sending = "Sending %s";
    std::string waitingDevice = "Unpacking on your device...";
    std::string done = "Done";
    std::string notAccepted = "Not accepted: %s";
    std::string tooLarge = "File too large";
    std::string noSpace = "Not enough free space on the device";
    std::string busy = "The device is busy, try again in a moment";
    std::string expired = "This page has expired: scan the code on the device again";
    std::string lost = "Connection lost";
    std::string saves = "Your saved games";
    std::string noSaves = "No saved games yet.";
    std::string savesNote = "Download a copy to keep them safe.";
    std::string keepOpen = "Keep the Wi-Fi page open on the device while sending.";
};

struct SaveFile {
    std::string fileName;  // "SAVE3.SAV" in savesDir
    std::string label;     // "4. H5V1 - Harkonnen 5   2026-12-06 10:15"
};

// A finished upload waiting for the main thread.
struct Received {
    int id = 0;
    std::string path;      // in receivedDir
    std::string fileName;  // its sanitized name
    FileKind kind = FileKind::None;
    std::uint64_t bytes = 0;
};

// What the page shows (and the device's status line).
struct Status {
    enum State { Waiting, Receiving, Received, Unpacking, Done, Error };
    State state = Waiting;
    int id = 0;                 // the upload this is about (0 = none yet)
    std::string file;           // its name
    std::uint64_t got = 0, total = 0;  // Receiving: bytes
    float fraction = 0;         // Unpacking: 0..1 (from the importer)
    std::string message;        // Done / Error: in the player's language
    int filesDone = 0;          // uploads handled since the page opened
};
const char* stateName(Status::State s);

class Server {
public:
    struct Config {
        std::string receivedDir;            // where uploads land (created)
        std::string savesDir;               // where save downloads are read from
        std::string bindAddress;            // "" = every IPv4 interface; "127.0.0.1" for the self-test
        std::vector<std::uint16_t> ports{8080, 8081, 8000, 8888, 18080, 28080};  // tried in order, then any free port
        std::uint64_t maxBytes = 4ull << 30;  // per file
        std::uint64_t spaceMargin = 64ull << 20;  // free space kept after a file
        std::string token;                  // "" = makeToken()
        std::function<void(const std::string&)> log;  // events (SDL_Log in the app); called from the server threads
    };
    Server();
    ~Server();  // stop()
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    bool start(const Config& cfg, std::string& error);
    void stop();
    bool running() const { return running_; }
    std::uint16_t port() const { return port_; }
    const std::string& token() const { return cfg_.token; }
    std::string url(const std::string& ip) const;  // "http://<ip>:<port>/t/<token>/"

    void setPageText(const PageText& t);
    void setSaves(const std::vector<SaveFile>& s);

    Status status() const;
    // Main thread: the next finished upload (false when none).
    bool takeReceived(Received& out);
    // Main thread, while it handles an upload: unpacking progress, then the outcome (the page shows `message`).
    void setUnpacking(int id, float fraction);
    void setResult(int id, bool ok, const std::string& message);
    // An upload is being received or handled (new ones get "busy").
    bool busy() const;

    // Counters for the log / tests.
    int requests() const { return requests_; }

private:
    struct Impl;
    void acceptLoop();
    void serve(std::intptr_t sock);
    Config cfg_;
    std::unique_ptr<Impl> impl_;
    std::atomic<bool> running_{false}, stop_{false};
    std::atomic<int> requests_{0};
    std::uint16_t port_ = 0;
    std::thread acceptThread_;
    mutable std::mutex mutex_;
    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    std::vector<Worker> workers_;
    std::atomic<int> active_{0};
    PageText text_;
    std::vector<SaveFile> saves_;
    Status status_;
    std::deque<Received> queue_;
    bool handling_ = false;  // a received file is queued / being imported
    bool uploading_ = false;
    int nextId_ = 1;
};

// The HTML page (self-contained; tests check it is built from the text).
std::string pageHtml(const PageText& t, std::uint64_t maxBytes);

// --wifi-receive-selftest: a server on 127.0.0.1 in a temporary folder, an upload with the right token arrives, a
// wrong token gets 404, a save downloads, a bad file type is refused. 0 = passed.
int runSelfTest();

}  // namespace d2k::platform::wifi
