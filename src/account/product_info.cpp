#include "account/product_info.h"

#include "config/config.h"

#include <steammessages_clientserver_appinfo.pb.h>

#include <lucent/log.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::account {

namespace {

constexpr auto kPicsTimeout = std::chrono::seconds(60);
// Package buffers carry a 4-byte change number before the binary KeyValues.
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

} // namespace

ProductInfo::ProductInfo(cm::Client& client)
    : client_(client), store_(Config::from_environment().data_dir() / "appinfo") {
}

std::map<std::uint32_t, kv::Node> ProductInfo::apps(std::span<const std::uint32_t> app_ids) {
    if (app_ids.empty()) {
        return {};
    }
    CMsgClientPICSAccessTokenRequest token_request;
    for (std::uint32_t app : app_ids) {
        token_request.add_appids(app);
    }
    auto tokens = client_.call(cm::EMsg::ClientPICSAccessTokenRequest, token_request, kPicsTimeout)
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
    request.set_meta_data_only(true);
    std::map<std::uint32_t, std::string> texts;
    std::map<std::uint32_t, AppInfoVersion> wanted;
    for (const auto& part : product_info(client_, request)) {
        for (const auto& app : part.apps()) {
            AppInfoVersion version{app.appid(), app.sha(), app.size()};
            if (std::optional<std::string> text = store_.kept(version)) {
                texts.emplace(app.appid(), std::move(*text));
            } else {
                wanted.emplace(app.appid(), std::move(version));
            }
        }
    }
    const std::size_t kept = texts.size();
    if (!wanted.empty()) {
        request.clear_apps();
        for (const auto& [app, version] : wanted) {
            auto* entry = request.add_apps();
            entry->set_appid(app);
            entry->set_access_token(token_of[app]);
        }
        request.set_meta_data_only(false);
        for (const auto& part : product_info(client_, request)) {
            for (const auto& app : part.apps()) {
                const auto version = wanted.find(app.appid());
                if (app.buffer().empty() || version == wanted.end()) {
                    continue;
                }
                store_.keep(version->second, app.buffer());
                texts.insert_or_assign(app.appid(), app.buffer());
                wanted.erase(version);
            }
        }
    }
    const std::size_t sent = texts.size() - kept;
    std::vector<AppInfoVersion> left;
    left.reserve(wanted.size());
    for (auto& [app, version] : wanted) {
        left.push_back(std::move(version));
    }
    texts.merge(store_.fetch(left));
    lucent::info("appinfo", "{} apps: {} kept, {} from the CM, {} from the web", app_ids.size(),
                 kept, sent, texts.size() - kept - sent);

    std::map<std::uint32_t, kv::Node> out;
    for (const auto& [app, text] : texts) {
        kv::Node root = kv::parse_text(text);
        if (const kv::Node* info = root.find("appinfo")) {
            out[app] = *info;
        }
    }
    return out;
}

kv::Node ProductInfo::app(std::uint32_t app_id) {
    std::uint32_t ids[] = {app_id};
    std::map<std::uint32_t, kv::Node> found = apps(ids);
    auto it = found.find(app_id);
    if (it == found.end()) {
        throw std::runtime_error("Steam returned no app info for " + std::to_string(app_id));
    }
    return std::move(it->second);
}

std::map<std::uint32_t, kv::Node> ProductInfo::packages(std::span<const PackageRequest> packages) {
    CMsgClientPICSProductInfoRequest request;
    for (const PackageRequest& package : packages) {
        auto* entry = request.add_packages();
        entry->set_packageid(package.package_id);
        entry->set_access_token(package.access_token);
    }
    request.set_meta_data_only(false);
    std::map<std::uint32_t, kv::Node> out;
    for (const auto& part : product_info(client_, request)) {
        for (const auto& package : part.packages()) {
            if (package.missing_token() || package.buffer().size() <= kPackageBufferPrefix) {
                lucent::warn("pics", "package {} came back without info", package.packageid());
                continue;
            }
            std::span<const std::byte> bytes(
                reinterpret_cast<const std::byte*>(package.buffer().data()) + kPackageBufferPrefix,
                package.buffer().size() - kPackageBufferPrefix);
            kv::Node root = kv::parse_binary(bytes);
            if (!root.children.empty()) {
                out[package.packageid()] = std::move(root.children.front());
            }
        }
    }
    return out;
}

} // namespace fumarole::account
