#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::program_maker {

// The registry's word on where Steam is, pointed at this program's folder while the object lives:
// Steam's module looks at the folder named there, and refuses the prefix when it is not the
// running client's. The library writes beside it; all of it but `InstallPath` is put back
// afterwards.
class SteamFolderKeys {
  public:
    SteamFolderKeys(const std::wstring& folder, std::uint32_t app_id);
    ~SteamFolderKeys();
    SteamFolderKeys(const SteamFolderKeys&) = delete;
    SteamFolderKeys& operator=(const SteamFolderKeys&) = delete;

  private:
    struct Value {
        std::wstring name;
        DWORD type = 0;
        std::vector<BYTE> data;
    };
    struct Key {
        HKEY root = nullptr;
        std::wstring path;
        bool existed = false;
        std::vector<Value> values;
    };

    void put_all_back() const;
    static Key read(HKEY root, const std::wstring& path);
    static void put_back(const Key& key);

    std::vector<Key> keys_;
    Key active_process_;
};

} // namespace fumarole::program_maker
