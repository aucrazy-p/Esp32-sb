#pragma once

#include "core/language.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace tt {

inline constexpr char kProvisionUrl[] = "http://192.168.4.1";
inline constexpr char kProvisionPortal[] = "http://192.168.4.1/";
inline constexpr int64_t kProvisionTrialUs = 30'000'000;

enum class ProvisionState { Idle, Starting, WaitingPhone, PhoneJoined, Connecting, Connected, Failed, Closing, TimedOut };
enum class ProvisionExit { None, Left, IdleTimeout, SessionLimit, Finished, StartFailed };
enum class ProvisionFailure { None, Password, NotFound, Timeout, Save, Connection };

class ProvisionSession {
public:
    bool begin();
    bool opened(int64_t now);
    bool activity(int64_t now);
    void phones(unsigned count, unsigned joins, int64_t now);
    bool submit(int64_t now);
    bool cancel(int64_t now);
    bool begin_save(int64_t now);
    bool connected(int64_t now);
    void failed(ProvisionFailure failure, int64_t now);
    void advance(int64_t now);
    bool close(ProvisionExit reason);
    bool closed();

    ProvisionState state() const { return state_; }
    ProvisionExit reason() const { return reason_; }
    ProvisionFailure failure() const { return failure_; }
    unsigned phone_count() const { return phones_; }
    bool joined() const { return joined_; }
    int seconds_remaining(int64_t now) const;
    int trial_seconds(int64_t now) const;

private:
    ProvisionState waiting_state() const { return joined_ ? ProvisionState::PhoneJoined : ProvisionState::WaitingPhone; }

    ProvisionState state_ = ProvisionState::Idle;
    ProvisionExit reason_ = ProvisionExit::None;
    ProvisionFailure failure_ = ProvisionFailure::None;
    int64_t opened_us_{};
    int64_t activity_us_{};
    int64_t trial_us_{};
    int64_t connected_us_{};
    unsigned phones_{};
    bool joined_{};
    bool saving_{};
};

std::array<char, 14> provisioning_name(std::span<const uint8_t, 6> mac);
std::array<char, 9> provisioning_password(std::span<const uint8_t, 8> random);
std::string wifi_join_payload(std::string_view name, std::string_view password);
struct CredentialError {
    const char* code;
    const char* message;
};

const CredentialError* provisioning_credential_error(std::string_view ssid, std::string_view password);
const char* provisioning_failure_text(ProvisionFailure failure, Translation tr = {Language::Chinese});

}
