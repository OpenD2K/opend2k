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

enum class FileKind { None, Installer, CdImage, CueSheet, DiscBin, Movie, Save, DataFolder, Subtitle };
// By extension (any case): .exe Installer, .iso CdImage, .cue CueSheet, .bin DiscBin, .vqa Movie, .sav Save, .srt Subtitle.
// DataFolder is never an extension: the "data-done" of a sent data folder (Received::path = its staging folder).
FileKind kindOf(std::string_view fileName);
const char* kindName(FileKind k);
// A safe base name: the part after the last '/' or '\', characters outside [A-Za-z0-9 ._()+-] become '_', no leading
// dots / spaces, at most 120 characters (the extension kept). "" when no stem or no extension is left.
std::string sanitizeFileName(std::string_view raw);

// "Data folder files" (the in-app sender, platform/wifi_send.hpp): another OpenD2K sends its already unpacked game data
// folder file by file, each with its path inside the data folder ("bin/Templates.bin", "UI_DATA/MAINMENU.UIL").
// A safe relative path, or "" when refused: '/' or '\' separated, 1..4 parts, each [A-Za-z0-9 ._()+-] only (refused,
// never rewritten), no "", "." or ".." part, no leading dot, at most 120 characters per part, no Windows device name,
// and the extension one of the game's data file types (isDataFileExtension). The result uses '/'.
std::string sanitizeDataPath(std::string_view raw);
// The game data folder's file types: R16 R8 BIN MAP MIS AUD UIB UIL TGA BMP INI FNT PAL FPL RS RES VQA (any case).
bool isDataFileExtension(std::string_view fileName);
constexpr std::uint64_t kMaxDataFileBytes = 512ull << 20;  // per data folder file (the largest original file is ~7 MB)
constexpr int kMaxDataFiles = 30000;                       // per sent folder (the Gruntmods data folder has ~8700)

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
                           "cutscenes (.vqa), saved games (.sav), subtitles (.srt).";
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
    std::string dataInvalid = "The sent files are not a complete Dune 2000 data folder";  // data-done (the in-app sender)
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
    int dataFiles = 0;          // data folder files received since the last data-begin (the in-app sender)
    std::uint64_t dataBytes = 0;
};
const char* stateName(Status::State s);

class Server {
public:
    struct Config {
        std::string receivedDir;            // where uploads land (created)
        bool preserveDiscs = false;         // 3D Classic: keep .cue/.bin pairs together, never overwrite a mounted image
        std::string savesDir;               // where save downloads are read from
        std::string bindAddress;            // "" = every IPv4 interface; "127.0.0.1" for the self-test
        std::vector<std::uint16_t> ports{8080, 8081, 8000, 8888, 18080, 28080};  // tried in order, then any free port
        std::uint64_t maxBytes = 4ull << 30;  // per file
        std::uint64_t spaceMargin = 64ull << 20;  // free space kept after a file
        std::string token;                  // "" = makeToken()
        // Data folder files from another OpenD2K go to <dataStageDir>/Dune 2000/data/<path> ("" = refused, 404). The
        // folder is emptied when the server starts and on data-begin; data-done hands it to the main thread.
        std::string dataStageDir;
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
    std::string discDir_;  // used only by the single uploading worker
    int nextId_ = 1;
};

// The HTML page (self-contained; tests check it is built from the text).
std::string pageHtml(const PageText& t, std::uint64_t maxBytes);

// --wifi-receive-selftest: a server on 127.0.0.1 in a temporary folder, an upload with the right token arrives, a
// wrong token gets 404, a save downloads, a bad file type is refused; then the in-app sender (wifi_send.hpp) sends a
// small data folder, cutscenes and saves to it end to end. 0 = passed.
int runSelfTest();

// ---- A small HTTP/1.1 client (the in-app sender and the self-test) ----

struct HttpReply {
    int status = 0;     // 0 = no answer (could not connect, connection lost before the status line, cancelled)
    std::string body;   // up to 1 MB
    std::string error;  // why there is no answer (English, for the log)
};
// One request to `ip` (an IPv4 literal only, never a host name) : `port` over a fresh connection (Connection: close).
// The body: `bodyBytes` bytes (Content-Length; PUT / POST always send it) pulled from `source` in chunks (it returns
// the bytes it filled, 0 = failed). `cancel` (optional) aborts at the next chunk / second. Connecting gives up after
// 5 s, a silent connection after `idleSeconds`.
HttpReply httpRequest(const std::string& ip, std::uint16_t port, const std::string& method, const std::string& target,
                      std::uint64_t bodyBytes = 0, const std::function<std::size_t(char*, std::size_t)>& source = {},
                      const std::atomic<bool>* cancel = nullptr, int idleSeconds = 30);
// %XX for everything but [A-Za-z0-9-._~] (query values).
std::string urlEncode(std::string_view s);

// The receive protocol's version, answered by GET <token>/hello ({"app":"OpenD2K","proto":N,"data":true|false}).
constexpr int kReceiveProtocol = 1;

}  // namespace d2k::platform::wifi
