// The pages of the workshop screen that need the website: signing in with a code, the own creations, ratings and
// reports, and the review before an upload. The texts are the website's where it has the same ones.
#include "platform/workshop_screen.hpp"

#include "platform/platform_info.hpp"
#include "platform/settings.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <iterator>
#include <set>

namespace d2k::platform {
namespace ws = editor::workshop;
using render::tr;
using render::trf;

namespace {
// The kind of machine, never a name.
std::string deviceName() {
    if (kTVOS) return "OpenD2K on an Apple TV";
    if (kAndroid) return SDL_IsTV() ? "OpenD2K on an Android TV" : "OpenD2K on an Android device";
    if (kIOS) return isPhoneDevice() ? "OpenD2K on an iPhone" : "OpenD2K on an iPad";
#if defined(__APPLE__)
    return "OpenD2K on a Mac";
#elif defined(_WIN32)
    return "OpenD2K on a Windows computer";
#else
    return "OpenD2K on a Linux computer";
#endif
}
std::string megabytes(std::int64_t bytes) {
    if (bytes > 0 && bytes < std::int64_t(ws::kMiB)) return std::to_string((bytes+1023)/1024) + " KB";
    const double mb = double(bytes) / double(ws::kMiB);
    return trf(mb < 10 && bytes % std::int64_t(ws::kMiB) ? "%.1f MB" : "%.0f MB", mb);
}
std::string named(const char* pattern, const std::string& name) {
    const std::string p = tr(pattern);
    const auto at = p.find("%s");
    return at == std::string::npos ? p : p.substr(0,at) + name + p.substr(at+2);
}
// Without "https://": less to type with a remote control.
std::string shortAddress(const std::string& url) { return url.starts_with("https://") ? url.substr(8) : url; }
// A TV has no browser to open: there the address, the code and the QR code are enough.
bool canOpenPages(const Settings& s) { return !kTVOS && !SDL_IsTV() && !s.tvLayout(); }

constexpr const char* kReasons[][2] = {{"copy","Copy of someone’s work"}, {"spam","Spam or abuse"}, {"broken","Doesn’t work"}, {"other","Other problem"}};
}  // namespace

// ---- the account ----------------------------------------------------------------------------------------------------

void WorkshopScreen::openAccount() {
    visit(Page::Account);
    selected_ = 0;
    listScroll_ = 0;
    askAccount();
}

// Also without a sign-in: the terms, and whether the workshop is open at all.
void WorkshopScreen::askAccount() {
    readKey();
    asked_ = false;
    offline_.clear();
    account_.reset();
    mine_.clear();
    dropOlder();
    busy_ = tr("Loading...");
    client_.account(key(),siteLanguage());
}

void WorkshopScreen::readKey() {
    if (!keyInMemory_) login_ = keyFile_.load();
}

void WorkshopScreen::forgetKey(const std::string& key) {
    keyFile_.forget(key);
    if (login_ && login_->key == key) {
        login_.reset();
        keyInMemory_ = false;
    }
    readKey();  // a newer one stays, and is used from now on
    account_.reset();
    mine_.clear();
    dropOlder();
}

void WorkshopScreen::signOut() {
    readKey();
    busy_ = tr("Loading...");
    if (!client_.signOut(key())) openAccount();  // signed out elsewhere already
}

ws::Listing* WorkshopScreen::selectedMine() {
    return selected_ >= 0 && selected_ < int(mine_.size()) ? &mine_[std::size_t(selected_)] : nullptr;
}

// Results of the jobs that only the pages in this file start.
void WorkshopScreen::online(workshop::Reply& reply) {
    using workshop::Operation;
    using workshop::Trouble;
    const std::string error = reply.ok() ? std::string() : tr(reply.error.c_str());
    switch (reply.operation) {
    case Operation::Account:
        asked_ = true;
        if (reply.trouble == Trouble::SignIn && login_) {
            askAccount();  // an old key was refused, there is a newer one
            return;
        }
        if (reply.trouble == Trouble::SignIn) message(error,true);
        else if (!reply.ok()) offline_ = error;
        account_ = std::move(reply.account);
        mine_ = std::move(reply.items);
        // The next full page behind what is here. A page that overlaps does no harm, see pollOlder().
        olderPage_ = reply.more ? int(mine_.size()) / workshop::Client::kMinePage + 1 : 0;
        olderNext_ = 0;
        selected_ = std::clamp(selected_,0,std::max(0,int(mine_.size())-1));
        if (account_ && login_ && login_->name != account_->name) {
            login_->name = account_->name;
            if (!keyInMemory_) keyFile_.save(*login_);
        }
        return;
    case Operation::Publish:
        if (reply.ok()) {
            if (shareOnly()) {
                published_ = leaving_ = true;
                return;
            }
            openAccount();
            message(tr("Published in the workshop."));
            return;
        }
        if (reply.trouble == Trouble::Terms) declared_ = false;
        if (reply.trouble == Trouble::Terms || (reply.trouble == Trouble::SignIn && login_)) askAccount();
        if (reply.trouble == Trouble::Unsure && !shareOnly()) openAccount();
        message(reply.trouble == Trouble::Refused ? placedMessage(reply.error,reply.place,story_) : error,true);
        return;
    case Operation::Look:
        if (reply.trouble == Trouble::SignIn && login_) {
            rate(Listing(item_));  // with the newer key
            return;
        }
        if (!reply.ok()) {
            message(error,true);
            return;
        }
        if (!reply.items.empty()) item_ = std::move(reply.items.front());
        stars_ = reply.stars;
        yours_ = reply.yours;
        return;
    case Operation::Vote:
        if (reply.ok()) stars_ = reply.stars;
        message(reply.ok() ? tr("Rating saved.") : error,!reply.ok());
        return;
    case Operation::Report:
        message(reply.ok() ? tr("Thank you. A moderator will look at it.") : error,!reply.ok());
        return;
    case Operation::Delete:
        openAccount();
        message(reply.ok() ? tr("Deleted.") : error,!reply.ok());
        return;
    case Operation::SignOut:
        // This device forgets the key in any case, also when the player did not wait for the answer.
        forgetKey(reply.key);
        openAccount();
        if (reply.ok() || reply.trouble == Trouble::SignIn) message(tr("Signed out."));
        else message(tr("Signed out on this device. The website did not answer: end this game there too, under My workshop."),true);
        return;
    default: return;
    }
}

void WorkshopScreen::dropOlder() {
    older_.cancel();
    workshop::Reply ignored;
    older_.poll(ignored);
    olderPage_ = 0;
}

// Every frame: on My workshop, adds older creations to the end of the list, one page after another.
void WorkshopScreen::pollOlder() {
    constexpr std::size_t most = 5000;
    const auto now = SDL_GetTicks();
    workshop::Reply reply;
    if (older_.poll(reply)) {
        if (reply.ok()) {
            // Something new or deleted elsewhere moves the pages: nothing is listed twice.
            std::set<std::string> known;
            for (const auto& l : mine_) known.insert(l.item);
            for (auto& l : reply.items) if (known.insert(l.item).second) mine_.push_back(std::move(l));
            olderPage_ = reply.more && mine_.size() < most ? olderPage_ + 1 : 0;
            olderNext_ = now + 1200;  // the website takes 60 a minute
        } else if (reply.trouble == workshop::Trouble::SignIn) {
            olderPage_ = 0;
        } else {
            olderNext_ = now + 20000;
        }
    }
    if (olderPage_ && page_ == Page::Account && login_ && now >= olderNext_ && !older_.pending() && !client_.pending()) older_.mine(olderPage_,key());
}

void WorkshopScreen::drawAccount() {
    header("Community workshop");
    if (drawTabs(Shelf::Mine)) return;
    const auto back = [&] {
        if (!ui_.button(r(18,363,93,26),tr("Back")) && !ui_.takeBack()) return;
        leaving_ = true;
    };
    if (asked_ && (!login_ || !offline_.empty())) {
        ui_.panel(r(18,80,604,210));
        const bool failed = !offline_.empty();
        ui_.wrapped(failed ? offline_ : tr("Sign in with Discord to upload. We only learn your Discord name and user number, not your email address."),
                    r(90,112,460,90),theme::kText,ts_);
        if (ui_.button(r(205,220,230,28),failed ? tr("Try again") : tr("Sign in with Discord"),ButtonStyle::Primary)) {
            if (failed) askAccount();
            else startSignIn();
            return;
        }
        // Also while the website is away: nobody has to leave a key on somebody else's computer.
        if (login_) {
            fitted(r(90,186,460,22),std::string(tr("Signed in as")) + " " + login_->name,theme::kDim);
            if (ui_.button(r(490,363,132,26),tr("Sign out"))) {
                signOut();
                return;
            }
        }
        back();
        return;
    }
    if (!asked_) {  // came back from another page
        askAccount();
        return;
    }
    ui_.panel(r(18,75,604,64));
    label(r(30,79,430,18),std::string(tr("Signed in as")) + " " + login_->name,theme::kTitle);
    if (ui_.button(r(490,81,122,24),tr("Sign out"))) {
        signOut();
        return;
    }
    if (account_) {
        const auto& a = *account_;
        const bool trusted = a.level == "trusted", normal = a.level == "normal";
        label(r(30,97,450,16),trf("Uploads today: %d of %d",a.uploads,a.uploadsMax) + "     " +
              tr("Space used:") + " " + megabytes(a.bytes) + " / " + megabytes(a.bytesMax));
        const std::string level = std::string(tr(trusted ? "Trusted uploader." : normal ? "Uploader." : "New uploader.")) + " " +
            tr(trusted ? "Players like your work, so you have the highest limits. Thank you!"
               : normal ? "Your limits grow when three of your creations have been online for two weeks and at least ten players rate them with 4 stars or better on average."
                        : "Your limits grow when your account is 7 days old and one of your creations is online.");
        if (a.blocked) fitted(r(30,113,582,24),tr("This account can’t upload or rate. If you think that is a mistake, write to us.") + std::string(" ") + terms_.contact,theme::kBad);
        else fitted(r(30,113,582,24),level,theme::kDim);
    }
    std::vector<ListRow> rows;
    for (const auto& l : mine_) rows.push_back({l.title,l.hidden ? tr("Hidden") : ""});
    ui_.list(r(18,146,293,161),rows,selected_,listScroll_);
    if (olderPage_) label(r(20,315,290,23),tr("Loading..."),theme::kDim);
    ui_.panel(r(319,146,303,161));
    const auto* l = selectedMine();
    if (l) {
        label(r(330,151,281,19),l->title,theme::kTitle);
        chart(r(330,174,96,96),l->preview,l->palette);
        label(r(436,174,176,16),std::string(tr("Downloads")) + "  " + std::to_string(l->downloads));
        label(r(436,191,176,16),l->votes ? std::string(tr("Rating")) + "  " + std::to_string(l->tenths/10) + "." + std::to_string(l->tenths%10) +
              "  (" + std::to_string(l->votes) + ")" : tr("No ratings yet"));
        label(r(436,208,176,16),megabytes(std::int64_t(l->bytes)));
        if (l->hidden) fitted(r(330,274,281,30),tr("This creation is hidden until a moderator has looked at it."),theme::kBad);
    } else {
        ui_.wrapped(std::string(tr("You have not uploaded anything yet.")) + "\n\n" +
                    tr("Choose a creation in the Library, or a map in the editor, and select Upload."),r(336,166,270,120),theme::kText,ts_);
    }
    if (ui_.button(r(319,315,303,23),tr("Delete..."),ButtonStyle::Normal,l)) {
        item_ = *l;
        visit(Page::Delete);
        return;
    }
    back();
}

// From the library on this device. Nothing on the website changes.
void WorkshopScreen::drawRemove() {
    header("Library");
    ui_.panel(r(65,108,510,154));
    ui_.wrapped(named("Remove “%s” from your library? Games you saved in it can’t be continued without it. Your own maps and copies stay.",
                      item_.damaged ? tr("Damaged file") : item_.title),r(84,124,475,76),theme::kText,ts_);
    if (ui_.button(r(81,215,210,29),tr("Cancel")) || ui_.takeBack()) {
        visit(Page::Library);
        return;
    }
    if (ui_.button(r(348,215,210,29),tr("Remove"),ButtonStyle::Primary)) {
        std::string error;
        const bool gone = store_.remove(item_.id,error);
        installed_ = store_.entries();
        refresh(true);
        message(gone ? tr("Removed.") : tr(error.c_str()),!gone);
    }
}

void WorkshopScreen::drawDelete() {
    header("My workshop");
    ui_.panel(r(65,108,510,154));
    ui_.wrapped(named("Delete “%s” with its ratings? This can’t be undone. Copies that players already have stay with them.",item_.title),
                r(84,124,475,76),theme::kText,ts_);
    if (ui_.button(r(81,215,210,29),tr("Cancel")) || ui_.takeBack()) {
        visit(Page::Account);
        return;
    }
    if (ui_.button(r(348,215,210,29),tr("Delete"),ButtonStyle::Primary)) {
        busy_ = tr("Loading...");
        client_.remove(item_.item,key());
    }
}

// ---- signing in -----------------------------------------------------------------------------------------------------

void WorkshopScreen::startSignIn() {
    signInFrom_ = page_ == Page::SignIn ? signInFrom_ : page_;
    visit(Page::SignIn);
    code_ = {};
    qr_.set({});
    wantCode_ = true;
}

// Every frame, on every page: starts the next question when it is time and takes the answers.
void WorkshopScreen::pollSignIn() {
    const auto now = SDL_GetTicks();
    workshop::Reply reply;
    if (signer_.poll(reply)) {
        if (reply.login) {
            login_ = std::move(reply.login);
            const bool kept = keyFile_.save(*login_);
            keyInMemory_ = !kept;
            code_ = {};
            asked_ = false;
            if (page_ == Page::SignIn) {
                const auto to = signInFrom_;
                visit(to);
                if (to == Page::Rate) rate(item_);
                else askAccount();
            }
            message(kept ? named("Signed in as %s.",login_->name) : tr("Signed in. The key could not be saved: you have to sign in again next time."),!kept);
        } else if (page_ != Page::SignIn) {
            code_ = {};
        } else if (reply.operation == workshop::Operation::SignIn && reply.ok()) {
            code_ = std::move(reply.code);
            qr_.set(code_.url);
            codeEnds_ = now + Uint64(code_.expires) * 1000;
            nextPoll_ = now + Uint64(code_.interval) * 1000;
        } else if (reply.operation == workshop::Operation::SignIn || reply.trouble == workshop::Trouble::Expired ||
                   reply.trouble == workshop::Trouble::Closed) {
            code_ = {};
            message(tr(reply.error.c_str()),true);
        } else {
            // Not yet, or the network was away for a moment. Slower after a problem.
            nextPoll_ = now + Uint64(code_.interval) * (reply.ok() ? 1000 : 2000);
        }
    }
    if (page_ != Page::SignIn) {
        wantCode_ = false;
        code_ = {};
        return;
    }
    if (signer_.pending()) return;
    if (wantCode_) {
        wantCode_ = false;
        signer_.signIn(deviceName(),ws::kLanguages[std::size_t(std::clamp(render::uiLanguage(),0,editor::kTextLanguages-1))]);
    } else if (!code_.device.empty() && now >= codeEnds_) {
        code_ = {};
        message(tr("This code is too old. Please get a new one."),true);
    } else if (!code_.device.empty() && now >= nextPoll_) {
        signer_.pollSignIn(code_.device);
    }
}

void WorkshopScreen::drawSignIn() {
    header("Sign in with Discord");
    if (ui_.button(r(18,363,120,26),tr("Cancel")) || ui_.takeBack()) {
        const auto to = signInFrom_;
        visit(to);
        return;
    }
    if (code_.code.empty()) {
        ui_.panel(r(18,61,604,264));
        const bool waiting = wantCode_ || signer_.pending();
        ui_.wrapped(waiting ? tr("Loading...") : tr("The game shows a code here. Type it on the OpenD2K website, on any device, to sign in."),
                    r(90,140,460,60),theme::kText,ts_);
        if (!waiting && ui_.button(r(205,220,230,28),tr("New code"),ButtonStyle::Primary)) startSignIn();
        return;
    }
    ui_.panel(r(18,61,388,264));
    fitted(r(32,72,360,32),tr("1. Open this address on your phone or computer:"));
    const auto address = shortAddress(code_.url);
    const auto line = r(32,106,360,34), big = r(32,192,360,62);
    const auto one = [&](const std::string& s, SDL_FRect box, std::initializer_list<float> sizes, Colour c) {
        float size = ts_;
        for (float k : sizes)
            if (ui_.textWidth(s,k*s_) <= box.w && ui_.textHeight(k*s_) <= box.h) {
                size = k*s_;
                break;
            }
        ui_.text(s,box.x,box.y+(box.h-ui_.textHeight(size))*.5f,c,size);
    };
    one(address,line,{2.f,1.8f,1.6f,1.4f,1.2f,1.f,.9f,.8f},theme::kAccent);
    fitted(r(32,152,360,36),tr("2. Sign in there with Discord and type this code:"));
    one(code_.code,big,{4.6f,4.2f,3.8f,3.4f,3.f},theme::kTitle);
    const auto left = codeEnds_ > SDL_GetTicks() ? int((codeEnds_ - SDL_GetTicks()) / 60000) + 1 : 1;
    fitted(r(32,264,360,50),std::string(tr("The game goes on by itself when you are done.")) + " " + trf("The code works for %d more minutes.",left),theme::kDim);
    qr_.draw(ui_,r(414,61,208,208));
    fitted(r(418,274,200,50),tr("The QR code opens the address. You still type the code yourself."),theme::kDim);
    if (canOpenPages(settings_) && ui_.button(r(429,363,193,26),tr("Open in browser"),ButtonStyle::Primary) && !SDL_OpenURL(code_.url.c_str()))
        message(tr("The browser could not be opened. Please type the address."),true);
}

// ---- ratings and reports --------------------------------------------------------------------------------------------

void WorkshopScreen::rate(const Listing& item) {
    item_ = item;
    readKey();
    visit(Page::Rate);
    stars_ = reason_ = 0;
    yours_ = false;
    if (!login_) return;
    busy_ = tr("Loading...");
    client_.look(item_.item,key());
}

void WorkshopScreen::drawRate() {
    header("Rate or report",item_.title);
    ui_.panel(r(18,58,300,250));
    chart(r(32,72,150,150),item_.preview,item_.palette);
    fitted(r(32,230,272,20),item_.author.empty() ? tr("No author named") : item_.author,theme::kAccent);
    fitted(r(32,250,272,20),std::string(tr("Uploaded by")) + " " + item_.uploader,theme::kDim);
    ui_.panel(r(326,58,296,112));
    label(r(338,63,272,20),tr("Rate this creation"),theme::kTitle);
    if (!login_) {
        fitted(r(338,86,272,34),tr("Sign in to rate this creation."));
        if (ui_.button(r(338,128,272,28),tr("Sign in with Discord"),ButtonStyle::Primary)) {
            startSignIn();
            return;
        }
    } else if (yours_) {
        fitted(r(338,90,272,60),tr("You can’t rate your own creation."));
    } else {
        for (int i = 1; i <= 5; ++i)
            if (ui_.button(r(338+55.f*float(i-1),88,51,32),std::to_string(i),i <= stars_ ? ButtonStyle::Primary : ButtonStyle::Normal)) {
                busy_ = tr("Loading...");
                client_.vote(item_.item,i,key());
                return;
            }
        label(r(338,130,120,24),stars_ ? trf("%d of 5",stars_) : tr("5 is the best"),theme::kDim);
        if (stars_ && ui_.button(r(462,130,148,24),tr("Take it back"),ButtonStyle::Subtle)) {
            busy_ = tr("Loading...");
            client_.vote(item_.item,0,key());
            return;
        }
    }
    ui_.panel(r(326,178,296,130));
    label(r(338,183,272,20),tr("Report"),theme::kTitle);
    std::vector<std::string> reasons;
    for (const auto& reason : kReasons) reasons.push_back(tr(reason[1]));
    ui_.choice(r(338,206,272,26),"",reason_,reasons);
    if (ui_.button(r(338,238,272,26),tr("Send report"))) {
        busy_ = tr("Loading...");
        client_.report(item_.item,kReasons[std::clamp(reason_,0,int(std::size(kReasons))-1)][0],key());
        return;
    }
    if (!terms_.contact.empty()) fitted(r(338,268,272,36),std::string(tr("Copyright complaints and questions:")) + " " + terms_.contact,theme::kDim);
    if (ui_.button(r(18,363,93,26),tr("Back")) || ui_.takeBack()) visit(Page::Library);
}

// ---- before an upload -----------------------------------------------------------------------------------------------

void WorkshopScreen::drawReview() {
    if (!asked_) {
        askAccount();
        return;
    }
    header("Upload to the workshop",story_.title);
    ui_.panel(r(18,55,604,134));
    chart(r(30,65,114,114),cover_,story_.palette);
    label(r(160,62,450,20),story_.title,theme::kTitle);
    label(r(160,82,450,18),story_.author.empty() ? tr("No author named") : story_.author,theme::kAccent);
    fitted(r(160,104,450,46),tr("Anyone can download this package, including its text and author name. Leave out personal information. Maps more than 95% identical to game maps are declined."));
    if (account_)
        fitted(r(160,154,450,30),std::string(tr("Signed in as")) + " " + account_->name + ".  " + trf("Uploads today: %d of %d",account_->uploads,account_->uploadsMax) +
               "     " + tr("Space used:") + " " + megabytes(account_->bytes) + " / " + megabytes(account_->bytesMax),theme::kDim);
    ui_.panel(r(18,196,604,138));
    const bool ready = offline_.empty() && terms_.version > 0;
    if (!ready) {
        ui_.wrapped(offline_,r(40,212,560,60),theme::kText,ts_);
        if (ui_.button(r(240,290,160,25),tr("Try again"))) {
            askAccount();
            return;
        }
    } else {
        fitted(r(32,202,576,46),tr(terms_.notice),theme::kDim);
        fitted(r(32,250,576,34),tr(terms_.consent),theme::kTitle);
        if (ui_.toggle(r(32,288,330,38),tr("I agree"),declared_)) message({});
        if (canOpenPages(settings_)) {
            if (ui_.button(r(400,294,208,26),tr("Terms for uploads"),ButtonStyle::Subtle)) SDL_OpenURL(terms_.url.c_str());
        } else {
            fitted(r(380,290,228,34),std::string(tr("Terms for uploads")) + ": " + shortAddress(terms_.url),theme::kDim);
        }
    }
    if (ui_.button(r(18,363,120,26),tr("Cancel")) || ui_.takeBack()) {
        if (shareOnly()) leaving_ = true;
        else visit(Page::Library);
        return;
    }
    if (shareOnly() && ui_.button(r(150,363,220,26),tr("Save workshop file..."))) {
        chooseFile(true);
        return;
    }
    if (ready && !login_) {
        if (ui_.button(r(392,363,230,26),tr("Sign in with Discord"),ButtonStyle::Primary)) startSignIn();
        return;
    }
    const bool may = ready && declared_ && account_ && !account_->blocked;
    if (ui_.button(r(429,363,193,26),tr("Publish"),ButtonStyle::Primary,may)) {
        busy_ = tr("Checking the maps…");
        client_.publish(story_,data_,key(),terms_.version);
    }
}

}  // namespace d2k::platform
