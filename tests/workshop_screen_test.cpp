// Real widgets and save metadata. The test only opens the offline library and uses a software surface.
#include "platform/workshop_screen.hpp"

#include "platform/saves.hpp"
#include "platform/settings.hpp"
#include "workshop_fixture.hpp"

#include <chrono>
#include <filesystem>

using namespace d2k;
using namespace d2k::platform;
namespace ws = d2k::editor::workshop;
namespace fs = std::filesystem;
using d2k::editor::fixture::make;

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (false)

// A down frame then an up frame. Do not call internal page methods. This checks the same
// transitions as the menu and works on build machines without a window or a display.
static MenuResult click(Ui& ui, WorkshopScreen& screen, float x, float y) {
    MenuResult result;
    for (bool down : {true,false}) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = down;
        e.button.x = x;
        e.button.y = y;
        ui.handleEvent(e);
        screen.event(e);
        ui.beginFrame();
        result = screen.draw(0,0,1,1);
        ui.endFrame();
    }
    return result;
}

static std::string install(const ws::Package& p, const ws::Store& store) {
    ws::Bytes bytes;
    std::string error;
    if (ws::encode(p,bytes,error) && store.install(bytes,ws::packageId(bytes),error)) return ws::packageId(bytes);
    std::fprintf(stderr,"Cannot install fixture: %s\n",error.c_str());
    ++failures;
    return {};
}

static void testLocal(Ui& ui, const std::string& root, bool mission) {
    ws::Store store(root);
    Settings settings;
    settings.language = "ru";
    settings.skirmishAi = 7;
    formats::CommunityProgress progress;
    auto p = make(mission);
    if (mission) {
        p.kind = ws::Kind::Campaign;
        CHECK(ws::append(p,make(true).chapters.front()));
        CHECK(ws::append(p,make(true).chapters.front()));
        p.chapters[0].next = {1,2};
        p.chapters[1].next.clear();
    }
    const auto id = install(p,store);
    if (id.empty()) return;
    WorkshopScreen library(nullptr,ui,settings,root,{},progress);
    library.open(WorkshopScreen::Entry::Installed);
    const auto start = click(ui,library,520,376);
    CHECK(start.kind == MenuResult::Start);
    CHECK(start.start.map == ws::Store::stem(id,0) + ".MAP");
    CHECK(start.start.contentOverlay == store.directory(id,0));
    CHECK(start.start.title == "Ветер");
    CHECK(start.start.skirmish == !mission);
    // Let game_data obtain the terrain and tile attributes from the overlay's own .MIS.
    // The .MIS stem by itself is not a loadable R16 file name.
    CHECK(start.start.tileset.empty());
    if (!mission) CHECK(start.start.sk.aiPlayers == 1);
    else CHECK(start.start.briefing == "Спасите базу");

    auto resumed = gameStartOf(saveMetaOf(start.start,0));
    CHECK(resumed.map == start.start.map && resumed.contentOverlay.empty());
    Menu menu(nullptr,ui.renderer(),ui,settings);
    menu.userMapsFolder(root);
    menu.resolveUserMap(resumed);
    CHECK(resumed.contentOverlay == start.start.contentOverlay);
    WorkshopScreen after(nullptr,ui,settings,root,{},progress);
    CHECK(after.returned(resumed,false));
    CHECK(progress.won.empty());
    if (!mission) {
        CHECK(after.returned(resumed,true));
        CHECK(progress.won.empty());
        return;
    }
    click(ui,after,83,114);
    CHECK(click(ui,after,520,376).kind == MenuResult::None);
    CHECK(after.returned(resumed,true));
    CHECK(progress.won.size() == 1);
    const auto next = click(ui,after,520,376);
    CHECK(next.kind == MenuResult::Start && next.start.map == ws::Store::stem(id,1)+".MAP");

    // A restart with no network still unlocks both branches, in the right profile.
    CHECK(progress.save(root+"/progress.ini"));
    auto disk = formats::CommunityProgress::load(root+"/progress.ini");
    WorkshopScreen again(nullptr,ui,settings,root,{},disk);
    again.open(WorkshopScreen::Entry::Installed);
    click(ui,again,517,324);
    click(ui,again,83,114);
    const auto branch = click(ui,again,520,376);
    CHECK(branch.kind == MenuResult::Start && branch.start.map == ws::Store::stem(id,2)+".MAP");
    const auto copy = click(ui,again,98,325);
    CHECK(copy.kind == MenuResult::Editor && !copy.path.empty() && copy.path != ws::Store::stem(id,2));
    CHECK(store.entries().size() == 1);
}

static void testAuthor(Ui& ui, const std::string& root) {
    Settings settings;
    formats::CommunityProgress progress;
    ws::Store store(root);
    if (install(make(true),store).empty()) return;
    WorkshopScreen edit(nullptr,ui,settings,root,{},progress);
    edit.open(WorkshopScreen::Entry::Campaign);
    auto hit = [&](float x, float y) { return click(ui,edit,x,y); };
    auto type = [&](const char* utf8) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = utf8;
        ui.handleEvent(e);
        edit.event(e);
    };
    hit(90,56);
    type("Dune\nwatch");
    hit(466,56);
    type("Lin");
    hit(142,86);
    type("A cold dawn.\r\nTwo paths.");
    for (int i = 0; i < 3; ++i) {
        hit(521,22);
        hit(520,375);
    }
    hit(512,155);  // cover = third slot
    hit(590,193);  // next palette
    hit(76,120);
    hit(216,313);  // choose routes from #1
    hit(80,94);
    hit(505,376);  // add 1 -> 3
    hit(52,376);
    hit(89,314);   // add a French briefing
    hit(291,69);
    hit(164,104);
    type("Le vent");
    hit(178,135);
    type("Au nord\npuis au sud.");
    hit(61,375);
    hit(531,375);  // save locally, no consent or network needed
    const auto list = store.entries();
    CHECK(list.size() == 2);
    for (const auto& entry : list) {
        if (entry.kind != ws::Kind::Campaign) continue;
        ws::Package story;
        std::string error;
        CHECK(store.open(entry.id,story,error));
        CHECK(story.title == "Dunewatch" && story.author == "Lin");
        CHECK(story.description == "A cold dawn.\nTwo paths.");
        CHECK(story.chapters.size() == 3 && story.cover == 2 && story.palette == 1);
        if (story.chapters.size() != 3) return;
        CHECK((story.chapters[0].next == std::vector<int>{1,2}));
        const auto& text = story.chapters[0].texts[1];
        CHECK(text.title == "Le vent" && text.briefing == "Au nord\npuis au sud.");
        return;
    }
    CHECK(false);
}

// No website: the page says it, stays usable, and everything local goes on.
static void testOffline(Ui& ui, const std::string& root) {
    Settings settings;
    settings.workshopServer = "http://127.0.0.1:1";  // nobody listens there
    formats::CommunityProgress progress;
    ws::Store store(root);
    const auto id = install(make(true),store);
    WorkshopScreen page(nullptr,ui,settings,root,{},progress);
    page.open(WorkshopScreen::Entry::Browse);
    const auto settle = [&] {
        for (int i = 0; i < 3000; ++i) {
            ui.beginFrame();
            page.draw(0,0,1,1);
            ui.endFrame();
            if (!page.waiting()) return true;
            SDL_Delay(2);
        }
        return false;
    };
    CHECK(settle());
    CHECK(click(ui,page,520,376).kind == MenuResult::None);  // nothing to download
    click(ui,page,320,234);  // try again
    CHECK(settle());
    click(ui,page,159,55);   // the library
    CHECK(click(ui,page,520,376).kind == MenuResult::Start);
    click(ui,page,260,55);   // my workshop, signed out: says that nobody is there, before anybody tries to sign in
    CHECK(settle());
    click(ui,page,320,234);  // so this is "try again", not "sign in"
    CHECK(settle() && page.signInCode().empty());
    // Another screen signs in. This one notices, and signs out here although the website does not answer.
    const fs::path pref = SDL_getenv("D2K_PREF_DIR");
    const workshop::KeyFile keys(pref.string() + "/","http://127.0.0.1:1");
    CHECK(keys.save({"d2k_" + std::string(64,'7'),"Paul"}));
    click(ui,page,320,234);
    CHECK(settle() && keys.load());
    click(ui,page,556,376);  // sign out
    CHECK(settle() && !keys.load());
    // The same when the player does not wait for the answer.
    CHECK(keys.save({"d2k_" + std::string(64,'8'),"Paul"}));
    click(ui,page,320,234);
    CHECK(settle());
    click(ui,page,556,376);
    if (page.waiting()) click(ui,page,320,212);
    CHECK(settle() && !keys.load());
    click(ui,page,159,55);
    click(ui,page,240,326);  // upload...: the review needs the terms
    CHECK(settle());
    click(ui,page,520,376);  // publish does nothing
    CHECK(!page.waiting() && !page.leaving());
    click(ui,page,60,376);
    CHECK(click(ui,page,520,376).kind == MenuResult::Start && !id.empty());
    // Out of the library: first not, then yes.
    click(ui,page,180,376);
    click(ui,page,180,229);
    CHECK(store.entries().size() == 1);
    click(ui,page,180,376);
    click(ui,page,450,229);
    CHECK(store.entries().empty() && click(ui,page,520,376).kind == MenuResult::None);
}

// The whole way through the pages against the real website code (docs/workshop.md "Tests against the website"):
// sign in, upload with the consent, see it, download it as another player would, play, delete, sign out.
static void testWebsite(Ui& ui, const std::string& root, const std::string& server, const std::string& browser) {
    Settings settings;
    settings.workshopServer = server;
    formats::CommunityProgress progress;
    ws::Store store(root);
    auto p = make(true);
    p.title = "Clicked " + std::to_string(SDL_GetPerformanceCounter());
    const auto id = install(p,store);
    fs::create_directories(root + "-data/maps");  // the copy check wants a game folder
    WorkshopScreen page(nullptr,ui,settings,root,root + "-data",progress);
    const auto until = [&](auto ready) {
        for (int i = 0; i < 6000; ++i) {
            ui.beginFrame();
            page.draw(0,0,1,1);
            ui.endFrame();
            if (ready()) return true;
            SDL_Delay(5);
        }
        CHECK(false);
        return false;
    };
    const auto settle = [&] { return until([&] { return !page.waiting(); }); };
    const auto hit = [&](float x, float y) { return click(ui,page,x,y); };
    page.open(WorkshopScreen::Entry::Installed);
    hit(240,326);           // upload...
    settle();
    hit(510,376);           // sign in, from the review
    until([&] { return !page.signInCode().empty(); });
    CHECK(std::system((browser + " " + server + " " + page.signInCode() + " 700" + std::to_string(SDL_GetPerformanceCounter() % 100000)).c_str()) == 0);
    until([&] { return page.signInCode().empty() && !page.waiting(); });
    CHECK(fs::exists(fs::path(SDL_getenv("D2K_PREF_DIR")) / "workshop.key"));
    CHECK(store.entries().size() == 1);
    hit(520,376);           // publish without agreeing: nothing
    CHECK(!page.waiting());
    hit(330,307);           // I agree
    hit(520,376);           // publish
    CHECK(page.waiting());
    settle();               // and the list of own creations
    // Another player: an empty library, the newest creation, download and play.
    ws::Store other(root + "-other");
    WorkshopScreen guest(nullptr,ui,settings,root + "-other",{},progress);
    guest.open(WorkshopScreen::Entry::Browse);
    MenuResult started;
    const auto wait = [&] {
        for (int i = 0; i < 6000 && started.kind == MenuResult::None; ++i) {
            ui.beginFrame();
            started = guest.draw(0,0,1,1);
            ui.endFrame();
            if (!guest.waiting()) break;
            SDL_Delay(5);
        }
    };
    wait();
    click(ui,guest,520,376);
    wait();
    CHECK(started.kind == MenuResult::Start && started.start.map == ws::Store::stem(id,0) + ".MAP");
    CHECK(started.start.contentOverlay == other.directory(id,0));
    // 455 more own creations, put straight into the test website's database: the newest 400 come at once, the
    // others while the page is in use.
    const char* site = SDL_getenv("WORKSHOP_DATA");
    if (site) {
        const std::string sql = "WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM c WHERE x<455) INSERT INTO items"
            "(id,account,file,path,bytes,kind,terrain,players,title,author,description,search,details,created,changed) "
            "SELECT lower(hex(randomblob(8))),account,lower(hex(randomblob(32))),path||x,bytes,kind,terrain,players,'Copy '||x,author,description,search,details,created,changed "
            "FROM items,c WHERE n=(SELECT max(n) FROM items)";
        CHECK(std::system(("sqlite3 '" + std::string(site) + "/private/workshop.sqlite3' \"" + sql + "\"").c_str()) == 0);
        hit(159,55);
        hit(260,55);
        settle();
        CHECK(page.ownCreations() == 400 && page.loadingOlder());
        hit(100,205);       // the list works meanwhile
        CHECK(!page.waiting());
        until([&] { return !page.loadingOlder(); });
        CHECK(page.ownCreations() == 456);
        CHECK(std::system(("sqlite3 '" + std::string(site) + "/private/workshop.sqlite3' \"DELETE FROM items WHERE title LIKE 'Copy %'\"").c_str()) == 0);
        hit(159,55);
        hit(260,55);
        settle();
        CHECK(page.ownCreations() == 1 && !page.loadingOlder());
    }
    // Back to the author: delete it and sign out.
    hit(470,326);
    hit(450,229);
    CHECK(page.waiting());
    settle();
    hit(550,92);
    settle();
    CHECK(!fs::exists(fs::path(SDL_getenv("D2K_PREF_DIR")) / "workshop.key"));
    guest.open(WorkshopScreen::Entry::Browse);
    started = {};
    wait();
    CHECK(!guest.leaving());
}

int main(int argc, char** argv) {
    const auto root = fs::temp_directory_path() / ("d2k-workshop-ui-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    SDL_setenv_unsafe("D2K_PREF_DIR",root.string().c_str(),1);  // never the player's own key
    if (!SDL_Init(0)) return 1;
    auto* surface = SDL_CreateSurface(640,400,SDL_PIXELFORMAT_RGBA32);
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    if (!renderer) {
        std::fprintf(stderr, "No software renderer: %s\n", SDL_GetError());
        return 1;
    }
    {
        Ui ui(renderer);
        Ui::ModernScope modern(ui);
        testLocal(ui,(root/"maps").string(),false);
        testLocal(ui,(root/"story").string(),true);
        testAuthor(ui,(root/"author").string());
        testOffline(ui,(root/"offline").string());
        if (argc == 3) testWebsite(ui,(root/"site").string(),argv[1],argv[2]);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    fs::remove_all(root);
    return failures ? 1 : 0;
}
