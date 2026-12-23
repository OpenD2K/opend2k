#include "platform/workshop_screen.hpp"

#include "platform/settings.hpp"
#include "platform/user_data.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <utility>

namespace d2k::platform {
namespace ws = editor::workshop;
using render::tr;

namespace {
const char* typeName(ws::Kind kind) {
    switch (kind) {
    case ws::Kind::Map: return tr("Skirmish");
    case ws::Kind::Mission: return tr("Mission");
    case ws::Kind::Campaign: return tr("Campaign");
    }
    return "";
}
std::string dimensions(const ws::Listing& l) {
    return std::to_string(l.width) + " x " + std::to_string(l.height);
}
std::string fileSize(std::size_t n) {
    return n < ws::kMiB ? std::to_string((n+1023)/1024) + " KB" : render::trf("%.1f MB",double(n)/double(ws::kMiB));
}
std::string ratingText(const ws::Listing& l) {
    if (!l.votes) return tr("No ratings yet");
    return std::string(tr("Rating")) + "  " + std::to_string(l.tenths/10) + "." + std::to_string(l.tenths%10) + "  (" + std::to_string(l.votes) + ")";
}
std::string progressKey(const std::string& id) { return "workshop_" + id; }

bool readFile(const std::string& path, ws::Bytes& bytes) {
    // Includes document-provider URIs on mobile. Do not rely on a reported length.
    SDL_IOStream* f = SDL_IOFromFile(path.c_str(), "rb");
    if (!f) return false;
    std::array<std::uint8_t, 32768> buf;
    while (bytes.size() <= ws::kMaxPackage) {
        const auto n = SDL_ReadIO(f, buf.data(), buf.size());
        if (!n) break;
        bytes.insert(bytes.end(), buf.data(), buf.data() + n);
    }
    const bool ok = SDL_GetIOStatus(f) == SDL_IO_STATUS_EOF && bytes.size() <= ws::kMaxPackage;
    SDL_CloseIO(f);
    return ok;
}
}  // namespace

// The website speaks five of the eight languages. The English answer is translated here (render/ui_text).
std::string siteLanguage() {
    static constexpr const char* codes[] = {"en","fr","de","es","ru"};
    const int i = render::uiLanguage();
    return i >= 0 && i < 5 ? codes[i] : codes[0];
}
std::string placedMessage(const std::string& error, const ws::Place& place, const ws::Package& p) {
    std::string where;
    if (p.kind == ws::Kind::Campaign && place.chapter >= 0 && place.chapter < int(p.chapters.size()))
        where = std::to_string(place.chapter+1) + ". " + p.chapters[std::size_t(place.chapter)].texts[0].title;
    if (*place.field) {
        where += (where.empty() ? "" : " / ") + std::string(tr(place.field));
        if (place.chapter >= 0) where += std::string(" (") + ws::kLanguageNames[std::size_t(place.language)] + ")";
    }
    if (place.x >= 0) where += (where.empty() ? "" : " / ") + std::to_string(place.x) + ", " + std::to_string(place.y);
    return (where.empty() ? "" : where + ": ") + tr(error);
}

struct WorkshopScreen::FileChoice {
    std::mutex mutex;
    std::string path, suggested;
    bool done = false, failed = false;
};

WorkshopScreen::WorkshopScreen(SDL_Window* window, Ui& ui, Settings& settings, std::string user, std::string data,
                               formats::CommunityProgress& progress)
    : window_(window), ui_(ui), settings_(settings), user_(std::move(user)), data_(std::move(data)), store_(user_),
      progress_(&progress), client_(workshop::serverAddress(settings.workshopAddress())), signer_(client_.server()), older_(client_.server()),
      keyFile_(prefPath(), client_.server()), login_(keyFile_.load()) {}

WorkshopScreen::WorkshopScreen(SDL_Window* window, Ui& ui, Settings& settings, std::string data, Package saved)
    : window_(window), ui_(ui), settings_(settings), data_(std::move(data)), store_(user_),
      client_(workshop::serverAddress(settings.workshopAddress())), signer_(client_.server()), older_(client_.server()), keyFile_(prefPath(), client_.server()),
      login_(keyFile_.load()), story_(std::move(saved)) {
    visit(Page::Review);
    updateCover();
}

void WorkshopScreen::label(SDL_FRect box, const std::string& text, Colour colour, float scale) {
    const auto size = scale ? scale : ts_;
    ui_.text(ui_.ellipsize(text, box.w, size), box.x, box.y + (box.h - ui_.textHeight(size)) * 0.5f, colour, size);
}

// The whole text in the box: smaller when it has to be, scrolled never.
void WorkshopScreen::fitted(SDL_FRect box, const std::string& text, Colour colour) {
    const auto size = ui_.fitScale(text, box, {ts_, ts_*.93f, ts_*.86f, ts_*.8f, ts_*.74f, ts_*.68f, ts_*.62f});
    ui_.wrapped(text, box, colour, size);
}

void WorkshopScreen::prose(SDL_FRect box, const std::string& text) {
    const float bar = std::max(5.f, s_ * 5);
    SDL_FRect inner = box;
    inner.w -= bar + 3 * s_;
    const auto height = ui_.wrapped(text, inner, theme::kText, ts_, 0, false);
    const auto top = ui_.beginScroll(box, textScroll_, height, bar);
    ui_.wrapped(text, inner, theme::kText, ts_, box.y - top);
    ui_.endScroll();
}

void WorkshopScreen::event(const SDL_Event& ev) {
    if (!focus_) return;
    const bool paragraphs = edit_ == 12 || edit_ == 22;  // campaign description or mission briefing
    if (paragraphs && line_.composition.empty() && ev.type == SDL_EVENT_KEY_DOWN &&
        (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) && (ev.key.mod & SDL_KMOD_SHIFT)) {
        ui_.takeActivate();
        line_.insert("\n", true);
    } else {
        const auto action = ui_.editLine(line_, ev, paragraphs);
        if (action == Ui::TextResult::Submit || action == Ui::TextResult::Cancel) {
            submit_ = action == Ui::TextResult::Submit && page_ == Page::Library;
            stopEdit(action == Ui::TextResult::Cancel);
            return;
        }
    }
    if (*focus_ != line_.value) {
        *focus_ = line_.value;
        if (page_ != Page::Library) dirty_ = true;
        textScroll_ = 0;
    }
}

void WorkshopScreen::stopEdit(bool restore) {
    if (focus_) {
        if (restore) *focus_ = previous_;
        if (window_) SDL_StopTextInput(window_);
    }
    focus_ = nullptr;
    edit_ = 0;
}

bool WorkshopScreen::field(SDL_FRect rect, int id, const char* title, std::string& value, std::size_t limit) {
    bool hot = false;
    const bool select = ui_.hotspot(rect, &hot, false);
    if (focus_ && edit_ == id && ui_.clicked() && !ui_.overField(rect)) stopEdit();
    if (select && edit_ != id) {
        stopEdit();
        previous_ = value;
        focus_ = &value;
        edit_ = id;
        line_.start(value, limit);
        ui_.startText(window_);
    }
    const bool typing = edit_ == id;
    // Keep offsets byte-compatible with the line editor. Full paragraphs are shown in the panel below.
    std::string visible = value;
    std::replace(visible.begin(), visible.end(), '\n', ' ');
    if (!typing) {
        // textField reserves a right margin and cursor. Leave room for both to keep the first glyph.
        const float left = std::max(rect.w*.34f, ui_.textWidth(tr(title),ts_)+14*ts_);
        visible = ui_.ellipsize(visible,rect.w-left-7*ts_-ui_.textWidth("_",ts_),ts_);
    }
    ui_.textField(rect, tr(title), visible, typing, false, typing ? &line_ : nullptr, ts_);
    if (typing || hot) ui_.outline(rect, typing ? theme::kTitle : theme::kAccent, 1);
    return typing;
}

// The same four palettes as the web gallery. Draw terrain runs first, then points on top so a
// single starting flag remains legible even when the map is 1024 cells across.
void WorkshopScreen::chart(SDL_FRect box, const ws::Overview& grid, int palette) {
    static constexpr unsigned colours[4][5] = {
        {0xce9654, 0xb07944, 0x754631, 0x432b26, 0xfa6925}, {0xe1ba7d, 0xbc8953, 0x635340, 0x37312b, 0xe55520},
        {0x7da9ab, 0x648e96, 0x495969, 0x2a2a3d, 0xfb883d}, {0xba7853, 0x965c46, 0x604047, 0x342535, 0xffb444}};
    ui_.fill(box, {13, 9, 6, 235});
    ui_.outline(box, theme::kEdge, 1);
    if (!grid.width || !grid.height || grid.cells.size() != std::size_t(grid.width * grid.height)) return;
    const float step = std::min((box.w - 6*s_) / grid.width, (box.h - 6*s_) / grid.height);
    const float ox = box.x + (box.w - step*grid.width) * .5f;
    const float oy = box.y + (box.h - step*grid.height) * .5f;
    const auto cell = [&](int x, int y) { return grid.cells[std::size_t(y * grid.width + x)]; };
    for (int y = 0; y < grid.height; ++y) {
        for (int x = 0; x < grid.width;) {
            const char ch = cell(x,y);
            int end = x+1;
            while (end < grid.width && cell(end,y) == ch) ++end;
            const auto idx = ch == 'd' ? 1 : ch == 'r' ? 2 : ch == 'c' ? 3 : ch == 'p' ? 4 : 0;
            const auto rgb = colours[std::clamp(palette,0,3)][idx];
            const float X = std::round(ox+x*step), Y = std::round(oy+y*step);
            ui_.fill({X, Y, std::round(ox + end*step)-X, std::round(oy+(y+1)*step)-Y},
                     {Uint8(rgb>>16), Uint8(rgb>>8), Uint8(rgb), 255});
            x = end;
        }
    }
    for (int y = 0; y < grid.height; ++y)
        for (int x = 0; x < grid.width; ++x) {
            const auto ch = cell(x,y);
            if (ch != 'b' && ch != 'x') continue;
            const float a = std::max(1.0f, (ch=='x' ? 1.65f : .91f)*s_);
            const float X = ox+(x+.5f)*step, Y = oy+(y+.5f)*step;
            ui_.fill({X-a-1, Y-a-1, a*2+2, a*2+2}, {32,24,18,255});
            ui_.fill({X-a, Y-a, a*2, a*2}, ch == 'x' ? Colour{155,248,255,255} : Colour{255,220,75,255});
        }
}

void WorkshopScreen::header(const char* title, const std::string& detail) {
    label(r(18,7,shareOnly() ? 600 : 333,27),tr(title),theme::kTitle,1.34f*s_);
    if (!detail.empty()) label(r(19,31,601,18),detail,theme::kDim);
}

void WorkshopScreen::message(const std::string& text, bool failure) {
    status_ = text;
    failed_ = failure;
}

void WorkshopScreen::visit(Page p) {
    stopEdit();
    page_ = p;
    message({});
    ui_.resetFocus();
    scroll_ = Ui::kShowSelected;
    textScroll_ = 0;
    submit_ = false;
    declared_ = false;
}

void WorkshopScreen::open(Entry e) {
    if (shareOnly()) return;
    installed_ = store_.entries();
    rateFirst_ = e == Entry::Rate;
    if (e == Entry::Campaign) editCampaign(true);
    else if (e == Entry::Account) openAccount();
    else if (e == Entry::SignIn) startSignIn();
    else refresh(e == Entry::Installed || e == Entry::Review);
    if (e == Entry::Review && !rows_.empty()) run(Action::Publish,rows_.front().id);
}

void WorkshopScreen::refresh(bool local, int number, const std::string& select) {
    visit(Page::Library);
    local_ = local;
    selected_ = 0;
    listScroll_ = 0;
    rows_.clear();
    more_ = false;
    offline_.clear();
    number_ = std::clamp(number, 1, 99999);
    if (local_) {
        browseLocal(select);
        return;
    }
    workshop::Query q;
    q.kind = tab_ == 1 ? "map" : tab_ == 2 ? "mission" : tab_ == 3 ? "campaign" : "";
    q.page = number_;
    q.search = query_;
    q.popular = sort_ != 0;
    action_ = Action::Browse;
    busy_ = tr("Loading...");
    client_.browse(std::move(q), terms_.version ? "" : siteLanguage());
}

void WorkshopScreen::browseLocal(const std::string& select) {
    for (const auto& entry : installed_) {
        if (tab_ && (entry.damaged || int(entry.kind) + 1 != tab_)) continue;
        if (!query_.empty() && !SDL_strcasestr((entry.title + " " + entry.author + " " + entry.description).c_str(), query_.c_str()))
            continue;
        if (entry.id == select) {
            selected_ = int(rows_.size());
            listScroll_ = Ui::kShowSelected;
        }
        rows_.push_back(entry);
    }
}

bool WorkshopScreen::installed(const std::string& id) const {
    return std::any_of(installed_.begin(), installed_.end(), [&](const Listing& l) { return l.id == id; });
}

bool WorkshopScreen::restore(const std::string& id, int chapter) {
    stopEdit();
    std::string error;
    if (!store_.open(id, story_, error)) {
        message(tr(error.c_str()),true);
        return false;
    }
    wins_.clear();
    cover_ = {};
    id_ = id;
    const int count = int(story_.chapters.size());
    for (int i = 0; i < count; ++i)
        if (progress_->isWon(progressKey(id), Store::stem(id, i))) wins_.insert(i);
    chapter_ = std::clamp(chapter, 0, count - 1);
    dirty_ = false;
    return true;
}

bool WorkshopScreen::returned(const GameStart& start, bool won) {
    if (shareOnly()) return false;
    const auto found = store_.identify(start.map);
    if (found.chapter < 0 || store_.directory(found.id, found.chapter) != start.contentOverlay) return false;
    if (!restore(found.id, found.chapter)) return false;
    installed_ = store_.entries();
    local_ = true;
    if (won && !start.skirmish) {
        progress_->markWon(progressKey(found.id), Store::stem(found.id, found.chapter));
        wins_.insert(found.chapter);
        for (int next : story_.chapters[found.chapter].next)
            if (!wins_.contains(next)) {
                chapter_ = next;
                break;
            }
    }
    refresh(true, 1, found.id);
    if (story_.kind == ws::Kind::Campaign) visit(Page::Missions);
    return true;
}

void WorkshopScreen::play() {
    if (!ws::unlocked(story_, chapter_, wins_)) return;
    std::string error;
    if (!store_.ready(id_, story_, chapter_, error)) {
        message(tr(error.c_str()),true);
        return;
    }
    const auto& c = story_.chapters[chapter_];
    const int lang = ws::languageIndex(settings_.language);
    UserMap info;
    info.stem = Store::stem(id_, chapter_);
    info.dir = store_.directory(id_, chapter_);
    info.mission = story_.kind != ws::Kind::Map;
    info.name = ws::title(c, lang);
    info.description = ws::briefing(c, lang);
    if (info.dir.empty()) {
        message(tr("Could not read the workshop file."), true);
        return;
    }
    result_.kind = MenuResult::Start;
    auto& s = result_.start;
    s = userMapStart(info);
    s.sk.difficulty = settings_.skirmishDifficulty;
    if (!info.mission) {
        // Quick play uses free starting positions and at least one opponent. The normal start
        // path fills the optional game rules from Settings just as for editor tests.
        s.sk.playerHouse = settings_.skirmishHouse;
        s.sk.aiPlayers = std::clamp(settings_.skirmishAi, 1, c.players - 1);
        s.sk.techLevel = settings_.skirmishTech;
        s.sk.startingCredits = std::uint32_t(settings_.skirmishCredits);
        s.readyBasesRule = settings_.skirmishKit;
        s.sk.unitCount = settings_.skirmishUnits;
        s.sk.playerColor = settings_.skirmishColour;
        s.sk.worms = std::clamp(settings_.skirmishWorms, 0, 3);
        s.sk.crates = settings_.skirmishCrates;
    }
}

void WorkshopScreen::copy() {
    std::string stem, error;
    if (!store_.editCopy(story_, chapter_, data_, stem, error)) {
        message(tr(error.c_str()),true);
        return;
    }
    result_.kind = MenuResult::Editor;
    result_.path = stem;
}

void WorkshopScreen::run(Action action, const std::string& id) {
    stopEdit();
    if (!installed(id)) {
        action_ = action;
        busy_ = tr("Downloading...");
        const auto listed = std::find_if(rows_.begin(), rows_.end(), [&](const Listing& l) { return l.id == id; });
        if (listed != rows_.end()) client_.download(*listed, store_);
        return;
    }
    if (!restore(id)) return;
    if (action == Action::Copy) {
        if (story_.kind == ws::Kind::Campaign) editCampaign(false);
        else copy();
    } else if (action == Action::Publish) {
        visit(Page::Review);
        asked_ = false;  // the terms and the limits of this moment
        updateCover();
    } else if (action == Action::Open || story_.kind == ws::Kind::Campaign) {
        if (action == Action::Play) {
            for (int i = 0; i < int(story_.chapters.size()); ++i)
                if (ws::unlocked(story_, i, wins_) && !wins_.contains(i)) {
                    chapter_ = i;
                    break;
                }
            play();
        } else visit(Page::Missions);
    } else if (action == Action::Play) play();
}

void WorkshopScreen::finish(workshop::Reply& reply) {
    using workshop::Operation;
    if (reply.cancelled) {
        // Never leave an empty catalogue between the player and an installed game.
        if (reply.operation == Operation::Browse) refresh(true);
        else if (reply.operation == Operation::SignOut) online(reply);
        else if (reply.operation == Operation::Delete) openAccount();
        else if (reply.operation == Operation::Account && page_ == Page::Review) asked_ = true, offline_ = tr("Cancelled");
        else if (reply.operation == Operation::Account) refresh(true);
        return;
    }
    if (reply.trouble == workshop::Trouble::SignIn) forgetKey(reply.key);
    if (reply.terms.version) terms_ = std::move(reply.terms);
    switch (reply.operation) {
    case Operation::Browse:
        // The page itself says why it is empty. The library is one tab away.
        if (!reply.ok()) offline_ = tr(reply.error.c_str());
        rows_ = std::move(reply.items);
        more_ = reply.more;
        if (std::exchange(rateFirst_,false) && !rows_.empty()) rate(Listing(rows_.front()));
        return;
    case Operation::Download:
    case Operation::Import:
        if (!reply.ok()) {
            for (auto& fresh : reply.items)
                for (auto& row : rows_) if (row.item == fresh.item) row = fresh;
            message(tr(reply.error.c_str()),true);
            return;
        }
        installed_ = store_.entries();
        if (!installed(reply.id)) message(tr("Could not install this workshop item."), true);
        else if (reply.operation == Operation::Import) {
            tab_ = 0;
            query_.clear();
            refresh(true,1,reply.id);
            message(tr("Installed"));
        } else if (action_ != Action::Install) run(action_, reply.id);
        else message(tr("Installed"));
        return;
    default: online(reply);
    }
}

void WorkshopScreen::chooseFile(bool save) {
    stopEdit();
    message({});
    file_ = std::make_shared<FileChoice>();
    static const SDL_DialogFileFilter filter{"OpenD2K Workshop", "d2kwork"};
    // The file dialog may outlive this screen. The callback owns its reference until it returns.
    auto* user = new std::shared_ptr<FileChoice>(file_);
    auto cb = [](void* opaque, const char* const* names, int) {
        std::unique_ptr<std::shared_ptr<FileChoice>> ptr(static_cast<std::shared_ptr<FileChoice>*>(opaque));
        auto& f = **ptr;
        const std::lock_guard lock(f.mutex);
        if (names && names[0]) f.path = names[0];
        f.failed = !names;
        f.done = true;
    };
    if (save) {
        file_->suggested = shareOnly() ? "OpenD2K.d2kwork" : "OpenD2K-" + id_.substr(0, 16) + ".d2kwork";
        SDL_ShowSaveFileDialog(cb, user, window_, &filter, 1, file_->suggested.c_str());
    } else {
#ifdef __ANDROID__
        SDL_ShowOpenFileDialog(cb, user, window_, nullptr, 0, nullptr, false);
#else
        SDL_ShowOpenFileDialog(cb, user, window_, &filter, 1, nullptr, false);
#endif
    }
}

void WorkshopScreen::fileResult() {
    const auto f = file_;
    {
        const std::lock_guard lock(f->mutex);
        if (!f->done) return;
    }
    file_.reset();
    if (f->failed) {
        message(tr("File selection is unavailable."),true);
        return;
    }
    if (f->path.empty()) return;
    Bytes bytes;
    std::string err;
    if (f->suggested.empty()) {
        if (!readFile(f->path, bytes)) {
            message(tr("Could not read the workshop file."), true);
            return;
        }
        busy_ = tr("Checking the maps…");
        client_.import(std::move(bytes),store_);
    } else {
        ws::Place place;
        if (shareOnly()) {
            if (!ws::encode(story_,bytes,err,&place) || !ws::canShare(story_,data_,err,&place)) {
                message(placedMessage(err,place,story_),true);
                return;
            }
        } else if (!ws::readArchive(store_.archive(id_), bytes, err) || ws::packageId(bytes) != id_) {
            message(tr("The installed workshop file has changed."),true);
            return;
        } else if (ws::isOldFormat(bytes)) {
            // Made by a test version: other players and the website read format 2 only.
            Package again;
            if (!ws::encode(story_,bytes,err,&place) || !ws::decode(bytes,again,err)) {
                message(placedMessage(err,place,story_),true);
                return;
            }
        }
        auto dest = f->path;
        if (!dest.starts_with("content://") && !dest.ends_with(".d2kwork")) dest += ".d2kwork";
        SDL_IOStream* out = SDL_IOFromFile(dest.c_str(), "wb");
        bool ok = out && SDL_WriteIO(out, bytes.data(), bytes.size()) == bytes.size();
        if (out && !SDL_CloseIO(out)) ok = false;
        message(ok ? tr("Workshop file saved.") : tr("Could not save the workshop file."),!ok);
    }
}

void WorkshopScreen::drawLibrary() {
    header("Community workshop");
    if (ui_.button(r(355,9,119,24),tr("Import..."))) {
        chooseFile(false);
        return;
    }
    if (ui_.button(r(481,9,141,24),tr("Campaign editor"))) {
        editCampaign(true);
        return;
    }
    if (drawTabs(local_ ? Shelf::Library : Shelf::Browse)) return;
    if (ui_.choice(r(local_ ? 326 : 316,43,local_ ? 150 : 140,25),tr("Type"),tab_,{tr("All"),tr("Maps"),tr("Missions"),tr("Campaigns")})) {
        refresh(local_);
        return;
    }
    if (!local_ && ui_.choice(r(460,43,162,25),tr("Sort"),sort_,{tr("Newest"),tr("Most popular")})) {
        refresh(false);
        return;
    }
    if (local_) label(r(486,43,136,25),tr("Available offline"),theme::kDim);
    if (!local_ && !offline_.empty()) {
        ui_.panel(r(18,106,604,164));
        ui_.wrapped(offline_,r(100,140,440,70),theme::kText,ts_);
        if (ui_.button(r(240,222,160,25),tr("Try again"),ButtonStyle::Primary)) refresh(false);
        if (ui_.button(r(18,363,93,26),tr("Back")) || ui_.takeBack()) leaving_ = true;
        return;
    }
    field(r(18,75,223,24),1,"Search",query_,160);
    if (ui_.button(r(247,75,64,24),tr("Find")) || submit_) {
        refresh(local_);
        return;
    }
    std::vector<ListRow> list;
    for (const auto& a : rows_) list.push_back({a.damaged ? tr("Damaged file") : a.title, a.damaged ? "" : typeName(a.kind)});
    const int old = selected_;
    // Online the lower part belongs to the notice about the makers.
    const float lift = local_ ? 0.f : 40.f;
    const int row = ui_.list(r(18,106,293,201-lift), list, selected_, listScroll_);
    if (selected_ != old) textScroll_ = 0;
    const Listing* item = selected_ >= 0 && selected_ < int(rows_.size()) ? &rows_[selected_] : nullptr;
    const Listing* shelved = local_ ? item : nullptr;  // what Remove works on
    ui_.panel(r(319,75,303,232-lift));
    if (item && item->damaged) {
        prose(r(338,116,268,163),tr("This file is damaged or was made by an older test version. You can remove it and install the creation again."));
        item = nullptr;
    } else if (item) {
        const auto& l = *item;
        label(r(330,81,281,21),l.title,theme::kTitle,std::min(ts_+.5f,s_*1.24f));
        chart(r(330,106,112,112),l.preview,l.palette);
        std::vector<std::pair<std::string,Colour>> facts{{l.author.empty() ? typeName(l.kind) : l.author, theme::kAccent}};
        if (!local_) facts.push_back({std::string(tr("Uploaded by")) + " " + l.uploader, theme::kDim});
        facts.push_back({dimensions(l) + "   " + tr(ws::terrainName(l.terrain)), theme::kText});
        facts.push_back({(l.kind == ws::Kind::Map ? std::string(tr("Players")) + "  " + std::to_string(l.players)
                                                  : std::string(tr("Missions")) + "  " + std::to_string(l.count)) +
                         "     " + fileSize(l.bytes), theme::kText});
        if (!local_) {
            facts.push_back({std::string(tr("Downloads")) + "  " + std::to_string(l.downloads), theme::kDim});
            facts.push_back({ratingText(l), theme::kDim});
        }
        if (installed(l.id)) facts.push_back({tr("Installed"), theme::kAccent});
        for (std::size_t i = 0; i < facts.size(); ++i) label(r(452,106+16.f*float(i),159,16),facts[i].first,facts[i].second);
        prose(r(330,224,281,75-lift),l.description);
    } else {
        prose(r(338,116,268,163),local_ && installed_.empty()
            ? tr("No installed creations yet. Browse the workshop or import a .d2kwork file.")
            : !local_ && query_.empty() && !tab_ ? tr("No creations yet. Share a map from the editor to start the collection.")
            : tr("No results. Try another search."));
    }
    const bool ready = item && installed(item->id);
    if (local_) {
        if (ui_.button(r(18,315,143,23),tr("Export..."),ButtonStyle::Normal,ready) && restore(item->id)) {
            chooseFile(true);
            return;
        }
        if (ui_.button(r(168,315,143,23),tr("Upload..."),ButtonStyle::Normal,ready)) {
            run(Action::Publish,item->id);
            return;
        }
    } else {
        if (more_ || number_ > 1) {
            if (ui_.button(r(18,273,100,23),tr("Previous"),ButtonStyle::Normal,number_>1)) {
                refresh(false,number_-1);
                return;
            }
            label(r(147,273,53,23),std::to_string(number_),theme::kTitle);
            if (ui_.button(r(211,273,100,23),tr("Next"),ButtonStyle::Normal,more_)) {
                refresh(false,number_+1);
                return;
            }
        }
        std::string notice = tr(terms_.notice);
        if (!terms_.contact.empty()) notice += std::string(" ") + tr("Copyright complaints and questions:") + " " + terms_.contact;
        fitted(r(20,300,600,38),notice,theme::kDim);
        if (ui_.button(r(319,273,145,23),tr("Rate or report"),ButtonStyle::Normal,item)) {
            rate(*item);
            return;
        }
    }
    const float row2 = local_ ? 315.f : 273.f;
    if (local_ && ui_.button(r(319,row2,145,23),tr("Edit a copy"),ButtonStyle::Normal,item)) {
        run(Action::Copy, item->id);
        return;
    }
    if (shelved && ui_.button(r(118,363,125,26),tr("Remove..."))) {
        item_ = *shelved;
        visit(Page::Remove);
        return;
    }
    const char* openText = !ready ? tr("Install") : item->kind == ws::Kind::Campaign ? tr("Choose mission") : tr("Open");
    if (ui_.button(r(471,row2,151,23),openText,ButtonStyle::Normal,item)) {
        run(ready ? Action::Open : Action::Install,item->id);
        return;
    }
    if (ui_.button(r(18,363,93,26),tr("Back")) || ui_.takeBack()) {
        stopEdit();
        leaving_ = true;
        return;
    }
    if ((ui_.button(r(415,363,207,26),ready ? tr("Play") : tr("Download and play"),ButtonStyle::Primary,item)
         || row >= 0) && item) run(Action::Play,item->id);
}

void WorkshopScreen::drawMissions() {
    const auto lang = ws::languageIndex(settings_.language);
    header(typeName(story_.kind),story_.title);
    std::vector<ListRow> missions;
    for (int i = 0; i < int(story_.chapters.size()); ++i) {
        const auto& c = story_.chapters[i];
        const char* state = wins_.contains(i) ? tr("Won") : ws::unlocked(story_,i,wins_) ? "" : tr("Locked");
        missions.push_back({std::to_string(i+1) + ". " + ws::title(c,lang),state});
    }
    const int old = chapter_;
    const auto activated = ui_.list(r(18,58,272,248),missions,chapter_,scroll_);
    if (chapter_ != old || cover_.cells.empty()) {
        std::string error;
        if (!ws::inspect(story_.chapters[chapter_],story_.kind,error)) message(tr(error.c_str()),true);
        cover_ = ws::overview(story_.chapters[chapter_]);
        textScroll_ = 0;
    }
    const auto& c = story_.chapters[chapter_];
    const bool canPlay = ws::unlocked(story_,chapter_,wins_);
    ui_.panel(r(298,58,324,248));
    chart(r(310,69,105,105),cover_,story_.palette);
    label(r(425,72,187,24),ws::title(c,lang),theme::kTitle);
    label(r(425,100,186,20),std::string(tr(ws::terrainName(c.terrain)))+"    "+std::to_string(c.width)+" x "+std::to_string(c.height),theme::kDim);
    label(r(425,130,181,19),canPlay ? tr("Briefing") : tr("Locked"),theme::kAccent);
    std::string routes;
    const auto add = [&](int v) { routes += (routes.empty() ? " " : ", ") + std::to_string(v+1); };
    if (canPlay) {
        for (auto v : c.next) add(v);
    } else {
        for (int v = 0; v < chapter_; ++v) {
            const auto& links = story_.chapters[v].next;
            if (std::find(links.begin(),links.end(),chapter_) != links.end()) add(v);
        }
    }
    if (!routes.empty()) label(r(425,151,181,19),std::string(canPlay ? tr("Unlocks") : tr("Requires")) + routes);
    const auto text = ws::briefing(c,lang);
    prose(r(310,181,300,116),canPlay ? (text.empty() ? story_.description : text) : tr("Win a linked mission to unlock this one."));
    if (ui_.button(r(18,314,272,25),tr("Edit a copy"))) {
        copy();
        return;
    }
    if (ui_.choice(r(298,314,324,25),tr("Difficulty"),settings_.skirmishDifficulty,{tr("Easy"),tr("Normal"),tr("Hard")}))
        textScroll_ = 0;
    if (ui_.button(r(18,363,93,26),tr("Back")) || ui_.takeBack()) {
        visit(Page::Library);
        return;
    }
    if (story_.kind == ws::Kind::Campaign && ui_.button(r(242,363,173,26),tr("Campaign editor"))) {
        editCampaign(false);
        return;
    }
    if ((ui_.button(r(422,363,200,26),tr("Play"),ButtonStyle::Primary,canPlay) || activated >= 0) && canPlay) play();
}

bool WorkshopScreen::drawTabs(Shelf here) {
    const auto tab = [&](float x, float w, const char* text, Shelf s) {
        return ui_.button(r(x,43,w,25),tr(text),here == s ? ButtonStyle::Primary : ButtonStyle::Subtle);
    };
    if (tab(18,92,"Browse",Shelf::Browse)) refresh(false);
    else if (tab(113,92,"Library",Shelf::Library)) refresh(true);
    else if (tab(208,104,"My workshop",Shelf::Mine)) openAccount();
    else return false;
    return true;
}

MenuResult WorkshopScreen::draw(float x, float y, float scale, float textScale, float wide, bool phone) {
    result_ = {};
    x_ = x; y_ = y; s_ = scale; wide_ = wide;
    // The map and labels share a stage. Enlarge the default compact list font only once, also at 4K.
    ts_ = std::min(std::max(textScale, 0.88f*scale), (phone ? 1.2f : 1.04f)*scale);
    ui_.bodyScale = ts_;
    ui_.textScale = std::min(ui_.textScale, (phone ? 1.32f : 1.13f)*scale);
    ui_.minRowH = std::max(ui_.minRowH, 22.0f*scale);
    if (file_) fileResult();
    workshop::Reply reply;
    if (client_.poll(reply)) finish(reply);
    pollSignIn();
    pollOlder();
    if (leaving_ || result_.kind != MenuResult::None) return std::move(result_);
    if (client_.pending() || file_) {
        header("Community workshop");
        ui_.panel(r(100,138,440,102));
        const bool sending = !file_ && client_.sentPercent() > 0;
        const bool sent = sending && client_.sentPercent() == 100;
        const auto text = file_ ? tr("Choose a workshop file")
                        : sent ? tr("Everything is sent and is being checked. You can close this window; the result is under My workshop.")
                        : sending ? render::trf("Sending: %d%%",client_.sentPercent()) : busy_;
        fitted(r(118,152,407,38),text,theme::kTitle);
        if (!file_ && (ui_.button(r(240,200,160,25),sent ? tr("Close") : tr("Cancel")) || ui_.takeBack())) client_.cancel();
        return {};
    }
    if (focus_ && ui_.takeBack()) stopEdit(true);
    switch (page_) {
    case Page::Library: drawLibrary(); break;
    case Page::Missions: drawMissions(); break;
    case Page::Review: drawReview(); break;
    case Page::Compose: drawCompose(); break;
    case Page::Sources: drawSources(); break;
    case Page::Links: drawLinks(); break;
    case Page::Briefing: drawBriefing(); break;
    case Page::Discard: drawDiscard(); break;
    case Page::Account: drawAccount(); break;
    case Page::SignIn: drawSignIn(); break;
    case Page::Rate: drawRate(); break;
    case Page::Delete: drawDelete(); break;
    case Page::Remove: drawRemove(); break;
    }
    if (!status_.empty()) fitted(r(20,340,600,22),status_,failed_ ? theme::kBad : theme::kAccent);
    return std::move(result_);
}

}  // namespace d2k::platform
