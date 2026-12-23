#pragma once

#include <charconv>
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
    // Appends a leaf.
    void add(std::string child_key, std::string child_value);
};

// The decimal number `text` starts with, else 0.
template <class Number> Number number_of(std::string_view text) {
    Number value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

// Text KeyValues ("VDF"): quoted or bare tokens, // comments, [$PLATFORM] conditionals ignored.
Node parse_text(std::string_view text);

// Text KeyValues for `root`'s children, tab-indented; a node with children is a block.
std::string write_text(const Node& root);

// Binary KeyValues as carried in PICS package buffers.
Node parse_binary(std::span<const std::byte> bytes);

} // namespace fumarole::kv
