#include <cassert>
#include <cstdio>

#include "sys/provisioning_session.h"

using namespace tt;

namespace {

constexpr int64_t second = 1'000'000;
constexpr int64_t minute = 60 * second;

void credentials()
{
    assert(provisioning_name(std::array<uint8_t, 6>{0, 82, 40, 19, 0x3f, 0x2a}).data() == std::string_view("TermTank-3F2A"));
    for (unsigned n = 0; n < 256; ++n) {
        std::array<uint8_t, 8> random{};
        random.fill(static_cast<uint8_t>(n));
        const auto password = provisioning_password(random);
        const std::string_view text(password.data());
        assert(text.size() == 8 && text.find_first_not_of("23456789ABCDEFGHJKLMNPQRSTUVWXYZ") == text.npos);
    }
    assert(wifi_join_payload("a\\b;c,d:e\"f", "a;b,c:d\"e\\f") == "WIFI:T:WPA;S:a\\\\b\\;c\\,d\\:e\\\"f;P:a\\;b\\,c\\:d\\\"e\\\\f;;");
    assert(!provisioning_credential_error("开放网络", ""));
    assert(!provisioning_credential_error(std::string(32, 'n'), "12345678"));
    assert(!provisioning_credential_error("home", std::string(63, 'p')));
    assert(provisioning_credential_error("", ""));
    assert(provisioning_credential_error(std::string(33, 'n'), ""));
    assert(provisioning_credential_error(std::string_view("a\0b", 3), ""));
    assert(provisioning_credential_error("home", "1234567"));
    assert(provisioning_credential_error("home", std::string(64, 'p')));
    assert(provisioning_credential_error("home", std::string_view("1234567\0", 8)));
}

void inactivity()
{
    ProvisionSession session;
    assert(session.begin() && session.opened(0));
    assert(session.seconds_remaining(0) == 900);
    session.phones(1, 1, 5 * minute);
    assert(session.state() == ProvisionState::PhoneJoined && session.phone_count() == 1);
    session.phones(0, 0, 6 * minute);
    assert(session.state() == ProvisionState::PhoneJoined && session.phone_count() == 0);
    assert(session.activity(10 * minute));
    for (int64_t now = 10 * minute; now < 25 * minute; now += second) {
        session.advance(now);
        (void)session.seconds_remaining(now);
    }
    assert(session.state() == ProvisionState::PhoneJoined);
    assert(!session.activity(25 * minute));
    assert(session.reason() == ProvisionExit::IdleTimeout);
    assert(!session.close(ProvisionExit::Left));
    assert(session.closed() && !session.closed());
    assert(session.state() == ProvisionState::Idle);
}

void session_limit()
{
    ProvisionSession session;
    assert(session.begin() && session.opened(0));
    assert(session.activity(14 * minute));
    assert(session.activity(28 * minute));
    assert(!session.submit(30 * minute));
    assert(session.reason() == ProvisionExit::SessionLimit);
    assert(session.closed());

    assert(session.begin() && session.opened(0));
    assert(session.activity(14 * minute));
    assert(session.activity(28 * minute));
    assert(session.submit(30 * minute - second));
    session.advance(30 * minute);
    assert(session.state() == ProvisionState::Connecting);
    assert(session.begin_save(30 * minute + 29 * second - 1));
    assert(!session.cancel(30 * minute + 29 * second));
    assert(session.connected(30 * minute + 29 * second));
    assert(session.reason() == ProvisionExit::SessionLimit);
    assert(session.closed());

    assert(session.begin() && session.opened(0));
    assert(session.activity(14 * minute));
    assert(session.activity(28 * minute));
    assert(session.submit(30 * minute - second));
    assert(!session.begin_save(30 * minute + 29 * second));
    assert(!session.connected(30 * minute + 29 * second));
    assert(session.reason() == ProvisionExit::SessionLimit);
    assert(session.closed());
}

void exit_paths()
{
    ProvisionSession session;
    assert(!session.close(ProvisionExit::Left));
    assert(session.begin() && session.opened(0));
    assert(session.submit(second));
    assert(session.cancel(2 * second));
    assert(!session.begin_save(2 * second));
    assert(session.state() == ProvisionState::WaitingPhone);
    assert(session.submit(3 * second));
    session.failed(ProvisionFailure::Password, 4 * second);
    assert(session.state() == ProvisionState::Failed);
    assert(session.failure() == ProvisionFailure::Password);
    assert(session.seconds_remaining(4 * second) == 899);
    assert(session.submit(5 * second));
    assert(session.connected(6 * second));
    session.advance(21 * second - 1);
    assert(session.state() == ProvisionState::Connected);
    session.advance(21 * second);
    assert(session.reason() == ProvisionExit::Finished);
    assert(session.closed());

    assert(session.begin() && session.opened(0) && session.submit(second));
    assert(session.close(ProvisionExit::Left));
    assert(!session.connected(2 * second));
    assert(!session.close(ProvisionExit::Finished));
    assert(session.closed());

    assert(session.begin());
    assert(session.close(ProvisionExit::StartFailed));
    assert(!session.opened(0));
    assert(session.closed());
}

}

int main()
{
    credentials();
    inactivity();
    session_limit();
    exit_paths();
    std::puts("PASS: provisioning credentials, exit deadlines, rollback states and idempotent close");
}
