// old_client_probe.exe <steamclient.dll> <empty folder>: what a 2010 steam_api does with the
// steamclient. Asks CreateInterface for SteamClient010 and calls all 24 of its slots by number, in
// the order and with the arguments LIMBO's steam_api.dll (32-bit) uses in SteamAPI_Init and
// SteamAPI_Shutdown, the rest between them. On x86 each call must leave the stack where it was.
// The empty folder stands in for fumarole's config and data, so nothing signs in. Exit 0 when every
// slot answered as expected.
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef __i386__
#define PROBE_THISCALL __thiscall
#else
#define PROBE_THISCALL
#endif

namespace fumarole::probe {

namespace {

constexpr int kLimbo = 48000;

std::uintptr_t stack_pointer() {
    std::uintptr_t value = 0;
#ifdef __i386__
    __asm__ volatile("movl %%esp, %0" : "=r"(value));
#endif
    return value;
}

// A slot called as an MSVC caller does. A callee that pops another number of words leaves this
// frame unusable, so the probe ends there.
template <class R, class... Args>
[[gnu::noinline]] R call(void* object, std::size_t slot, Args... args) {
    void* const* vtable = *static_cast<void* const**>(object);
    auto method = reinterpret_cast<R(PROBE_THISCALL*)(void*, Args...)>(vtable[slot]);
    const std::uintptr_t before = stack_pointer();
    R result = method(object, args...);
    if (stack_pointer() != before) {
        std::fprintf(stderr, "slot %u moved the stack\n", static_cast<unsigned>(slot));
        std::_Exit(1);
    }
    return result;
}

class Probe {
  public:
    explicit Probe(void* client) : client_(client) {
    }

    int run() {
        const int pipe = call<int>(client_, 0);
        expect(pipe != 0, "slot 0 CreateSteamPipe");
        const int user = call<int>(client_, 2, pipe);
        expect(user != 0, "slot 2 ConnectToGlobalUser");

        void* account = fetch(5, user, pipe, "SteamUser014");
        fetch(8, user, pipe, "SteamFriends008");
        void* utils = call<void*>(client_, 9, pipe, "SteamUtils005");
        expect(utils != nullptr, "slot 9 SteamUtils005");
        fetch(10, user, pipe, "SteamMatchMaking008");
        fetch(12, user, pipe, "SteamMatchMakingServers002");
        fetch(14, user, pipe, "STEAMUSERSTATS_INTERFACE_VERSION009");
        fetch(16, user, pipe, "STEAMAPPS_INTERFACE_VERSION004");
        fetch(17, user, pipe, "SteamNetworking004");
        fetch(18, user, pipe, "STEAMREMOTESTORAGE_INTERFACE_VERSION004");
        if (utils != nullptr) {
            expect(call<int>(utils, 9) == kLimbo, "SteamUtils005 slot 9 GetAppID");
        }
        if (account != nullptr) {
            expect(call<int>(account, 0) == user, "SteamUser014 slot 0 GetHSteamUser");
            std::uint64_t steam_id = ~0ULL;
            expect(call<std::uint64_t*>(account, 2, &steam_id) == &steam_id && steam_id == 0,
                   "SteamUser014 slot 2 GetSteamID");
        }

        int server_pipe = 0;
        const int server = call<int>(client_, 3, &server_pipe, 3);
        expect(server != 0 && server_pipe != 0, "slot 3 CreateLocalUser");
        fetch(6, server, server_pipe, "SteamGameServer010");
        fetch(15, server, server_pipe, "SteamGameServerStats001");
        fetch(13, user, pipe, "STEAMAPPS_INTERFACE_VERSION004");
        fetch(23, user, pipe, "STEAMHTTP_INTERFACE_VERSION001");
        expect(call<void*>(client_, 11, server, server_pipe, "SteamMasterServerUpdater001") ==
                   nullptr,
               "slot 11, the retired master server updater");
        call<int>(client_, 7, 0U, 0);
        call<int>(client_, 19);
        call<int>(client_, 20);
        call<int>(client_, 21, static_cast<void*>(nullptr));

        call<int>(client_, 4, server_pipe, server);
        expect(call<bool>(client_, 1, server_pipe), "slot 1 BReleaseSteamPipe");
        call<int>(client_, 4, pipe, user);
        expect(!call<bool>(client_, 22), "slot 22 with a pipe open");
        expect(call<bool>(client_, 1, pipe), "slot 1 BReleaseSteamPipe");
        expect(call<bool>(client_, 22), "slot 22 BShutdownIfAllPipesClosed");
        std::printf("SteamClient010: %d checks, %d failed\n", checks_, failed_);
        return failed_ == 0 ? 0 : 1;
    }

  private:
    void* fetch(std::size_t slot, int user, int pipe, const char* version) {
        void* object = call<void*>(client_, slot, user, pipe, version);
        expect(object != nullptr, version);
        return object;
    }
    void expect(bool met, const char* what) {
        ++checks_;
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed_;
        }
    }

    void* client_;
    int checks_ = 0;
    int failed_ = 0;
};

int run(const char* dll_path, const char* empty_folder) {
    _putenv_s("FUMAROLE_CONFIG_DIR", empty_folder);
    _putenv_s("FUMAROLE_DATA_DIR", empty_folder);
    _putenv_s("SteamAppId", "48000");
    HMODULE dll = LoadLibraryA(dll_path);
    if (dll == nullptr) {
        std::fprintf(stderr, "cannot load %s (error %lu)\n", dll_path, GetLastError());
        return 1;
    }
    auto create = reinterpret_cast<void*(__cdecl*)(const char*, int*)>(
        reinterpret_cast<void*>(GetProcAddress(dll, "CreateInterface")));
    void* client = create == nullptr ? nullptr : create("SteamClient010", nullptr);
    if (client == nullptr) {
        std::fprintf(stderr, "no SteamClient010\n");
        return 1;
    }
    return Probe(client).run();
}

} // namespace

} // namespace fumarole::probe

int main(int argc, char** argv) {
    if (argc != 3 || std::strcmp(argv[1], "--help") == 0) {
        std::printf(
            "usage: old_client_probe <steamclient.dll> <empty folder>\n"
            "Calls every SteamClient010 slot as a 2010 steam_api does; signs in nowhere.\n");
        return argc == 2 && std::strcmp(argv[1], "--help") == 0 ? 0 : 2;
    }
    return fumarole::probe::run(argv[1], argv[2]);
}
