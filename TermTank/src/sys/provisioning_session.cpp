#include "provisioning_session.h"

#include <algorithm>
#include <cstdio>

namespace tt {
namespace {

constexpr int64_t second_us = 1'000'000;
constexpr int64_t idle_us = 15 * 60 * second_us;
constexpr int64_t limit_us = 30 * 60 * second_us;
constexpr int64_t success_us = 15 * second_us;

}

bool ProvisionSession::begin()
{
    if (state_ != ProvisionState::Idle) {
        return false;
    }
    *this = {};
    state_ = ProvisionState::Starting;
    return true;
}

bool ProvisionSession::opened(int64_t now)
{
    if (state_ != ProvisionState::Starting) {
        return false;
    }
    opened_us_ = activity_us_ = now;
    state_ = waiting_state();
    return true;
}

bool ProvisionSession::activity(int64_t now)
{
    advance(now);
    if (state_ == ProvisionState::Idle || state_ == ProvisionState::Starting || state_ == ProvisionState::Closing) {
        return false;
    }
    activity_us_ = now;
    return true;
}

void ProvisionSession::phones(unsigned count, unsigned joins, int64_t now)
{
    phones_ = count;
    if (joins && activity(now)) {
        joined_ = true;
        if (state_ == ProvisionState::WaitingPhone) {
            state_ = ProvisionState::PhoneJoined;
        }
    }
}

bool ProvisionSession::submit(int64_t now)
{
    advance(now);
    if (state_ != ProvisionState::WaitingPhone && state_ != ProvisionState::PhoneJoined && state_ != ProvisionState::Failed) {
        return false;
    }
    trial_us_ = activity_us_ = now;
    state_ = ProvisionState::Connecting;
    failure_ = ProvisionFailure::None;
    return true;
}

bool ProvisionSession::cancel(int64_t now)
{
    advance(now);
    if (state_ != ProvisionState::Connecting || saving_) {
        return false;
    }
    state_ = waiting_state();
    advance(now);
    return true;
}

bool ProvisionSession::begin_save(int64_t now)
{
    advance(now);
    if (state_ != ProvisionState::Connecting || saving_) {
        return false;
    }
    saving_ = true;
    return true;
}

bool ProvisionSession::connected(int64_t now)
{
    if (state_ != ProvisionState::Connecting || (!saving_ && !begin_save(now))) {
        return false;
    }
    saving_ = false;
    connected_us_ = now;
    state_ = ProvisionState::Connected;
    advance(now);
    return true;
}

void ProvisionSession::failed(ProvisionFailure failure, int64_t now)
{
    if (state_ == ProvisionState::Connecting) {
        saving_ = false;
        state_ = ProvisionState::Failed;
        failure_ = failure;
        advance(now);
    }
}

void ProvisionSession::advance(int64_t now)
{
    switch (state_) {
    case ProvisionState::Idle:
    case ProvisionState::Starting:
    case ProvisionState::Closing:
    case ProvisionState::TimedOut:
        return;
    case ProvisionState::Connecting:
        if (saving_ || now - trial_us_ < kProvisionTrialUs) {
            return;
        }
        state_ = ProvisionState::Failed;
        failure_ = ProvisionFailure::Timeout;
        break;
    default:
        break;
    }
    if (now - opened_us_ >= limit_us) {
        close(ProvisionExit::SessionLimit);
    } else if (state_ == ProvisionState::Connected) {
        if (now - connected_us_ >= success_us) {
            close(ProvisionExit::Finished);
        }
    } else if (now - activity_us_ >= idle_us) {
        close(ProvisionExit::IdleTimeout);
    }
}

bool ProvisionSession::close(ProvisionExit reason)
{
    if (state_ == ProvisionState::Idle || state_ == ProvisionState::Closing) {
        return false;
    }
    state_ = ProvisionState::Closing;
    reason_ = reason;
    return true;
}

bool ProvisionSession::closed()
{
    if (state_ != ProvisionState::Closing) {
        return false;
    }
    state_ = ProvisionState::Idle;
    phones_ = 0;
    joined_ = false;
    return true;
}

int ProvisionSession::seconds_remaining(int64_t now) const
{
    if (state_ == ProvisionState::Idle || state_ == ProvisionState::Starting || state_ == ProvisionState::Closing) {
        return 0;
    }
    int64_t deadline = opened_us_ + limit_us;
    if (state_ == ProvisionState::Connecting) {
        deadline = std::min(std::max(deadline, trial_us_ + kProvisionTrialUs), activity_us_ + idle_us);
    } else if (state_ == ProvisionState::Connected) {
        deadline = std::min(deadline, connected_us_ + success_us);
    } else {
        deadline = std::min(deadline, activity_us_ + idle_us);
    }
    return static_cast<int>((std::max(int64_t{0}, deadline - now) + second_us - 1) / second_us);
}

int ProvisionSession::trial_seconds(int64_t now) const
{
    return state_ == ProvisionState::Connecting ? static_cast<int>((now - trial_us_) / second_us) : 0;
}

std::array<char, 14> provisioning_name(std::span<const uint8_t, 6> mac)
{
    std::array<char, 14> name{};
    std::snprintf(name.data(), name.size(), "TermTank-%02X%02X", unsigned(mac[4]), unsigned(mac[5]));
    return name;
}

std::array<char, 9> provisioning_password(std::span<const uint8_t, 8> random)
{
    constexpr std::string_view alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    static_assert(alphabet.size() == 32);
    std::array<char, 9> password{};
    for (size_t i = 0; i < random.size(); ++i) {
        password[i] = alphabet[random[i] & 31];
    }
    return password;
}

std::string wifi_join_payload(std::string_view name, std::string_view password)
{
    std::string text = "WIFI:T:WPA;S:";
    const auto append_field = [&](std::string_view value) {
        for (char ch : value) {
            if (std::string_view{"\\;,:\""}.find(ch) != std::string_view::npos) {
                text += '\\';
            }
            text += ch;
        }
    };
    append_field(name);
    text += ";P:";
    append_field(password);
    text += ";;";
    return text;
}

const CredentialError* provisioning_credential_error(std::string_view ssid, std::string_view password)
{
    if (ssid.empty() || ssid.size() > 32 || ssid.find('\0') != ssid.npos) {
        static constexpr CredentialError error{"ssid", "网络名须为 1–32 字节"};
        return &error;
    }
    if ((!password.empty() && (password.size() < 8 || password.size() > 63)) ||
        password.find('\0') != password.npos) {
        static constexpr CredentialError error{"password", "密码须为 8–63 字节，开放网络可留空"};
        return &error;
    }
    return nullptr;
}

const char* provisioning_failure_text(ProvisionFailure failure, Translation tr)
{
    switch (failure) {
    case ProvisionFailure::None: return "";
    case ProvisionFailure::Password: return tr("密码错误", "Wrong password");
    case ProvisionFailure::NotFound: return tr("找不到网络，请确认已开启 2.4 GHz", "Not found · 2.4 GHz only");
    case ProvisionFailure::Timeout: return tr("连接超时", "Timed out");
    case ProvisionFailure::Save: return tr("网络保存失败", "Save failed");
    case ProvisionFailure::Connection: return tr("连接失败", "Failed");
    }
    return "";
}

}
