// What a chat message in Steam's markup is made of, and that a friend's words cannot pass for more.
#include "account/message_parts.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

using fumarole::account::message_parts;
using fumarole::account::MessagePart;
using fumarole::account::plain_text;
using Kind = MessagePart::Kind;

int failures = 0;

void expect(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}

MessagePart part(Kind kind, std::string text) {
    MessagePart out;
    out.kind = kind;
    out.text = std::move(text);
    return out;
}

} // namespace

int main() {
    const std::vector<MessagePart> mixed =
        message_parts(R"(nice [emoticon]steamhappy[/emoticon] [b]one[/b] \[ok])");
    expect(mixed == std::vector<MessagePart>{part(Kind::Text, "nice "),
                                             part(Kind::Emoticon, "steamhappy"),
                                             part(Kind::Text, " one [ok]")},
           "words, an emoticon, a style dropped and an escaped bracket");
    expect(plain_text(mixed) == "nice :steamhappy: one [ok]", "and as one line");

    const auto picture = message_parts(
        R"([img src="https://images.steamusercontent.com/ugc/1/" thumbnail_src="https://images.steamusercontent.com/ugc/1/?w=9" height="720" width="1280" title="a.png"][/img])");
    expect(picture.size() == 1 && picture[0].kind == Kind::Picture && picture[0].width == 1280 &&
               picture[0].height == 720 && picture[0].text == "a.png" &&
               !picture[0].thumbnail.empty(),
           "a picture with its size");
    for (const char* elsewhere :
         {R"([img src="https://example.invalid/a.png"][/img])",
          R"([img src="http://images.steamusercontent.com/a"][/img])",
          R"([img src="https://a@example.invalid/.steamusercontent.com"][/img])",
          R"([img src="https://example.invalid?.steamusercontent.com"][/img])"}) {
        const auto parts = message_parts(elsewhere);
        expect(parts.size() == 1 && parts[0].kind == Kind::Link,
               "a picture anywhere else is a link");
    }
    expect(message_parts(R"([sticker type="Sticker_Wave" limit="0"][/sticker])") ==
               std::vector<MessagePart>{part(Kind::Sticker, "Sticker_Wave")},
           "a sticker");
    const auto link = message_parts("[url=https://example.invalid/x]look[/url]");
    expect(link.size() == 1 && link[0].kind == Kind::Link && link[0].text == "look" &&
               link[0].url == "https://example.invalid/x",
           "a link");
    for (const char* words : {"[", "a[0] = b[i]", "[/", "[emoticon", "[img]", "[odd]x[/odd]", "\\",
                              "[url=\"", "[b", "[/emoticon]"}) {
        expect(plain_text(message_parts(words)) == words, "what is no markup stays as written");
    }
    std::string many;
    for (int i = 0; i < 1000; ++i) {
        many += "[emoticon]a[/emoticon]";
    }
    expect(message_parts(many).size() < 300, "a flood is words");
    return failures == 0 ? 0 : 1;
}
