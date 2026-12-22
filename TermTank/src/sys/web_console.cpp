#include "sys/web_console.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>

#include "core/ecosystem.h"
#include "sys/json_string.h"
#include "sys/net_ntp.h"

namespace tt {
namespace {

constexpr std::string_view digits = "0123456789abcdef";
constexpr int64_t pair_lifetime = 60'000'000;
constexpr unsigned pair_attempts = 5;

constexpr int no_change = -1000;

struct SettingField {
    std::string_view key;
    int min;
    int max;
    int step;
    bool boolean{};
    bool Features::*required{};
    bool Features::*also_required{};

    bool available(const Features& features) const
    {
        return (!required || features.*required) && (!also_required || features.*also_required);
    }
};

constexpr std::array fields{
    SettingField{"theme", 0, THEME_COUNT - 1, 1},
    SettingField{"brightness_level", 0, kAutomaticBrightnessLevel, 1, false, &Features::brightness},
    SettingField{"prism_brightness_level", 0, std::size(kPrismBrightnessLevels) - 1, 1, false,
                 &Features::prism, &Features::brightness},
    SettingField{"clock_enabled", 0, 1, 1, true},
    SettingField{"prism_enabled", 0, 1, 1, true, &Features::prism},
    SettingField{"prism_mirror_h", 0, 1, 1, true, &Features::prism},
    SettingField{"prism_mirror_v", 0, 1, 1, true, &Features::prism},
    SettingField{"prism_viewport_scale", 70, 100, 5, false, &Features::prism},
    SettingField{"sonar_visible", 0, 1, 1, true, &Features::sonar},
    SettingField{"smart_night", 0, 1, 1, true, &Features::smart_night},
    SettingField{"language", 0, 1, 1},
    SettingField{"utc_offset_minutes", -720, 840, 15},
};

std::array<int, fields.size()> read_settings(const Settings& settings)
{
    return {settings.theme, settings.brightness_level, settings.prism_brightness_level, settings.clock_enabled,
            settings.prism_enabled, settings.prism_mirror_h, settings.prism_mirror_v, settings.prism_viewport_scale,
            settings.sonar_visible, settings.smart_night, static_cast<int>(settings.language), settings.utc_offset_minutes};
}

void write_settings(Settings& settings, const std::array<int, fields.size()>& patch)
{
    auto values = read_settings(settings);
    for (size_t i = 0; i < values.size(); ++i) {
        if (patch[i] != no_change) {
            values[i] = patch[i];
        }
    }
    settings.theme = values[0];
    settings.brightness_level = values[1];
    settings.prism_brightness_level = values[2];
    settings.clock_enabled = values[3];
    settings.prism_enabled = values[4];
    settings.prism_mirror_h = values[5];
    settings.prism_mirror_v = values[6];
    settings.prism_viewport_scale = values[7];
    settings.sonar_visible = values[8];
    settings.smart_night = values[9];
    settings.language = static_cast<Language>(values[10]);
    settings.utc_offset_minutes = static_cast<int16_t>(values[11]);
}

struct JsonObject {
    std::string_view remaining;

    void whitespace()
    {
        remaining.remove_prefix(std::min(remaining.find_first_not_of(" \t\r\n"), remaining.size()));
    }

    bool take(char c)
    {
        whitespace();
        if (!remaining.starts_with(c)) {
            return false;
        }
        remaining.remove_prefix(1);
        return true;
    }

    std::optional<std::string_view> string()
    {
        if (!take('"')) {
            return std::nullopt;
        }
        const auto end = remaining.find('"');
        if (end == remaining.npos) {
            return std::nullopt;
        }
        const auto result = remaining.substr(0, end);
        remaining.remove_prefix(end + 1);
        return result;
    }

    bool finished()
    {
        whitespace();
        return remaining.empty();
    }
};

bool parse_settings(std::string_view body, std::array<int, fields.size()>& patch)
{
    JsonObject json{body};
    patch.fill(no_change);
    if (!json.take('{')) {
        return false;
    }
    do {
        const auto key = json.string();
        if (!key || !json.take(':')) {
            return false;
        }
        const auto field = std::ranges::find(fields, *key, &SettingField::key);
        if (field == fields.end()) {
            return false;
        }
        auto& value = patch[field - fields.begin()];
        if (value != no_change) {
            return false;
        }
        json.whitespace();
        if (field->boolean) {
            if (json.remaining.starts_with("true")) {
                value = 1;
                json.remaining.remove_prefix(4);
            } else if (json.remaining.starts_with("false")) {
                value = 0;
                json.remaining.remove_prefix(5);
            } else {
                return false;
            }
        } else {
            const auto* first = json.remaining.data();
            const auto [end, error] = std::from_chars(first, first + json.remaining.size(), value);
            if (error != std::errc{} || value < field->min || value > field->max ||
                (end - first > 1 && *first == '0') || (end - first > 2 && first[0] == '-' && first[1] == '0') ||
                (value - field->min) % field->step) {
                return false;
            }
            json.remaining.remove_prefix(end - first);
        }
    } while (json.take(','));
    return json.take('}') && json.finished();
}

bool parse_pair(std::string_view body, ConsoleToken& challenge, unsigned& code)
{
    JsonObject json{body};
    if (!json.take('{')) {
        return false;
    }
    bool has_challenge = false;
    bool has_code = false;
    do {
        const auto key = json.string();
        if (!key || !json.take(':')) {
            return false;
        }
        const auto value = json.string();
        if (!value) {
            return false;
        }
        if (*key == "challenge" && !has_challenge && value->size() == challenge.size() &&
            value->find_first_not_of(digits) == value->npos) {
            std::ranges::copy(*value, challenge.begin());
            has_challenge = true;
        } else if (*key == "code" && !has_code && value->size() == 4 &&
                   value->find_first_not_of("0123456789") == value->npos) {
            std::from_chars(value->data(), value->data() + value->size(), code);
            has_code = true;
        } else {
            return false;
        }
    } while (json.take(','));
    return has_challenge && has_code && json.take('}') && json.finished();
}

bool equal_token(const ConsoleToken& expected, std::string_view token)
{
    if (token.size() != expected.size()) {
        return false;
    }
    unsigned mismatch = 0;
    for (size_t i = 0; i < expected.size(); ++i) {
        mismatch |= static_cast<unsigned char>(expected[i] ^ token[i]);
    }
    return mismatch == 0 && expected[0] != 0;
}

const char* stock_code(FishStock stock)
{
    switch (stock) {
    case FishStock::Locked: return "locked";
    case FishStock::VolumeLimit: return "space";
    case FishStock::CountLimit: return "full";
    case FishStock::InsufficientPoints: return "points";
    default: return "";
    }
}

ConsoleResponse error(int status, const char* code, const char* text)
{
    std::string body = R"({"code":")";
    body += code;
    body += R"(","error":)";
    append_json_string(body, text);
    body += '}';
    return {status, std::move(body)};
}

ConsoleResponse settings_json(const Settings& settings, const Features& features)
{
    const auto values = read_settings(settings);
    std::string json = "{";
    for (size_t i = 0; i < fields.size(); ++i) {
        if (!fields[i].available(features)) {
            continue;
        }
        if (json.size() > 1) {
            json += ',';
        }
        json += '"';
        json += fields[i].key;
        json += "\":";
        json += fields[i].boolean ? (values[i] ? "true" : "false") : std::to_string(values[i]);
    }
    json += '}';
    return {200, std::move(json)};
}

ConsoleResponse creatures_json(const ConsoleStatus& status)
{
    const auto& palette = TT_THEMES[status.settings.theme];
    std::string json;
    json.reserve(2600);
    json += status.aquarium_visible ? R"({"aquarium_visible":true)" : R"({"aquarium_visible":false)";
    json += R"(,"points":)" + std::to_string(status.points) + R"(,"species":[)";
    for (unsigned i = 0; i < SPECIES_COUNT; ++i) {
        const auto& def = TT_SPECIES[i];
        const auto creature = status.creatures[i];
        const bool unlocked = creature.stock != FishStock::Locked;
        const bool unknown = def.is_hidden_egg && !unlocked;
        char reason[80];
        Ecosystem::format_fish_stock(creature.stock, def.id, reason, sizeof(reason));
        char row[320];
        std::snprintf(row, sizeof(row),
                      R"(%s{"id":%u,"name":"%s","unknown":%s,"halves":%u,"cost":%u,"count":%u,)"
                      R"("unlocked":%s,"color":%u,"reason":"%s","unlock_cost":%u,"hint":)",
                      i ? "," : "", i, unknown ? "未知彩蛋" : def.name_cn,
                      unknown ? "true" : "false", unknown ? 0 : def.capacity_halves,
                      unknown ? 0 : Ecosystem::fish_stock_cost(def.id), creature.count,
                      unlocked ? "true" : "false", palette.slots[def.color_slot], reason,
                      unlocked || unknown ? 0u : def.unlock_cost);
        json += row;
        append_json_string(json, unknown ? def.lore_hint : "");
        json += R"(,"name_en":)";
        append_json_string(json, unknown ? "Mystery" : def.name_en);
        json += R"(,"hint_en":)";
        append_json_string(json, unknown ? def.lore_en : "");
        json += R"(,"reason_code":)";
        append_json_string(json, stock_code(creature.stock));
        json += '}';
    }
    json += "]}";
    return {200, std::move(json)};
}

ConsoleResponse status_json(const ConsoleStatus& status, const Features& features)
{
    const auto& palette = TT_THEMES[status.settings.theme];
    char json[512];
    std::snprintf(json, sizeof(json),
                  R"({"version":"%s","board":"%s","capacity_used":%u,"capacity_halves":%u,"fish_count":%u,)"
                  R"("fish_limit":%u,"points":%lu,"fps":%u.%u,"heap_free":%u,"psram_free":%u,)"
                  R"("simulated":%s,"theme":%u,"palette":[%u,%u,%u,%u,%u],)"
                  R"("rssi":%d,"signal_bars":%u,"ip":"%s","ssid":)",
                  status.version, status.board->hardware.model_name, status.capacity_used, status.board->scene.capacity_halves,
                  status.fish_count, status.board->scene.max_fish_cap, static_cast<unsigned long>(status.points),
                  status.fps_tenths / 10, status.fps_tenths % 10, status.heap_free, status.psram_free,
                  status.simulated ? "true" : "false", status.settings.theme, palette.slots[COLOR_SLOT_PRIMARY],
                  palette.slots[COLOR_SLOT_SECONDARY], palette.slots[COLOR_SLOT_ACCENT], palette.slots[COLOR_SLOT_CORAL],
                  palette.slots[COLOR_SLOT_GOLD], status.rssi, signal_bars(status.rssi), status.ip.data());
    std::string body(json);
    append_json_string(body, status.ssid.data());
    if (features.smart_night) {
        const auto& display = status.display;
        body += R"(,"local_minutes":)";
        body += display.local_minutes ? std::to_string(*display.local_minutes) : "null";
        body += R"(,"brightness_pct":)";
        body += display.brightness ? std::to_string(*display.brightness) : "null";
    }
    char capability_json[96];
    std::snprintf(capability_json, sizeof(capability_json),
                  R"(,"features":{"prism":%s,"brightness":%s,"sonar":%s,"knock_feed":%s}})",
                  features.prism ? "true" : "false", features.brightness ? "true" : "false",
                  features.sonar ? "true" : "false", features.knock_feed ? "true" : "false");
    body += capability_json;
    return {200, std::move(body)};
}

}

void WebConsole::init(Random random, void* storage, SaveTokens save_tokens, const Features& features,
                      const ConsoleTokens& tokens)
{
    const std::lock_guard lock(mutex_);
    random_ = random;
    storage_ = storage;
    save_tokens_ = save_tokens;
    tokens_ = tokens;
    features_ = features;
    expires_at_ = 0;
    attempts_ = 0;
    snapshot_ = {};
    available_ = false;
    for (auto& slot : slots_) {
        if (slot.state != SlotState::Free && slot.state != SlotState::Cancelled) {
            slot.state = SlotState::Done;
            slot.result = Result::Unauthorized;
        } else {
            slot.state = SlotState::Free;
        }
    }
    queued_ = 0;
    front_ = 0;
    completed_.notify_all();
}

bool WebConsole::authorized_locked(std::string_view token) const
{
    bool authorized = false;
    for (const auto& saved : tokens_) {
        authorized |= equal_token(saved, token);
    }
    return authorized;
}

bool WebConsole::authorized(std::string_view token) const
{
    const std::lock_guard lock(mutex_);
    return authorized_locked(token);
}

void WebConsole::set_available(bool enabled)
{
    if (available_.exchange(enabled) == enabled || enabled) {
        return;
    }
    const std::lock_guard lock(mutex_);
    queued_ = front_ = 0;
    for (auto& slot : slots_) {
        if (slot.state == SlotState::Cancelled) {
            slot.state = SlotState::Free;
        } else if (slot.state != SlotState::Free && slot.state != SlotState::Done) {
            slot.state = SlotState::Done;
            slot.result = Result::Unavailable;
        }
    }
    completed_.notify_all();
}

ConsoleResponse WebConsole::request(const ConsoleRequest& request)
{
    const bool bootstrap = request.method == "POST" &&
        (request.path == "/api/pair/start" || request.path == "/api/pair");
    Command command{};
    ConsoleStatus status;
    Features features;
    {
        const std::lock_guard lock(mutex_);
        if (!available()) {
            return error(503, "unavailable", "网页控制台暂不可用");
        }
        if (!bootstrap && !authorized_locked(request.token)) {
            return error(401, "pair_required", "请先配对");
        }
        status = snapshot_;
        features = features_;
    }
    if (request.path.size() > max_path || request.body.size() > max_body) {
        return error(400, "too_long", "请求过长");
    }
    if (!status.board) {
        return error(503, "starting", "鱼缸正在启动");
    }
    if (request.method == "GET") {
        if (request.path == "/api/status") {
            return status_json(status, features);
        }
        if (request.path == "/api/settings") {
            return settings_json(status.settings, features);
        }
        if (request.path == "/api/creatures") {
            return creatures_json(status);
        }
    } else if (request.method == "POST") {
        if (request.path == "/api/pair/start") {
            command.action = Action::PairStart;
            return enqueue(command);
        }
        if (request.path == "/api/pair") {
            command.action = Action::Pair;
            return parse_pair(request.body, command.challenge, command.code)
                ? enqueue(command) : error(400, "invalid_pair", "配对请求无效");
        }
        std::ranges::copy(request.token, command.token.begin());
        if (request.path == "/api/feed" || request.path == "/api/tap") {
            command.action = request.path == "/api/feed" ? Action::Feed : Action::Tap;
            return enqueue(command);
        }
        constexpr std::string_view creatures = "/api/creatures/";
        if (request.path.starts_with(creatures)) {
            const auto route = request.path.substr(creatures.size());
            unsigned id;
            const auto [end, status] = std::from_chars(route.data(), route.data() + route.size(), id);
            if (status != std::errc{} || id >= SPECIES_COUNT) {
                return error(404, "not_found", "物种不存在");
            }
            const std::string_view action{end, route.data() + route.size()};
            command.species = static_cast<SpeciesId>(id);
            if (action == "/unlock") {
                command.action = Action::Unlock;
                return enqueue(command);
            }
            if (action == "/add") {
                command.action = Action::Add;
                return enqueue(command);
            }
            if (action == "/release") {
                command.action = Action::Release;
                if (!request.body.empty()) {
                    JsonObject json{request.body};
                    if (!json.take('{')) {
                        return error(400, "invalid_confirmation", "确认参数无效");
                    }
                    if (!json.take('}')) {
                        if (json.string() != "confirm" || !json.take(':')) {
                            return error(400, "invalid_confirmation", "确认参数无效");
                        }
                        json.whitespace();
                        if (!json.remaining.starts_with("true")) {
                            return error(400, "invalid_confirmation", "确认参数无效");
                        }
                        json.remaining.remove_prefix(4);
                        if (!json.take('}')) {
                            return error(400, "invalid_confirmation", "确认参数无效");
                        }
                        command.confirmed = true;
                    }
                    if (!json.finished()) {
                        return error(400, "invalid_confirmation", "确认参数无效");
                    }
                }
                return enqueue(command);
            }
        }
        if (request.path == "/api/settings") {
            command.action = Action::Settings;
            return parse_settings(request.body, command.settings)
                ? enqueue(command) : error(400, "invalid_setting", "设置值无效");
        }
    }
    return error(404, "unknown_request", "接口不存在");
}

ConsoleResponse WebConsole::enqueue(const Command& command)
{
    const std::lock_guard lock(mutex_);
    if (!available()) {
        return error(503, "unavailable", "网页控制台暂不可用");
    }
    if (command.action == Action::Settings) {
        for (size_t i = 0; i < fields.size(); ++i) {
            if (command.settings[i] != no_change && !fields[i].available(features_)) {
                return error(409, "unsupported", "当前设备不支持此设置");
            }
        }
    }
    const auto slot = std::ranges::find(slots_, SlotState::Free, &Slot::state);
    if (slot == slots_.end()) {
        return error(503, "busy", "请求队列已满");
    }
    if (++next_ticket_ == 0) {
        ++next_ticket_;
    }
    *slot = Slot{next_ticket_, SlotState::Queued, command};
    queue_[(front_ + queued_) % queue_.size()] = slot - slots_.begin();
    ++queued_;
    return {202, {}, next_ticket_};
}

ConsoleResponse WebConsole::wait(uint32_t ticket)
{
    std::unique_lock lock(mutex_);
    const auto slot = std::ranges::find(slots_, ticket, &Slot::ticket);
    if (slot == slots_.end() || slot->state == SlotState::Free) {
        return error(503, "expired", "请求已失效");
    }
    if (!completed_.wait_for(lock, std::chrono::seconds(1), [&] { return slot->state == SlotState::Done; })) {
        slot->state = slot->state == SlotState::Applied ? SlotState::Free : SlotState::Cancelled;
        return error(503, "timeout", "设备未及时响应");
    }
    const auto reply = *slot;
    slot->state = SlotState::Free;
    lock.unlock();
    if (reply.result == Result::Unauthorized) {
        return error(401, "invalid_code", "配对码无效、已过期或配对已撤销");
    }
    if (reply.result == Result::Unavailable) {
        return error(503, "unavailable", "网页控制台暂不可用");
    }
    if (reply.result == Result::StorageFailed) {
        return error(503, "save_failed", "无法保存配对");
    }
    if (reply.result == Result::HiddenAquarium) {
        return error(409, "menu_open", "请返回鱼缸画面");
    }
    if (reply.result == Result::UnlockRejected) {
        return TT_SPECIES[reply.command.species].is_hidden_egg
            ? error(409, "secret", "达成条件后自动解锁") : error(409, "points", "点数不足");
    }
    if (reply.result == Result::StockRejected) {
        char reason[80];
        Ecosystem::format_fish_stock(reply.stock, reply.command.species, reason, sizeof(reason));
        return error(409, stock_code(reply.stock), reason);
    }
    if (reply.result == Result::ConfirmRelease) {
        return {409, R"({"code":"confirm_release","error":"请确认放生","confirm":true})"};
    }
    const std::string_view token{reply.reply.data(), reply.reply.size()};
    if (reply.command.action == Action::PairStart) {
        return {200, std::string{R"({"challenge":")"} + std::string(token) + R"(","expires_in":)" + std::to_string(reply.expires_in) + "}"};
    }
    if (reply.command.action == Action::Pair) {
        return {200, std::string{R"({"token":")"} + std::string(token) + R"("})"};
    }
    return {200, R"({"ok":true})"};
}

ConsoleToken WebConsole::random_token() const
{
    ConsoleToken token{};
    std::array<uint8_t, token.size() / 2> bytes{};
    random_(bytes.data(), bytes.size());
    for (size_t i = 0; i < bytes.size(); ++i) {
        token[2 * i] = digits[bytes[i] >> 4];
        token[2 * i + 1] = digits[bytes[i] & 15];
    }
    return token;
}

std::optional<unsigned> WebConsole::pair_code(int64_t now) const
{
    return now < expires_at_ && attempts_ < pair_attempts ? std::optional{code_} : std::nullopt;
}

bool WebConsole::update_tokens(const ConsoleTokens& tokens)
{
    if (!save_tokens_(storage_, tokens)) {
        return false;
    }
    const std::lock_guard lock(mutex_);
    tokens_ = tokens;
    return true;
}

void WebConsole::execute(Slot& slot, int64_t now, Settings& settings, Ecosystem& ecosystem, bool aquarium_visible)
{
    const auto& command = slot.command;
    switch (command.action) {
    case Action::PairStart:
        if (now >= expires_at_) {
            uint32_t value;
            random_(&value, sizeof(value));
            code_ = value % 10000;
            challenge_ = random_token();
            expires_at_ = now + pair_lifetime;
            attempts_ = 0;
        }
        slot.reply = challenge_;
        slot.expires_in = static_cast<unsigned>((expires_at_ - now + 999'999) / 1'000'000);
        return;
    case Action::Pair: {
        if (!pair_code(now) || command.challenge != challenge_) {
            slot.result = Result::Unauthorized;
            return;
        }
        if (command.code != code_) {
            ++attempts_;
            slot.result = Result::Unauthorized;
            return;
        }
        expires_at_ = 0;
        auto tokens = tokens_;
        std::rotate(tokens.begin(), tokens.begin() + 1, tokens.end());
        tokens.back() = slot.reply = random_token();
        if (!update_tokens(tokens)) {
            slot.result = Result::StorageFailed;
        }
        return;
    }
    default:
        break;
    }
    if (!authorized({command.token.data(), command.token.size()})) {
        slot.result = Result::Unauthorized;
        return;
    }
    if (command.action == Action::Settings) {
        write_settings(settings, command.settings);
        return;
    }
    if (!aquarium_visible) {
        slot.result = Result::HiddenAquarium;
        return;
    }
    switch (command.action) {
    case Action::Unlock:
        if (!ecosystem.unlocked(command.species) && !ecosystem.unlock(command.species)) {
            slot.result = Result::UnlockRejected;
        }
        break;
    case Action::Add:
        slot.stock = ecosystem.stock_fish(command.species);
        if (slot.stock != FishStock::Available) {
            slot.result = Result::StockRejected;
        }
        break;
    case Action::Release:
        if (const auto* fish = ecosystem.newest_fish(command.species)) {
            if (fish->age_seconds >= kFishReleaseConfirmationAge && !command.confirmed) {
                slot.result = Result::ConfirmRelease;
            } else {
                ecosystem.depart_fish(fish - ecosystem.fish().data());
            }
        }
        break;
    case Action::Feed:
        ecosystem.console_feed();
        break;
    case Action::Tap:
        ecosystem.knock_center();
        break;
    default:
        break;
    }
}

unsigned WebConsole::paired_count() const
{
    return std::ranges::count_if(tokens_, [](const auto& token) { return token[0] != 0; });
}

void WebConsole::clear_pairings()
{
    expires_at_ = 0;
    if (paired_count()) {
        update_tokens({});
    }
}

void WebConsole::apply(int64_t now, Settings& settings, Ecosystem& ecosystem, bool aquarium_visible,
                       bool clear_requested)
{
    if (clear_requested) {
        clear_pairings();
    }
    for (size_t i = 0; i < queue_capacity; ++i) {
        size_t index;
        Slot active;
        {
            const std::lock_guard lock(mutex_);
            if (!queued_) {
                return;
            }
            index = queue_[front_];
            front_ = (front_ + 1) % queue_.size();
            --queued_;
            auto& slot = slots_[index];
            if (slot.state == SlotState::Cancelled) {
                slot.state = SlotState::Free;
                continue;
            }
            slot.state = SlotState::Running;
            active = slot;
        }
        execute(active, now, settings, ecosystem, aquarium_visible);
        const std::lock_guard lock(mutex_);
        auto& slot = slots_[index];
        if (slot.state == SlotState::Cancelled) {
            slot.state = SlotState::Free;
        } else {
            slot.reply = active.reply;
            slot.expires_in = active.expires_in;
            slot.result = active.result;
            slot.stock = active.stock;
            slot.state = SlotState::Applied;
        }
    }
}

void WebConsole::publish(const BoardProfile& profile, const Ecosystem& ecosystem, const char* version,
                         const Settings& settings, unsigned fps_tenths, unsigned heap_free, unsigned psram_free,
                         bool aquarium_visible, const NetworkClock& network, ConsoleDisplay display, bool simulated)
{
    const std::unique_lock lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        return;
    }
    snapshot_ = {&profile, version, fps_tenths, heap_free, psram_free, ecosystem.fish_capacity_used(),
                 static_cast<unsigned>(ecosystem.fish().size()), ecosystem.points(), settings, simulated, aquarium_visible,
                 display, {}};
    std::ranges::copy(std::string_view(network.ssid()), snapshot_.ssid.begin());
    std::ranges::copy(std::string_view(network.ip_address()), snapshot_.ip.begin());
    snapshot_.rssi = network.rssi();
    for (unsigned id = 0; id < SPECIES_COUNT; ++id) {
        snapshot_.creatures[id].stock = ecosystem.fish_stock(static_cast<SpeciesId>(id));
    }
    for (const auto& fish : ecosystem.fish()) {
        ++snapshot_.creatures[fish.species].count;
    }
    bool notify = false;
    for (auto& slot : slots_) {
        if (slot.state == SlotState::Applied) {
            slot.state = SlotState::Done;
            notify = true;
        }
    }
    if (notify) {
        completed_.notify_all();
    }
}

}
