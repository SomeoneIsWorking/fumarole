#include "launcher/registry_string.h"

namespace fumarole::launcher {

std::optional<std::wstring> read_registry_string(HKEY root, const wchar_t* key,
                                                 const wchar_t* name) {
    DWORD size = 0;
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ, nullptr, value.data(), &size) !=
        ERROR_SUCCESS) {
        return std::nullopt;
    }
    value.resize(value.find(L'\0'));
    return value;
}

LSTATUS write_registry_string(HKEY root, const wchar_t* key, const wchar_t* name,
                              const std::wstring& value) {
    const DWORD bytes = static_cast<DWORD>(value.size() + 1) * DWORD{sizeof(wchar_t)};
    return RegSetKeyValueW(root, key, name, REG_SZ, value.c_str(), bytes);
}

} // namespace fumarole::launcher
