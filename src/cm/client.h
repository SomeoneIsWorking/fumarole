#pragma once

#include "cm/emsg.h"
#include "cm/web_socket.h"

#include <steammessages_base.pb.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace google::protobuf {
class MessageLite;
}

namespace fumarole::cm {

struct Packet {
    EMsg emsg{};
    CMsgProtoBufHeader header;
    std::string body;

    int eresult() const {
        return header.eresult();
    }
    template <class Message> Message parse() const {
        Message message;
        if (!message.ParseFromString(body)) {
            throw std::runtime_error("malformed body for EMsg " +
                                     std::to_string(static_cast<std::uint32_t>(emsg)));
        }
        return message;
    }
};

// Responses addressed to one job id; a request can be answered by several packets.
class Job {
  public:
    // The next answer; throws when none comes in time or the job failed.
    Packet next(std::chrono::milliseconds timeout);
    // An answer from Steam. DestJobFailed, which has no body, fails the job.
    void deliver(Packet packet);
    void fail(const std::string& reason);

  private:
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Packet> packets_;
    std::string failure_;
};

// One signed or unsigned connection to a Steam CM over WebSocket, with a reader thread that routes
// job responses, one-shot expectations and per-EMsg handlers.
class Client {
  public:
    using Handler = std::function<void(const Packet&)>;

    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // Handlers run on the reader thread.
    void on(EMsg emsg, Handler handler);
    // Called on the reader thread when the connection is lost.
    void on_lost(std::function<void()> handler);
    // Stops the reader thread: no handler runs after it returns.
    void stop();
    std::future<Packet> expect(EMsg emsg);

    void send(EMsg emsg, const google::protobuf::MessageLite& body);
    void send(EMsg emsg, const CMsgProtoBufHeader& header,
              const google::protobuf::MessageLite& body);
    // Sends the session's last message (a log off); the server closing the connection after it is
    // expected, not a failure.
    void send_last(EMsg emsg, const google::protobuf::MessageLite& body);
    std::shared_ptr<Job> start_job(EMsg emsg, const google::protobuf::MessageLite& body);
    Packet call(EMsg emsg, const google::protobuf::MessageLite& body,
                std::chrono::milliseconds timeout);
    // A call Steam routes to an app's back-end server (leaderboards): `routing_appid` set.
    Packet call_for_app(EMsg emsg, std::uint32_t app_id, const google::protobuf::MessageLite& body,
                        std::chrono::milliseconds timeout);
    // Unified service method ("Authentication.PollAuthSessionStatus#1").
    Packet call_service(std::string_view method, const google::protobuf::MessageLite& request,
                        bool authenticated, std::chrono::milliseconds timeout);
    // Unified service notification: no job, no response.
    void notify_service(std::string_view method, const google::protobuf::MessageLite& request);

    void start_heartbeat(std::chrono::seconds interval);
    bool connected() const {
        return !closed_.load();
    }
    const std::string& server() const {
        return server_;
    }

  private:
    std::shared_ptr<Job> register_job(CMsgProtoBufHeader& header);
    void send_frame(EMsg emsg, const CMsgProtoBufHeader& header,
                    const google::protobuf::MessageLite& body);
    CMsgProtoBufHeader session_header();
    void reader_loop();
    void handle_frame(std::string_view frame);
    void dispatch(Packet packet);
    void fail_all(const std::string& reason);

    std::string server_;
    std::unique_ptr<WebSocket> socket_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> closed_{false};
    std::atomic<bool> closing_{false};

    std::mutex mutex_;
    std::map<std::uint64_t, std::weak_ptr<Job>> jobs_;
    std::map<EMsg, Handler> handlers_;
    std::multimap<EMsg, std::promise<Packet>> expectations_;
    std::function<void()> on_lost_;
    std::uint64_t next_job_id_ = 1;
    std::uint64_t steam_id_ = 0;
    std::int32_t session_id_ = 0;
    std::chrono::seconds heartbeat_interval_{0};
    std::chrono::steady_clock::time_point last_heartbeat_;
    std::string failure_;

    std::thread reader_;
};

} // namespace fumarole::cm
