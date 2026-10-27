#include "account/licences.h"

#include "kv/key_values.h"

#include <steammessages_clientserver_appinfo.pb.h>

#include <lucent/log.h>

#include <charconv>
#include <stdexcept>

namespace fumarole::account {

namespace {

// ELicenseFlags that mean the licence grants nothing now.
constexpr std::uint32_t kLicenceInactive = 0x04U     // Pending
                                           | 0x08U   // Expired
                                           | 0x10U   // CancelledByUser
                                           | 0x20U   // CancelledByAdmin
                                           | 0x400U  // CancelledByFriendlyFraudLock
                                           | 0x800U; // NotActivated
constexpr auto kPicsTimeout = std::chrono::seconds(60);
constexpr size_t kPackageBufferPrefix = 4;

std::vector<CMsgClientPICSProductInfoResponse>
product_info(cm::Client& client, const CMsgClientPICSProductInfoRequest& request) {
    auto job = client.start_job(cm::EMsg::ClientPICSProductInfoRequest, request);
    std::vector<CMsgClientPICSProductInfoResponse> parts;
    while (true) {
        parts.push_back(job->next(kPicsTimeout).parse<CMsgClientPICSProductInfoResponse>());
        if (!parts.back().response_pending()) {
            return parts;
        }
    }
}

std::uint32_t to_u32(std::string_view text) {
    std::uint32_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

} // namespace

Licences::Licences(Session& session) : session_(session) {
    const CMsgClientLicenseList& list = session_.licence_list();
    CMsgClientPICSProductInfoRequest request;
    for (const auto& licence : list.licenses()) {
        if ((licence.flags() & kLicenceInactive) != 0) {
            continue;
        }
        auto* package = request.add_packages();
        package->set_packageid(licence.package_id());
        package->set_access_token(licence.access_token());
        ++active_packages_;
    }
    request.set_meta_data_only(false);
    for (const auto& part : product_info(session_.client(), request)) {
        for (const auto& package : part.packages()) {
            if (package.missing_token() || package.buffer().size() <= kPackageBufferPrefix) {
                lucent::warn("licences", "package {} came back without info", package.packageid());
                continue;
            }
            std::span<const std::byte> bytes(
                reinterpret_cast<const std::byte*>(package.buffer().data()) + kPackageBufferPrefix,
                package.buffer().size() - kPackageBufferPrefix);
            kv::Node root = kv::parse_binary(bytes);
            if (root.children.empty()) {
                continue;
            }
            if (const kv::Node* apps = root.children.front().find("appids")) {
                for (const kv::Node& app : apps->children) {
                    owned_apps_.insert(to_u32(app.value));
                }
            }
        }
    }
    lucent::info("licences", "{} licences, {} active, {} apps", list.licenses_size(),
                 active_packages_, owned_apps_.size());
}

std::vector<AppInfo> Licences::describe(std::span<const std::uint32_t> app_ids) {
    CMsgClientPICSAccessTokenRequest token_request;
    for (std::uint32_t app : app_ids) {
        token_request.add_appids(app);
    }
    auto tokens = session_.client()
                      .call(cm::EMsg::ClientPICSAccessTokenRequest, token_request, kPicsTimeout)
                      .parse<CMsgClientPICSAccessTokenResponse>();
    std::map<std::uint32_t, std::uint64_t> token_of;
    for (const auto& token : tokens.app_access_tokens()) {
        token_of[token.appid()] = token.access_token();
    }

    CMsgClientPICSProductInfoRequest request;
    for (std::uint32_t app : app_ids) {
        auto* entry = request.add_apps();
        entry->set_appid(app);
        entry->set_access_token(token_of[app]);
    }
    request.set_meta_data_only(false);
    std::vector<AppInfo> out;
    for (const auto& part : product_info(session_.client(), request)) {
        for (const auto& app : part.apps()) {
            AppInfo info;
            info.app_id = app.appid();
            std::string_view text(app.buffer());
            if (!text.empty()) {
                kv::Node root = kv::parse_text(text);
                info.name = root.text("appinfo/common/name");
                info.type = root.text("appinfo/common/type");
            }
            out.push_back(std::move(info));
        }
    }
    return out;
}

} // namespace fumarole::account
