#include "launcher/script_registry.h"

#include "launcher/registry_string.h"
#include "launcher/report.h"
#include "launcher/script_file.h"

#include <cstdint>
#include <cwctype>
#include <string_view>

namespace fumarole::launcher {

namespace {

// One value per script written: its path, and the state it was written in.
constexpr const wchar_t* kWrittenKey = L"Software\\fumarole\\InstallScripts";
constexpr std::wstring_view kCdKeyToken = L"%CDKEY%";
constexpr std::string_view kDefaultLanguage = "english";

enum class Existing : std::uint8_t { Replace, Keep };

struct Context {
    const ScriptFile& script;
    std::string language;
};

std::wstring expand(std::wstring text, const std::wstring& install_dir) {
    text = replace_all(std::move(text), kInstallDirToken, install_dir);
    text = replace_all(std::move(text), L"%ROOTDRIVE%", install_dir.substr(0, 1));
    const DWORD size = ExpandEnvironmentStringsW(text.c_str(), nullptr, 0);
    std::wstring out(size, L'\0');
    const DWORD written = ExpandEnvironmentStringsW(text.c_str(), out.data(), size);
    if (written == 0 || written > size) {
        return text;
    }
    out.resize(written - 1);
    return out;
}

bool present(const RegistryKey& key, const wchar_t* name) {
    return RegGetValueW(key.root, key.path.c_str(), name, RRF_RT_ANY, nullptr, nullptr, nullptr) ==
           ERROR_SUCCESS;
}

void write_value(const RegistryKey& key, const kv::Node& value, bool number, Existing existing,
                 const Context& context) {
    const std::wstring name = widen(value.key);
    const wchar_t* const stored = name == L"(Default)" ? nullptr : name.c_str();
    const std::wstring raw = widen(value.value);
    if (raw.find(kCdKeyToken) != std::wstring::npos) {
        note(L"install script " + context.script.path + L": " + name +
             L" left out, it needs the game's CD key");
        return;
    }
    if (existing == Existing::Keep && present(key, stored)) {
        return;
    }
    const std::wstring text = expand(raw, context.script.install_dir);
    LSTATUS status = ERROR_SUCCESS;
    if (number) {
        // "-1" is a value scripts use; a DWORD keeps its bits.
        const auto wide = static_cast<DWORD>(kv::number_of<std::int64_t>(value.value));
        status = RegSetKeyValueW(key.root, key.path.c_str(), stored, REG_DWORD, &wide, sizeof wide);
    } else {
        status = write_registry_string(key.root, key.path.c_str(), stored, text);
    }
    if (status != ERROR_SUCCESS) {
        SetLastError(static_cast<DWORD>(status));
        report(L"cannot write " + key.path + L"\\" + name);
    }
}

// The values under a "string" or "dword" block; a block inside it holds one language's values.
void write_values(const RegistryKey& key, const kv::Node& block, bool number, Existing existing,
                  const Context& context) {
    const kv::Node* spoken = block.find(context.language);
    if (spoken == nullptr || spoken->children.empty()) {
        spoken = block.find(kDefaultLanguage);
    }
    for (const kv::Node& value : block.children) {
        if (value.children.empty()) {
            write_value(key, value, number, existing, context);
        } else if (&value == spoken) {
            for (const kv::Node& own : value.children) {
                write_value(key, own, number, existing, context);
            }
        }
    }
}

void write_section(const kv::Node* section, Existing existing, const Context& context) {
    if (section == nullptr) {
        return;
    }
    for (const kv::Node& entry : section->children) {
        const std::optional<RegistryKey> key = parse_key(widen(entry.key));
        if (!key) {
            note(L"install script " + context.script.path + L": no such registry key " +
                 widen(entry.key));
            continue;
        }
        if (const kv::Node* strings = entry.find("string")) {
            write_values(*key, *strings, false, existing, context);
        }
        if (const kv::Node* numbers = entry.find("dword")) {
            write_values(*key, *numbers, true, existing, context);
        }
    }
}

// What a script's `Registry` was written for: its folder, the language and its text (FNV-1a).
std::wstring state_of(const Context& context, std::string_view text) {
    std::uint64_t hash = 0xcbf29ce484222325U;
    for (const char byte : text) {
        hash = (hash ^ static_cast<unsigned char>(byte)) * 0x100000001b3U;
    }
    return context.script.install_dir + L"|" + widen(context.language) + L"|" +
           std::to_wstring(hash);
}

} // namespace

void write_script_registry(const std::wstring& spec, const std::wstring& language) {
    std::string spoken;
    for (const wchar_t letter : language) {
        spoken += static_cast<char>(std::towlower(letter));
    }
    const std::optional<std::vector<ScriptFile>> scripts = script_files(spec);
    if (!scripts) {
        return;
    }
    for (const ScriptFile& script : *scripts) {
        const std::optional<std::string> text = script_text(script.path);
        if (!text) {
            continue;
        }
        const Context context{script, spoken};
        const kv::Node root = kv::parse_text(*text);
        const std::wstring state = state_of(context, *text);
        if (read_registry_string(HKEY_CURRENT_USER, kWrittenKey, script.path.c_str()) != state) {
            write_section(root.path("installscript/Registry"), Existing::Replace, context);
            write_registry_string(HKEY_CURRENT_USER, kWrittenKey, script.path.c_str(), state);
        }
        write_section(root.path("installscript/Registry If Not Present"), Existing::Keep, context);
    }
}

} // namespace fumarole::launcher
