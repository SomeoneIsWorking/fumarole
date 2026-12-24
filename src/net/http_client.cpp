#include "net/http_client.h"

#include "net/tls_roots.h"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <stdexcept>

namespace fumarole::net {

namespace {

size_t append_body(char* data, size_t size, size_t count, void* user) {
    static_cast<std::string*>(user)->append(data, size * count);
    return size * count;
}

struct HeaderListFree {
    void operator()(curl_slist* list) const {
        curl_slist_free_all(list);
    }
};

using HeaderList = std::unique_ptr<curl_slist, HeaderListFree>;

void append_header(HeaderList& list, const std::string& line) {
    curl_slist* grown = curl_slist_append(list.get(), line.c_str());
    if (grown == nullptr) {
        throw std::runtime_error("curl_slist_append failed");
    }
    // The list grew in place or was created: either way `grown` is its head.
    curl_slist* previous = list.release();
    static_cast<void>(previous);
    list.reset(grown);
}

bool has_header(const HttpHeaders& headers, std::string_view name) {
    return std::ranges::any_of(headers, [name](const auto& header) {
        return std::ranges::equal(header.first, name, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    });
}

} // namespace

HttpClient::HttpClient() : curl_(curl_easy_init()) {
    if (curl_ == nullptr) {
        throw std::runtime_error("curl_easy_init failed");
    }
    use_system_roots(curl_);
}

HttpClient::~HttpClient() {
    curl_easy_cleanup(static_cast<CURL*>(curl_));
}

HttpResponse HttpClient::get(const std::string& url, std::chrono::seconds timeout,
                             const HttpHeaders& headers) {
    return send("GET", url, {}, timeout, headers);
}

HttpResponse HttpClient::send(const std::string& method, const std::string& url,
                              const std::string& body, std::chrono::seconds timeout,
                              const HttpHeaders& headers) {
    auto* curl = static_cast<CURL*>(curl_);
    HeaderList header_list;
    for (const auto& [name, value] : headers) {
        std::string line = name;
        line += ": ";
        line += value;
        append_header(header_list, line);
    }
    bool has_body = method != "GET" && method != "HEAD";
    if (has_body) {
        // An empty value removes the header curl would add itself.
        if (!has_header(headers, "Content-Type")) {
            append_header(header_list, "Content-Type:");
        }
        append_header(header_list, "Expect:");
    }
    HttpResponse response;
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list.get());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    if (has_body) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    } else {
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method == "GET" ? nullptr : method.c_str());
        curl_easy_setopt(curl, CURLOPT_NOBODY, method == "HEAD" ? 1L : 0L);
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, static_cast<long>(timeout.count()));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "fumarole");
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(curl, CURLOPT_NOBODY, 0L);
    if (rc != CURLE_OK) {
        throw std::runtime_error(method + " " + url + " failed: " + curl_easy_strerror(rc));
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    return response;
}

} // namespace fumarole::net
