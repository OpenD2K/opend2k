#include "platform/workshop_screen.hpp"

namespace d2k::platform {

void Menu::openWorkshop(bool campaign, bool local) {
    stopTextInput();
    workshop_ = std::make_shared<WorkshopScreen>(window_, ui_, settings_, userMapsDir_, dataDir_, progress_);
    open(MenuPage::Workshop);
    workshop_->open(campaign ? WorkshopScreen::Entry::Campaign
                             : local ? WorkshopScreen::Entry::Installed : WorkshopScreen::Entry::Browse);
}

void Menu::showWorkshopPage(const std::string& name) {
    using Entry = WorkshopScreen::Entry;
    workshop_->open(name == "workshop-signin" ? Entry::SignIn : name == "workshop-review" ? Entry::Review
                    : name == "workshop-rate" ? Entry::Rate : Entry::Account);
}

void Menu::workshopEvent(const SDL_Event& event) {
    if (workshop_) workshop_->event(event);
}

MenuResult Menu::pageWorkshop() {
    // A plain work surface keeps authored colours legible in every graphics preset.
    backdrop({}, 0.04f);
    if (!workshop_) openWorkshop(false, true);
    auto result = workshop_->draw(st_.x, st_.y, st_.s, ts_, st_.wide, phoneText());
    if (workshop_->leaving()) {
        workshop_.reset();
        open(MenuPage::Community);
    }
    return result;
}

bool Menu::returnToWorkshop(const GameStart& start, bool won) {
    if (!start.map.starts_with("W") || start.map.size() != 28 || userMapsDir_.empty()) return false;
    auto page = std::make_shared<WorkshopScreen>(window_, ui_, settings_, userMapsDir_, dataDir_, progress_);
    if (!page->returned(start, won && start.playAsSide < 0)) return false;
    if (won && start.playAsSide < 0 && !start.skirmish) saveCommunityProgress();
    workshop_ = std::move(page);
    open(MenuPage::Workshop);
    return true;
}

}  // namespace d2k::platform
