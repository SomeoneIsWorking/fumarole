#include "account/pics_answer.h"

#include <lucent/log.h>

#include <algorithm>
#include <cstddef>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace fumarole::account {

namespace {

// Package buffers carry a 4-byte change number before the binary KeyValues.
constexpr std::size_t kPackageBufferPrefix = 4;

void check_all_answered(const char* what, const std::set<std::uint32_t>& answered,
                        std::span<const std::uint32_t> asked) {
    const auto missing = std::ranges::count_if(asked, [&](std::uint32_t id) {
        return !answered.contains(id);
    });
    if (missing != 0) {
        throw std::runtime_error("Steam's answer left out " + std::to_string(missing) + " of " +
                                 std::to_string(asked.size()) + " " + what + "; try again later");
    }
}

} // namespace

void check_names_apps(const PicsAnswer& answer, std::span<const std::uint32_t> asked) {
    std::set<std::uint32_t> answered;
    for (const auto& part : answer) {
        answered.insert(part.unknown_appids().begin(), part.unknown_appids().end());
        for (const auto& app : part.apps()) {
            answered.insert(app.appid());
        }
    }
    check_all_answered("apps", answered, asked);
}

std::map<std::uint32_t, kv::Node> package_infos(const PicsAnswer& answer,
                                                std::span<const std::uint32_t> asked) {
    std::map<std::uint32_t, kv::Node> infos;
    std::set<std::uint32_t> answered;
    for (const auto& part : answer) {
        answered.insert(part.unknown_packageids().begin(), part.unknown_packageids().end());
        for (const auto& package : part.packages()) {
            if (package.missing_token()) {
                lucent::warn("pics", "Steam denies the info of package {}", package.packageid());
                answered.insert(package.packageid());
                continue;
            }
            if (package.buffer().size() <= kPackageBufferPrefix) {
                continue;
            }
            const std::span<const std::byte> bytes(
                reinterpret_cast<const std::byte*>(package.buffer().data()) + kPackageBufferPrefix,
                package.buffer().size() - kPackageBufferPrefix);
            answered.insert(package.packageid());
            kv::Node root = kv::parse_binary(bytes);
            if (!root.children.empty()) {
                infos[package.packageid()] = std::move(root.children.front());
            }
        }
    }
    check_all_answered("packages", answered, asked);
    return infos;
}

} // namespace fumarole::account
