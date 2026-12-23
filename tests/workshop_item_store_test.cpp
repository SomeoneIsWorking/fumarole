// A Workshop item's record: its state as Steam's version moves on, its place, and what is read
// back from disk; a launch does not wait behind a sync.
#include "workshop/item_store.h"

#include "fs/file_lock.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <mutex>

namespace fumarole::workshop {

namespace {

constexpr std::uint64_t kItem = 9000000001;
constexpr std::uint64_t kOldManifest = 8000000000000000001;
constexpr std::uint64_t kNewManifest = 8000000000000000002;

PublishedFileDetails details(std::uint64_t content) {
    PublishedFileDetails item;
    item.set_publishedfileid(kItem);
    item.set_title("A \"quoted\"\nmod");
    item.set_hcontent_file(content);
    item.set_time_subscribed(1700000000);
    return item;
}

class Checks {
  public:
    void expect(bool holds, const char* what) {
        if (!holds) {
            std::fprintf(stderr, "failed: %s\n", what);
            ++failed_;
        }
    }
    int status() const {
        return failed_ == 0 ? 0 : 1;
    }

  private:
    int failed_ = 0;
};

int run(const std::filesystem::path& dir) {
    Checks checks;
    std::filesystem::remove_all(dir);
    const ItemStore store(dir, 480);
    checks.expect(store.load().empty(), "no record is no items");

    StoredItem item = stored_item(details(kOldManifest), nullptr);
    checks.expect(item.state() == ItemState::Missing, "a new subscription is missing");
    item.installed_content = item.content;
    item.size = 12;
    checks.expect(item.state() == ItemState::Installed, "downloaded is installed");
    checks.expect(store.item_path(item) == store.item_dir(kItem), "a depot item is its folder");

    store.save({item});
    const std::vector<StoredItem> read = store.load();
    checks.expect(read.size() == 1 && read[0].id == kItem && read[0].title == item.title &&
                      read[0].installed_content == kOldManifest && read[0].size == 12 &&
                      read[0].subscribed == 1700000000,
                  "a record reads back as written");

    item.disabled = true;
    store.save({item});
    checks.expect(store.load()[0].disabled && stored_item(details(kNewManifest), &item).disabled,
                  "an item switched off stays so through the record and a newer version");
    item.disabled = false;

    const StoredItem updated = stored_item(details(kNewManifest), &item);
    checks.expect(updated.state() == ItemState::Outdated, "a newer version is outdated");
    checks.expect(updated.installed_content == kOldManifest, "and the old one is still here");

    PublishedFileDetails file = details(kOldManifest);
    file.set_file_url("https://example.invalid/file");
    StoredItem single = stored_item(file, nullptr);
    single.installed_content = single.content;
    checks.expect(store.item_path(single).filename() ==
                      std::to_string(kOldManifest) + "_legacy.bin",
                  "a single file is its own place");

    checks.expect(stored_item(details(0), nullptr).state() == ItemState::NoContent,
                  "a collection has nothing to download");
    {
        const fs::FileLock sync(dir / "sync.lock");
        checks.expect(!fs::FileLock(dir / "sync.lock", std::try_to_lock).held(),
                      "a lock another holds is not waited for");
    }
    checks.expect(fs::FileLock(dir / "sync.lock", std::try_to_lock).held(), "a free lock is taken");
    return checks.status();
}

} // namespace

} // namespace fumarole::workshop

int main(int argc, char** argv) {
    try {
        return argc == 2 ? fumarole::workshop::run(argv[1]) : 2;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s\n", failure.what());
        return 1;
    }
}
