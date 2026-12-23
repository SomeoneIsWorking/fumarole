#include "workshop/item_store.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "kv/key_values.h"

#include <stdexcept>
#include <string_view>

namespace fumarole::workshop {

ItemState StoredItem::state() const {
    if (content == 0) {
        return ItemState::NoContent;
    }
    if (installed_content == 0) {
        return ItemState::Missing;
    }
    return installed_content == content ? ItemState::Installed : ItemState::Outdated;
}

bool is_single_file(const PublishedFileDetails& details) {
    return !details.file_url().empty();
}

StoredItem stored_item(const PublishedFileDetails& details, const StoredItem* previous) {
    StoredItem item = previous != nullptr ? *previous : StoredItem{};
    item.id = details.publishedfileid();
    item.title = details.title();
    item.subscribed = details.time_subscribed();
    item.content = details.hcontent_file();
    if (previous == nullptr || previous->installed_content == 0) {
        item.single_file = is_single_file(details);
    }
    return item;
}

ItemStore::ItemStore(const std::filesystem::path& data_dir, std::uint32_t app_id)
    : dir_(data_dir / "workshop" / std::to_string(app_id)) {
}

std::filesystem::path ItemStore::item_dir(std::uint64_t item) const {
    return dir_ / "content" / std::to_string(item);
}

std::filesystem::path ItemStore::item_path(const StoredItem& item) const {
    // Steam's own name for a single uploaded file.
    return item.single_file
               ? item_dir(item.id) / (std::to_string(item.installed_content) + "_legacy.bin")
               : item_dir(item.id);
}

std::vector<StoredItem> ItemStore::load() const {
    const std::filesystem::path path = dir_ / "items.vdf";
    if (!std::filesystem::exists(path)) {
        return {};
    }
    const kv::Node root = kv::parse_text(fs::read_file(path));
    const kv::Node* items = root.find("items");
    if (items == nullptr) {
        throw std::runtime_error(path.string() + " is not a record of Workshop items");
    }
    std::vector<StoredItem> out;
    for (const kv::Node& node : items->children) {
        StoredItem item;
        item.id = kv::number_of<std::uint64_t>(node.key);
        item.title = node.text("title");
        item.subscribed = kv::number_of<std::uint32_t>(node.text("subscribed"));
        item.content = kv::number_of<std::uint64_t>(node.text("content"));
        item.installed_content = kv::number_of<std::uint64_t>(node.text("installed"));
        item.size = kv::number_of<std::uint64_t>(node.text("size"));
        item.updated = kv::number_of<std::uint32_t>(node.text("updated"));
        item.single_file = node.text("single_file") == "1";
        item.disabled = node.text("disabled") == "1";
        out.push_back(std::move(item));
    }
    return out;
}

void ItemStore::save(const std::vector<StoredItem>& items) const {
    kv::Node list;
    list.key = "items";
    for (const StoredItem& item : items) {
        kv::Node node;
        node.key = std::to_string(item.id);
        node.add("title", item.title);
        node.add("subscribed", std::to_string(item.subscribed));
        node.add("content", std::to_string(item.content));
        node.add("installed", std::to_string(item.installed_content));
        node.add("size", std::to_string(item.size));
        node.add("updated", std::to_string(item.updated));
        node.add("single_file", item.single_file ? "1" : "0");
        node.add("disabled", item.disabled ? "1" : "0");
        list.children.push_back(std::move(node));
    }
    kv::Node root;
    root.children.push_back(std::move(list));
    std::filesystem::create_directories(dir_);
    fs::write_file_atomically(dir_ / "items.vdf", kv::write_text(root), fs::kSharedFile);
}

} // namespace fumarole::workshop
