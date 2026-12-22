#pragma once
// Enhanced in-game UI: the top of the right-hand column and the readouts along the top edge,
// drawn with the modern procedural skin (UiSkin):
//  - the column background (brushed graphite, house-colour accent on the battlefield edge),
//  - the minimap frame (radarRect(); the session draws the minimap or the radar-off screen),
//  - the command buttons with vector icons: repair, sell (click modes), guard, retreat, and
//    UPGRADE / STARPORT (enabled under the original's conditions: something upgradable / a
//    starport; they open the production panel's Special sections),
//  - "Transfers to allies" (multiplayer, when the lobby rule allows it): GIVE (the selected units) and 500 / 1000 /
//    5000 (credits) above the minimap, away from routine production clicks,
//  - top: OPTIONS (pause menu), the power readout (lamp, output / demand), the credits readout and
//    the mission timer when one runs.
// Drawing only reads the World; clicks become CommandActions for the session.

#include "game/world.hpp"
#include "render/ui_skin.hpp"

#include <string>
#include <vector>

namespace d2k::render {

struct CommandAction {
    enum Kind { None, Options, RepairMode, RepairBuildings, RepairVehicles, SellMode, Guard, Retreat, Upgrade, Starport, GiveUnits, SendCredits } kind = None;
    int amount = 0;  // SendCredits
    int recipient = -1;  // ally shown when the transfer was pressed
};

class CommandPanel {
public:
    explicit CommandPanel(UiSkin& skin) : skin_(skin) {}

    // Both drawing and picking use the same absolute HUD coordinates.
    void layout(float panelX, int right, int outH, bool compact = false, bool repairButtons = false, bool largeMap = false,
                int left = 0);
    static constexpr float kBlockH = 212;  // original pixels: minimap + command rows
    float blockBottom() const;
    // A negative side disables the corresponding type of transfer.
    void setCoop(int give, int credits, const std::string& partner, bool hasUnits) {
        if ((pressed_ == kGive && (coopGive_ != give || !hasUnits)) ||
            (pressed_ >= kCr500 && coopCredits_ != credits)) pressed_ = -1;
        coopGive_ = give;
        coopCredits_ = credits;
        coopRow_ = give >= 0 || credits >= 0;
        coopPartner_ = partner;
        coopHasUnits_ = hasUnits;
    }
    SDL_FRect radarRect() const;
    SDL_FRect creditsRect() const;
    float topBarH() const { return skin_.px(compact_ ? 26 : 22); }

    // cursorMode: the session's click mode (2 repair, 3 sell) shows its button active.
    // upgradeLit / starportLit: the production panel shows that section.
    // mouseX / mouseY: hover.
    void drawBlock(const game::World& w, int side, int cursorMode, bool upgradeLit, bool starportLit, float mouseX = -1,
                   float mouseY = -1);
    void setRepairBoxHint(bool on) { repairBoxHint_ = on; }
    // Upgrade reminder: 0..1 = the glow of the UPGRADE button this frame (shown only while an upgrade can start);
    // negative = off (Settings::upgradeReminder). Presentation only.
    void setUpgradePulse(float p) { upgradePulse_ = p; }
    void drawTopBar(const game::World& w, int side, float mouseX = -1, float mouseY = -1);

    CommandAction mouseDown(float x, float y, int button, const game::World& w, int side);
    // Options and transfers need both a press and a release on the same button.
    bool waitingForRelease() const { return pressed_ >= kOptions; }
    void cancelPress() { pressed_ = -1; }
    CommandAction mouseUp(float x, float y);
    bool contains(float x, float y) const;
    std::vector<UiSkin::TipLine> tooltipAt(float x, float y, const game::World& w, int side) const;
    // Gamepad panel mode: the enabled buttons' rectangles.
    std::vector<SDL_FRect> navButtons(const game::World& w, int side) const;

private:
    enum Btn { kRepair, kRepairBuildings, kRepairVehicles, kSell, kGuard, kRetreat,
               kUpgrade, kStarport, kOptions, kGive, kCr500, kCr1000, kCr5000, kCount };
    bool visible(int b) const;
    float toolsHeight() const { return largeMap_ ? 22.0f : 0.0f; }
    bool largeMap_ = false;
    float radarOffset() const;
    SDL_FRect buttonRect(int b) const;
    bool enabled(int b, const game::World& w, int side) const;
    int hit(float x, float y) const;
    SDL_FRect powerRect() const;
    SDL_FRect timerRect() const;

    UiSkin& skin_;
    bool compact_ = false, repairButtons_ = false, repairBoxHint_ = false;
    float panelX_ = 0;
    int left_ = 0, right_ = 0, outH_ = 0;
    int pressed_ = -1;
    float upgradePulse_ = -1;
    bool timerShown_ = false;
    bool coopRow_ = false, coopHasUnits_ = false;
    int coopGive_ = -1, coopCredits_ = -1;
    std::string coopPartner_;
};

}  // namespace d2k::render
