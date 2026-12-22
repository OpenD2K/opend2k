#include "platform/subtitle_overlay.hpp"
#include "platform/ui.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace d2k::platform;
int main() {
    struct Size {
        int w, h;
    };
    int bad = 0;
    for (Size s : {Size{640, 400}, Size{800, 360}, Size{1280, 720}, Size{1920, 886}}) {
        SDL_Surface* surface = SDL_CreateSurface(s.w, s.h, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
        if (!renderer) return 2;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        {
            Ui ui(renderer);
            SDL_FRect inner{float(s.w / 16), 5.f, float(s.w - 2 * (s.w / 16)), float(s.h - 19)};
            if (captions::draw(ui, "", inner).w != 0) ++bad;
            int sample = 0;
            for (const char* text :
                 {"At first light, take your squad to the eastern gate and wait for the signal.",
                  "La passerelle est ouverte. Préparez les deux transports pour le départ.",
                  "Підготуйте обидві машини. Вирушаємо на світанку.", "Дождитесь сигнала у восточных ворот.",
                  "大门已经打开。先派出一辆车，其他车辆留在原地等候下一条命令。", "Hay una patrulla al otro lado de la colina.",
                  "Wir erreichen das Nordtor vor Sonnenuntergang.", "We vertrekken voor zonsopgang. Houd de weg vrij."}) {
                SDL_SetRenderDrawColor(renderer, 156, 117, 83, 255);
                SDL_RenderClear(renderer);
                auto box = captions::draw(ui, text, inner);
                SDL_RenderPresent(renderer);
                if (box.x < inner.x || box.w <= 0 || box.x + box.w > inner.x + inner.w + 0.5f || box.y < inner.y + inner.h * .62f ||
                    box.h <= 0 || box.y + box.h > inner.y + inner.h || ui.modern())
                    ++bad;
                int bright = 0, spill = 0;
                for (int y = 0; y < s.h; ++y) {
                    auto* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + surface->pitch * y);
                    for (int x = 0; x < s.w; ++x)
                        if ((row[x] & 255) > 171) {
                            ++bright;
                            if (x + 1 < box.x || x > box.x + box.w || y + 1 < box.y || y > box.y + box.h) ++spill;
                        }
                }
                if (bright < 40 || spill) ++bad;
                if (const char* op = std::getenv("D2K_TEST_SUBTITLE_SHOTS")) {
                    const std::string path =
                        std::string(op) + "/demo-" + std::to_string(s.w) + "-" + std::to_string(sample) + ".bmp";
                    if (!SDL_SaveBMP(surface, path.c_str())) ++bad;
                    std::printf("%d %d box%.0f,%.0f %.0fx%.0f ink%d spill%d\n", s.w, sample, box.x, box.y, box.w, box.h, bright,
                                spill);
                }
                ++sample;
            }
        }
        SDL_DestroyRenderer(renderer);
        SDL_DestroySurface(surface);
    }
    SDL_Quit();
    std::printf("subtitle overlay in eight languages, four viewport sizes, %d failures\n", bad);
    return bad ? 1 : 0;
}
