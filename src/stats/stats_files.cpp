#include "stats/stats_files.h"

#include "fs/atomic_file.h"

#include <lucent/log.h>

#include <exception>

namespace fumarole::stats {

namespace {

// The part of binary KeyValues the values file uses.
class ValuesWriter {
  public:
    void open(std::string_view key) {
        entry('\x00', key);
    }
    void close() {
        bytes_.push_back('\x08');
    }
    void number(std::string_view key, std::uint32_t value) {
        entry('\x02', key);
        for (unsigned shift = 0; shift < 32; shift += 8) {
            bytes_.push_back(static_cast<char>((value >> shift) & 0xFFU));
        }
    }
    const std::string& bytes() const {
        return bytes_;
    }

  private:
    void entry(char type, std::string_view key) {
        bytes_.push_back(type);
        bytes_ += key;
        bytes_.push_back('\0');
    }

    std::string bytes_;
};

void keep(const std::filesystem::path& path, std::string_view bytes) {
    try {
        std::filesystem::create_directories(path.parent_path());
        fs::write_file_atomically(path, bytes, fs::kPrivateFile);
    } catch (const std::exception& failure) {
        lucent::warn("stats", "{} not kept: {}", path.string(), failure.what());
    }
}

} // namespace

StatsFiles::StatsFiles(const std::filesystem::path& data_dir, std::uint32_t app_id,
                       std::uint64_t steam_id)
    : schema_(data_dir / "stats" / ("UserGameStatsSchema_" + std::to_string(app_id) + ".bin")),
      values_(data_dir / "stats" /
              ("UserGameStats_" + std::to_string(static_cast<std::uint32_t>(steam_id)) + "_" +
               std::to_string(app_id) + ".bin")) {
}

void StatsFiles::keep_schema(std::string_view schema) const {
    keep(schema_, schema);
}

void StatsFiles::keep_values(const std::vector<KeptStat>& stats) const {
    ValuesWriter out;
    out.open("cache");
    for (const KeptStat& stat : stats) {
        out.open(std::to_string(stat.id));
        out.number("data", stat.value);
        if (!stat.unlocks.empty()) {
            out.open("AchievementTimes");
            for (const KeptUnlock& unlock : stat.unlocks) {
                out.number(std::to_string(unlock.bit), unlock.time);
            }
            out.close();
        }
        out.close();
    }
    out.close();
    out.close();
    keep(values_, out.bytes());
}

} // namespace fumarole::stats
