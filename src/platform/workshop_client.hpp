#pragma once
// One worker per open workshop or editor. No network activity at startup or while browsing local files.
// The page owns all widget state, the worker owns its buffers. Only a joined result crosses the boundary.
#include "editor/workshop_store.hpp"

#include <atomic>
#include <functional>
#include <thread>

namespace d2k::platform::workshop {

enum class Operation { Browse, Download, Publish };

struct Query {
    std::string kind, search, terrain;
    int page = 1, players = 0;
    bool popular = false;
};

struct Reply {
    Operation operation = Operation::Browse;
    std::string id, error;  // unlocalized, trusted keys only
    bool more = false, cancelled = false;
    std::vector<editor::workshop::Listing> items;
    editor::workshop::Bytes bytes;
    bool ok() const { return !cancelled && error.empty(); }
};

class Client {
public:
    Client() = default;
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    ~Client();
    bool browse(Query query);
    bool download(std::string id);
    bool publish(editor::workshop::Package package, std::string dataDir, bool declared);
    bool pending() const { return worker_.joinable(); }
    void cancel();
    bool poll(Reply& result);

private:
    bool begin(Operation op, std::function<void(Reply&)> fn);
    std::atomic<bool> cancel_{false}, done_{false};
    Reply reply_;
    std::thread worker_;
};

}  // namespace d2k::platform::workshop
