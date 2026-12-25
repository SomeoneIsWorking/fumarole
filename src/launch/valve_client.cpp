#include "launch/valve_client.h"

#include "fs/atomic_file.h"
#include "net/gunzip.h"
#include "net/http_client.h"

#include <lucent/content.h>
#include <lucent/log.h>

#include <array>
#include <chrono>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fumarole::launch {

namespace {

// Version 1797911173 (file version 11.36.18.21) of `steam_client_win64`, Valve's update manifest,
// and its `bins_win64` package. A package stays on the server for about two years. The library
// and the service must be of one version: their calls do not match otherwise.
constexpr const char* kPackage = "https://client-update.steamstatic.com/"
                                 "bins_win64.zip.ce2fc7b3b3d461621668b4de36bf9ba59ffdd956";
constexpr std::array<ValveFile, 7> kFiles = {{
    {"steamclient.dll", 38730902, 9254791, 23238808,
     "60af67757a081fd4d63d62f17640abe9c50dca307580768f442df75ce4f12fc8"},
    {"tier0_s.dll", 66490420, 182449, 371864,
     "add598044b18e6c8239224587db4c4661cac4f481f696a07e7d3a233e9fbedb8"},
    {"vstdlib_s.dll", 72310220, 209730, 415384,
     "48c27e8f5585892c3d2a99a96cc2eb56f8b8a50ff83ddf602881b4868e5a4c24"},
    {"bin/SteamService.dll", 11682517, 2330819, 4972696,
     "823f54585357554321bf5308d02b3413f68c9488b8fb6c4a5e6f542d26394e34"},
    {"bin/SteamService.exe", 14013386, 1865008, 4133528,
     "ae38323212ba33ff00bda90794643d924ac068688246d369345545dacf1277f8"},
    {"bin/service_current_versions.vdf", 34455025, 383, 808,
     "c8a22346b6c398aa0b7cf0675739d84892594869001399dfac48cd67b92ffda5"},
    {"bin/service_minimum_versions.vdf", 34455470, 371, 727,
     "a75ecb06d45017d2289ec27dac9f418c6ef82a9352e012670a0c67161c25c52c"},
}};
constexpr auto kTimeout = std::chrono::seconds(300);
constexpr long kPartialContent = 206;

std::string fetch_range(std::uint64_t offset, std::uint64_t size) {
    net::HttpClient http;
    const net::HttpResponse response = http.get(
        kPackage, kTimeout,
        {{"Range", "bytes=" + std::to_string(offset) + "-" + std::to_string(offset + size - 1)}});
    if (response.status != kPartialContent) {
        throw std::runtime_error("Valve's server answered " + std::to_string(response.status) +
                                 " for the Steam client's files");
    }
    return response.body;
}

} // namespace

ValveClient::ValveClient(std::filesystem::path dir)
    : ValveClient(std::move(dir), kFiles, fetch_range) {
}

ValveClient::ValveClient(std::filesystem::path dir, std::span<const ValveFile> files,
                         FetchRange fetch)
    : dir_(std::move(dir)), files_(files), fetch_(std::move(fetch)) {
}

bool ValveClient::holds(const ValveFile& file) const {
    const std::filesystem::path path = dir_ / file.name;
    std::error_code missing;
    if (std::filesystem::file_size(path, missing) != file.size || missing) {
        return false;
    }
    std::string error;
    const std::optional<lucent::content::Sha256> digest = lucent::content::sha256_file(path, error);
    return digest && lucent::content::sha256_hex(*digest) == file.sha256;
}

std::uint64_t ValveClient::missing_bytes() const {
    std::uint64_t bytes = 0;
    for (const ValveFile& file : files_) {
        bytes += holds(file) ? 0 : file.packed;
    }
    return bytes;
}

void ValveClient::fetch(const Progress& progress) const {
    std::vector<const ValveFile*> missing;
    std::uint64_t total = 0;
    for (const ValveFile& file : files_) {
        if (!holds(file)) {
            missing.push_back(&file);
            total += file.packed;
        }
    }
    std::uint64_t done = 0;
    for (const ValveFile* file : missing) {
        const std::string bytes = net::inflate_raw(fetch_(file->offset, file->packed), file->size);
        if (lucent::content::sha256_hex(lucent::content::sha256(
                std::as_bytes(std::span(bytes.data(), bytes.size())))) != file->sha256) {
            throw std::runtime_error(std::string(file->name) +
                                     " from Valve's server is not the file expected");
        }
        const std::filesystem::path path = dir_ / file->name;
        std::filesystem::create_directories(path.parent_path());
        fs::write_file_atomically(path, bytes, fs::kSharedFile);
        done += file->packed;
        lucent::info("launch", "fetched Valve's {} ({} bytes)", file->name, file->size);
        progress(done, total);
    }
}

void ValveClient::copy_to(const std::filesystem::path& folder) const {
    for (const ValveFile& file : files_) {
        std::filesystem::create_directories((folder / file.name).parent_path());
        std::filesystem::copy_file(dir_ / file.name, folder / file.name);
    }
}

} // namespace fumarole::launch
