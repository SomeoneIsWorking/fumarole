#include "kv/key_values.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace fumarole::kv {

namespace {

bool equal_folded(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) ==
               std::tolower(static_cast<unsigned char>(y));
    });
}

class TextParser {
  public:
    explicit TextParser(std::string_view text) : text_(text) {
    }

    Node parse_root() {
        Node root;
        parse_children(root, false);
        return root;
    }

  private:
    enum class Token : std::uint8_t { String, Open, Close, End };

    void parse_children(Node& parent, bool nested) {
        while (true) {
            std::string key;
            Token token = next(key);
            if (token == Token::End) {
                if (nested) {
                    throw std::runtime_error("KeyValues text: unterminated block");
                }
                return;
            }
            if (token == Token::Close) {
                if (!nested) {
                    throw std::runtime_error("KeyValues text: unbalanced '}'");
                }
                return;
            }
            if (token != Token::String) {
                throw std::runtime_error("KeyValues text: expected a key");
            }
            Node node;
            node.key = std::move(key);
            std::string value;
            Token after = next(value);
            if (after == Token::Open) {
                parse_children(node, true);
            } else if (after == Token::String) {
                node.value = std::move(value);
            } else {
                throw std::runtime_error("KeyValues text: key without value: " + node.key);
            }
            skip_conditional();
            parent.children.push_back(std::move(node));
        }
    }

    void skip_space_and_comments() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == '\0') {
                ++pos_;
            } else if (text_.substr(pos_, 2) == "//") {
                while (pos_ < text_.size() && text_[pos_] != '\n') {
                    ++pos_;
                }
            } else {
                return;
            }
        }
    }

    void skip_conditional() {
        size_t save = pos_;
        skip_space_and_comments();
        if (pos_ < text_.size() && text_[pos_] == '[') {
            size_t close = text_.find(']', pos_);
            pos_ = close == std::string_view::npos ? text_.size() : close + 1;
            return;
        }
        pos_ = save;
    }

    Token next(std::string& out) {
        skip_space_and_comments();
        if (pos_ >= text_.size()) {
            return Token::End;
        }
        char c = text_[pos_];
        if (c == '{') {
            ++pos_;
            return Token::Open;
        }
        if (c == '}') {
            ++pos_;
            return Token::Close;
        }
        out.clear();
        if (c == '"') {
            ++pos_;
            while (pos_ < text_.size() && text_[pos_] != '"') {
                char ch = text_[pos_++];
                if (ch == '\\' && pos_ < text_.size()) {
                    char esc = text_[pos_++];
                    switch (esc) {
                    case 'n':
                        out.push_back('\n');
                        break;
                    case 't':
                        out.push_back('\t');
                        break;
                    default:
                        out.push_back(esc);
                        break;
                    }
                } else {
                    out.push_back(ch);
                }
            }
            if (pos_ >= text_.size()) {
                throw std::runtime_error("KeyValues text: unterminated string");
            }
            ++pos_;
            return Token::String;
        }
        while (pos_ < text_.size()) {
            char ch = text_[pos_];
            if (std::isspace(static_cast<unsigned char>(ch)) != 0 || ch == '{' || ch == '}' ||
                ch == '"' || ch == '\0') {
                break;
            }
            out.push_back(ch);
            ++pos_;
        }
        return Token::String;
    }

    std::string_view text_;
    size_t pos_ = 0;
};

class BinaryParser {
  public:
    explicit BinaryParser(std::span<const std::byte> bytes) : bytes_(bytes) {
    }

    Node parse_root() {
        Node root;
        parse_children(root);
        return root;
    }

  private:
    enum Type : std::uint8_t {
        Subtree = 0,
        String = 1,
        Int32 = 2,
        Float32 = 3,
        Pointer = 4,
        WideString = 5,
        Color = 6,
        UInt64 = 7,
        End = 8,
        Int64 = 10,
        AlternateEnd = 11,
    };

    void parse_children(Node& parent) {
        while (true) {
            auto type = static_cast<Type>(read_byte());
            if (type == End || type == AlternateEnd) {
                return;
            }
            Node node;
            node.key = read_string();
            switch (type) {
            case Subtree:
                parse_children(node);
                break;
            case String:
                node.value = read_string();
                break;
            case Int32:
            case Pointer:
            case Color:
                node.value = std::to_string(static_cast<std::int32_t>(read<std::uint32_t>()));
                break;
            case Float32: {
                auto bits = read<std::uint32_t>();
                float value = 0;
                std::memcpy(&value, &bits, sizeof value);
                node.value = std::to_string(value);
                break;
            }
            case UInt64:
                node.value = std::to_string(read<std::uint64_t>());
                break;
            case Int64:
                node.value = std::to_string(static_cast<std::int64_t>(read<std::uint64_t>()));
                break;
            default:
                throw std::runtime_error("KeyValues binary: unsupported type " +
                                         std::to_string(static_cast<int>(type)));
            }
            parent.children.push_back(std::move(node));
        }
    }

    std::uint8_t read_byte() {
        need(1);
        return static_cast<std::uint8_t>(bytes_[pos_++]);
    }

    template <class T> T read() {
        need(sizeof(T));
        T value{};
        std::memcpy(&value, bytes_.data() + pos_, sizeof(T));
        pos_ += sizeof(T);
        return value;
    }

    std::string read_string() {
        std::string out;
        while (true) {
            auto c = static_cast<char>(read_byte());
            if (c == '\0') {
                return out;
            }
            out.push_back(c);
        }
    }

    void need(size_t count) const {
        if (pos_ + count > bytes_.size()) {
            throw std::runtime_error("KeyValues binary: truncated");
        }
    }

    std::span<const std::byte> bytes_;
    size_t pos_ = 0;
};

} // namespace

const Node* Node::find(std::string_view child_key) const {
    for (const Node& child : children) {
        if (equal_folded(child.key, child_key)) {
            return &child;
        }
    }
    return nullptr;
}

const Node* Node::path(std::string_view keys) const {
    const Node* node = this;
    while (node != nullptr && !keys.empty()) {
        size_t slash = keys.find('/');
        node = node->find(keys.substr(0, slash));
        keys = slash == std::string_view::npos ? std::string_view() : keys.substr(slash + 1);
    }
    return node;
}

std::string_view Node::text(std::string_view keys) const {
    const Node* node = path(keys);
    return node == nullptr ? std::string_view() : std::string_view(node->value);
}

void Node::add(std::string child_key, std::string child_value) {
    Node& child = children.emplace_back();
    child.key = std::move(child_key);
    child.value = std::move(child_value);
}

Node parse_text(std::string_view text) {
    return TextParser(text).parse_root();
}

Node parse_binary(std::span<const std::byte> bytes) {
    return BinaryParser(bytes).parse_root();
}

namespace {

void write_quoted(std::string& out, std::string_view text) {
    out.push_back('"');
    for (char c : text) {
        switch (c) {
        case '"':
        case '\\':
            out.push_back('\\');
            out.push_back(c);
            break;
        case '\n':
            out += "\\n";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            out.push_back(c);
            break;
        }
    }
    out.push_back('"');
}

void write_children(std::string& out, const Node& parent, size_t depth) {
    for (const Node& node : parent.children) {
        out.append(depth, '\t');
        write_quoted(out, node.key);
        if (node.children.empty()) {
            out += "\t\t";
            write_quoted(out, node.value);
            out.push_back('\n');
            continue;
        }
        out.push_back('\n');
        out.append(depth, '\t');
        out += "{\n";
        write_children(out, node, depth + 1);
        out.append(depth, '\t');
        out += "}\n";
    }
}

} // namespace

std::string write_text(const Node& root) {
    std::string out;
    write_children(out, root, 0);
    return out;
}

} // namespace fumarole::kv
