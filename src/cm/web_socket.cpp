#include "cm/web_socket.h"

#include "net/tls_roots.h"

#include <curl/curl.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <fcntl.h>
#include <poll.h>
#endif

#include <array>
#include <stdexcept>

namespace fumarole::cm {

namespace {

CURL* handle(void* curl) {
    return static_cast<CURL*>(curl);
}

bool has_flag(const curl_ws_frame& frame, unsigned flag) {
    return (static_cast<unsigned>(frame.flags) & flag) != 0;
}

curl_socket_t socket_of(CURL* curl) {
    curl_socket_t sock = CURL_SOCKET_BAD;
    if (curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &sock) != CURLE_OK) {
        return CURL_SOCKET_BAD;
    }
    return sock;
}

// A game started while the connection is up must not inherit it.
int keep_from_children(void*, curl_socket_t sock, curlsocktype) {
#ifndef _WIN32
    if (::fcntl(sock, F_SETFD, FD_CLOEXEC) != 0) {
        return CURL_SOCKOPT_ERROR;
    }
#else
    static_cast<void>(sock);
#endif
    return CURL_SOCKOPT_OK;
}

// Whether the socket became ready for `events` (POLLIN or POLLOUT) within the timeout.
bool wait_socket(curl_socket_t sock, short events, std::chrono::milliseconds timeout) {
    if (sock == CURL_SOCKET_BAD) {
        throw std::runtime_error("WebSocket has no socket");
    }
#ifdef _WIN32
    WSAPOLLFD fd{};
    fd.fd = sock;
    fd.events = events;
    return WSAPoll(&fd, 1, static_cast<INT>(timeout.count())) > 0;
#else
    pollfd fd{};
    fd.fd = sock;
    fd.events = events;
    return poll(&fd, 1, static_cast<int>(timeout.count())) > 0;
#endif
}

} // namespace

WebSocket::WebSocket(const std::string& url) : curl_(curl_easy_init()) {
    if (curl_ == nullptr) {
        throw std::runtime_error("curl_easy_init failed");
    }
    CURL* curl = handle(curl_);
    net::use_system_roots(curl);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_SOCKOPTFUNCTION, keep_from_children);
    CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        curl_easy_cleanup(curl);
        curl_ = nullptr;
        throw std::runtime_error("WebSocket connect to " + url +
                                 " failed: " + curl_easy_strerror(rc));
    }
}

WebSocket::~WebSocket() {
    if (curl_ != nullptr) {
        size_t sent = 0;
        curl_ws_send(handle(curl_), "", 0, &sent, 0, CURLWS_CLOSE);
        curl_easy_cleanup(handle(curl_));
    }
}

bool WebSocket::wait_readable(std::chrono::milliseconds timeout) {
    return wait_socket(socket_of(handle(curl_)), POLLIN, timeout);
}

bool WebSocket::wait_writable() {
    return wait_socket(socket_of(handle(curl_)), POLLOUT, std::chrono::seconds(5));
}

void WebSocket::send(std::string_view message) {
    std::lock_guard lock(mutex_);
    size_t offset = 0;
    while (true) {
        size_t sent = 0;
        CURLcode rc = curl_ws_send(handle(curl_), message.data() + offset, message.size() - offset,
                                   &sent, 0, CURLWS_BINARY);
        offset += sent;
        if (rc == CURLE_OK && offset == message.size()) {
            return;
        }
        if (rc != CURLE_OK && rc != CURLE_AGAIN) {
            throw std::runtime_error(std::string("WebSocket send failed: ") +
                                     curl_easy_strerror(rc));
        }
        if (!wait_writable()) {
            throw std::runtime_error("WebSocket send timed out");
        }
    }
}

std::optional<std::string> WebSocket::receive(std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, 65536> buffer{};
    while (true) {
        {
            std::lock_guard lock(mutex_);
            size_t got = 0;
            const curl_ws_frame* meta = nullptr;
            CURLcode rc = curl_ws_recv(handle(curl_), buffer.data(), buffer.size(), &got, &meta);
            if (rc == CURLE_OK && meta != nullptr) {
                if (has_flag(*meta, CURLWS_CLOSE)) {
                    throw std::runtime_error("WebSocket closed by server");
                }
                if (has_flag(*meta, CURLWS_BINARY) || has_flag(*meta, CURLWS_TEXT) ||
                    has_flag(*meta, CURLWS_CONT)) {
                    partial_.append(buffer.data(), got);
                    if (meta->bytesleft == 0 && !has_flag(*meta, CURLWS_CONT)) {
                        std::string message;
                        message.swap(partial_);
                        return message;
                    }
                }
                continue;
            }
            if (rc != CURLE_AGAIN) {
                throw std::runtime_error(std::string("WebSocket receive failed: ") +
                                         curl_easy_strerror(rc));
            }
        }
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return std::nullopt;
        }
        wait_readable(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now));
    }
}

} // namespace fumarole::cm
