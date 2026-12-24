#pragma once

#include "account/app_info_store.h"
#include "cm/client.h"
#include "kv/key_values.h"

#include <cstdint>
#include <map>
#include <span>

namespace fumarole::account {

struct PackageRequest {
    std::uint32_t package_id = 0;
    std::uint64_t access_token = 0;
};

// PICS product info: the KeyValues of apps and packages as Steam serves them to this session.
class ProductInfo {
  public:
    explicit ProductInfo(cm::Client& client);

    // App info roots ("appinfo") by app id; app access tokens are requested first. Only versions
    // the store does not hold are asked for, and those Steam names without their text come from its
    // web host. An answer that leaves an app out is an error.
    std::map<std::uint32_t, kv::Node> apps(std::span<const std::uint32_t> app_ids);
    // One app's info root; throws if Steam returns none.
    kv::Node app(std::uint32_t app_id);
    // Package info by package id (`package_infos`).
    std::map<std::uint32_t, kv::Node> packages(std::span<const PackageRequest> packages);

  private:
    cm::Client& client_;
    AppInfoStore store_;
};

} // namespace fumarole::account
