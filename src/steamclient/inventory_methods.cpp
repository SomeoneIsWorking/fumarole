#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamInventory: item definitions are not available from fumarole. Loading reports done at
// once so a game does not wait, and the definition list is empty.
namespace fumarole::steamclient {

namespace {

using ItemDef = std::int32_t;

bool FUMAROLE_THISCALL load_item_definitions(Interface* self) {
    lucent::info("steamclient",
                 "LoadItemDefinitions -> true, SteamInventoryDefinitionUpdate_t posted with no "
                 "definitions (inventory not available)");
    self->client->callbacks().post(kSteamInventoryDefinitionUpdate, std::string(1, '\0'));
    return true;
}

bool FUMAROLE_THISCALL item_definition_ids(Interface* self, ItemDef* /*ids*/,
                                           std::uint32_t* count) {
    if (count != nullptr) {
        *count = 0;
    }
    if (self->client->first_call("GetItemDefinitionIDs")) {
        lucent::info("steamclient", "GetItemDefinitionIDs -> false (inventory not available)");
    }
    return false;
}

} // namespace

std::vector<ServedMethod> inventory_methods() {
    return {
        serve("LoadItemDefinitions", &load_item_definitions),
        serve("GetItemDefinitionIDs", &item_definition_ids),
    };
}

} // namespace fumarole::steamclient
