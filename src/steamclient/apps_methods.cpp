#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamApps: ownership from the account's licence list on Steam's servers.
namespace fumarole::steamclient {

namespace {

bool answer_ownership(Client& client, const char* method, AppId app) {
    bool owned = client.connection().owns(app);
    lucent::info("steamclient", "{}({}) -> {} (licence list from Steam, {} active licences)",
                 method, app, owned, client.connection().active_licences());
    return owned;
}

bool FUMAROLE_THISCALL is_subscribed(Interface* self) {
    return answer_ownership(*self->client, "BIsSubscribed", self->client->app_id());
}

bool FUMAROLE_THISCALL is_subscribed_app(Interface* self, AppId app) {
    return answer_ownership(*self->client, "BIsSubscribedApp", app);
}

// A DLC without depots is installed when owned; fumarole installs no DLC depots separately.
bool FUMAROLE_THISCALL is_dlc_installed(Interface* self, AppId app) {
    return answer_ownership(*self->client, "BIsDlcInstalled", app);
}

// fumarole never installs low-violence depots.
bool FUMAROLE_THISCALL is_low_violence(Interface* /*self*/) {
    return false;
}

const char* FUMAROLE_THISCALL current_game_language(Interface* /*self*/) {
    return account::kClientLanguage;
}

// Comma-separated API language names, as Steam gives them; never null, since callers split it.
const char* FUMAROLE_THISCALL available_game_languages(Interface* self) {
    std::string languages = self->client->connection().app_info_value("depots/baselanguages");
    if (languages.empty()) {
        languages = account::kClientLanguage;
    }
    if (self->client->first_call("GetAvailableGameLanguages")) {
        lucent::info("steamclient", "GetAvailableGameLanguages() -> {}", languages);
    }
    return self->client->kept(std::move(languages));
}

// A DLC is installed in its game's directory. The answer is the path's length.
std::uint32_t FUMAROLE_THISCALL app_install_dir(Interface* self, AppId app, char* folder,
                                                std::uint32_t size) {
    Client& client = *self->client;
    const std::string& directory = client.app_install_dir();
    const bool installed = app == client.app_id() || client.connection().owns_dlc(app);
    if (client.first_call("GetAppInstallDir " + std::to_string(app))) {
        lucent::info("steamclient", "GetAppInstallDir({}) -> {}", app,
                     installed ? directory : "not installed here");
    }
    if (folder != nullptr && size > 0) {
        folder[0] = '\0';
    }
    if (!installed || directory.empty()) {
        return 0;
    }
    if (folder != nullptr && size > 0) {
        folder[directory.copy(folder, size - 1)] = '\0';
    }
    return static_cast<std::uint32_t>(directory.size());
}

int FUMAROLE_THISCALL app_build_id(Interface* self) {
    return static_cast<int>(self->client->app_build_id());
}

// fumarole installs the public branch only.
bool FUMAROLE_THISCALL current_beta_name(Interface* /*self*/, char* name, int size) {
    if (name != nullptr && size > 0) {
        name[0] = '\0';
    }
    return false;
}

// The running app's owner: the account when its licences grant the app.
Returned<SteamId>* FUMAROLE_THISCALL app_owner(Interface* self, Returned<SteamId>* out) {
    Connection& connection = self->client->connection();
    out->value.value = connection.owns(self->client->app_id()) ? connection.steam_id() : 0;
    return out;
}

int FUMAROLE_THISCALL dlc_count(Interface* self) {
    std::vector<account::Dlc> dlc = self->client->connection().dlc();
    if (self->client->first_call("GetDLCCount")) {
        std::size_t owned = 0;
        for (const account::Dlc& entry : dlc) {
            owned += entry.owned ? 1 : 0;
        }
        lucent::info("steamclient", "GetDLCCount() -> {} (app info from Steam, {} owned)",
                     dlc.size(), owned);
    }
    return static_cast<int>(dlc.size());
}

// The Steamworks ABI fixes this signature.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
bool FUMAROLE_THISCALL dlc_data_by_index(Interface* self, int index, AppId* app, bool* available,
                                         char* name, int name_size) {
    // NOLINTEND(bugprone-easily-swappable-parameters)
    std::vector<account::Dlc> dlc = self->client->connection().dlc();
    if (index < 0 || static_cast<std::size_t>(index) >= dlc.size()) {
        return false;
    }
    const account::Dlc& entry = dlc[static_cast<std::size_t>(index)];
    if (app != nullptr) {
        *app = entry.app_id;
    }
    if (available != nullptr) {
        *available = entry.available;
    }
    if (name != nullptr && name_size > 0) {
        std::size_t copied = entry.name.copy(name, static_cast<std::size_t>(name_size) - 1);
        name[copied] = '\0';
    }
    if (self->client->first_call("BGetDLCDataByIndex " + std::to_string(index))) {
        lucent::info("steamclient", "BGetDLCDataByIndex({}) -> {} available {} owned {}", index,
                     entry.app_id, entry.available, entry.owned);
    }
    return true;
}

} // namespace

std::vector<ServedMethod> apps_methods() {
    return {
        serve("BIsSubscribed", &is_subscribed),
        serve("BIsSubscribedApp", &is_subscribed_app),
        serve("BIsDlcInstalled", &is_dlc_installed),
        serve("BIsLowViolence", &is_low_violence),
        serve("GetCurrentGameLanguage", &current_game_language),
        serve("GetAvailableGameLanguages", &available_game_languages),
        serve("GetCurrentBetaName", &current_beta_name),
        serve("GetAppInstallDir", &app_install_dir),
        serve("GetAppBuildId", &app_build_id),
        serve_returning<&app_owner>("GetAppOwner"),
        serve("GetDLCCount", &dlc_count),
        serve("BGetDLCDataByIndex", &dlc_data_by_index),
    };
}

} // namespace fumarole::steamclient
