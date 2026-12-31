#include "cli/friends_command.h"

#include "account/friends.h"
#include "account/game_join.h"
#include "account/logon_refusal.h"
#include "account/messages.h"
#include "account/personas.h"
#include "account/product_info.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "account/token_store.h"
#include "cli/session_input.h"
#include "cm/client.h"
#include "launch/wine_launch.h"

#include <steammessages_clientserver_friends.pb.h>

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string_view>
#include <utility>

namespace fumarole::cli {

namespace {

using account::ChatMessage;
using account::Persona;

constexpr auto kListTimeout = std::chrono::seconds(10);
constexpr auto kNamesTimeout = std::chrono::seconds(5);

// EPersonaState by the names `show` and `--as` take.
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 3> kShown = {{
    {"online", 1},
    {"away", 3},
    {"invisible", 7},
}};

std::uint32_t shown_state(std::string_view name) {
    const auto* found =
        std::ranges::find(kShown, name, &std::pair<std::string_view, std::uint32_t>::first);
    if (found == kShown.end()) {
        throw NotACommand("show: online, away or invisible, not " + std::string(name));
    }
    return found->second;
}

const char* state_name(std::uint32_t state) {
    switch (state) {
    case 1: // online
    case 5: // looking to trade
    case 6: // looking to play
        return "online";
    case 2:
        return "busy";
    case 3: // away
    case 4: // snooze
        return "away";
    default:
        return "offline";
    }
}

// The number `word` is; 0 for no number, which nothing here is.
template <typename Number> Number number(std::string_view word) {
    Number value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    return error == std::errc() && end == word.data() + word.size() ? value : 0;
}

std::uint64_t friend_id(std::string_view word) {
    const auto id = number<std::uint64_t>(word);
    if (id == 0) {
        throw NotACommand("not a Steam id: " + std::string(word));
    }
    return id;
}

std::uint32_t unix_seconds(std::string_view word) {
    const auto time = number<std::uint32_t>(word);
    if (time == 0) {
        throw NotACommand("not a time: " + std::string(word));
    }
    return time;
}

std::string word_list(const std::vector<std::string>& words) {
    std::string out = "[";
    for (const std::string& word : words) {
        out += (out.size() == 1 ? "" : ",") + lucent::text::json_quote(word);
    }
    return out + "]";
}

// The signed-in account and what Steam says by itself, which waits here until the session's own
// thread takes it.
class SignedIn {
  public:
    SignedIn(const account::StoredSignIn& sign_in, InputLines& input)
        : input_(input), personas_(client_), friends_(client_, personas_), messages_(client_) {
        personas_.on_change([this](std::uint64_t steam_id, std::uint32_t) {
            note(steam_id);
        });
        friends_.on_change([this](std::uint64_t steam_id) {
            note(steam_id);
        });
        messages_.on_message([this](const ChatMessage& message) {
            {
                const std::lock_guard lock(mutex_);
                arrived_.push_back(message);
            }
            input_.wake();
        });
        messages_.on_read([this](std::uint64_t steam_id) {
            {
                const std::lock_guard lock(mutex_);
                read_.insert(steam_id);
            }
            input_.wake();
        });
        client_.on_lost([this] {
            input_.wake();
        });
        session_ = std::make_unique<account::Session>(client_, sign_in);
    }
    ~SignedIn() {
        session_.reset();
        client_.stop();
    }
    SignedIn(const SignedIn&) = delete;
    SignedIn& operator=(const SignedIn&) = delete;
    SignedIn(SignedIn&&) = delete;
    SignedIn& operator=(SignedIn&&) = delete;

    cm::Client& client() {
        return client_;
    }
    const account::Session& session() const {
        return *session_;
    }
    account::Personas& personas() {
        return personas_;
    }
    account::Friends& friends() {
        return friends_;
    }
    account::Messages& messages() {
        return messages_;
    }

    bool has_news() {
        const std::lock_guard lock(mutex_);
        return !changed_.empty() || !arrived_.empty() || !read_.empty();
    }
    std::set<std::uint64_t> take_changed() {
        const std::lock_guard lock(mutex_);
        return std::exchange(changed_, {});
    }
    // The friends whose messages were read on another device.
    std::set<std::uint64_t> take_read() {
        const std::lock_guard lock(mutex_);
        return std::exchange(read_, {});
    }
    std::deque<ChatMessage> take_messages() {
        const std::lock_guard lock(mutex_);
        return std::exchange(arrived_, {});
    }

  private:
    void note(std::uint64_t steam_id) {
        {
            const std::lock_guard lock(mutex_);
            changed_.insert(steam_id);
        }
        input_.wake();
    }

    InputLines& input_;
    std::mutex mutex_;
    std::set<std::uint64_t> changed_;
    std::deque<ChatMessage> arrived_;
    std::set<std::uint64_t> read_;
    cm::Client client_;
    account::Personas personas_;
    account::Friends friends_;
    account::Messages messages_;
    std::unique_ptr<account::Session> session_;
};

// Answers a session's commands and prints what changes between them.
class FriendsSession {
  public:
    explicit FriendsSession(SignedIn& steam) : steam_(steam) {
    }

    // Steam sends friends' states only to an account that has said how it is shown.
    void show(std::string_view name) {
        CMsgClientChangeStatus status;
        status.set_persona_state(shown_state(name));
        status.set_persona_set_by_user(true);
        steam_.client().send(cm::EMsg::ClientChangeStatus, status);
        steam_.personas().refresh(ids());
    }

    // Prints the command's answer; throws NotACommand, or what stopped it.
    void run(const Words& words) {
        if (words.empty()) {
            throw NotACommand("no command");
        }
        const std::string& verb = words[0];
        if (verb == "list" && words.size() == 1) {
            list();
        } else if (verb == "show" && words.size() == 2) {
            show(words[1]);
            print_line(R"({"event":"shown","as":)" + lucent::text::json_quote(words[1]) + "}");
        } else if (verb == "messages" && words.size() == 2) {
            const std::uint64_t id = friend_id(words[1]);
            std::string out;
            for (const ChatMessage& message : steam_.messages().recent(steam_.session(), id)) {
                out += (out.empty() ? "{" : ",{") + message_fields(message) + "}";
            }
            print_line(R"({"event":"messages","id":")" + std::to_string(id) + R"(","messages":[)" +
                       out + "]}");
        } else if (verb == "unread" && words.size() == 1) {
            std::string out;
            for (const account::Unread& with : steam_.messages().unread()) {
                out += (out.empty() ? R"({"id":")" : R"(,{"id":")") +
                       std::to_string(with.friend_id) + R"(","count":)" +
                       std::to_string(with.count) + "}";
            }
            print_line(R"({"event":"unread","friends":[)" + out + "]}");
        } else if (verb == "read" && words.size() == 3) {
            const std::uint64_t id = friend_id(words[1]);
            steam_.messages().mark_read(id, unix_seconds(words[2]));
            print_line(R"({"event":"read","id":")" + std::to_string(id) + "\"}");
        } else if (verb == "send" && words.size() == 3 && !words[2].empty()) {
            const ChatMessage sent = steam_.messages().send(friend_id(words[1]), words[2]);
            print_line(R"({"event":"sent",)" + message_fields(sent) + "}");
        } else {
            throw NotACommand("not a friends command: " + verb);
        }
    }

    // Prints what Steam said by itself: changed friends once they were listed, and messages.
    void tell() {
        const std::set<std::uint64_t> changed = steam_.take_changed();
        if (listed_) {
            learn_games({changed.begin(), changed.end()});
            for (const std::uint64_t id : changed) {
                if (is_friend(id)) {
                    print_line(R"({"event":"friend",)" + friend_fields(id) + "}");
                } else if (told_.erase(id) != 0) {
                    print_line(R"({"event":"gone","id":")" + std::to_string(id) + "\"}");
                }
            }
        }
        for (const ChatMessage& message : steam_.take_messages()) {
            print_line(R"({"event":"message",)" + message_fields(message) + "}");
        }
        for (const std::uint64_t id : steam_.take_read()) {
            print_line(R"({"event":"seen","id":")" + std::to_string(id) + "\"}");
        }
    }

  private:
    bool is_friend(std::uint64_t id) {
        return steam_.friends().relationship(id) == account::Relationship::Friend;
    }

    std::vector<std::uint64_t> ids() {
        std::vector<std::uint64_t> out;
        for (const account::FriendEntry& entry : steam_.friends().list()) {
            if (entry.relationship == account::Relationship::Friend) {
                out.push_back(entry.steam_id);
            }
        }
        return out;
    }

    void list() {
        if (!steam_.friends().wait_loaded(kListTimeout)) {
            throw std::runtime_error("Steam sent no friends list");
        }
        const std::vector<std::uint64_t> friends = ids();
        if (!steam_.personas().wait_named(friends, kNamesTimeout)) {
            lucent::warn("friends", "Steam has not named every friend yet");
        }
        static_cast<void>(steam_.take_changed());
        listed_ = true;
        learn_games(friends);
        std::string out;
        for (const std::uint64_t id : friends) {
            out += (out.empty() ? "{" : ",{") + friend_fields(id) + "}";
        }
        print_line(R"({"event":"friends","friends":[)" + out + "]}");
    }

    // The names of the apps these users play, asked of Steam once each.
    void learn_games(const std::vector<std::uint64_t>& users) {
        std::vector<std::uint32_t> unknown;
        for (const std::uint64_t id : users) {
            const std::uint32_t app =
                account::played_app(steam_.personas().persona(id).value_or(Persona{}));
            if (app != 0 && games_.try_emplace(app).second) {
                unknown.push_back(app);
            }
        }
        if (unknown.empty()) {
            return;
        }
        try {
            for (const auto& [app, info] : account::ProductInfo(steam_.client()).apps(unknown)) {
                if (const kv::Node* common = info.find("common")) {
                    if (const kv::Node* name = common->find("name")) {
                        games_[app] = name->value;
                    }
                }
            }
        } catch (const std::exception& failure) {
            lucent::warn("friends", "no names for {} games: {}", unknown.size(), failure.what());
            for (const std::uint32_t app : unknown) {
                games_.erase(app);
            }
        }
    }

    std::string friend_fields(std::uint64_t id) {
        told_.insert(id);
        const Persona persona = steam_.personas().persona(id).value_or(Persona{});
        const std::uint32_t app = account::played_app(persona);
        const auto known = games_.find(app);
        const std::string& game = app != 0 && known != games_.end() && !known->second.empty()
                                      ? known->second
                                      : persona.game_name;
        const auto doing = persona.rich_presence.find("status");
        const std::optional<std::string> join = account::join_line(persona);
        return R"("id":")" + std::to_string(id) + R"(","name":)" +
               lucent::text::json_quote(persona.name.value_or(std::string())) + R"(,"avatar":)" +
               lucent::text::json_quote(persona.avatar.empty()
                                            ? std::string()
                                            : "https://avatars.steamstatic.com/" + persona.avatar +
                                                  "_full.jpg") +
               R"(,"state":")" + state_name(persona.state) + R"(","playing":)" +
               (persona.game_id != 0 ? "true" : "false") + R"(,"app_id":)" + std::to_string(app) +
               R"(,"game":)" + lucent::text::json_quote(game) + R"(,"doing":)" +
               lucent::text::json_quote(doing == persona.rich_presence.end() ? std::string()
                                                                             : doing->second) +
               R"(,"join":)" +
               word_list(join ? launch::split_command_line(*join) : std::vector<std::string>()) +
               R"(,"last_seen":)" + std::to_string(persona.last_seen);
    }

    static std::string message_fields(const ChatMessage& message) {
        return R"("id":")" + std::to_string(message.friend_id) + R"(","mine":)" +
               (message.mine ? "true" : "false") + R"(,"time":)" + std::to_string(message.time) +
               R"(,"ordinal":)" + std::to_string(message.ordinal) + R"(,"text":)" +
               lucent::text::json_quote(message.text) + parts_field(message.parts);
    }

    // What a message is made of, for one that is more than words.
    static std::string parts_field(const std::vector<account::MessagePart>& parts) {
        using Kind = account::MessagePart::Kind;
        if (std::ranges::all_of(parts, [](const account::MessagePart& part) {
                return part.kind == Kind::Text;
            })) {
            return {};
        }
        std::string out;
        for (const account::MessagePart& part : parts) {
            out += (out.empty() ? R"({"kind":")" : R"(,{"kind":")") +
                   std::string(kind_name(part.kind)) + R"(","text":)" +
                   lucent::text::json_quote(part.text);
            if (!part.url.empty()) {
                out += R"(,"url":)" + lucent::text::json_quote(part.url);
            }
            if (part.kind == Kind::Picture) {
                out += R"(,"thumbnail":)" + lucent::text::json_quote(part.thumbnail) +
                       R"(,"width":)" + std::to_string(part.width) + R"(,"height":)" +
                       std::to_string(part.height);
            }
            out += "}";
        }
        return R"(,"parts":[)" + out + "]";
    }

    static std::string_view kind_name(account::MessagePart::Kind kind) {
        using Kind = account::MessagePart::Kind;
        switch (kind) {
        case Kind::Text:
            return "text";
        case Kind::Picture:
            return "picture";
        case Kind::Emoticon:
            return "emoticon";
        case Kind::Sticker:
            return "sticker";
        case Kind::Link:
            return "link";
        }
        return "text";
    }

    SignedIn& steam_;
    // The names of the apps friends play; an empty one is an app Steam has no name for.
    std::map<std::uint32_t, std::string> games_;
    // Friends the caller has been told of.
    std::set<std::uint64_t> told_;
    bool listed_ = false;
};

int session(const Config& config, std::string_view shown) {
    static_cast<void>(shown_state(shown));
    if (!account::TokenStore(config.config_dir()).load()) {
        throw account::SignInEnded("Not signed in to Steam. Sign in to Steam first.");
    }
    const account::StoredSignIn sign_in(config.config_dir());
    InputLines input;
    SignedIn steam(sign_in, input);
    FriendsSession commands(steam);
    static_cast<void>(steam.friends().wait_loaded(kListTimeout));
    commands.show(shown);
    while (input.wait_for([&steam] {
        return steam.has_news() || !steam.client().connected();
    })) {
        if (!steam.client().connected()) {
            return 1;
        }
        try {
            if (const std::optional<std::string> line = input.take()) {
                commands.run(words_of(*line));
            }
        } catch (const std::exception& failure) {
            lucent::error("friends", "{}", failure.what());
            print_line(R"({"event":"error","message":)" + lucent::text::json_quote(failure.what()) +
                       "}");
        }
        try {
            commands.tell();
        } catch (const std::exception& failure) {
            lucent::error("friends", "{}", failure.what());
        }
    }
    return 0;
}

} // namespace

std::optional<int> friends(const Config& config, const std::vector<std::string>& arguments) {
    try {
        if (arguments.size() == 1 && arguments[0] == "session") {
            return session(config, "invisible");
        }
        if (arguments.size() == 3 && arguments[0] == "session" && arguments[1] == "--as") {
            return session(config, arguments[2]);
        }
    } catch (const NotACommand& mistake) {
        lucent::error("friends", "{}", mistake.what());
    }
    return std::nullopt;
}

} // namespace fumarole::cli
