#pragma once
// A QR code for an address, drawn with the menu's own rectangles.
#include "platform/ui.hpp"

#include <string>
#include <vector>

namespace d2k::platform {

class QrCode {
public:
    void set(const std::string& text);  // "" or a text that does not fit: no code
    bool empty() const { return !size_; }
    // A white square with the quiet zone, centred in `box`.
    void draw(Ui& ui, const SDL_FRect& box) const;

private:
    int size_ = 0;
    std::vector<bool> dark_;
};

}  // namespace d2k::platform
