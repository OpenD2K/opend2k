#pragma once
// The same workshop opens from the Community page in both menu styles. The UI never names a
// file using server text. Local campaigns are saved as snapshots under the active user map root.
#include "platform/menu.hpp"
#include "platform/ui.hpp"
#include "platform/ui_line.hpp"
#include "platform/qr_code.hpp"
#include "platform/workshop_client.hpp"

#include <optional>

namespace d2k::platform {

class WorkshopScreen {
public:
    WorkshopScreen(SDL_Window* window, Ui& ui, Settings& settings, std::string user, std::string data,
                   formats::CommunityProgress& progress);
    // Modal preview of a saved map in the editor. No access to campaigns or the online catalogue.
    WorkshopScreen(SDL_Window* window, Ui& ui, Settings& settings, std::string data,
                   editor::workshop::Package saved);
    bool published() const { return published_; }
    enum class Entry { Browse, Installed, Campaign, Account, SignIn, Review, Rate };  // from SignIn on: screenshots
    void open(Entry e);
    bool returned(const GameStart& start, bool won);
    void event(const SDL_Event& event);
    // wide: the stage's x stretch, phone: larger text (Menu::phoneText, GitHub #109).
    MenuResult draw(float x, float y, float scale, float textScale, float wide = 1, bool phone = false);
    bool leaving() const { return leaving_; }
    const std::string& signInCode() const { return code_.code; }  // on the screen now (tests)
    std::size_t ownCreations() const { return mine_.size(); }  // tests
    bool loadingOlder() const { return olderPage_ > 0; }
    bool waiting() const { return client_.pending() || signer_.pending(); }  // for an answer (tests, screenshots)

private:
    using Listing = editor::workshop::Listing;
    using Package = editor::workshop::Package;
    using Bytes = editor::workshop::Bytes;
    using Store = editor::workshop::Store;
    enum class Page { Library, Missions, Compose, Sources, Links, Briefing, Review, Discard, Account, SignIn, Rate, Delete, Remove };
    enum class Action { Browse, Open, Play, Copy, Install, Publish };
    enum class Shelf { Browse, Library, Mine };  // the three tabs
    struct FileChoice;
    struct Source {
        std::string title, id, dir, stem;
    };

    SDL_Window* window_;
    Ui& ui_;
    Settings& settings_;
    const std::string user_, data_;
    const Store store_;
    formats::CommunityProgress* progress_ = nullptr;  // absent in the editor's share dialog
    bool shareOnly() const { return !progress_; }
    bool published_ = false;
    workshop::Client client_;
    // Signing in runs beside everything else: a code the player has just agreed to is not lost when he leaves the page.
    workshop::Client signer_;
    const workshop::KeyFile keyFile_;
    std::optional<workshop::Login> login_;
    bool keyInMemory_ = false;  // the file could not be written: this screen has the only copy
    workshop::Terms terms_;
    std::optional<workshop::Account> account_;
    std::vector<Listing> mine_;
    workshop::Client older_;  // more of them, while the page is already usable
    int olderPage_ = 0;       // the next one, 0: there are no more
    Uint64 olderNext_ = 0;
    bool asked_ = false;       // terms_ and account_ are the website's last answer (or offline_ says why not)
    std::string offline_;      // why the online pages are empty; "" = they work
    std::string busy_;         // what the running job is, for the player
    Listing item_;             // Rate, Delete
    int stars_ = 0, reason_ = 0;
    bool yours_ = false, rateFirst_ = false;
    workshop::SignInCode code_;  // empty: none on the screen
    QrCode qr_;
    bool wantCode_ = false;
    Uint64 codeEnds_ = 0, nextPoll_ = 0;
    Page signInFrom_ = Page::Account;
    Page page_ = Page::Library;
    Action action_ = Action::Browse;
    MenuResult result_;
    bool leaving_ = false, local_ = true, more_ = false, failed_ = false, declared_ = false;
    std::shared_ptr<FileChoice> file_;
    std::string status_;
    float x_ = 0, y_ = 0, s_ = 1, ts_ = 1, scroll_ = 0, textScroll_ = 0, listScroll_ = 0;
    int tab_ = 0, sort_ = 0, number_ = 1, selected_ = 0, chapter_ = 0, language_ = 0;
    int source_ = 0, link_ = 0, branch_ = 0;
    bool dirty_ = false;
    std::string query_, id_;
    std::vector<Listing> installed_, rows_;
    std::vector<Source> sources_;
    Package story_;
    editor::workshop::Overview cover_;
    std::set<int> wins_;
    int edit_ = 0;
    LineEdit line_;
    std::string* focus_ = nullptr;
    std::string previous_;
    bool submit_ = false;

    SDL_FRect r(float x, float y, float w, float h) const { return {x_ + x*s_*wide_, y_ + y*s_, w*s_*wide_, h*s_}; }
    float wide_ = 1;
    void label(SDL_FRect box, const std::string& text, Colour colour = theme::kText, float scale = 0);
    void prose(SDL_FRect box, const std::string& text);
    bool field(SDL_FRect rect, int id, const char* title, std::string& value, std::size_t limit);
    void stopEdit(bool restore = false);
    void chart(SDL_FRect box, const editor::workshop::Overview& grid, int palette);
    void header(const char* label, const std::string& detail = {});
    void message(const std::string& text, bool failure = false);
    void visit(Page p);
    void refresh(bool local, int number = 1, const std::string& select = {});
    void browseLocal(const std::string& select);
    bool restore(const std::string& id, int chapter = 0);
    bool installed(const std::string& id) const;
    void finish(workshop::Reply& reply);
    void chooseFile(bool save);
    void fileResult();
    void run(Action action, const std::string& id);
    void play();
    void copy();
    void drawLibrary();
    void drawMissions();
    void drawReview();
    void drawRemove();
    bool drawTabs(Shelf here);  // true: another one was chosen
    void fitted(SDL_FRect box, const std::string& text, Colour colour = theme::kText);
    Listing* selectedMine();

    // workshop_online.cpp
    std::string key() const { return login_ ? login_->key : std::string(); }
    void openAccount();
    void askAccount();
    void readKey();  // another screen (the editor's upload dialog) may have signed in or out
    void forgetKey(const std::string& key);  // the website refused this one, or the player signs out
    void signOut();
    void startSignIn();
    void pollSignIn();
    void pollOlder();
    void dropOlder();
    void rate(const Listing& item);
    void online(workshop::Reply& reply);
    void drawAccount();
    void drawSignIn();
    void drawRate();
    void drawDelete();

    void editCampaign(bool create);
    void saveCampaign();
    void pickSources();
    void drawCompose();
    void drawSources();
    void drawBriefing();
    void drawLinks();
    void drawDiscard();
    void drawStoryList(SDL_FRect area);
    void updateCover();
};

// "2. Desert winds / Briefing (Deutsch): This text is too long...": the message and where it belongs, translated.
std::string placedMessage(const std::string& error, const editor::workshop::Place& place, const editor::workshop::Package& package);

std::string siteLanguage();  // the website's language nearest to the game's

}  // namespace d2k::platform
