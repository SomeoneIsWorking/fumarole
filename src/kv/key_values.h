#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::kv {

// One Valve KeyValues node; leaves hold a value, subtrees hold children.
class Node {
  public:
    std::string key;
    std::string value;
    std::vector<Node> children;

    // First child with this key (case-insensitive, as Valve compares keys), or nullptr.
    const Node* find(std::string_view child_key) const;
    // Walks a '/'-separated path of child keys.
    const Node* path(std::string_view keys) const;
    std::string_view text(std::string_view keys) const;
};

// Text KeyValues ("VDF"): quoted or bare tokens, // comments, [$PLATFORM] conditionals ignored.
Node parse_text(std::string_view text);

// Text KeyValues for `root`'s children, tab-indented; a node with children is a block.
std::string write_text(const Node& root);

// Binary KeyValues as carried in PICS package buffers.
Node parse_binary(std::span<const std::byte> bytes);

} // namespace fumarole::kv
