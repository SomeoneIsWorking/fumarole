#include "content/verifier.h"

#include <openssl/evp.h>

#include <chrono>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr std::size_t kSha1Size = 20;
constexpr std::size_t kReadBuffer = std::size_t{1} << 20U;

struct DigestFree {
    void operator()(EVP_MD_CTX* context) const {
        EVP_MD_CTX_free(context);
    }
};

std::string sha1_file(const std::filesystem::path& path, std::vector<char>& buffer) {
    std::ifstream in(path, std::ios::binary);
    std::unique_ptr<EVP_MD_CTX, DigestFree> context(EVP_MD_CTX_new());
    if (!in || !context || EVP_DigestInit_ex(context.get(), EVP_sha1(), nullptr) != 1) {
        throw std::runtime_error("cannot hash " + path.string());
    }
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        if (in.gcount() > 0 &&
            EVP_DigestUpdate(context.get(), buffer.data(), static_cast<size_t>(in.gcount())) != 1) {
            throw std::runtime_error("cannot hash " + path.string());
        }
    }
    if (!in.eof()) {
        throw std::runtime_error("cannot read " + path.string());
    }
    std::string digest(kSha1Size, '\0');
    unsigned length = 0;
    if (EVP_DigestFinal_ex(context.get(), reinterpret_cast<unsigned char*>(digest.data()),
                           &length) != 1 ||
        length != kSha1Size) {
        throw std::runtime_error("cannot hash " + path.string());
    }
    return digest;
}

} // namespace

VerifyReport Verifier::verify(const InstallRecord& record) const {
    namespace stdfs = std::filesystem;
    VerifyReport report;
    auto start = std::chrono::steady_clock::now();
    std::vector<char> buffer(kReadBuffer);
    for (const InstalledDepot& depot : record.depots) {
        std::optional<Manifest> manifest = store_.load_manifest(depot.depot_id, depot.manifest_id);
        if (!manifest) {
            throw std::runtime_error("manifest " + std::to_string(depot.manifest_id) +
                                     " of depot " + std::to_string(depot.depot_id) +
                                     " is not saved; reinstall the app");
        }
        for (const FileMapping& file : manifest->files()) {
            stdfs::path relative = Manifest::relative_path(file.filename());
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
                           (file.size() == 0 || sha1_file(path, buffer) == file.sha_content());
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
