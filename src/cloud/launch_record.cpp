#include "cloud/launch_record.h"

#include "fs/atomic_file.h"
#include "kv/key_values.h"

#include <charconv>
#include <fstream>
#include <iterator>
#include <string>

namespace fumarole::cloud {

void LaunchRecord::save(std::uint64_t client_instance_id) const {
    kv::Node id;
    id.key = "client_instance_id";
    id.value = std::to_string(client_instance_id);
    kv::Node launch;
    launch.key = "launch";
    launch.children.push_back(std::move(id));
    kv::Node root;
    root.children.push_back(std::move(launch));
    std::filesystem::create_directories(path_.parent_path());
    fs::write_file_atomically(path_, kv::write_text(root), fs::kPrivateFile);
}

std::optional<std::uint64_t> LaunchRecord::load() const {
    std::ifstream in(path_, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    kv::Node root = kv::parse_text(text);
    std::string_view value = root.text("launch/client_instance_id");
    std::uint64_t id = 0;
    auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), id);
    if (ec != std::errc() || id == 0) {
        return std::nullopt;
    }
    return id;
}

void LaunchRecord::clear() const {
    std::filesystem::remove(path_);
}

} // namespace fumarole::cloud
