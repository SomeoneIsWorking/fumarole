#include "launcher/start_channel.h"

#include "launcher/report.h"
#include "launcher/start_channel_contract.h"

#include <array>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

namespace fumarole::launcher {

namespace {

// How long a request of another launch is handed on before the memory is freed for the next one,
// and the pause that lets the other channel take it.
constexpr ULONGLONG kHandOnMilliseconds = 5000;
constexpr DWORD kHandOnPause = 50;

struct StartRequest {
    DWORD pid = 0;
    std::string file;
    std::string event;
};

// The request in `memory`; nullopt when it does not have the form the games write.
std::optional<StartRequest> read_request(HANDLE memory) {
    const void* view = MapViewOfFile(memory, FILE_MAP_READ, 0, 0, kStartRequestSize);
    if (view == nullptr) {
        return std::nullopt;
    }
    std::array<char, kStartRequestSize> bytes{};
    std::memcpy(bytes.data(), view, bytes.size());
    UnmapViewOfFile(view);

    StartRequestHead head{};
    std::memcpy(&head, bytes.data(), sizeof head);
    // Two texts closed by a zero: the game's file, then the event.
    const std::string_view texts = std::string_view(bytes.data(), bytes.size()).substr(sizeof head);
    const std::size_t file_end = texts.find('\0');
    if (file_end == std::string_view::npos) {
        return std::nullopt;
    }
    const std::size_t event = file_end + 1;
    const std::size_t event_end = texts.find('\0', event);
    if (event_end == std::string_view::npos) {
        return std::nullopt;
    }
    StartRequest request{head.pid, std::string(texts.substr(0, file_end)),
                         std::string(texts.substr(event, event_end - event))};
    const std::string pid = std::to_string(head.pid);
    if (!request.file.ends_with("." + pid + kStartFileSuffix) ||
        !request.event.starts_with(kStartEventPrefix + pid + "_")) {
        return std::nullopt;
    }
    return request;
}

} // namespace

StartChannel::StartChannel(HANDLE job)
    : job_(job), written_(CreateSemaphoreW(nullptr, 0, kStartRequestLimit, kStartRequestWritten)),
      free_(CreateSemaphoreW(nullptr, 1, kStartRequestLimit, kStartRequestFree)),
      memory_(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                 kStartRequestSize, kStartRequestMemory)),
      stop_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
    if (!written_.valid() || !free_.valid() || !memory_.valid() || !stop_.valid()) {
        report(L"cannot open the start check's channel");
        return;
    }
    server_ = std::thread([this] {
        serve();
    });
}

StartChannel::~StartChannel() {
    if (server_.joinable()) {
        SetEvent(stop_.get());
        server_.join();
    }
}

void StartChannel::serve() const {
    const std::array<HANDLE, 2> waits{stop_.get(), written_.get()};
    ULONGLONG handed_on_since = 0;
    while (WaitForMultipleObjects(static_cast<DWORD>(waits.size()), waits.data(), FALSE,
                                  INFINITE) == WAIT_OBJECT_0 + 1) {
        if (!answer()) {
            const ULONGLONG now = GetTickCount64();
            handed_on_since = handed_on_since == 0 ? now : handed_on_since;
            if (now - handed_on_since < kHandOnMilliseconds) {
                ReleaseSemaphore(written_.get(), 1, nullptr);
                WaitForSingleObject(stop_.get(), kHandOnPause);
                continue;
            }
            note(L"a start check of no launch here is left unanswered");
        }
        handed_on_since = 0;
        ReleaseSemaphore(free_.get(), 1, nullptr);
    }
}

bool StartChannel::is_own(DWORD pid) const {
    // Wine does not take the limited right for this question.
    const OwnedHandle process(OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid));
    BOOL inside = FALSE;
    return process.valid() && IsProcessInJob(process.get(), job_, &inside) != 0 && inside != FALSE;
}

bool StartChannel::answer() const {
    const std::optional<StartRequest> request = read_request(memory_.get());
    if (!request) {
        note(L"a start check of an unknown form is left unanswered");
        return true;
    }
    if (!is_own(request->pid)) {
        return false;
    }
    DeleteFileA(request->file.c_str());
    const OwnedHandle event(OpenEventA(EVENT_MODIFY_STATE, FALSE, request->event.c_str()));
    if (!event.valid() || SetEvent(event.get()) == 0) {
        report(L"cannot answer the start check of process " + std::to_wstring(request->pid));
        return true;
    }
    note(L"answered the start check of process " + std::to_wstring(request->pid));
    return true;
}

} // namespace fumarole::launcher
