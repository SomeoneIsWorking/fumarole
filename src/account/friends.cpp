#include "account/friends.h"

#include "cm/emsg.h"

#include <steammessages_clientserver_friends.pb.h>

#include <algorithm>
#include <utility>

namespace fumarole::account {

namespace {

// A steam id's account type (bits 52-55); groups (clans) share the list with users.
constexpr std::uint64_t kIndividualAccount = 1;

bool individual(std::uint64_t steam_id) {
    return ((steam_id >> 52U) & 0xFU) == kIndividualAccount;
}

} // namespace

Friends::Friends(cm::Client& client, Personas& personas) : personas_(personas) {
    client.on(cm::EMsg::ClientFriendsList, [this](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientFriendsList>();
        std::vector<std::uint64_t> listed;
        std::vector<std::uint64_t> changed;
        std::function<void(std::uint64_t)> handler;
        {
            std::lock_guard lock(mutex_);
            if (!message.bincremental()) {
                entries_.clear();
            }
            for (const auto& entry : message.friends()) {
                if (!individual(entry.ulfriendid())) {
                    continue;
                }
                const auto relationship = static_cast<Relationship>(entry.efriendrelationship());
                auto found =
                    std::ranges::find(entries_, entry.ulfriendid(), &FriendEntry::steam_id);
                if (relationship == Relationship::None) {
                    if (found != entries_.end()) {
                        entries_.erase(found);
                    }
                } else if (found == entries_.end()) {
                    entries_.push_back({entry.ulfriendid(), relationship});
                } else {
                    found->relationship = relationship;
                }
                listed.push_back(entry.ulfriendid());
            }
            if (loaded_) {
                changed = listed;
            }
            loaded_ = true;
            handler = on_change_;
        }
        loaded_changed_.notify_all();
        personas_.request(listed);
        if (handler) {
            for (std::uint64_t steam_id : changed) {
                handler(steam_id);
            }
        }
    });
}

bool Friends::wait_loaded(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    return loaded_changed_.wait_for(lock, timeout, [this] {
        return loaded_;
    });
}

std::vector<FriendEntry> Friends::list() {
    std::lock_guard lock(mutex_);
    return entries_;
}

Relationship Friends::relationship(std::uint64_t steam_id) {
    std::lock_guard lock(mutex_);
    auto found = std::ranges::find(entries_, steam_id, &FriendEntry::steam_id);
    return found == entries_.end() ? Relationship::None : found->relationship;
}

void Friends::on_change(std::function<void(std::uint64_t)> handler) {
    std::lock_guard lock(mutex_);
    on_change_ = std::move(handler);
}

} // namespace fumarole::account
