#include <algorithm>
#include <array>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "sim/control_api.h"
#include "sys/web_console.h"

namespace tt {
WebConsole& sim_console();
}

struct SimMeta {
    int32_t width;
    int32_t height;
    int32_t shape;
    int32_t board_type;
    int32_t fish_count;
    int32_t fish_cap;
    int32_t weed_count;
    int32_t weed_max_pct;
    uint32_t points;
    int32_t menu_open;
    int32_t prism_enabled;
    int32_t clock_enabled;
    int32_t brightness;
    int32_t theme;
    int32_t hot_x;
    int32_t hot_y;
    int32_t hot_w;
    int32_t hot_h;
};

extern "C" {
void sim_init(int board_type);
void sim_step(int dt_us, int pressed, int x, int y);
void sim_usb_companion(const char* bytes, size_t size);
void sim_get_meta(SimMeta* out);
void sim_imu_tap(float x, float y, float z);
void sim_add_points(uint32_t points);
void sim_grow_weeds();
void sim_menu_fixture();
void sim_toggle_menu();
void sim_toggle_clock();
void sim_toggle_prism();
void sim_announce_hour();
void sim_fast_forward(int seconds);
void sim_set_seed(uint32_t seed);
int sim_frame_guard_intact();
void sim_fill_tank(uint32_t seed);
void sim_console_meta(int* output);
void sim_network_event(int event);
void sim_provision_event(int event);
void sim_provision_meta(int* output);
int sim_provision_request(const char* method, const char* uri, const char* body, size_t length,
                          char* output, size_t capacity);
}

namespace {

constexpr int kFrameUs = 20'000;

class Random {
public:
    explicit Random(uint64_t seed) : state_(seed) {}

    uint64_t next()
    {
        uint64_t z = (state_ += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    int range(int low, int high)
    {
        return low + static_cast<int>(next() % static_cast<uint64_t>(high - low + 1));
    }

    float unit() { return static_cast<float>(next() >> 40) / static_cast<float>(1ull << 24); }

    bool chance(int percent) { return range(1, 100) <= percent; }

private:
    uint64_t state_;
};

constexpr std::string_view kCompanionLines[] = {
    "TT:STATE idle\n",
    "TT:STATE busy\n",
    "TT:STATE busy 0\n",
    "TT:STATE busy 1\n",
    "TT:STATE busy 0.5\n",
    "TT:STATE busy -3\n",
    "TT:STATE busy 99999999999\n",
    "TT:STATE busy nan\n",
    "TT:EVENT success\n",
    "TT:EVENT error\n",
    "TT:\n",
    "TT:STATE\n",
    "\n",
    "\r\n",
};

struct Point {
    int x;
    int y;
};

class Driver {
public:
    Driver(uint32_t seed, int board, bool trace) : random_(seed), seed_(seed), fixed_board_(board), trace_(trace) {}

    void reset()
    {
        const int board = fixed_board_ >= 0 ? fixed_board_ : random_.range(0, sim_board_count() - 1);
        sim_set_seed(seed_ ? seed_ : 1);
        sim_init(board);
        sim_network_event(5);
        pair_console();
        log("init board=%d", board);
    }

    void pair_console()
    {
        auto& console = tt::sim_console();
        const auto start = console.request({"POST", "/api/pair/start", "{}", {}});
        assert(start.ticket);
        sim_step(kFrameUs, 0, -1, -1);
        const auto challenge = console.wait(start.ticket).body.substr(14, 32);
        std::array<int, 6> meta{};
        sim_console_meta(meta.data());
        assert(meta[0] >= 0 && meta[0] <= 9999);
        char code[5];
        std::snprintf(code, sizeof(code), "%04u", static_cast<unsigned>(meta[0]));
        const auto body = std::string{R"({"challenge":")"} + challenge + R"(","code":")" + code + R"("})";
        const auto paired = console.request({"POST", "/api/pair", body, {}});
        assert(paired.ticket);
        sim_step(kFrameUs, 0, -1, -1);
        const auto result = console.wait(paired.ticket);
        assert(result.status == 200);
        console_token_ = result.body.substr(10, 32);
    }

    void act(int index)
    {
        index_ = index;
        const int roll = random_.range(1, 100);
        if (roll <= 28) {
            tap(any_point());
        } else if (roll <= 34) {
            tap(hotzone());
        } else if (roll <= 44) {
            swipe();
        } else if (roll <= 48) {
            drag();
        } else if (roll <= 51) {
            long_press();
        } else if (roll <= 54) {
            cancelled_press();
        } else if (roll <= 68) {
            idle();
        } else if (roll <= 71) {
            const int seconds = random_.chance(80) ? random_.range(1, 120) : random_.range(121, 7200);
            log("fast_forward %d", seconds);
            sim_fast_forward(seconds);
        } else if (roll <= 77) {
            companion();
        } else if (roll <= 81) {
            const float x = (random_.unit() - .5f) * 6.f;
            const float y = (random_.unit() - .5f) * 6.f;
            const float z = (random_.unit() - .5f) * 6.f;
            log("imu_tap %.3f %.3f %.3f", x, y, z);
            sim_imu_tap(x, y, z);
        } else if (roll <= 83) {
            log("toggle_prism");
            sim_toggle_prism();
        } else if (roll <= 85) {
            log("toggle_clock");
            sim_toggle_clock();
        } else if (roll <= 88) {
            log("toggle_menu");
            sim_toggle_menu();
        } else if (roll <= 90) {
            const auto points = static_cast<uint32_t>(random_.range(1, 2000));
            log("add_points %u", points);
            sim_add_points(points);
        } else if (roll <= 91) {
            log("grow_weeds");
            sim_grow_weeds();
        } else if (roll <= 93) {
            log("menu_fixture");
            sim_menu_fixture();
        } else if (roll <= 95) {
            const auto fill_seed = static_cast<uint32_t>(random_.next());
            log("fill_tank %u", fill_seed);
            sim_fill_tank(fill_seed);
        } else if (roll <= 97) {
            log("announce_hour");
            sim_announce_hour();
        } else if (roll <= 99) {
            busy_burst();
        } else {
            reset();
        }
        if (index % 41 == 0) {
            constexpr int network_events[]{0, 1, 4, 5, 6};
            const int event = network_events[random_.range(0, 4)];
            log("network event %d", event);
            sim_network_event(event);
            step(0, {-1, -1});
        }
        if (index % 37 == 0) {
            console_action();
        }
        if (index % 113 == 0) {
            phone_action();
        }
        if (!sim_frame_guard_intact()) {
            std::fprintf(stderr, "FRAME_GUARD_CORRUPTED action=%d\n", index_);
            std::fflush(stderr);
            std::abort();
        }
    }

    uint64_t frames() const { return frames_; }

private:
    void phone_action()
    {
        if (meta().menu_open) {
            sim_toggle_menu();
        }
        sim_toggle_menu();
        if (!tap_control("menu.tab.system") || !tap_control("system.network") ||
            !tap_control("network.phone_setup")) {
            return;
        }
        step(0, {-1, -1});
        std::array<int, 4> status{};
        sim_provision_meta(status.data());
        if (!status[3]) {
            return;
        }
        log("provision: phone joins and leaves");
        sim_provision_event(1);
        sim_provision_event(2);
        sim_provision_event(1);
        constexpr std::string_view body = R"({"ssid":"Office-IoT","password":"testonly"})";
        char response[512]{};
        const int accepted = sim_provision_request("POST", "/api/prov/connect", body.data(), body.size(),
                                                    response, sizeof(response));
        assert(accepted == 202);
        if (random_.chance(50)) {
            log("provision: close menu during trial");
            sim_toggle_menu();
        } else {
            log("provision: deliver success at expired trial and session deadline");
            sim_provision_event(4);
        }
        step(0, {-1, -1});
        sim_provision_meta(status.data());
        assert(!status[3]);
    }

    void console_action()
    {
        auto& console = tt::sim_console();
        const auto status = console.request({"GET", "/api/status", {}, console_token_});
        if (status.status == 503) {
            return;
        }
        if (status.status == 401) {
            pair_console();
        } else {
            assert(status.status == 200);
        }
        switch ((seed_ ^ static_cast<uint32_t>(index_ / 37)) % 5) {
        case 0:
            log("console get status");
            assert(console.request({"GET", "/api/status", {}, console_token_}).status == 200);
            break;
        case 1:
            log("console truncated json");
            assert(console.request({"POST", "/api/settings", R"({"prism_enabled":)", console_token_}).status == 400);
            break;
        case 2: {
            log("console long path");
            const std::string path(1000, 'x');
            assert(console.request({"GET", path, {}, console_token_}).status == 400);
            break;
        }
        case 3: {
            log("console setting update");
            const auto result = console.request({"POST", "/api/settings", R"({"theme":1})",
                                                 console_token_});
            assert(result.ticket);
            sim_step(kFrameUs, 0, -1, -1);
            assert(console.wait(result.ticket).status == 200);
            break;
        }
        case 4: {
            log("console concurrent queue saturation");
            std::array<uint32_t, 2 * tt::WebConsole::queue_capacity> tickets{};
            const auto submit = [&console, this](std::span<uint32_t> batch) {
                for (auto& ticket : batch) {
                    const auto result = console.request({"POST", "/api/settings", R"({"clock_enabled":true})",
                                                         console_token_});
                    assert(result.status == 202 || result.status == 503);
                    ticket = result.ticket;
                }
            };
            auto batch = std::span{tickets};
            {
                std::jthread producer(submit, batch.first<tt::WebConsole::queue_capacity>());
                submit(batch.last<tt::WebConsole::queue_capacity>());
            }
            assert(std::ranges::count_if(tickets, [](uint32_t ticket) { return ticket != 0; }) ==
                   tt::WebConsole::queue_capacity);
            sim_step(kFrameUs, 0, -1, -1);
            for (const auto ticket : tickets) {
                if (ticket) {
                    assert(console.wait(ticket).status == 200);
                }
            }
            break;
        }
        }
    }

    std::string console_token_;

    void log(const char* format, ...)
    {
        if (!trace_) {
            return;
        }
        std::fprintf(stdout, "%d: ", index_);
        va_list args;
        va_start(args, format);
        std::vfprintf(stdout, format, args);
        va_end(args);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }

    SimMeta meta() const
    {
        SimMeta m{};
        sim_get_meta(&m);
        return m;
    }

    void step(int pressed, Point p, int dt = kFrameUs)
    {
        sim_step(dt, pressed, p.x, p.y);
        ++frames_;
    }

    int frame_dt()
    {
        const int roll = random_.range(1, 100);
        if (roll <= 70) {
            return kFrameUs;
        }
        if (roll <= 85) {
            return random_.range(1'000, 19'999);
        }
        return random_.range(20'001, 140'000);
    }

    Point any_point()
    {
        const auto m = meta();
        if (random_.chance(5)) {
            return {random_.range(-80, m.width + 80), random_.range(-80, m.height + 80)};
        }
        return {random_.range(0, m.width - 1), random_.range(0, m.height - 1)};
    }

    Point hotzone()
    {
        const auto m = meta();
        return {m.hot_x + random_.range(0, std::max(0, m.hot_w - 1)), m.hot_y + random_.range(0, std::max(0, m.hot_h - 1))};
    }

    void tap(Point p)
    {
        log("tap %d %d", p.x, p.y);
        step(1, p, frame_dt());
        if (random_.chance(30)) {
            step(1, p, frame_dt());
        }
        step(0, p, frame_dt());
    }

    bool tap_control(std::string_view id)
    {
        std::vector<tt::SimControl> controls(32);
        int count = sim_controls(controls.data(), static_cast<int>(controls.size()), false);
        if (count > static_cast<int>(controls.size())) {
            controls.resize(count);
            count = sim_controls(controls.data(), count, false);
        }
        for (const auto& control : std::span(controls).first(count)) {
            if (!control.visible || !control.enabled || control.landmark || control.id != id) {
                continue;
            }
            const auto& hit = control.hit;
            const auto& clip = control.clip;
            const int left = control.clipped ? std::max(hit.x, clip.x) : hit.x;
            const int top = control.clipped ? std::max(hit.y, clip.y) : hit.y;
            const int right = control.clipped ? std::min(hit.x + hit.w, clip.x + clip.w) : hit.x + hit.w;
            const int bottom = control.clipped ? std::min(hit.y + hit.h, clip.y + clip.h) : hit.y + hit.h;
            if (left < right && top < bottom) {
                tap({left + (right - left) / 2, top + (bottom - top) / 2});
                return true;
            }
            return false;
        }
        return false;
    }

    void swipe()
    {
        const Point start = random_.chance(30) ? hotzone() : any_point();
        const Point end{start.x + random_.range(-260, 260), start.y + random_.range(-260, 260)};
        const int samples = random_.range(1, 8);
        log("swipe %d %d -> %d %d samples=%d", start.x, start.y, end.x, end.y, samples);
        step(1, start, frame_dt());
        for (int i = 1; i <= samples; ++i) {
            step(1, {start.x + (end.x - start.x) * i / samples, start.y + (end.y - start.y) * i / samples}, frame_dt());
        }
        step(0, end, frame_dt());
    }

    void drag()
    {
        Point p = any_point();
        const int samples = random_.range(10, 60);
        log("drag from %d %d samples=%d", p.x, p.y, samples);
        step(1, p);
        for (int i = 0; i < samples; ++i) {
            p.x += random_.range(-30, 30);
            p.y += random_.range(-30, 30);
            step(1, p);
        }
        step(0, p);
    }

    void long_press()
    {
        const Point p = any_point();
        const int holds = random_.range(4, 30);
        log("long_press %d %d holds=%d", p.x, p.y, holds);
        for (int i = 0; i < holds; ++i) {
            step(1, p, 100'000);
        }
        step(0, p);
    }

    void cancelled_press()
    {
        const Point p = any_point();
        log("cancelled_press %d %d", p.x, p.y);
        step(1, p, frame_dt());
        step(2, {-1, -1}, frame_dt());
        step(0, p, frame_dt());
    }

    void idle()
    {
        const int count = random_.chance(85) ? random_.range(1, 50) : random_.range(51, 1500);
        log("idle %d", count);
        for (int i = 0; i < count; ++i) {
            step(0, {-1, -1}, frame_dt());
        }
    }

    void companion()
    {
        std::string line;
        if (random_.chance(70)) {
            line = kCompanionLines[random_.range(0, static_cast<int>(std::size(kCompanionLines)) - 1)];
        } else {
            const int size = random_.chance(80) ? random_.range(1, 64) : random_.range(65, 1024);
            line = random_.chance(50) ? "TT:" : "";
            for (int i = 0; i < size; ++i) {
                line.push_back(static_cast<char>(random_.range(0, 255)));
            }
            if (random_.chance(70)) {
                line.push_back('\n');
            }
        }
        log("companion %zu bytes", line.size());
        sim_usb_companion(line.data(), line.size());
    }

    void busy_burst()
    {
        constexpr std::string_view busy = "TT:STATE busy 1\n";
        const int frames = random_.range(20, 400);
        log("busy_burst frames=%d", frames);
        sim_usb_companion(busy.data(), busy.size());
        for (int i = 0; i < frames; ++i) {
            step(0, {-1, -1});
        }
    }

    Random random_;
    uint32_t seed_;
    int fixed_board_;
    bool trace_;
    int index_ = -1;
    uint64_t frames_ = 0;
};

int number(const char* text)
{
    char* end = nullptr;
    const long value = std::strtol(text, &end, 10);
    if (!end || *end != '\0') {
        std::fprintf(stderr, "invalid number: %s\n", text);
        std::exit(2);
    }
    return static_cast<int>(value);
}

}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--list-boards") {
        for (int index = 0; index < sim_board_count(); ++index) {
            tt::SimBoardInfo info{};
            if (!sim_board_info(index, &info)) {
                return 2;
            }
            std::printf("%s\t%s\t%s\n", info.slug, info.display_name, info.model_name);
        }
        return 0;
    }
    uint32_t seed = 1;
    int actions = 2000;
    int board = -1;
    bool trace = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--trace") {
            trace = true;
        } else if (i + 1 < argc && arg == "--seed") {
            seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        } else if (i + 1 < argc && arg == "--actions") {
            actions = number(argv[++i]);
        } else if (i + 1 < argc && arg == "--board") {
            board = number(argv[++i]);
            if (board < 0 || board >= sim_board_count()) {
                std::fprintf(stderr, "invalid board index: %d\n", board);
                return 2;
            }
        } else {
            std::fprintf(stderr, "usage: crash_fuzz [--seed N] [--actions N] [--board index] [--trace]\n");
            return 2;
        }
    }
    Driver driver(seed, board, trace);
    driver.reset();
    for (int i = 0; i < actions; ++i) {
        driver.act(i);
    }
    std::printf("ok seed=%u actions=%d frames=%llu\n", seed, actions, static_cast<unsigned long long>(driver.frames()));
    return 0;
}
