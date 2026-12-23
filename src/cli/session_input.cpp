#include "cli/session_input.h"

#include <lucent/json.h>

#include <condition_variable>
#include <cstdio>
#include <deque>
#include <iostream>
#include <mutex>
#include <thread>
#include <utility>

namespace fumarole::cli {

struct InputLines::Lines {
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
};

InputLines::InputLines() : lines_(std::make_shared<Lines>()) {
    std::thread([lines = lines_] {
        std::string line;
        while (std::getline(std::cin, line)) {
            lines->add(line);
        }
        lines->end();
    }).detach();
}

std::optional<std::string> InputLines::take() {
    const std::lock_guard lock(lines_->mutex);
    if (lines_->waiting.empty()) {
        return std::nullopt;
    }
    std::string line = std::move(lines_->waiting.front());
    lines_->waiting.pop_front();
    return line;
}

std::optional<std::string> InputLines::wait() {
    static_cast<void>(wait_for([] {
        return false;
    }));
    return take();
}

bool InputLines::wait_for(const std::function<bool()>& other) {
    std::unique_lock lock(lines_->mutex);
    lines_->arrived.wait(lock, [this, &other] {
        return lines_->ended || !lines_->waiting.empty() || other();
    });
    return !lines_->ended || !lines_->waiting.empty();
}

void InputLines::wake() {
    const std::lock_guard lock(lines_->mutex);
    lines_->arrived.notify_one();
}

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

void print_line(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

} // namespace fumarole::cli
