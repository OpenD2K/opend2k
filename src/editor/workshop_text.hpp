#pragma once
// The rules for every text in a workshop package: the same as the website's (website/workshop.md "Texts",
// website/app/Workshop/Text.php). Pure.

#include <cstddef>
#include <string_view>

namespace d2k::editor::workshop {

enum class TextFault {
    None,
    Long,    // more bytes than the limit
    Hidden,  // not UTF-8, control characters, or characters nobody sees or that turn the text around
    Empty,   // a title without a visible character
    Link,    // a web address in the title, the author or the description
};

inline constexpr std::size_t kTitleBytes = 160, kAuthorBytes = 120, kProseBytes = 8192, kMessageBytes = 4096;

// `lines`: line breaks are fine.
TextFault checkText(std::string_view text, std::size_t limit, bool lines = false);
// The older, looser rule of format 1: UTF-8 without control characters. Enough to show and store it safely.
bool plainText(std::string_view text, std::size_t limit, bool lines = false);
TextFault checkTitle(std::string_view text);
bool hasLink(std::string_view text);

// What to tell the player (an English key for tr); "" for None.
const char* textFaultMessage(TextFault fault);

}  // namespace d2k::editor::workshop
