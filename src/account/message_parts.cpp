#include "account/message_parts.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>

namespace fumarole::account {

namespace {

using Kind = MessagePart::Kind;

// Past this many the rest of a message is words.
constexpr std::size_t kMostParts = 200;

constexpr std::array<std::string_view, 12> kStyles = {
    "b", "i", "u", "strike", "spoiler", "code", "pre", "quote", "noparse", "h1", "h2", "h3"};
constexpr std::array<std::string_view, 4> kPictureHosts = {
    ".steamusercontent.com", ".steamstatic.com", ".steamcommunity.com", ".akamaihd.net"};

struct Tag {
    std::string name;
    bool closes = false;
    // What stands after the name's own `=`, under an empty key, and each `key=value`.
    std::map<std::string, std::string, std::less<>> values;
    // Just after its `]`.
    std::size_t end = 0;

    std::string value(std::string_view key) const {
        const auto found = values.find(key);
        return found == values.end() ? std::string() : found->second;
    }
};

bool is_name(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

// The tag that starts at the `[` at `at`; nothing when none does.
std::optional<Tag> tag_at(std::string_view text, std::size_t at) {
    Tag tag;
    std::size_t i = at + 1;
    if (i < text.size() && text[i] == '/') {
        tag.closes = true;
        ++i;
    }
    const auto name = [&text, &i] {
        const std::size_t start = i;
        while (i < text.size() && is_name(text[i])) {
            ++i;
        }
        return std::string(text.substr(start, i - start));
    };
    const auto value = [&text, &i] {
        std::string out;
        const bool quoted = i < text.size() && text[i] == '"';
        i += quoted ? 1 : 0;
        while (i < text.size() && (quoted ? text[i] != '"' : text[i] != ' ' && text[i] != ']')) {
            i += text[i] == '\\' && i + 1 < text.size() ? 1 : 0;
            out += text[i++];
        }
        i += quoted ? 1 : 0;
        return out;
    };
    tag.name = name();
    if (tag.name.empty()) {
        return std::nullopt;
    }
    if (i < text.size() && text[i] == '=') {
        ++i;
        tag.values[""] = value();
    }
    while (i < text.size() && text[i] == ' ') {
        ++i;
        const std::string key = name();
        if (key.empty()) {
            continue;
        }
        if (i < text.size() && text[i] == '=') {
            ++i;
            tag.values[key] = value();
        }
    }
    if (i >= text.size() || text[i] != ']') {
        return std::nullopt;
    }
    tag.end = i + 1;
    return tag;
}

std::string unescaped(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size() && (text[i + 1] == '[' || text[i + 1] == '\\')) {
            ++i;
        }
        out += text[i];
    }
    return out;
}

bool steams_own(std::string_view url) {
    constexpr std::string_view scheme = "https://";
    if (!url.starts_with(scheme)) {
        return false;
    }
    const std::string_view rest = url.substr(scheme.size());
    const std::string_view host = rest.substr(0, rest.find_first_of("/?#"));
    return host.find_first_of("@:") == std::string_view::npos &&
           std::ranges::any_of(kPictureHosts, [host](std::string_view one) {
               return host.ends_with(one);
           });
}

std::uint32_t pixels(const std::string& word) {
    std::uint32_t value = 0;
    std::from_chars(word.data(), word.data() + word.size(), value);
    return value;
}

// What `tag` around `inner` stands for; nothing when it is no part of its own.
std::optional<MessagePart> part_of(const Tag& tag, const std::string& inner) {
    MessagePart part;
    const auto either = [&tag](std::string_view first, std::string_view second) {
        std::string value = tag.value(first);
        return value.empty() ? tag.value(second) : value;
    };
    if (tag.name == "emoticon") {
        part.kind = Kind::Emoticon;
        part.text = inner.empty() ? tag.value("") : inner;
        return part.text.empty() ? std::nullopt : std::optional(part);
    }
    if (tag.name == "sticker") {
        part.kind = Kind::Sticker;
        part.text = either("type", "");
        return part.text.empty() ? std::nullopt : std::optional(part);
    }
    if (tag.name == "img") {
        part.url = either("src", "");
        part.url = part.url.empty() ? inner : part.url;
        part.text = tag.value("title");
        if (!steams_own(part.url)) {
            part.kind = Kind::Link;
            part.text = part.url;
            return part.url.empty() ? std::nullopt : std::optional(part);
        }
        part.kind = Kind::Picture;
        part.thumbnail = tag.value("thumbnail_src");
        if (!steams_own(part.thumbnail)) {
            part.thumbnail.clear();
        }
        part.width = pixels(tag.value("width"));
        part.height = pixels(tag.value("height"));
        return part;
    }
    if (tag.name == "url" || tag.name == "og") {
        part.kind = Kind::Link;
        part.url = either("", "url");
        part.url = part.url.empty() ? inner : part.url;
        part.text = inner.empty() ? tag.value("title") : inner;
        part.text = part.text.empty() ? part.url : part.text;
        return part.url.empty() ? std::nullopt : std::optional(part);
    }
    return std::nullopt;
}

} // namespace

std::vector<MessagePart> message_parts(std::string_view markup) {
    std::vector<MessagePart> parts;
    std::string words;
    std::map<std::string, std::size_t> styles;
    const auto settle = [&parts, &words] {
        if (!words.empty()) {
            MessagePart part;
            part.text = std::exchange(words, {});
            parts.push_back(std::move(part));
        }
    };
    for (std::size_t i = 0; i < markup.size();) {
        if (markup[i] == '\\' && i + 1 < markup.size() &&
            (markup[i + 1] == '[' || markup[i + 1] == '\\')) {
            words += markup[i + 1];
            i += 2;
            continue;
        }
        const std::optional<Tag> tag =
            markup[i] == '[' && parts.size() < kMostParts ? tag_at(markup, i) : std::nullopt;
        if (!tag) {
            words += markup[i++];
            continue;
        }
        const std::string close = "[/" + tag->name + "]";
        if (std::ranges::find(kStyles, tag->name) != kStyles.end()) {
            // One without its other half is words, as in "b[i]".
            std::size_t& open = styles[tag->name];
            const bool paired =
                tag->closes ? open > 0 : markup.find(close, tag->end) != std::string_view::npos;
            if (paired) {
                open = tag->closes ? open - 1 : open + 1;
                i = tag->end;
            } else {
                words += markup[i++];
            }
            continue;
        }
        const std::size_t end = tag->closes ? std::string_view::npos : markup.find(close, tag->end);
        const std::size_t inner = end == std::string_view::npos ? tag->end : end;
        std::optional<MessagePart> part =
            tag->closes ? std::nullopt
                        : part_of(*tag, unescaped(markup.substr(tag->end, inner - tag->end)));
        if (!part) {
            words += markup[i++];
            continue;
        }
        settle();
        parts.push_back(std::move(*part));
        i = end == std::string_view::npos ? tag->end : end + close.size();
    }
    settle();
    return parts;
}

std::string plain_text(const std::vector<MessagePart>& parts) {
    std::string out;
    for (const MessagePart& part : parts) {
        switch (part.kind) {
        case Kind::Text:
            out += part.text;
            break;
        case Kind::Emoticon:
            out += ":" + part.text + ":";
            break;
        case Kind::Sticker:
            out += "Sticker: " + part.text;
            break;
        case Kind::Picture:
        case Kind::Link:
            out +=
                part.text.empty() || part.text == part.url ? part.url : part.text + " " + part.url;
            break;
        }
    }
    return out;
}

} // namespace fumarole::account
