#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>

namespace fumarole::program_maker {

// Valve's steamclient.dll, unmodified, in this process, through the engine interfaces its own
// client uses. Their methods have no published numbers, so each is found by the name its own code
// passes to the library's profiler, and an interface by its class name; a library where one is
// missing is refused.
//
// Never called: InvalidateCredentials, DestroyCachedCredentials and SetLoginInformation of
// IClientUser. They end the sign-in at Steam, and with it the one the player's fumarole keeps.
class ValveLibrary {
  public:
    // Loads it from `folder`, which becomes Steam's folder for it. Nullopt with `why` set.
    static std::optional<ValveLibrary> load(const std::wstring& folder, std::string& why);

    // Signs in with a refresh token kept from an earlier sign-in.
    void sign_in(const std::string& account_name, std::uint64_t steam_id,
                 const std::string& refresh_token);
    bool signed_in() const;
    // Whether the app counts as installed, with nothing left to do to it.
    bool installed(std::uint32_t app_id) const;
    // Asks Steam to make the app's marked files. How many it is making; 0 when it does not begin.
    int make_programs(std::uint32_t app_id) const;

    struct Event {
        enum class Kind : std::uint8_t { SignInFailed, MakingEnded };
        Kind kind = Kind::MakingEnded;
        // Steam's EResult.
        int result = 0;
        std::uint32_t app_id = 0;
    };
    // Lets the library work, then the next event that matters here.
    std::optional<Event> run();

  private:
    void* engine_ = nullptr;
    void* user_ = nullptr;
    void* apps_ = nullptr;
    int pipe_ = 0;
    FARPROC next_callback_ = nullptr;
    FARPROC free_callback_ = nullptr;
    int run_frame_ = -1;
    int log_on_ = -1;
    int logon_state_ = -1;
    int set_login_token_ = -1;
    int request_custom_binaries_ = -1;
    int app_install_state_ = -1;
};

} // namespace fumarole::program_maker
