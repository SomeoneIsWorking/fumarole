#include "launch/steam_host.h"

#include "launch/process_group.h"
#include "launch/stop_catcher.h"

#include <lucent/log.h>

#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace fumarole::launch {

namespace {

// The service a Mac libsteam_api asks for the running Steam's pid and path (CIPCToolMachClient).
constexpr const char* kIpcToolService = "com.valvesoftware.steam.ipctool";
// Its requests (CSimpleMachClient), each a 32-byte message with the command at byte 24:
// - version: the client's protocol version (104) at byte 28, which the reply must echo there or
//   the client logs "ipcserver restart: expected: 104, got: 0" and sends kill;
// - kill: one way, asks a stale server to quit; it gets no reply;
// - GetSteamPath: the reply carries Steam's pid at byte 28 and its path at 32.
constexpr std::int32_t kVersion = 100001;
constexpr std::int32_t kKill = 100000;
constexpr std::int32_t kGetSteamPath = 14;
// The client's receive buffer is 0x228 bytes and the kernel appends an 8-byte trailer.
constexpr std::size_t kMaxReply = 0x220;
// The name the reply gives Steam's executable: the client swaps the last path component for
// steamclient.dylib, so only its directory matters.
constexpr const char* kSteamExecutable = "steam_osx";
constexpr mach_msg_timeout_t kReceiveTimeoutMs = 200;
constexpr mach_msg_timeout_t kSendTimeoutMs = 1000;

struct Request {
    mach_msg_header_t header;
    std::int32_t command;
    std::int32_t argument;
    char rest[1024];
    mach_msg_trailer_t trailer;
};

struct Reply {
    mach_msg_header_t header;
    std::int32_t command;
    std::int32_t value; // the pid, or the echoed version
    char path[kMaxReply - sizeof(mach_msg_header_t) - 2 * sizeof(std::int32_t)];
};
static_assert(sizeof(Reply) == kMaxReply);
static_assert(offsetof(Reply, value) == 28 && offsetof(Reply, path) == 32);

// Serves GetSteamPath on the checked-in port until stopped.
class IpcToolServer {
  public:
    IpcToolServer(mach_port_t port, std::string steam_path)
        : port_(port), steam_path_(std::move(steam_path)), thread_([this] {
              serve();
          }) {
    }
    ~IpcToolServer() {
        stop_ = true;
        thread_.join();
        mach_port_mod_refs(mach_task_self(), port_, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    IpcToolServer(const IpcToolServer&) = delete;
    IpcToolServer& operator=(const IpcToolServer&) = delete;

  private:
    void serve() {
        while (!stop_) {
            Request request{};
            kern_return_t received =
                mach_msg(&request.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(request),
                         port_, kReceiveTimeoutMs, MACH_PORT_NULL);
            if (received == MACH_RCV_TIMED_OUT) {
                continue;
            }
            if (received != MACH_MSG_SUCCESS) {
                lucent::warn("steam-host", "ipctool receive failed: {:#x}",
                             static_cast<unsigned>(received));
                continue;
            }
            answer(request);
        }
    }

    void answer(Request& request) {
        const bool has_body = request.header.msgh_size >= offsetof(Request, rest);
        const std::int32_t command = has_body ? request.command : -1;
        if (command == kKill) {
            lucent::warn("steam-host", "the game asked the Steam service to restart; ignored");
            mach_msg_destroy(&request.header);
            return;
        }
        if (request.header.msgh_remote_port == MACH_PORT_NULL) {
            mach_msg_destroy(&request.header);
            return;
        }
        Reply reply{};
        reply.command = command;
        std::size_t size = offsetof(Reply, path);
        if (command == kVersion && has_body) {
            reply.value = request.argument;
            lucent::info("steam-host", "answered the version check: {}", request.argument);
        } else if (command == kGetSteamPath) {
            reply.value = static_cast<std::int32_t>(::getpid());
            std::size_t length = std::min(steam_path_.size(), sizeof(reply.path) - 1);
            std::memcpy(reply.path, steam_path_.data(), length);
            size += (length + 1 + 3) & ~std::size_t{3};
            lucent::info("steam-host", "answered GetSteamPath: pid {}, {}", reply.value,
                         steam_path_);
        } else {
            lucent::warn("steam-host", "unknown ipctool request {} (id {}); answered empty",
                         command, request.header.msgh_id);
        }
        reply.header.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(request.header.msgh_bits), 0);
        reply.header.msgh_size = static_cast<mach_msg_size_t>(size);
        reply.header.msgh_remote_port = request.header.msgh_remote_port;
        reply.header.msgh_local_port = MACH_PORT_NULL;
        reply.header.msgh_id = request.header.msgh_id;
        kern_return_t sent =
            mach_msg(&reply.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, reply.header.msgh_size, 0,
                     MACH_PORT_NULL, kSendTimeoutMs, MACH_PORT_NULL);
        if (sent != MACH_MSG_SUCCESS) {
            lucent::warn("steam-host", "ipctool reply failed: {:#x}", static_cast<unsigned>(sent));
            mach_msg_destroy(&reply.header);
        }
    }

    mach_port_t port_;
    std::string steam_path_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

} // namespace

std::filesystem::path game_executable(const std::filesystem::path& path) {
    if (!std::filesystem::is_directory(path)) {
        return path;
    }
    const std::string text = path.string();
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(text.data()),
        static_cast<CFIndex>(text.size()), true);
    CFBundleRef bundle = url ? CFBundleCreate(kCFAllocatorDefault, url) : nullptr;
    CFURLRef executable = bundle ? CFBundleCopyExecutableURL(bundle) : nullptr;
    std::filesystem::path found;
    char buffer[PATH_MAX];
    if (executable && CFURLGetFileSystemRepresentation(
                          executable, true, reinterpret_cast<UInt8*>(buffer), sizeof(buffer))) {
        found = buffer;
    }
    for (CFTypeRef owned : {static_cast<CFTypeRef>(executable), static_cast<CFTypeRef>(bundle),
                            static_cast<CFTypeRef>(url)}) {
        if (owned) {
            CFRelease(owned);
        }
    }
    if (found.empty()) {
        throw std::runtime_error(text + " is a folder but not an app bundle with an executable");
    }
    return found;
}

SteamHostSetup steam_host_setup(const std::filesystem::path& binaries_dir,
                                const std::filesystem::path& /*data_dir*/,
                                std::uint32_t /*app_id*/) {
    const std::filesystem::path steamclient = binaries_dir / "steamclient.dylib";
    if (!std::filesystem::is_regular_file(steamclient)) {
        throw std::runtime_error(steamclient.string() + " is missing; build the macOS steamclient");
    }
    // An older libsteam_api with no Steam to ask loads steamclient.dylib by its bare name.
    return {{"--steam-dir", binaries_dir.string()}, {{"DYLD_LIBRARY_PATH", binaries_dir.string()}}};
}

int run_steam_host(const SteamHostRequest& request) {
    const std::vector<std::string>& game = request.game;
    mach_port_t existing = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, kIpcToolService, &existing) == KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), existing);
        throw std::runtime_error("Steam (or another fumarole game) is running and owns " +
                                 std::string(kIpcToolService) +
                                 "; quit it so the game signs in through fumarole");
    }
    mach_port_t port = MACH_PORT_NULL;
    kern_return_t checked_in = bootstrap_check_in(bootstrap_port, kIpcToolService, &port);
    if (checked_in != KERN_SUCCESS) {
        throw std::runtime_error("cannot register " + std::string(kIpcToolService) + ": " +
                                 bootstrap_strerror(checked_in));
    }
    IpcToolServer server(
        port, (std::filesystem::absolute(request.steam_dir) / kSteamExecutable).string());

    StopCatcher catcher;
    pid_t child = start_in_own_group(game, {});
    lucent::info("steam-host", "game running as pid {}: {}", child, game.front());
    int code = wait_passing_stops(child, -child, "the game");
    lucent::info("steam-host", "game exited with {}", code);
    return code;
}

} // namespace fumarole::launch
