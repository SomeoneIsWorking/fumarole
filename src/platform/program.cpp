#include "platform/program.h"

#include <stdexcept>
#include <utility>

namespace fumarole::platform {

Program::Program(std::vector<std::string> command) : words_(std::move(command)) {
    if (words_.empty()) {
        throw std::runtime_error("no program to start");
    }
    argv_.reserve(words_.size() + 2);
    argv_.push_back(words_.front().data());
    for (std::string& word : words_) {
        argv_.push_back(word.data());
    }
    argv_.push_back(nullptr);
}

} // namespace fumarole::platform
