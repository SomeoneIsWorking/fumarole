#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::account {

// A stretch of a chat message: words, or something Steam draws in their place.
struct MessagePart {
    enum class Kind : std::uint8_t { Text, Picture, Emoticon, Sticker, Link };

    Kind kind = Kind::Text;
    // The words of a text or a link, a picture's title, an emoticon's or a sticker's name.
    std::string text;
    // Where a picture or a link is; a picture's smaller one, empty for none.
    std::string url;
    std::string thumbnail;
    // A picture's size in pixels; 0 when Steam does not say.
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool operator==(const MessagePart&) const = default;
};

// The parts of a message in Steam's markup. The marks of a style are dropped and their words kept;
// anything that is not markup of Steam's stays as it was written. A picture is one only at
// Steam's own hosts, any other is a link.
std::vector<MessagePart> message_parts(std::string_view markup);

// The parts as one line of words.
std::string plain_text(const std::vector<MessagePart>& parts);

} // namespace fumarole::account
