#include "platform/workshop_screen.hpp"

#include "platform/settings.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <exception>

namespace d2k::platform {
namespace ws = editor::workshop;
using render::tr;

void WorkshopScreen::editCampaign(bool create) {
    visit(Page::Compose);
    if (create) {
        id_.clear();
        story_ = {};
        story_.kind = ws::Kind::Campaign;
        chapter_ = 0;
    }
    dirty_ = false;
    language_ = ws::languageIndex(settings_.language);
    updateCover();
}

void WorkshopScreen::updateCover() {
    cover_ = story_.chapters.empty() ? ws::Overview{} : ws::overview(story_.chapters[story_.cover]);
}

void WorkshopScreen::saveCampaign() {
    stopEdit();
    Bytes bytes;
    std::string err;
    ws::Place place;
    if (!ws::encode(story_,bytes,err,&place)) {
        visit(Page::Compose);
        message(placedMessage(err,place,story_),true);
        if (place.chapter >= 0) chapter_ = place.chapter;
        return;
    }
    const auto id = ws::packageId(bytes);
    if (!store_.install(bytes,id,err)) {
        visit(Page::Compose);
        message(tr(err.c_str()),true);
        return;
    }
    dirty_ = false;
    installed_ = store_.entries();
    query_.clear();
    tab_ = 0;
    refresh(true,1,id);
    message(tr("Campaign saved. Select Upload to share it."));
}

void WorkshopScreen::pickSources() {
    visit(Page::Sources);
    source_ = 0;
    sources_.clear();
    for (const auto& pkg : editor::listPackages(user_)) {
        if (pkg.mission && pkg.playable)
            sources_.push_back({uiUtf8(pkg.name),{},pkg.dir,pkg.stem});
    }
    for (const auto& pkg : installed_) {
        if (pkg.kind == ws::Kind::Mission) sources_.push_back({pkg.title,pkg.id,{},{}});
    }
    cover_ = {};
}

void WorkshopScreen::drawSources() {
    header("Add mission", tr("Choose a saved mission. The campaign keeps its own copy."));
    std::vector<ListRow> rows;
    for (const auto& s : sources_) rows.push_back({s.title, s.id.empty() ? tr("Map editor") : tr("Installed")});
    const auto activated = ui_.list(r(18,60,604,267),rows,source_,scroll_);
    const bool available = source_ >= 0 && source_ < int(sources_.size());
    if (!available) prose(r(40,128,560,120),tr("In the map editor, save a playable mission first. You can also install a mission from the workshop."));
    if (ui_.button(r(18,363,104,26),tr("Back")) || ui_.takeBack()) {
        visit(Page::Compose);
        updateCover();
        return;
    }
    if ((ui_.button(r(443,363,179,26),tr("Add mission"),ButtonStyle::Primary,available) || activated>=0) && available) {
        const auto& src = sources_[source_];
        Package p;
        std::string err;
        ws::Place place;
        try {
            if (!(src.id.empty() ? ws::fromEditor(editor::readPackage(src.dir,src.stem),p,err,&place) : store_.open(src.id,p,err))) {
                message(placedMessage(err,place,p),true);
                return;
            }
        } catch (const std::exception&) {
            message(tr("Could not read the workshop file."),true);
            return;
        }
        if (p.kind != ws::Kind::Mission || p.chapters.size() != 1) {
            message(tr("Choose a mission first."),true);
            return;
        }
        auto& added = p.chapters.front();
        std::size_t size = added.mapBytes + added.misBytes, packed = added.packed.size();
        for (const auto& c : story_.chapters) size += c.mapBytes + c.misBytes, packed += c.packed.size();
        if (size > ws::kMaxCampaign || packed > ws::kMaxPackage || !ws::append(story_,std::move(added))) {
            message(tr("The campaign is too large. It may have up to 100 MB of maps and 32 MB as a file."),true);
            return;
        }
        chapter_ = int(story_.chapters.size()) - 1;
        dirty_ = true;
        visit(Page::Compose);
        updateCover();
    }
}

void WorkshopScreen::drawStoryList(SDL_FRect area) {
    std::vector<ListRow> rows;
    std::set<int> reachable{0};
    for (int i = 0; i < int(story_.chapters.size()); ++i) {
        const auto& c = story_.chapters[std::size_t(i)];
        std::string info;
        if (reachable.contains(i)) {
            reachable.insert(c.next.begin(),c.next.end());
            if (c.next.empty()) info = tr("End");
            else {
                info = ">";
                for (int n : c.next) info += (info == ">" ? " " : ", ") + std::to_string(n+1);
                if (info.size() > 14) info = "> " + std::to_string(c.next.front()+1) + " ...";
            }
        } else info = tr("No route");
        rows.push_back({std::to_string(i + 1)+". "+ws::title(c,language_), info});
    }
    const int pick = ui_.list(area,rows,chapter_,scroll_);
    if (rows.empty()) {
        chapter_ = 0;
        ui_.wrapped(tr("Add missions here. A win opens the routes shown on the right."),
                    {area.x+13*s_,area.y+23*s_,area.w-26*s_,area.h-32*s_},theme::kDim,ts_);
    } else if (pick >= 0) visit(Page::Briefing);
}

void WorkshopScreen::drawCompose() {
    header("Campaign editor");
    const int count = int(story_.chapters.size());
    const bool has = count > 0;
    if (ui_.button(r(444,9,178,25),tr("Add mission"),ButtonStyle::Primary,count<ws::kMaxChapters)) {
        pickSources();
        return;
    }
    field(r(18,43,346,25),10,"Campaign title",story_.title,160);
    field(r(370,43,252,25),11,"Author",story_.author,120);
    field(r(18,74,604,25),12,"Description",story_.description,8192);
    drawStoryList(r(18,106,291,156));
    if (page_ != Page::Compose) return;
    const auto move = [&](int dir) {
        stopEdit();
        if (!ws::move(story_,chapter_,chapter_+dir)) return;
        chapter_ += dir;
        dirty_ = true;
        scroll_ = Ui::kShowSelected;
        message(tr("Missions moved. Routes stay with their slots."));
    };
    if (ui_.button(r(18,269,87,25),tr("Up"),ButtonStyle::Normal,has && chapter_>0)) move(-1);
    if (ui_.button(r(111,269,87,25),tr("Down"),ButtonStyle::Normal,chapter_+1<count)) move(1);
    if (ui_.button(r(204,269,105,25),tr("Remove"),ButtonStyle::Normal,has)) {
        stopEdit();
        if (ws::remove(story_,chapter_)) {
            chapter_ = std::clamp(chapter_,0,std::max(0,count-2));
            dirty_ = true;
            scroll_ = Ui::kShowSelected;
            updateCover();
        }
        return;
    }
    if (ui_.button(r(18,301,143,26),tr("Briefings"),ButtonStyle::Normal,has)) {
        visit(Page::Briefing);
        return;
    }
    if (ui_.button(r(167,301,142,26),tr("Routes"),ButtonStyle::Normal,chapter_+1<count)) {
        link_ = 0;
        visit(Page::Links);
        return;
    }
    ui_.panel(r(316,106,306,222));
    chart(r(327,118,107,105),cover_,story_.palette);
    label(r(445,120,168,18),std::string(tr("Cover"))+(has ? "   "+std::to_string(story_.cover+1) : ""),theme::kTitle);
    if (ui_.button(r(445,145,166,26),tr("Use selected mission"),ButtonStyle::Normal,has && story_.cover != chapter_)) {
        story_.cover = chapter_;
        dirty_ = true;
        updateCover();
    }
    if (ui_.choice(r(445,179,166,27),tr("Colour"),story_.palette,{tr("Sand"),tr("Stone"),tr("Ice"),tr("Dusk")}))
        dirty_ = true;
    prose(r(328,233,282,84),story_.description.empty() ? tr("The cover uses a tactical view of your chosen mission.") : story_.description);
    if (ui_.button(r(18,363,105,26),tr("Back")) || ui_.takeBack()) {
        if (dirty_) visit(Page::Discard);
        else refresh(true,1,id_);
        return;
    }
    if (ui_.button(r(437,363,185,26),tr("Save campaign"),ButtonStyle::Primary,has)) saveCampaign();
}

void WorkshopScreen::drawLinks() {
    auto& c = story_.chapters[chapter_];
    const int count = int(story_.chapters.size());
    header("Routes",std::to_string(chapter_ + 1)+". "+ws::title(c,language_));
    std::vector<ListRow> list;
    for (int i = chapter_+1; i < count; ++i) {
        const auto name = std::to_string(i+1)+". "+ws::title(story_.chapters[i],language_);
        const bool linked = std::find(c.next.begin(),c.next.end(),i) != c.next.end();
        list.push_back({name, linked ? tr("Unlocked on victory") : ""});
    }
    const auto row = ui_.list(r(18,61,356,264),list,link_,scroll_);
    ui_.panel(r(381,61,241,264));
    prose(r(396,78,211,233),tr("Select every mission this victory should unlock. Multiple routes allow a choice. Leave the list unlinked to end a branch. Every mission must be reachable from the first."));
    const auto dest = chapter_+1+link_;
    const auto site = std::find(c.next.begin(),c.next.end(),dest);
    if ((ui_.button(r(413,363,209,26), site != c.next.end() ? tr("Remove route") : tr("Add route"),ButtonStyle::Primary,!list.empty())
        || row>=0) && dest > chapter_ && dest < count) {
        if (site == c.next.end()) {
            c.next.push_back(dest);
            std::sort(c.next.begin(),c.next.end());
        } else c.next.erase(site);
        dirty_ = true;
    }
    if (ui_.button(r(18,363,128,26),tr("Done")) || ui_.takeBack()) visit(Page::Compose);
}

void WorkshopScreen::drawBriefing() {
    auto& c = story_.chapters[chapter_];
    header("Briefings",std::to_string(chapter_+1)+". "+ws::title(c,language_));
    if (ui_.choice(r(18,57,289,26),tr("Language"),language_,
                   {ws::kLanguageNames.begin(),ws::kLanguageNames.end()})) {
        stopEdit();
        textScroll_ = 0;
    }
    const bool coop = branch_ != 0;
    if (ui_.choice(r(315,57,307,26),tr("Text"),branch_,{tr("Briefing"),tr("Co-op briefing")})) {
        stopEdit();
        textScroll_ = 0;
        return;
    }
    ws::Text& t = c.texts[language_];
    field(r(18,90,604,25),21,"Mission title",t.title,160);
    auto& value = coop ? t.coop : t.briefing;
    field(r(18,122,604,25),22,"Text",value,8192);
    ui_.panel(r(18,155,604,148));
    const auto& fallback = coop ? c.texts[0].coop : c.texts[0].briefing;
    prose(r(32,166,576,126),value.empty() ? fallback : value);
    label(r(19,311,602,21),tr("Shift+Enter starts a new line. Empty translations use the English text."),theme::kDim);
    if (ui_.button(r(18,363,106,26),tr("Done")) || ui_.takeBack()) {
        visit(Page::Compose);
        return;
    }
    auto go = [&](int offset) {
        stopEdit();
        chapter_ += offset;
        textScroll_ = 0;
    };
    if (ui_.button(r(364,363,126,26),tr("Previous"),ButtonStyle::Normal,chapter_>0)) go(-1);
    if (ui_.button(r(496,363,126,26),tr("Next"),ButtonStyle::Normal,chapter_+1<int(story_.chapters.size()))) go(1);
}

void WorkshopScreen::drawDiscard() {
    header("Campaign editor");
    ui_.panel(r(65,118,510,144));
    label(r(84,139,475,29),tr("Save the campaign before leaving?"),theme::kTitle);
    if (ui_.button(r(81,210,148,27),tr("Cancel")) || ui_.takeBack()) visit(Page::Compose);
    else if (ui_.button(r(241,210,150,27),tr("Discard"))) {
        dirty_ = false;
        story_ = {};
        refresh(true,1,id_);
    } else if (ui_.button(r(403,210,155,27),tr("Save"),ButtonStyle::Primary,!story_.chapters.empty())) saveCampaign();
}

}  // namespace d2k::platform
