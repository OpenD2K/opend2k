#include "platform/qr_code.hpp"

#include "qrcodegen.hpp"

#include <algorithm>
#include <cmath>
#include <exception>

namespace d2k::platform {

void QrCode::set(const std::string& text) {
    size_ = 0;
    dark_.clear();
    if (text.empty()) return;
    try {
        const auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        for (int y = 0; y < qr.getSize(); ++y)
            for (int x = 0; x < qr.getSize(); ++x) dark_.push_back(qr.getModule(x, y));
        size_ = qr.getSize();
    } catch (const std::exception&) {
        dark_.clear();
    }
}

void QrCode::draw(Ui& ui, const SDL_FRect& box) const {
    if (!size_) return;
    const int all = size_ + 8;  // four modules of quiet zone
    const float side = std::min(box.w, box.h), px = std::max(1.f, std::floor(side / float(all)));
    const float x0 = std::round(box.x + (box.w - px * float(all)) / 2), y0 = std::round(box.y + (box.h - px * float(all)) / 2);
    ui.fill({x0, y0, px * float(all), px * float(all)}, {255, 255, 255, 255});
    for (int y = 0; y < size_; ++y)
        for (int x = 0; x < size_;) {
            int run = 0;
            while (x + run < size_ && dark_[std::size_t(y * size_ + x + run)]) ++run;
            if (run) ui.fill({x0 + float(x + 4) * px, y0 + float(y + 4) * px, float(run) * px, px}, {0, 0, 0, 255});
            x += run + 1;
        }
}

}  // namespace d2k::platform
