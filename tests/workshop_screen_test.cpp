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

int main() {
    const auto root = fs::temp_directory_path() / ("d2k-workshop-ui-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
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
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    fs::remove_all(root);
    return failures ? 1 : 0;
}
