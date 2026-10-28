#pragma once

#include <chrono>
#include <string>

namespace fumarole::net {

struct HttpResponse {
    long status = 0;
    std::string body;
};

// One libcurl easy handle reused across requests, so connections to the same host stay alive. Not
// shared between threads.
class HttpClient {
  public:
    HttpClient();
    ~HttpClient();
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    // Throws on a transport failure; any HTTP status is returned.
    HttpResponse get(const std::string& url, std::chrono::seconds timeout);

  private:
    void* curl_ = nullptr;
};

} // namespace fumarole::net
