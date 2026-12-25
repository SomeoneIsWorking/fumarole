#include "launch/wine_build.h"

#include "fs/read_file.h"

#include <algorithm>
#include <string_view>
#include <system_error>

namespace fumarole::launch {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kMono = "wine-mono";
// How Windows code in Wine names a host path.
constexpr std::string_view kHostPath = "\\\\?\\unix";

// The build's folder as `wine` is given, and where a link leads.
std::vector<fs::path> build_folders(const fs::path& wine) {
    std::error_code error;
    std::vector<fs::path> folders{wine.parent_path().parent_path()};
    const fs::path real = fs::canonical(wine, error);
    if (!error && real != wine) {
        folders.push_back(real.parent_path().parent_path());
    }
    return folders;
}

// The UTF-16 strings of a program's data that begin with `start`, up to their end or the first
// character beyond ASCII.
std::vector<std::string> wide_strings(const std::string& data, std::string_view start) {
    std::string wide;
    for (const char letter : start) {
        wide += letter;
        wide += '\0';
    }
    std::vector<std::string> found;
    for (std::size_t at = data.find(wide); at != std::string::npos; at = data.find(wide, at + 1)) {
        std::string text;
        for (std::size_t i = at; i + 1 < data.size() && data[i] > 0 && data[i + 1] == 0; i += 2) {
            text += data[i];
        }
        found.push_back(std::move(text));
    }
    return found;
}

bool holds_mono(const fs::path& folder, const std::vector<std::string>& names) {
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder, error)) {
        const std::string file = entry.path().filename().string();
        const bool wanted =
            names.empty() ? file.starts_with(kMono)
                          : std::ranges::any_of(names, [&file](const std::string& name) {
                                return file == name ||
                                       (file.starts_with(name + "-") && file.ends_with(".msi"));
                            });
        if (wanted && entry.exists(error)) {
            return true;
        }
    }
    return false;
}

} // namespace

fs::path builtin_file(const fs::path& wine, const std::string& processor, const std::string& name) {
    std::error_code error;
    for (const fs::path& build : build_folders(wine)) {
        // The last two are Fedora's.
        for (const char* lib : {"lib", "lib64", "lib64/wine-wow64", "lib/wine-wow64"}) {
            fs::path file = build / lib / "wine" / (processor + "-windows") / name;
            if (fs::is_regular_file(file, error)) {
                return file;
            }
        }
    }
    return {};
}

bool finds_mono(const fs::path& wine, const fs::path& cache) {
    std::vector<fs::path> folders{cache};
    for (const fs::path& build : build_folders(wine)) {
        folders.push_back(build / "share" / "wine" / "mono");
    }
    std::vector<std::string> names;
    for (const char* processor : {"aarch64", "x86_64", "i386"}) {
        const fs::path mscoree = builtin_file(wine, processor, "mscoree.dll");
        if (mscoree.empty()) {
            continue;
        }
        const std::string data = ::fumarole::fs::read_file(mscoree);
        for (const std::string& name : wide_strings(data, "\\" + std::string(kMono))) {
            names.push_back(name.substr(1));
        }
        for (const std::string& path : wide_strings(data, std::string(kHostPath) + "/")) {
            folders.emplace_back(path.substr(kHostPath.size()));
        }
        break;
    }
    if (names.empty()) {
        folders.insert(folders.end(), {"/usr/share/wine/mono", "/opt/wine/mono"});
    }
    return std::ranges::any_of(folders, [&names](const fs::path& folder) {
        return holds_mono(folder, names);
    });
}

} // namespace fumarole::launch
