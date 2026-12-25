#include "platform/program.h"

#ifdef __APPLE__
#include <crt_externs.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace fumarole::platform {

namespace {

char** own_environment() {
#ifdef __APPLE__
    return *_NSGetEnviron();
#else
    return environ;
#endif
}

bool names(std::string_view variable, std::string_view name) {
    return variable.starts_with(name) && variable.substr(name.size()).starts_with('=');
}

} // namespace

Program::Program(std::vector<std::string> command,
                 const std::vector<std::pair<std::string, std::string>>& environment)
    : words_(std::move(command)) {
    if (words_.empty()) {
        throw std::runtime_error("no program to start");
    }
    argv_.reserve(words_.size() + 2);
    argv_.push_back(words_.front().data());
    for (std::string& word : words_) {
        argv_.push_back(word.data());
    }
    argv_.push_back(nullptr);

    for (char** variable = own_environment(); variable != nullptr && *variable != nullptr;
         ++variable) {
        variables_.emplace_back(*variable);
    }
    for (const auto& [name, value] : environment) {
        std::erase_if(variables_, [&name](const std::string& variable) {
            return names(variable, name);
        });
        variables_.push_back(std::format("{}={}", name, value));
    }
    envp_.reserve(variables_.size() + 1);
    for (std::string& variable : variables_) {
        envp_.push_back(variable.data());
    }
    envp_.push_back(nullptr);
}

} // namespace fumarole::platform
