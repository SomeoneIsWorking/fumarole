#include "content/manifest_fetch.h"

#include <lucent/zip.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::content {

Manifest fetch_manifest(ContentService& service, ServerPool& servers, const DepotChoice& depot,
                        const DepotKey& key) {
    std::uint64_t code = service.manifest_request_code(depot);
    CdnClient cdn(servers);
    std::string zipped = cdn.manifest(depot.depot_id, depot.manifest_id, code);
    std::vector<std::uint8_t> bytes;
    std::string error;
    if (!lucent::zip::read_single_entry(
            std::span(reinterpret_cast<const std::uint8_t*>(zipped.data()), zipped.size()), bytes,
            error)) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": manifest archive: " + error);
    }
    Manifest manifest = Manifest::parse(bytes);
    if (manifest.depot_id() != depot.depot_id || manifest.manifest_id() != depot.manifest_id) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": the content server sent a different manifest");
    }
    manifest.decrypt_names(key);
    return manifest;
}

} // namespace fumarole::content
