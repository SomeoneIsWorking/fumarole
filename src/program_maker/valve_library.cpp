#include "program_maker/valve_library.h"

#include <psapi.h>

#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::program_maker {

namespace {

constexpr const char* kEngineInterface = "CLIENTENGINE_INTERFACE_VERSION005";
// IClientEngine::GetIClientUser, which the engine's other interface getters are built like.
constexpr int kGetClientUser = 8;
constexpr int kEngineSlots = 90;
constexpr int kSignedIn = 4;
constexpr int kFullyInstalled = 4;
constexpr int kResultOk = 1;
constexpr int kSignInFailedCallback = 102;
constexpr int kMakingEndedCallback = 0xf9079;
constexpr std::size_t kLongestMethod = 4000;
constexpr std::size_t kLongestName = 80;

struct Callback {
    int user;
    int id;
    const unsigned char* data;
    int size;
};

using Bytes = std::vector<unsigned char>;

void** table_of(void* object) {
    return *static_cast<void***>(object);
}

template <class Result, class... Arguments>
Result call(void* object, int slot, Arguments... arguments) {
    using Method = Result(__thiscall*)(void*, Arguments...);
    return reinterpret_cast<Method>(table_of(object)[slot])(object, arguments...);
}

// The library as it lies in memory.
class Image {
  public:
    explicit Image(HMODULE module) {
        MODULEINFO info{};
        GetModuleInformation(GetCurrentProcess(), module, &info, sizeof info);
        begin_ = static_cast<const unsigned char*>(info.lpBaseOfDll);
        end_ = begin_ + info.SizeOfImage;
    }

    bool holds(const void* address, std::size_t size = 1) const {
        const auto* at = static_cast<const unsigned char*>(address);
        return at >= begin_ && at < end_ && size <= static_cast<std::size_t>(end_ - at);
    }

    // A function's code, up to the padding after it.
    Bytes code(const void* function) const {
        const auto* begin = static_cast<const unsigned char*>(function);
        const auto* end = begin;
        while (holds(end, 2) && static_cast<std::size_t>(end - begin) < kLongestMethod &&
               (end[0] != 0xcc || end[1] != 0xcc)) {
            ++end;
        }
        return {begin, end};
    }

    // The slot of the method whose code names `name`; -1 when there is none.
    int slot_named(void* object, std::string_view name) const {
        void** methods = table_of(object);
        for (int slot = 0; holds(methods[slot]); ++slot) {
            const Bytes bytes = code(methods[slot]);
            for (std::size_t at = 0; at + sizeof(const char*) <= bytes.size(); ++at) {
                const char* text = nullptr;
                std::memcpy(static_cast<void*>(&text), &bytes[at], sizeof text);
                if (holds(text, kLongestName) &&
                    name == std::string_view(text, strnlen(text, kLongestName))) {
                    return slot;
                }
            }
        }
        return -1;
    }

    // The interface of class `name`, from the engine getters built like GetIClientUser.
    void* interface_named(void* engine, std::string_view name, int user, int pipe) const {
        void** methods = table_of(engine);
        const std::size_t known = code(methods[kGetClientUser]).size();
        for (int slot = kGetClientUser; slot < kEngineSlots && holds(methods[slot]); ++slot) {
            const Bytes bytes = code(methods[slot]);
            // Takes two arguments (`ret 8`) and differs only in what it hands out.
            constexpr std::size_t kSlack = 3;
            if (bytes.size() + kSlack < known || bytes.size() > known + kSlack ||
                bytes.size() < 3 || bytes[bytes.size() - 3] != 0xc2 ||
                bytes[bytes.size() - 2] != 8) {
                continue;
            }
            void* object = call<void*>(engine, slot, user, pipe);
            if (object != nullptr && class_name(object).find(name) != std::string_view::npos) {
                return object;
            }
        }
        return nullptr;
    }

  private:
    // MSVC's run-time type name: the object locator before the table, its type, the name in it.
    std::string_view class_name(void* object) const {
        constexpr int kTypeField = 3;
        constexpr std::size_t kNameOffset = 8;
        const auto* locator = static_cast<const unsigned char* const*>(table_of(object)[-1]);
        if (!holds(static_cast<const void*>(locator), (kTypeField + 1) * sizeof(void*))) {
            return {};
        }
        const unsigned char* type = locator[kTypeField];
        if (!holds(type, kNameOffset + kLongestName)) {
            return {};
        }
        const auto* text = reinterpret_cast<const char*>(type + kNameOffset);
        return {text, strnlen(text, kLongestName)};
    }

    const unsigned char* begin_ = nullptr;
    const unsigned char* end_ = nullptr;
};

} // namespace

std::optional<ValveLibrary> ValveLibrary::load(const std::wstring& folder, std::string& why) {
    SetCurrentDirectoryW(folder.c_str());
    SetDllDirectoryW(folder.c_str());
    HMODULE module = LoadLibraryW((folder + L"\\steamclient.dll").c_str());
    if (module == nullptr) {
        why = "Valve's library does not load, error " + std::to_string(GetLastError());
        return std::nullopt;
    }
    const Image image(module);
    using CreateInterface = void*(__cdecl*)(const char*, int*);
    using CreateGlobalUser = int(__cdecl*)(int*);
    const auto create_interface =
        reinterpret_cast<CreateInterface>(GetProcAddress(module, "CreateInterface"));
    const auto create_user =
        reinterpret_cast<CreateGlobalUser>(GetProcAddress(module, "Steam_CreateGlobalUser"));
    ValveLibrary library;
    library.next_callback_ = GetProcAddress(module, "Steam_BGetCallback");
    library.free_callback_ = GetProcAddress(module, "Steam_FreeLastCallback");
    if (create_interface == nullptr || create_user == nullptr ||
        library.next_callback_ == nullptr || library.free_callback_ == nullptr) {
        why = "Valve's library lacks an entry point";
        return std::nullopt;
    }
    int found = 0;
    library.engine_ = create_interface(kEngineInterface, &found);
    const int user = library.engine_ == nullptr ? 0 : create_user(&library.pipe_);
    if (user == 0) {
        why = "Valve's library does not start";
        return std::nullopt;
    }
    library.user_ = image.interface_named(library.engine_, "IClientUserMap@", user, library.pipe_);
    library.apps_ =
        image.interface_named(library.engine_, "IClientAppManagerMap@", user, library.pipe_);
    if (library.user_ == nullptr || library.apps_ == nullptr) {
        why = "Valve's library lacks an interface";
        return std::nullopt;
    }
    library.run_frame_ = image.slot_named(library.engine_, "CSteamClient::RunFrame");
    library.log_on_ = image.slot_named(library.user_, "LogOn");
    library.logon_state_ = image.slot_named(library.user_, "GetLogonState");
    library.set_login_token_ = image.slot_named(library.user_, "SetLoginToken");
    library.request_custom_binaries_ = image.slot_named(library.user_, "RequestCustomBinaries");
    library.app_install_state_ = image.slot_named(library.apps_, "GetAppInstallState");
    for (const int slot :
         {library.run_frame_, library.log_on_, library.logon_state_, library.set_login_token_,
          library.request_custom_binaries_, library.app_install_state_}) {
        if (slot < 0) {
            why = "Valve's library lacks a method";
            return std::nullopt;
        }
    }
    return library;
}

void ValveLibrary::sign_in(const std::string& account_name, std::uint64_t steam_id,
                           const std::string& refresh_token) {
    call<void>(user_, set_login_token_, refresh_token.c_str(), account_name.c_str());
    call<void>(user_, log_on_, steam_id);
}

bool ValveLibrary::signed_in() const {
    return call<int>(user_, logon_state_) == kSignedIn;
}

bool ValveLibrary::installed(std::uint32_t app_id) const {
    return call<int>(apps_, app_install_state_, app_id) == kFullyInstalled;
}

int ValveLibrary::make_programs(std::uint32_t app_id) const {
    int files = 0;
    const int result = call<int>(user_, request_custom_binaries_, app_id, false, true, &files);
    return result == kResultOk ? files : 0;
}

std::optional<ValveLibrary::Event> ValveLibrary::run() {
    call<void>(engine_, run_frame_);
    const auto next = reinterpret_cast<bool(__cdecl*)(int, Callback*)>(next_callback_);
    const auto done = reinterpret_cast<void(__cdecl*)(int)>(free_callback_);
    std::optional<Event> event;
    for (Callback callback{}; !event && next(pipe_, &callback); done(pipe_)) {
        if (callback.id == kSignInFailedCallback && callback.size >= 5) {
            // The result, then whether the library goes on trying by itself.
            int result = 0;
            std::memcpy(&result, callback.data, sizeof result);
            if (callback.data[sizeof result] == 0) {
                event = {Event::Kind::SignInFailed, result, 0};
            }
        } else if (callback.id == kMakingEndedCallback && callback.size >= 8) {
            Event ended;
            std::memcpy(&ended.result, callback.data, sizeof ended.result);
            std::memcpy(&ended.app_id, callback.data + sizeof ended.result, sizeof ended.app_id);
            event = ended;
        }
    }
    return event;
}

} // namespace fumarole::program_maker
