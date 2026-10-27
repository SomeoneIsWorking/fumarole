#pragma once

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace fumarole::cm {

// A client WebSocket over libcurl carrying whole binary messages; safe to send and receive from
// different threads.
class WebSocket {
  public:
    explicit WebSocket(const std::string& url);
    ~WebSocket();
    WebSocket(const WebSocket&) = delete;
    WebSocket& operator=(const WebSocket&) = delete;

    void send(std::string_view message);
    // A complete message, or nullopt if none arrived within the timeout. Throws once closed.
    std::optional<std::string> receive(std::chrono::milliseconds timeout);

  private:
    bool wait_readable(std::chrono::milliseconds timeout);
    bool wait_writable();

    void* curl_ = nullptr;
    std::mutex mutex_;
    std::string partial_;
};

} // namespace fumarole::cm
