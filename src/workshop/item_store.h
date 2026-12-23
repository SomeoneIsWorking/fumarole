#pragma once

#include <steammessages_publishedfile.steamclient.pb.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::workshop {

enum class ItemState : std::uint8_t {
    // Nothing of its own to download (a collection).
    NoContent,
    // Not downloaded, or its download did not finish.
    Missing,
    // Downloaded, and Steam has a newer version.
    Outdated,
    Installed,
};

// One subscribed item as recorded on this device.
struct StoredItem {
    std::uint64_t id = 0;
    std::string title;
    std::uint32_t subscribed = 0;
    // Steam's version of the item: the depot manifest, or for a single uploaded file its handle.
    std::uint64_t content = 0;
    // The version in the item's folder, whole; 0 when there is none.
    std::uint64_t installed_content = 0;
    // Bytes and update time (Unix seconds) of the installed version.
    std::uint64_t size = 0;
    std::uint32_t updated = 0;
    // The item is one uploaded file rather than a depot's folder ("legacy" in Steamworks).
    bool single_file = false;
    // Switched off on this device: still subscribed and kept up to date, but games are not told of
    // it.
    bool disabled = false;

    ItemState state() const;
};

// Whether Steam keeps the item as one uploaded file.
bool is_single_file(const PublishedFileDetails& details);
// The item as subscribed, with what `previous` has on disk.
StoredItem stored_item(const PublishedFileDetails& details, const StoredItem* previous);

// One app's Workshop items under fumarole's data directory: `workshop/<appid>/items.vdf`, the
// subscribed items, and each item's files in `workshop/<appid>/content/<item>/`.
class ItemStore {
  public:
    ItemStore(const std::filesystem::path& data_dir, std::uint32_t app_id);

    std::vector<StoredItem> load() const;
    void save(const std::vector<StoredItem>& items) const;

    const std::filesystem::path& dir() const {
        return dir_;
    }
    std::filesystem::path item_dir(std::uint64_t item) const;
    // What Steamworks gives a game as the item's place: its folder, or its one file.
    std::filesystem::path item_path(const StoredItem& item) const;

  private:
    std::filesystem::path dir_;
};

} // namespace fumarole::workshop
