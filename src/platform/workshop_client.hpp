#pragma once
// The website's workshop API, version 2 (website/workshop.md). One worker per open workshop or editor. No network
// activity at startup or while browsing local files. The page owns all widget state, the worker owns its buffers.
// A finished job hands over its reply. A job that was given up keeps its own state and ends by itself: cancelling and
// closing never wait for the network, whatever the platform's transport does with a waiting call.
#include "editor/workshop_store.hpp"
#include "platform/workshop_account.hpp"

#include <atomic>
#include <functional>
#include <memory>

namespace d2k::platform::workshop {

enum class Operation { Browse, Account, Download, Import, Publish, Mine, Look, Vote, Report, Delete, SignIn, Poll, SignOut };

struct Query {
    std::string kind, search, terrain;
    int page = 1, players = 0;
    bool popular = false;
};

// GET /terms: what the player agrees to before an upload, in one of the website's languages (English for the others).
struct Terms {
    int version = 0;  // 0: not asked yet
    std::string notice, consent, url, contact;
};

struct Account {
    std::string name, level;  // new, normal or trusted
    bool blocked = false;
    int uploads = 0, uploadsMax = 0;
    std::int64_t bytes = 0, bytesMax = 0;
};

struct SignInCode {
    std::string device;  // secret
    std::string code, url;
    int interval = 5, expires = 900;  // seconds
};

// What the page does about an error, besides showing it.
enum class Trouble {
    None,
    Closed,       // the website's workshop is switched off
    Unreachable,  // no answer, or none that makes sense
    SignIn,       // the key was revoked
    Terms,        // read them again
    Expired,      // the sign-in code
    Unsure,       // everything was sent, and then the connection or the player ended it
    Changed,      // a new version is there: Reply::items has it
    Refused,      // everything else: the message says it
};

struct Reply {
    Operation operation = Operation::Browse;
    Trouble trouble = Trouble::None;
    std::string id, error;  // unlocalized, trusted keys only
    std::string key;        // the key that was sent, for "the website refused this one"
    editor::workshop::Place place;  // Publish: where in the package
    bool more = false, cancelled = false;
    std::vector<editor::workshop::Listing> items;
    Terms terms;
    std::optional<Account> account;
    std::optional<Login> login;  // Poll, once the player has agreed
    SignInCode code;
    int stars = 0;       // Look: the own vote
    bool yours = false;  // Look
    editor::workshop::Bytes bytes;  // (the worker's)
    bool ok() const { return !cancelled && error.empty(); }
};

class Client {
public:
    explicit Client(std::string server) : server_(std::move(server)) {}
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    ~Client();
    const std::string& server() const { return server_; }
    // Each starts one job; false while another one runs. `language` = the terms too, "" = without.
    bool browse(Query query, std::string language = {});
    bool account(std::string key, std::string language);  // terms, and with a key the account and its items
    // Reply::more after account(): older creations than it gave. Pages of kMinePage from 1 on, the newest first.
    static constexpr int kMinePage = 50;
    bool mine(int page, std::string key);
    bool download(editor::workshop::Listing item, editor::workshop::Store store);  // and install
    bool import(editor::workshop::Bytes file, editor::workshop::Store store);
    bool publish(editor::workshop::Package package, std::string dataDir, std::string key, int terms);
    bool look(std::string item, std::string key);
    bool vote(std::string item, int stars, std::string key);
    bool report(std::string item, std::string reason, std::string key);
    bool remove(std::string item, std::string key);
    // What the player compares on the website, and the language ("de", "zh-CN") the sign-in page should open in.
    bool signIn(std::string device, std::string language);
    bool pollSignIn(std::string device);
    bool signOut(std::string key);
    bool pending() const { return job_ != nullptr; }
    int sentPercent() const;  // Publish
    void cancel();  // the next poll() has the answer
    bool poll(Reply& result);

private:
    struct Job {
        std::string server;
        std::atomic<bool> cancel{false}, done{false};
        std::atomic<std::size_t> sent{0}, total{0};
        Reply reply;  // the worker's until `done`
    };
    bool begin(Operation op, std::string key, std::function<void(Job&, Reply&)> fn);
    const std::string server_;
    std::shared_ptr<Job> job_;
};

bool validItem(std::string_view id);  // the website's id: 16 hex digits

}  // namespace d2k::platform::workshop
