// start_channel_check.exe: asks a StartChannel as a game with Custom Executable Generation does.
// Exit 0 when all holds.
#include "launcher/owned_handle.h"
#include "launcher/start_channel.h"
#include "launcher/start_channel_contract.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

namespace fumarole::launcher {

namespace {

constexpr DWORD kAnswerMilliseconds = 8000;
constexpr DWORD kSilenceMilliseconds = 500;
constexpr int kRepeats = 5;
constexpr DWORD kAddress = 4198400;

// The game's side: opens the objects by name, as they are or new, and writes its requests.
class Game {
  public:
    explicit Game(std::string file)
        : file_(std::move(file)),
          written_(CreateSemaphoreW(nullptr, 0, kStartRequestLimit, kStartRequestWritten)),
          free_(CreateSemaphoreW(nullptr, 1, kStartRequestLimit, kStartRequestFree)),
          memory_(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                     kStartRequestSize, kStartRequestMemory)) {
    }

    // Writes a request once the memory is free; false when it stays taken.
    bool ask(const std::string& event) const {
        if (WaitForSingleObject(free_.get(), kAnswerMilliseconds) != WAIT_OBJECT_0) {
            return false;
        }
        void* view = MapViewOfFile(memory_.get(), FILE_MAP_WRITE, 0, 0, kStartRequestSize);
        if (view == nullptr) {
            return false;
        }
        const StartRequestHead head{GetCurrentProcessId(), kAddress};
        std::string request(sizeof head, '\0');
        std::memcpy(request.data(), &head, sizeof head);
        request += file_;
        request += '\0' + event + '\0' + "STEAM_TERM_EVENT_1_1" + '\0';
        std::memcpy(view, request.data(), request.size());
        UnmapViewOfFile(view);
        return ReleaseSemaphore(written_.get(), 1, nullptr) != 0;
    }

  private:
    std::string file_;
    OwnedHandle written_;
    OwnedHandle free_;
    OwnedHandle memory_;
};

OwnedHandle event_named(const std::string& name) {
    return OwnedHandle(CreateEventA(nullptr, FALSE, FALSE, name.c_str()));
}

bool set_within(const OwnedHandle& event, DWORD milliseconds) {
    return WaitForSingleObject(event.get(), milliseconds) == WAIT_OBJECT_0;
}

int check() {
    int failed = 0;
    const auto expect = [&failed](bool met, const char* what) {
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed;
        }
    };
    const std::string pid = std::to_string(GetCurrentProcessId());
    const std::string own = kStartEventPrefix + pid + "_" + std::to_string(kAddress);
    const std::string foreign = std::string(kStartEventPrefix) + "1_1";
    const OwnedHandle own_event = event_named(own);
    const OwnedHandle foreign_event = event_named(foreign);

    const OwnedHandle job(CreateJobObjectW(nullptr, nullptr));
    const OwnedHandle other_job(CreateJobObjectW(nullptr, nullptr));
    expect(AssignProcessToJobObject(job.get(), GetCurrentProcess()) != 0, "a launch's own job");
    std::optional<StartChannel> channel(std::in_place, job.get());
    std::optional<StartChannel> other(std::in_place, other_job.get());
    const std::string file = "start_channel_check." + pid + kStartFileSuffix;
    std::ofstream(file) << "a game's account of its start";
    const Game game(file);
    expect(game.ask(own) && set_within(own_event, kAnswerMilliseconds), "a request is answered");
    expect(game.ask(own) && set_within(own_event, kAnswerMilliseconds), "and the next one");
    expect(!std::filesystem::exists(file), "the game's file is gone, as after Steam");
    expect(!set_within(foreign_event, 0), "another process's event stays unset");
    expect(game.ask(foreign) && !set_within(foreign_event, kSilenceMilliseconds),
           "an event of another process is refused");
    expect(game.ask(own) && set_within(own_event, kAnswerMilliseconds),
           "the memory is free again after a refusal");
    for (int i = 0; i < kRepeats; ++i) {
        expect(game.ask(own) && set_within(own_event, kAnswerMilliseconds),
               "the game's own launch answers, whichever sees the request first");
    }
    channel.reset();
    expect(game.ask(own) && !set_within(own_event, kSilenceMilliseconds),
           "another launch does not answer");
    expect(game.ask(own), "and frees the memory after a while");
    other.reset();
    expect(!set_within(own_event, kSilenceMilliseconds), "nobody answers once the channel is gone");
    std::printf("%d failed\n", failed);
    return failed == 0 ? 0 : 1;
}

} // namespace

} // namespace fumarole::launcher

int main() {
    try {
        return fumarole::launcher::check();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
