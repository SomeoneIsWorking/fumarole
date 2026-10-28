#include "content/verifier.h"

#include "crypto/sha1.h"
#include "fs/relative_path.h"

#include <chrono>
#include <stdexcept>

namespace fumarole::content {

VerifyReport Verifier::verify(const InstallRecord& record) const {
    namespace stdfs = std::filesystem;
    VerifyReport report;
    auto start = std::chrono::steady_clock::now();
    for (const InstalledDepot& depot : record.depots) {
        std::optional<Manifest> manifest = store_.load_manifest(depot.depot_id, depot.manifest_id);
        if (!manifest) {
            throw std::runtime_error("manifest " + std::to_string(depot.manifest_id) +
                                     " of depot " + std::to_string(depot.depot_id) +
                                     " is not saved; reinstall the app");
        }
        for (const FileMapping& file : manifest->files()) {
            stdfs::path relative = fs::relative_path(file.filename());
            stdfs::path path = record.path / relative;
            stdfs::file_status status = stdfs::symlink_status(path);
            if ((file.flags() & kFileFlagDirectory) != 0) {
                if (!stdfs::is_directory(status)) {
                    report.missing.push_back(relative.string());
                }
                continue;
            }
            if ((file.flags() & kFileFlagSymlink) != 0) {
                if (!stdfs::is_symlink(status)) {
                    report.missing.push_back(relative.string());
                }
                continue;
            }
            ++report.files;
            if (!stdfs::is_regular_file(status)) {
                report.missing.push_back(relative.string());
                continue;
            }
            report.bytes += file.size();
            // An empty file has nothing to hash.
            bool matches = stdfs::file_size(path) == file.size() &&
                           (file.size() == 0 || crypto::sha1_file(path) == file.sha_content());
            if (!matches) {
                report.wrong.push_back(relative.string());
            }
        }
    }
    report.seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return report;
}

} // namespace fumarole::content
