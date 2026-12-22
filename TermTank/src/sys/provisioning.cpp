#include "provisioning.h"

#include <new>

#include "net_ntp.h"

namespace tt {

void wipe_provisioning_password(std::span<char> password)
{
    for (volatile char& ch : password) {
        ch = 0;
    }
}

bool Provisioning::start(NetworkClock& network)
{
    const std::lock_guard guard(mutex_);
    if (!session_.begin()) {
        return false;
    }
    view_ = {};
    data_.reset(new (std::nothrow) Data);
    if (!data_) {
        session_.close(ProvisionExit::StartFailed);
        session_.closed();
        return false;
    }
    network_ = &network;
    network_->lock_for_phone();
    busy_ = true;
    return true;
}

void Provisioning::tick(int64_t now, bool console_stopped)
{
    {
        const std::lock_guard guard(mutex_);
        now_ = now;
        session_.advance(now);
        if (worker_started_ || session_.state() == ProvisionState::Idle ||
            (session_.state() == ProvisionState::Starting && !console_stopped)) {
            return;
        }
        if (session_.state() == ProvisionState::Starting && launch()) {
            worker_started_ = true;
            return;
        }
        session_.close(ProvisionExit::StartFailed);
    }
    closed();
}

void Provisioning::close()
{
    const std::lock_guard guard(mutex_);
    if (session_.close(ProvisionExit::Left)) {
        wipe_provisioning_password(data_->pending_password);
    }
}

void Provisioning::closed()
{
    const std::lock_guard guard(mutex_);
    if (session_.closed()) {
        wipe_provisioning_password(data_->password);
        wipe_provisioning_password(data_->pending_password);
        data_.reset();
        network_->unlock_for_phone();
        network_ = nullptr;
        worker_started_ = false;
        busy_ = false;
    }
}

bool Provisioning::cancel(std::optional<int64_t> now)
{
    const std::lock_guard guard(mutex_);
    if (!session_.cancel(now.value_or(now_))) {
        return false;
    }
    wipe_provisioning_password(data_->pending_password);
    data_->submit_pending = false;
    ++trial_revision_;
    view_.associated = false;
    view_.target.fill(0);
    return true;
}

ProvisionView Provisioning::view(bool display) const
{
    const std::lock_guard guard(mutex_);
    auto result = view_;
    result.state = session_.state();
    result.reason = session_.reason();
    result.failure = session_.failure();
    result.phones = session_.phone_count();
    result.joined = session_.joined();
    if (display && data_) {
        result.password = data_->password;
        result.qr = result.joined ? data_->portal_qr : data_->join_qr;
    }
    result.remaining = session_.seconds_remaining(now_);
    result.elapsed = session_.trial_seconds(now_);
    if (result.state == ProvisionState::Idle) {
        if (result.reason == ProvisionExit::Finished) {
            result.state = ProvisionState::Connected;
        } else if (result.reason == ProvisionExit::IdleTimeout || result.reason == ProvisionExit::SessionLimit) {
            result.state = ProvisionState::TimedOut;
        }
    }
    return result;
}

bool Provisioning::page_opened(int64_t now)
{
    const std::lock_guard guard(mutex_);
    return session_.activity(now);
}

}
