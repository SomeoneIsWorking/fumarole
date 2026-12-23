#include "cli/workshop_command.h"

#include "account/logon_refusal.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "account/token_store.h"
#include "cli/arguments.h"
#include "cm/client.h"
#include "workshop/item_sync.h"
#include "workshop/published_files.h"

#include <lucent/json.h>
#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fumarole::cli {

namespace {

using workshop::ItemState;
using workshop::StoredItem;
using Words = std::vector<std::string>;

// A command that is not one of `workshop`'s, or has the wrong arguments.
class NotACommand : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

std::uint64_t item_id(std::string_view word) {
    std::uint64_t id = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), id);
    if (error != std::errc() || end != word.data() + word.size() || id == 0) {
        throw NotACommand("not a Workshop item: " + std::string(word));
    }
    return id;
}

std::uint32_t app_of(const Words& words) {
    const std::optional<std::uint32_t> app =
        words.size() > 1 ? parse_app_id(words[1]) : std::nullopt;
    if (!app) {
        throw NotACommand(words[0] + " needs an app id");
    }
    return *app;
}

const char* state_name(ItemState state) {
    switch (state) {
    case ItemState::NoContent:
        return "none";
    case ItemState::Missing:
        return "missing";
    case ItemState::Outdated:
        return "outdated";
    case ItemState::Installed:
        return "installed";
    }
    return "none";
}

// EPublishedFileQueryType by the names `--sort` takes.
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 6> kSortOrders = {{
    {"trend", 3},
    {"top", 0},
    {"new", 1},
    {"updated", 21},
    {"subscribed", 9},
    {"text", 12},
}};

constexpr std::uint32_t kDefaultCount = 30;
constexpr std::uint32_t kMaxCount = 100;
// Days the trend order looks back over.
constexpr std::uint32_t kTrendDays = 7;

CPublishedFile_QueryFiles_Request search_request(const Words& words) {
    CPublishedFile_QueryFiles_Request request;
    request.set_appid(app_of(words));
    request.set_page(1);
    request.set_numperpage(kDefaultCount);
    std::string_view sort;
    for (std::size_t i = 2; i < words.size(); i += 2) {
        const std::string& flag = words[i];
        if (i + 1 == words.size()) {
            throw NotACommand("search: " + flag + " needs a value");
        }
        const std::string& value = words[i + 1];
        const std::optional<std::uint32_t> number = parse_app_id(value);
        if (flag == "--text") {
            request.set_search_text(value);
        } else if (flag == "--tag") {
            request.add_requiredtags(value);
        } else if (flag == "--sort") {
            sort = value;
        } else if (flag == "--page" && number) {
            request.set_page(*number);
        } else if (flag == "--count" && number) {
            request.set_numperpage(std::min(*number, kMaxCount));
        } else {
            throw NotACommand(std::string("search: ").append(flag).append(" ").append(value));
        }
    }
    if (sort.empty()) {
        sort = request.search_text().empty() ? "trend" : "text";
    }
    const auto* order =
        std::ranges::find(kSortOrders, sort, &std::pair<std::string_view, std::uint32_t>::first);
    if (order == kSortOrders.end()) {
        throw NotACommand("search: no order " + std::string(sort));
    }
    request.set_query_type(order->second);
    if (sort == "trend") {
        request.set_days(kTrendDays);
    }
    request.set_return_vote_data(true);
    request.set_return_tags(true);
    request.set_return_previews(true);
    request.set_return_short_description(true);
    request.set_strip_description_bbcode(true);
    return request;
}

void print_line(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

// The commands of one `workshop` run. They share a sign-in, made by the first that needs Steam.
class WorkshopCommands {
  public:
    explicit WorkshopCommands(const Config& config) : config_(config) {
    }

    // Prints the command's lines; throws NotACommand, or what stopped it.
    void run(const Words& words) {
        if (words.empty()) {
            throw NotACommand("no command");
        }
        const std::string& verb = words[0];
        if (verb == "installed" && words.size() == 2) {
            const std::uint32_t app = app_of(words);
            print_items(app, workshop::ItemStore(config_.data_dir(), app).load());
        } else if (verb == "list" && words.size() == 2) {
            list(app_of(words));
        } else if (verb == "sync" && words.size() == 2) {
            sync_later(app_of(words));
            print_changed(app_of(words), {}, {});
        } else if (verb == "stop" && words.size() == 1) {
            stop_download_ = true;
            workshop::SyncReport dropped;
            dropped.stopped = true;
            for (const std::uint32_t app : std::exchange(to_sync_, {})) {
                print_synced(app, dropped, {});
            }
        } else if (verb == "search") {
            search(search_request(words));
        } else if (verb == "item" && words.size() > 1) {
            describe(ids(words, 1));
        } else if ((verb == "subscribe" || verb == "unsubscribe") && words.size() > 2) {
            change(app_of(words), ids(words, 2), verb == "subscribe");
        } else {
            throw NotACommand("not a workshop command: " + verb);
        }
    }

    // Whether a command left an app's folder to be brought to its subscriptions.
    bool sync_waiting() const {
        return !to_sync_.empty();
    }

    // Brings the folder of the app that waited longest to its subscriptions and prints `progress`
    // and `synced`; false when it could not be done. `meanwhile` is called about ten times a
    // second and may run other commands.
    bool sync_next(const std::function<void()>& meanwhile) {
        const std::uint32_t app = to_sync_.front();
        to_sync_.erase(to_sync_.begin());
        stop_download_ = false;
        workshop::SyncOptions options;
        options.progress = [this, app](const workshop::SyncProgress& now) {
            downloading_ = now.item;
            print_progress(app, now);
        };
        options.meanwhile = [this, &meanwhile] {
            meanwhile();
            return !stop_download_;
        };
        workshop::SyncReport report;
        try {
            // A copy: a command run meanwhile may ask Steam for the list again.
            const workshop::SubscribedItems items = subscribed(app, true);
            report = workshop::ItemSync(steam().session,
                                        workshop::ItemStore(config_.data_dir(), app), app)
                         .run(items, options);
        } catch (const account::SignInsRefused&) {
            throw;
        } catch (const account::SignInEnded&) {
            throw;
        } catch (const std::exception& failure) {
            downloading_ = 0;
            lucent::error("workshop", "app {}: {}", app, failure.what());
            print_synced(app, report, failure.what());
            return false;
        }
        downloading_ = 0;
        print_synced(app, report, {});
        return true;
    }

    // Whether the sign-in's connection has ended, after which no command can succeed.
    bool disconnected() const {
        return steam_ && !steam_->client.connected();
    }

  private:
    struct Steam {
        cm::Client client;
        account::Session session;
        workshop::PublishedFiles files;

        explicit Steam(const account::StoredSignIn& sign_in)
            : session(client, sign_in), files(session) {
        }
    };

    Steam& steam() {
        if (!steam_) {
            // Either way the player has to sign in, so both end with the one status.
            if (!account::TokenStore(config_.config_dir()).load()) {
                throw account::SignInEnded("Not signed in to Steam. Sign in to Steam first.");
            }
            const account::StoredSignIn sign_in(config_.config_dir());
            steam_ = std::make_unique<Steam>(sign_in);
        }
        return *steam_;
    }

    static std::vector<std::uint64_t> ids(const Words& words, std::size_t first) {
        std::vector<std::uint64_t> out;
        for (const std::string& word : std::span(words).subspan(first)) {
            out.push_back(item_id(word));
        }
        return out;
    }

    const workshop::SubscribedItems& subscribed(std::uint32_t app, bool ask_again) {
        const auto known = subscribed_.find(app);
        if (known != subscribed_.end() && !ask_again) {
            return known->second;
        }
        return subscribed_[app] = steam().files.subscribed(app);
    }

    void list(std::uint32_t app) {
        const workshop::SubscribedItems& items = subscribed(app, true);
        print_details(app, 1, static_cast<std::uint32_t>(items.items.size()), items.items);
    }

    void search(const CPublishedFile_QueryFiles_Request& request) {
        subscribed(request.appid(), false);
        CPublishedFile_QueryFiles_Response response = steam().files.query(request);
        const std::vector<PublishedFileDetails> items(response.publishedfiledetails().begin(),
                                                      response.publishedfiledetails().end());
        print_details(request.appid(), request.page(), response.total(), items);
    }

    void describe(const std::vector<std::uint64_t>& items) {
        CPublishedFile_GetDetails_Request request;
        request.mutable_publishedfileids()->Assign(items.begin(), items.end());
        request.set_includetags(true);
        request.set_includevotes(true);
        request.set_includechildren(true);
        request.set_includeadditionalpreviews(true);
        request.set_strip_description_bbcode(true);
        const std::vector<PublishedFileDetails> details = steam().files.details(request);
        for (const PublishedFileDetails& item : details) {
            if (item.consumer_appid() != 0) {
                subscribed(item.consumer_appid(), false);
            }
        }
        print_details(details.empty() ? 0 : details.front().consumer_appid(), 1,
                      static_cast<std::uint32_t>(details.size()), details);
    }

    static void print_progress(std::uint32_t app, const workshop::SyncProgress& now) {
        print_line(
            "{\"event\":\"progress\",\"app_id\":" + std::to_string(app) + ",\"item\":\"" +
            std::to_string(now.item) + "\",\"title\":" + lucent::text::json_quote(now.title) +
            ",\"bytes_done\":" + std::to_string(now.bytes_done) +
            ",\"bytes_total\":" + std::to_string(now.bytes_total) + ",\"bytes_per_second\":" +
            std::to_string(static_cast<std::uint64_t>(now.bytes_per_second)) + "}");
    }

    void print_synced(std::uint32_t app, const workshop::SyncReport& report,
                      std::string_view error) const {
        std::string failed;
        for (const workshop::FailedItem& item : report.failed) {
            failed += (failed.empty() ? "" : ",");
            failed += "{\"id\":\"" + std::to_string(item.item) +
                      "\",\"title\":" + lucent::text::json_quote(item.title) +
                      ",\"reason\":" + lucent::text::json_quote(item.reason) + "}";
        }
        print_line("{\"event\":\"synced\",\"app_id\":" + std::to_string(app) +
                   ",\"downloaded\":" + id_list(report.downloaded) +
                   ",\"removed\":" + id_list(report.removed) + ",\"failed\":[" + failed +
                   "],\"stopped\":" + (report.stopped ? "true" : "false") +
                   ",\"again\":" + (waiting(app) ? "true" : "false") +
                   ",\"error\":" + lucent::text::json_quote(error) + "}");
    }

    bool waiting(std::uint32_t app) const {
        return std::ranges::find(to_sync_, app) != to_sync_.end();
    }

    // The app's folder follows its subscriptions as soon as no other sync runs.
    void sync_later(std::uint32_t app) {
        if (!waiting(app)) {
            to_sync_.push_back(app);
        }
    }

    // Subscriptions change at Steam first, then the app's folder follows them.
    void change(std::uint32_t app, const std::vector<std::uint64_t>& items, bool subscribe) {
        workshop::PublishedFiles& files = steam().files;
        for (const std::uint64_t item : items) {
            const int result =
                subscribe ? files.subscribe(app, item) : files.unsubscribe(app, item);
            if (result != cm::kResultOk) {
                throw std::runtime_error("item " + std::to_string(item) + ": " +
                                         (subscribe ? "subscribing" : "unsubscribing") +
                                         " refused with EResult " + std::to_string(result));
            }
            if (!subscribe && item == downloading_) {
                stop_download_ = true;
            }
            sync_later(app);
        }
        subscribed(app, true);
        print_changed(app, subscribe ? items : std::vector<std::uint64_t>{},
                      subscribe ? std::vector<std::uint64_t>{} : items);
    }

    static void print_changed(std::uint32_t app, const std::vector<std::uint64_t>& subscribed,
                              const std::vector<std::uint64_t>& unsubscribed) {
        print_line("{\"event\":\"changed\",\"app_id\":" + std::to_string(app) + ",\"subscribed\":" +
                   id_list(subscribed) + ",\"unsubscribed\":" + id_list(unsubscribed) + "}");
    }

    static std::string id_list(const std::vector<std::uint64_t>& items) {
        std::string out = "[";
        for (const std::uint64_t item : items) {
            out += (out.size() == 1 ? "\"" : ",\"") + std::to_string(item) + "\"";
        }
        return out + "]";
    }

    // The state, folder and installed version of an item on this device.
    static std::string local_json(const workshop::ItemStore& store, const StoredItem& item) {
        const bool here = item.installed_content != 0;
        return ",\"state\":\"" + std::string(state_name(item.state())) + "\",\"path\":" +
               lucent::text::json_quote(here ? store.item_path(item).string() : std::string()) +
               ",\"installed_size\":" + std::to_string(item.size) +
               ",\"installed_updated\":" + std::to_string(item.updated);
    }

    void print_items(std::uint32_t app, const std::vector<StoredItem>& items) const {
        const workshop::ItemStore store(config_.data_dir(), app);
        std::string out;
        for (const StoredItem& item : items) {
            out += (out.empty() ? "" : ",");
            out += "{\"id\":\"" + std::to_string(item.id) + "\",\"app_id\":" + std::to_string(app) +
                   ",\"title\":" + lucent::text::json_quote(item.title) + ",\"subscribed\":true" +
                   local_json(store, item) + "}";
        }
        print_line("{\"event\":\"items\",\"app_id\":" + std::to_string(app) +
                   ",\"page\":1,\"total\":" + std::to_string(items.size()) + ",\"items\":[" + out +
                   "]}");
    }

    std::string details_json(const PublishedFileDetails& item) const {
        const std::uint32_t app = item.consumer_appid();
        const workshop::ItemStore store(config_.data_dir(), app);
        const std::vector<StoredItem> stored = store.load();
        const auto here = std::ranges::find(stored, item.publishedfileid(), &StoredItem::id);
        const StoredItem local =
            workshop::stored_item(item, here == stored.end() ? nullptr : &*here);
        const auto known = subscribed_.find(app);
        const bool is_subscribed =
            known != subscribed_.end() &&
            std::ranges::any_of(known->second.items, [&item](const PublishedFileDetails& mine) {
                return mine.publishedfileid() == item.publishedfileid();
            });
        std::string tags;
        for (const PublishedFileDetails::Tag& tag : item.tags()) {
            tags += (tags.empty() ? "" : ",") + lucent::text::json_quote(tag.display_name().empty()
                                                                             ? tag.tag()
                                                                             : tag.display_name());
        }
        std::string previews;
        for (const PublishedFileDetails::Preview& preview : item.previews()) {
            if (!preview.url().empty()) {
                previews += (previews.empty() ? "" : ",") + lucent::text::json_quote(preview.url());
            }
        }
        std::string children;
        for (const PublishedFileDetails::Child& child : item.children()) {
            children +=
                (children.empty() ? "\"" : ",\"") + std::to_string(child.publishedfileid()) + "\"";
        }
        return "{\"id\":\"" + std::to_string(item.publishedfileid()) +
               "\",\"app_id\":" + std::to_string(app) +
               ",\"result\":" + std::to_string(item.result()) +
               ",\"title\":" + lucent::text::json_quote(item.title()) + ",\"description\":" +
               lucent::text::json_quote(item.file_description().empty() ? item.short_description()
                                                                        : item.file_description()) +
               ",\"preview_url\":" + lucent::text::json_quote(item.preview_url()) +
               ",\"previews\":[" + previews + "],\"creator\":\"" + std::to_string(item.creator()) +
               "\",\"collection\":" +
               (item.file_type() == workshop::kCollectionFile ? "true" : "false") +
               ",\"children\":[" + children + "],\"tags\":[" + tags +
               "],\"size\":" + std::to_string(item.file_size()) +
               ",\"created\":" + std::to_string(item.time_created()) +
               ",\"updated\":" + std::to_string(item.time_updated()) +
               ",\"subscribers\":" + std::to_string(item.subscriptions()) +
               ",\"votes_up\":" + std::to_string(item.vote_data().votes_up()) +
               ",\"votes_down\":" + std::to_string(item.vote_data().votes_down()) +
               ",\"score\":" + std::to_string(item.vote_data().score()) +
               ",\"subscribed\":" + (is_subscribed ? "true" : "false") + local_json(store, local) +
               "}";
    }

    void print_details(std::uint32_t app, std::uint32_t page, std::uint32_t total,
                       const std::vector<PublishedFileDetails>& items) const {
        std::string out;
        for (const PublishedFileDetails& item : items) {
            out += (out.empty() ? "" : ",") + details_json(item);
        }
        print_line("{\"event\":\"items\",\"app_id\":" + std::to_string(app) +
                   ",\"page\":" + std::to_string(page) + ",\"total\":" + std::to_string(total) +
                   ",\"items\":[" + out + "]}");
    }

    const Config& config_;
    std::unique_ptr<Steam> steam_;
    std::map<std::uint32_t, workshop::SubscribedItems> subscribed_;
    std::vector<std::uint32_t> to_sync_;
    std::uint64_t downloading_ = 0;
    bool stop_download_ = false;
};

// Standard input's lines, read on a thread of their own so that a download does not keep them
// waiting.
class InputLines {
  public:
    // The thread may outlive this object: nothing ends a read of standard input early.
    InputLines() {
        std::thread([lines = lines_] {
            std::string line;
            while (std::getline(std::cin, line)) {
                lines->add(line);
            }
            lines->end();
        }).detach();
    }

    // The next line that has arrived, without waiting.
    std::optional<std::string> take() {
        const std::lock_guard lock(lines_->mutex);
        return lines_->pop();
    }

    // Waits for the next line; nullopt at the end of input.
    std::optional<std::string> wait() {
        std::unique_lock lock(lines_->mutex);
        lines_->arrived.wait(lock, [this] {
            return lines_->ended || !lines_->waiting.empty();
        });
        return lines_->pop();
    }

  private:
    struct Lines {
        std::mutex mutex;
        std::condition_variable arrived;
        std::deque<std::string> waiting;
        bool ended = false;

        void add(const std::string& line) {
            const std::lock_guard lock(mutex);
            waiting.push_back(line);
            arrived.notify_one();
        }
        void end() {
            const std::lock_guard lock(mutex);
            ended = true;
            arrived.notify_one();
        }
        // With `mutex` held.
        std::optional<std::string> pop() {
            if (waiting.empty()) {
                return std::nullopt;
            }
            std::string line = std::move(waiting.front());
            waiting.pop_front();
            return line;
        }
    };

    std::shared_ptr<Lines> lines_ = std::make_shared<Lines>();
};

Words words_of(const std::string& line) {
    std::string error;
    const std::optional<lucent::json::Value> value = lucent::json::parse(line, error);
    if (!value || value->array() == nullptr) {
        throw NotACommand("a session's command is a JSON array of words" +
                          (error.empty() ? "" : ": " + error));
    }
    Words words;
    for (const lucent::json::Value& word : *value->array()) {
        if (word.string() == nullptr) {
            throw NotACommand("a session's command is a JSON array of words");
        }
        words.push_back(*word.string());
    }
    return words;
}

// Runs one line of a session; what stops it becomes an `error` line.
void answer(WorkshopCommands& commands, const std::string& line) {
    try {
        commands.run(words_of(line));
    } catch (const account::SignInsRefused&) {
        throw;
    } catch (const account::SignInEnded&) {
        throw;
    } catch (const std::exception& failure) {
        lucent::error("workshop", "{}", failure.what());
        print_line("{\"event\":\"error\",\"message\":" + lucent::text::json_quote(failure.what()) +
                   "}");
    }
}

int session(const Config& config) {
    WorkshopCommands commands(config);
    InputLines input;
    const auto answer_arrived = [&commands, &input] {
        while (const std::optional<std::string> line = input.take()) {
            answer(commands, *line);
        }
    };
    while (!commands.disconnected()) {
        answer_arrived();
        if (commands.sync_waiting()) {
            commands.sync_next(answer_arrived);
        } else if (const std::optional<std::string> line = input.wait()) {
            answer(commands, *line);
        } else {
            return 0;
        }
    }
    return 1;
}

} // namespace

std::optional<int> workshop(const Config& config, const std::vector<std::string>& arguments) {
    if (arguments.size() == 1 && arguments[0] == "session") {
        return session(config);
    }
    bool done = true;
    try {
        WorkshopCommands commands(config);
        commands.run(arguments);
        while (commands.sync_waiting()) {
            done = commands.sync_next([] {
            }) && done;
        }
    } catch (const NotACommand& mistake) {
        lucent::error("workshop", "{}", mistake.what());
        return std::nullopt;
    }
    return done ? 0 : 1;
}

} // namespace fumarole::cli
