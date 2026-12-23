#pragma once

#include <steammessages_publishedfile.steamclient.pb.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

// A published file's fields in the fixed-size C forms Steamworks hands games.
namespace fumarole::steamclient {

// Copies into a game's buffer, cut to it and always terminated; false when it was cut or there is
// no buffer.
inline bool copy_text(std::string_view text, char* out, std::size_t size) {
    if (out == nullptr || size == 0) {
        return false;
    }
    const std::size_t copied = text.copy(out, size - 1);
    out[copied] = '\0';
    return copied == text.size();
}

template <std::size_t N> bool copy_text(std::string_view text, char (&out)[N]) {
    return copy_text(text, out, N);
}

inline std::int32_t clamped_size(std::uint64_t size) {
    return static_cast<std::int32_t>(
        std::min<std::uint64_t>(size, std::numeric_limits<std::int32_t>::max()));
}

inline std::string joined_tags(const PublishedFileDetails& item) {
    std::string out;
    for (const PublishedFileDetails::Tag& tag : item.tags()) {
        out += (out.empty() ? "" : ",") + tag.tag();
    }
    return out;
}

inline const std::string& description_of(const PublishedFileDetails& item) {
    return item.file_description().empty() ? item.short_description() : item.file_description();
}

} // namespace fumarole::steamclient
