#include "account/qr_sign_in.h"

#include "account/qr_image.h"

#include <steammessages_auth.steamclient.pb.h>

#include <lucent/log.h>

#include <stdexcept>
#include <thread>

namespace fumarole::account {

namespace {

constexpr int kOsTypeLinuxUnknown = -203;
constexpr auto kCallTimeout = std::chrono::seconds(20);

CAuthentication_BeginAuthSessionViaQR_Response begin(cm::Client& client) {
    CAuthentication_BeginAuthSessionViaQR_Request request;
    request.set_device_friendly_name("fumarole");
    request.set_platform_type(k_EAuthTokenPlatformType_SteamClient);
    request.set_website_id("Client");
    auto* device = request.mutable_device_details();
    device->set_device_friendly_name("fumarole");
    device->set_platform_type(k_EAuthTokenPlatformType_SteamClient);
    device->set_os_type(kOsTypeLinuxUnknown);
    cm::Packet reply =
        client.call_service("Authentication.BeginAuthSessionViaQR#1", request, false, kCallTimeout);
    if (reply.eresult() != cm::kResultOk) {
        throw std::runtime_error("BeginAuthSessionViaQR failed with EResult " +
                                 std::to_string(reply.eresult()));
    }
    return reply.parse<CAuthentication_BeginAuthSessionViaQR_Response>();
}

} // namespace

QrSignIn::QrSignIn(std::filesystem::path png_path) : png_path_(std::move(png_path)) {
}

cm::Client& QrSignIn::connection() {
    if (client_ && !client_->connected()) {
        lucent::info("auth", "CM closed the unauthenticated connection; polling on a new one");
        client_.reset();
    }
    if (!client_) {
        client_ = std::make_unique<cm::Client>();
    }
    return *client_;
}

StoredAccount QrSignIn::run(std::chrono::minutes give_up_after) {
    auto deadline = std::chrono::steady_clock::now() + give_up_after;
    while (std::chrono::steady_clock::now() < deadline) {
        auto session = begin(connection());
        std::uint64_t client_id = session.client_id();
        write_qr_png(session.challenge_url(), png_path_);
        lucent::info("auth", "QR written to {}; scan it with the Steam mobile app",
                     png_path_.string());
        auto interval = std::chrono::milliseconds(
            static_cast<long>(std::max(1.0F, session.interval()) * 1000.0F));

        while (std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(interval);
            CAuthentication_PollAuthSessionStatus_Request poll;
            poll.set_client_id(client_id);
            poll.set_request_id(session.request_id());
            cm::Packet reply;
            try {
                reply = connection().call_service("Authentication.PollAuthSessionStatus#1", poll,
                                                  false, kCallTimeout);
            } catch (const std::exception&) {
                // A poll is idempotent: repeat it on a new connection if the transport dropped.
                if (client_->connected()) {
                    throw;
                }
                continue;
            }
            if (reply.eresult() == cm::kResultExpired ||
                reply.eresult() == cm::kResultFileNotFound) {
                lucent::info("auth", "QR session expired (EResult {}); starting a new one",
                             reply.eresult());
                break;
            }
            if (reply.eresult() != cm::kResultOk) {
                throw std::runtime_error("PollAuthSessionStatus failed with EResult " +
                                         std::to_string(reply.eresult()));
            }
            auto status = reply.parse<CAuthentication_PollAuthSessionStatus_Response>();
            if (status.new_client_id() != 0) {
                client_id = status.new_client_id();
            }
            if (!status.new_challenge_url().empty()) {
                write_qr_png(status.new_challenge_url(), png_path_);
                lucent::info("auth", "QR refreshed at {}", png_path_.string());
            }
            if (status.had_remote_interaction()) {
                lucent::info("auth", "QR scanned; waiting for approval in the mobile app");
            }
            if (!status.refresh_token().empty()) {
                lucent::info("auth", "approved for account {}", status.account_name());
                std::filesystem::remove(png_path_);
                StoredAccount account;
                account.account_name = status.account_name();
                account.refresh_token = status.refresh_token();
                return account;
            }
        }
    }
    throw std::runtime_error("QR sign-in was not approved in time");
}

} // namespace fumarole::account
