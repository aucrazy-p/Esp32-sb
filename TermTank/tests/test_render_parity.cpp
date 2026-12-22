#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string_view>
#include <vector>

#include "render/canvas_rgb565.h"

using tt::FontFace;

struct Sample {
    FontFace face;
    std::string_view text;
};

int main(int argc, char* argv[])
{
    if (argc != 2) {
        return 2;
    }

    constexpr std::array samples{
        Sample{FontFace::UiLarge, "网页配对码"},
        Sample{FontFace::UiLarge3x, "6004"},
        Sample{FontFace::UiCompact, "60 秒内有效"},
        Sample{FontFace::UiSmall, "网络 1/5"},
        Sample{FontFace::EcoLarge, "/><>"},
        Sample{FontFace::EcoSmall, "/><>"},
        Sample{FontFace::SceneSmall, "深海蝠鲼"},
        Sample{FontFace::ClockLarge, "11:24"},
        Sample{FontFace::ClockSmall, "23:24"},
    };

    constexpr int width = 400;
    constexpr int height = 480;
    constexpr uint16_t ink = 0xe7ff;
    constexpr uint16_t backdrop = 0x0863;
    std::vector<uint16_t> pixels(width * height, backdrop);
    tt::Canvas canvas{pixels.data(), width, height};
    int y = 12;
    for (const auto& sample : samples) {
        const auto size = canvas.measure(sample.text, sample.face);
        if (size.x <= 0 || size.x + 12 > width || size.y <= 0 || size.y + y > height) {
            return 1;
        }
        canvas.text({12, y}, sample.text, sample.face, ink);
        const auto first = pixels.begin() + y * width;
        const auto last = first + size.y * width;
        if (std::all_of(first, last, [](uint16_t pixel) { return pixel == backdrop; })) {
            return 1;
        }
        std::printf("%u %d %d\n", static_cast<unsigned>(sample.face), size.x, size.y);
        y += size.y + 8;
    }

    if (y + 40 > height) {
        return 1;
    }
    const tt::Point path[]{
        {15.f, y + 16.f}, {29.f, y + 28.f}, {44.f, y + 10.f}, {70.f, y + 18.f},
    };
    canvas.polyline(path, 4, 2.7f, ink, 220, true);
    if (std::all_of(pixels.begin() + y * width, pixels.end(), [](uint16_t pixel) {
            return pixel == backdrop;
        })) {
        return 1;
    }

    std::ofstream output(argv[1], std::ios::binary);
    output.write(reinterpret_cast<const char*>(pixels.data()),
                 static_cast<std::streamsize>(pixels.size() * sizeof(uint16_t)));
    return output ? 0 : 1;
}
