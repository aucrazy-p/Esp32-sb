#include "provisioning.h"

#include <charconv>

#include "json_string.h"

namespace tt {
namespace {

struct Credentials {
    std::string ssid;
    std::string password;

    ~Credentials() { wipe_provisioning_password(password); }
};

class JsonCredentials {
public:
    explicit JsonCredentials(std::string_view input) : input_(input) {}

    bool read(Credentials& credentials)
    {
        bool ssid = false;
        bool password = false;
        if (!take('{')) {
            return false;
        }
        do {
            std::string key;
            if (!string(key) || !take(':')) {
                return false;
            }
            if (key == "ssid" && !ssid && string(credentials.ssid)) {
                ssid = true;
            } else if (key == "password" && !password && string(credentials.password)) {
                password = true;
            } else {
                return false;
            }
        } while (take(','));
        if (!take('}')) {
            return false;
        }
        whitespace();
        return input_.empty() && ssid && password;
    }

private:
    void whitespace()
    {
        input_.remove_prefix(std::min(input_.find_first_not_of(" \t\r\n"), input_.size()));
    }

    bool take(char expected)
    {
        whitespace();
        if (!input_.starts_with(expected)) {
            return false;
        }
        input_.remove_prefix(1);
        return true;
    }

    bool hex4(uint32_t& value)
    {
        if (input_.size() < 4) {
            return false;
        }
        const auto* end = input_.data() + 4;
        const auto [next, error] = std::from_chars(input_.data(), end, value, 16);
        input_.remove_prefix(4);
        return error == std::errc{} && next == end;
    }

    bool unicode(std::string& output)
    {
        uint32_t code{};
        if (!hex4(code)) {
            return false;
        }
        if (code >= 0xd800 && code <= 0xdbff) {
            uint32_t low{};
            if (!input_.starts_with("\\u")) {
                return false;
            }
            input_.remove_prefix(2);
            if (!hex4(low) || low < 0xdc00 || low > 0xdfff) {
                return false;
            }
            code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
        } else if (code >= 0xdc00 && code <= 0xdfff) {
            return false;
        }
        if (code < 0x80) {
            output += static_cast<char>(code);
            return true;
        }
        if (code < 0x800) {
            output += static_cast<char>(0xc0 | (code >> 6));
        } else {
            if (code >= 0x10000) {
                output += static_cast<char>(0xf0 | (code >> 18));
                output += static_cast<char>(0x80 | ((code >> 12) & 63));
            } else {
                output += static_cast<char>(0xe0 | (code >> 12));
            }
            output += static_cast<char>(0x80 | ((code >> 6) & 63));
        }
        output += static_cast<char>(0x80 | (code & 63));
        return true;
    }

    bool string(std::string& output)
    {
        if (!take('"')) {
            return false;
        }
        output.reserve(input_.size());
        while (!input_.empty()) {
            const char ch = input_.front();
            input_.remove_prefix(1);
            if (ch == '"') {
                return true;
            }
            if (static_cast<unsigned char>(ch) < 0x20) {
                return false;
            }
            if (ch != '\\') {
                output += ch;
                continue;
            }
            if (input_.empty()) {
                return false;
            }
            const char escape = input_.front();
            input_.remove_prefix(1);
            if (escape == 'u') {
                if (!unicode(output)) {
                    return false;
                }
            } else {
                constexpr std::string_view escapes = "\"\\/bfnrt";
                constexpr std::string_view characters = "\"\\/\b\f\n\r\t";
                const auto index = escapes.find(escape);
                if (index == escapes.npos) {
                    return false;
                }
                output += characters[index];
            }
        }
        return false;
    }

    std::string_view input_;
};

std::string_view state_name(ProvisionState state)
{
    constexpr std::string_view names[]{"idle", "starting", "waiting", "joined", "connecting",
                                      "connected", "failed", "closing", "timed_out"};
    return names[static_cast<unsigned>(state)];
}

std::string_view failure_name(ProvisionFailure failure)
{
    constexpr std::string_view names[]{"", "password", "not_found", "timeout", "save", "connection"};
    return names[static_cast<unsigned>(failure)];
}

ProvisionReply error(int status, std::string_view code, std::string_view message)
{
    std::string body = "{\"error\":";
    append_json_string(body, message);
    body += R"(,"code":)";
    append_json_string(body, code);
    body += '}';
    return {status, std::move(body)};
}

}

ProvisionReply Provisioning::request(std::string_view method, std::string_view uri, std::string_view body, int64_t now)
{
    const ProvisionReply accepted{202, "{}"};
    const auto query = uri.find('?');
    const auto path = uri.substr(0, query);
    if (method == "POST" && path == "/api/prov/finish" && uri == "/api/prov/finish?cancel=1") {
        return cancel(now) ? accepted : error(409, "idle", "当前没有试连");
    }
    if (method == "GET" && path == "/api/prov/status") {
        if (!busy()) {
            return error(503, "closed", "热点已关闭");
        }
        const auto snapshot = view(false);
        std::string json = "{\"state\":";
        append_json_string(json, state_name(snapshot.state));
        json += ",\"reason\":";
        append_json_string(json, failure_name(snapshot.failure));
        json += ",\"message\":";
        append_json_string(json, provisioning_failure_text(snapshot.failure));
        json += ",\"hotspot\":";
        append_json_string(json, snapshot.hotspot.data());
        json += ",\"ssid\":";
        append_json_string(json, snapshot.target.data());
        json += ",\"ip\":";
        append_json_string(json, snapshot.ip.data());
        json += ",\"remaining\":" + std::to_string(snapshot.remaining);
        json += ",\"elapsed\":" + std::to_string(snapshot.elapsed);
        json += snapshot.associated ? ",\"associated\":true}" : ",\"associated\":false}";
        return {200, std::move(json)};
    }

    Credentials credentials;
    const bool connect = method == "POST" && path == "/api/prov/connect";
    if (connect) {
        if (!JsonCredentials(body).read(credentials)) {
            return error(400, "credentials", "请提供网络名和密码");
        }
        if (const auto* invalid = provisioning_credential_error(credentials.ssid, credentials.password)) {
            return error(400, invalid->code, invalid->message);
        }
    }
    const std::lock_guard guard(mutex_);
    if (!data_ || session_.state() == ProvisionState::Closing ||
        session_.state() == ProvisionState::Starting) {
        return error(503, "starting", "热点未就绪");
    }
    if (method == "GET" && path == "/api/prov/networks") {
        std::string json = view_.scanning ? "{\"scanning\":true,\"networks\":[" : "{\"scanning\":false,\"networks\":[";
        for (const auto& ap : data_->networks.entries()) {
            if (json.back() != '[') {
                json += ',';
            }
            json += "{\"ssid\":";
            append_json_string(json, ap.name());
            json += ",\"signal\":" + std::to_string(signal_bars(ap.rssi));
            json += ap.security == NetworkSecurity::Open ? ",\"protected\":false}" : ",\"protected\":true}";
        }
        json += "]}";
        return {200, std::move(json)};
    }
    if (connect) {
        if (!session_.submit(now)) {
            return error(409, "busy", "请等待当前配网操作结束");
        }
        view_.target.fill(0);
        view_.ip.fill(0);
        view_.associated = false;
        std::copy(credentials.ssid.begin(), credentials.ssid.end(), view_.target.begin());
        wipe_provisioning_password(data_->pending_password);
        std::copy(credentials.password.begin(), credentials.password.end(), data_->pending_password.begin());
        ++trial_revision_;
        data_->submit_pending = true;
        return accepted;
    }
    if (method == "POST" && path == "/api/prov/scan") {
        if (session_.state() == ProvisionState::Connecting || session_.state() == ProvisionState::Connected ||
            !session_.activity(now)) {
            return error(409, "busy", "请等待当前配网操作结束");
        }
        data_->refresh_pending = true;
        view_.scanning = true;
        return accepted;
    }
    if (method == "POST" && path == "/api/prov/finish") {
        session_.advance(now);
        if (session_.state() != ProvisionState::Connected || !session_.close(ProvisionExit::Finished)) {
            return error(409, "offline", "请先连接网络");
        }
        return accepted;
    }
    return method == "GET" ? ProvisionReply{303, "请打开 TermTank 手机配网页"} : error(404, "unknown", "未找到接口");
}

}
