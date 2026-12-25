#include "cli/launch_session.h"

#include <steammessages_clientserver_appinfo.pb.h>

#include <lucent/log.h>

#include <chrono>
#include <stdexcept>

namespace fumarole::cli {

namespace {

// A machine that slept keeps a dead connection open until something is sent on it.
constexpr auto kAnswerTimeout = std::chrono::seconds(10);

} // namespace

LaunchSession::LaunchSession(const Config& config)
    : sign_in_(config.config_dir()), logon_(std::make_unique<Logon>(sign_in_, 0)) {
}

bool LaunchSession::answers(std::uint32_t app_id) {
    if (!logon_->client.connected()) {
        return false;
    }
    try {
        CMsgClientPICSAccessTokenRequest request;
        request.add_appids(app_id);
        static_cast<void>(
            logon_->client.call(cm::EMsg::ClientPICSAccessTokenRequest, request, kAnswerTimeout));
        return true;
    } catch (const std::runtime_error& failure) {
        lucent::info("session", "the launch's connection is gone: {}", failure.what());
        return false;
    }
}

account::Session& LaunchSession::after_game(std::uint32_t app_id) {
    if (!answers(app_id)) {
        const std::uint64_t instance = logon_->session.client_instance_id();
        logon_.reset();
        logon_ = std::make_unique<Logon>(sign_in_, instance);
    }
    return logon_->session;
}

} // namespace fumarole::cli
