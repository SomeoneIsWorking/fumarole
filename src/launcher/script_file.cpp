#include "launcher/script_file.h"

#include "launch/launcher_contract.h"
#include "launcher/report.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fumarole::launcher {

namespace {

bool equal_ascii_ci(std::wstring_view one, std::wstring_view other) {
    return CompareStringOrdinal(one.data(), static_cast<int>(one.size()), other.data(),
                                static_cast<int>(other.size()), TRUE) == CSTR_EQUAL;
}

} // namespace

std::optional<std::vector<ScriptFile>> script_files(const std::wstring& spec) {
    std::vector<std::wstring> fields;
    for (size_t start = 0;;) {
        const size_t end = spec.find(launch::kInstallScriptsSeparator, start);
        fields.push_back(spec.substr(start, end - start));
        if (end == std::wstring::npos) {
            break;
        }
        start = end + 1;
    }
    if (fields.size() % 2 != 0) {
        note(L"malformed install scripts list");
        return std::nullopt;
    }
    std::vector<ScriptFile> files;
    for (size_t i = 0; i < fields.size(); i += 2) {
        files.push_back({std::move(fields[i]), std::move(fields[i + 1])});
    }
    return files;
}

std::optional<std::string> script_text(const std::wstring& path) {
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        report(L"cannot read " + path);
        return std::nullopt;
    }
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::wstring widen(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int size =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::wstring replace_all(std::wstring text, std::wstring_view token, const std::wstring& value) {
    for (size_t at = text.find(token); at != std::wstring::npos;
         at = text.find(token, at + value.size())) {
        text.replace(at, token.size(), value);
    }
    return text;
}

std::optional<RegistryKey> parse_key(const std::wstring& text) {
    const size_t slash = text.find(L'\\');
    if (slash == std::wstring::npos) {
        return std::nullopt;
    }
    const std::wstring_view root(text.data(), slash);
    if (equal_ascii_ci(root, L"HKEY_LOCAL_MACHINE")) {
        return RegistryKey{HKEY_LOCAL_MACHINE, text.substr(slash + 1)};
    }
    if (equal_ascii_ci(root, L"HKEY_CURRENT_USER")) {
        return RegistryKey{HKEY_CURRENT_USER, text.substr(slash + 1)};
    }
    return std::nullopt;
}

} // namespace fumarole::launcher
