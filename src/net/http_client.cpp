#include "net/http_client.h"

#include <curl/curl.h>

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

} // namespace

HttpClient::HttpClient() : curl_(curl_easy_init()) {
    if (curl_ == nullptr) {
        throw std::runtime_error("curl_easy_init failed");
    }
}

HttpClient::~HttpClient() {
    curl_easy_cleanup(static_cast<CURL*>(curl_));
}

HttpResponse HttpClient::get(const std::string& url, std::chrono::seconds timeout,
                             const HttpHeaders& headers) {
    auto* curl = static_cast<CURL*>(curl_);
    std::unique_ptr<curl_slist, HeaderListFree> header_list;
    for (const auto& [name, value] : headers) {
        std::string line = name;
        line += ": ";
        line += value;
        curl_slist* grown = curl_slist_append(header_list.get(), line.c_str());
        if (grown == nullptr) {
            throw std::runtime_error("curl_slist_append failed");
        }
        // The list grew in place or was created: either way `grown` is its head.
        curl_slist* previous = header_list.release();
        static_cast<void>(previous);
        header_list.reset(grown);
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list.get());
    HttpResponse response;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, static_cast<long>(timeout.count()));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "fumarole");
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
    if (rc != CURLE_OK) {
        throw std::runtime_error("GET " + url + " failed: " + curl_easy_strerror(rc));
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    return response;
}

} // namespace fumarole::net
