#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::net {

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;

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
    HttpResponse get(const std::string& url, std::chrono::seconds timeout,
                     const HttpHeaders& headers = {});
    // Any method with `body` sent as is; headers go out exactly as given, curl adds none of its own
    // content type or `Expect`.
    HttpResponse send(const std::string& method, const std::string& url, const std::string& body,
                      std::chrono::seconds timeout, const HttpHeaders& headers);

  private:
    void* curl_ = nullptr;
};

} // namespace fumarole::net
