#include "steamclient/vtable.h"

#include "steamclient/app_ticket_spec.h"
#include "steamclient/client.h"
#include "steamclient/interface_specs.h"
#include "steamclient/legacy_sdk_specs.h"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace fumarole::steamclient {

namespace {

constexpr auto kKnown = [] {
    std::array<const InterfaceSpec*, std::size(specs::kAll) + 1 + std::size(specs::kLegacy)> all{};
    std::size_t next = 0;
    for (const InterfaceSpec* spec : specs::kAll) {
        all[next++] = spec;
    }
    all[next++] = &specs::kSteamAppTicket;
    for (const InterfaceSpec* spec : specs::kLegacy) {
        all[next++] = spec;
    }
    return all;
}();

template <std::size_t> using Word = std::uint32_t;

std::uint64_t unserved_call(Interface* self, std::size_t slot) {
    self->client->gaps().record(*self->spec, slot);
    return 0;
}

template <const InterfaceSpec& Spec, std::size_t Slot, std::size_t... I>
std::uint64_t FUMAROLE_THISCALL unserved(Interface* self, Word<I>... /*words*/) {
    return unserved_call(self, Slot);
}

template <const InterfaceSpec& Spec, std::size_t Slot, std::size_t... I>
void* FUMAROLE_THISCALL unserved_returning(Interface* self, void* out, Word<I>... /*words*/) {
    unserved_call(self, Slot);
    std::memset(out, 0, sizeof(SteamId));
    return out;
}

// An Itanium i386 class return: the stub must return a class so it pops the hidden pointer.
template <const InterfaceSpec& Spec, std::size_t Slot> SteamId unserved_by_value(Interface* self) {
    unserved_call(self, Slot);
    return SteamId{};
}

// An x86 slot whose stack words only a 64-bit steam_api showed: a thiscall callee pops its
// arguments, so a stub cannot return without the count. The rest of the interface still serves an
// older game whose SDK ends before this slot; a game that does call it stops here, by name.
[[noreturn, maybe_unused]] void unknown_shape_call(Interface* self, std::size_t slot) {
    self->client->gaps().record(*self->spec, slot);
    lucent::error("steamclient", "{}::{} ({}) has no known x86 stack shape; stopping the game",
                  self->spec->family, self->spec->slots[slot].method, self->spec->version);
    std::abort();
}

template <const InterfaceSpec& Spec, std::size_t Slot>
void FUMAROLE_THISCALL unknown_shape(Interface* self) {
    unknown_shape_call(self, Slot);
}

template <const InterfaceSpec& Spec, std::size_t Slot, std::size_t... I>
const void* unserved_entry(std::index_sequence<I...> /*words*/) {
    if constexpr (kCalleePopsArguments && Spec.slots[Slot].words < 0) {
        return reinterpret_cast<const void*>(&unknown_shape<Spec, Slot>);
    } else if constexpr (Spec.slots[Slot].struct_return && kCalleePopsStructPointer) {
        return reinterpret_cast<const void*>(&unserved_by_value<Spec, Slot>);
    } else if constexpr (Spec.slots[Slot].struct_return && kHiddenStructReturn) {
        return reinterpret_cast<const void*>(&unserved_returning<Spec, Slot, I...>);
    } else {
        return reinterpret_cast<const void*>(&unserved<Spec, Slot, I...>);
    }
}

template <const InterfaceSpec& Spec, std::size_t... Slot>
std::vector<const void*> unserved_table(std::index_sequence<Slot...> /*slots*/) {
    // Stubs ignore their arguments unless the callee pops them (MSVC x86), where a slot of
    // unknown shape gets unknown_shape.
    return {unserved_entry<Spec, Slot>(
        std::make_index_sequence<static_cast<std::size_t>(
            std::max(0, Spec.slots[Slot].words - (Spec.slots[Slot].struct_return ? 1 : 0)))>())...};
}

template <std::size_t K> std::vector<const void*> unserved_table_of() {
    return unserved_table<*kKnown[K]>(std::make_index_sequence<kKnown[K]->slots.size()>());
}

template <std::size_t... K> constexpr auto table_makers(std::index_sequence<K...> /*known*/) {
    return std::array{&unserved_table_of<K>...};
}

constexpr auto kTableMakers = table_makers(std::make_index_sequence<kKnown.size()>());

} // namespace

std::span<const InterfaceSpec* const> known_interfaces() {
    return kKnown;
}

namespace {

// Two overloads as MSVC's vtables order them.
struct Overloads {
    std::string_view first;
    std::string_view second;
};

constexpr auto kOverloads = std::to_array<Overloads>({
    {"GetStatFloat", "GetStatInt32"},
    {"SetStatFloat", "SetStatInt32"},
    {"GetUserStatFloat", "GetUserStatInt32"},
    {"SetUserStatFloat", "SetUserStatInt32"},
    {"GetGlobalStatDouble", "GetGlobalStatInt64"},
    {"GetGlobalStatHistoryDouble", "GetGlobalStatHistoryInt64"},
    {"GetAchievementProgressLimitsFloat", "GetAchievementProgressLimitsInt32"},
    {"GetStat0", "GetStat"},
    {"SetStat0", "SetStat"},
    {"GetUserStat0", "GetUserStat"},
    {"GetGlobalStat0", "GetGlobalStat"},
    {"GetGlobalStatHistory0", "GetGlobalStatHistory"},
    {"CreateQueryAllUGCRequestCursor", "CreateQueryAllUGCRequestPage"},
    {"GetQueryFirstUGCKeyValueTag", "GetQueryUGCKeyValueTag"},
});

[[maybe_unused]] void restore_declared_order(const InterfaceSpec& spec,
                                             std::vector<const void*>& table) {
    for (std::size_t slot = 0; slot + 1 < spec.slots.size(); ++slot) {
        const bool overloads = std::ranges::any_of(kOverloads, [&](const Overloads& pair) {
            return spec.slots[slot].method == pair.first &&
                   spec.slots[slot + 1].method == pair.second;
        });
        if (overloads) {
            std::swap(table[slot], table[slot + 1]);
        }
    }
}

} // namespace

std::vector<const void*> build_vtable(const InterfaceSpec& spec,
                                      std::span<const ServedMethod> served) {
    std::vector<const void*> table;
    for (std::size_t k = 0; k < kKnown.size(); ++k) {
        if (kKnown[k] == &spec) {
            table = kTableMakers[k]();
        }
    }
    if (table.size() != spec.slots.size()) {
        throw std::logic_error("no stubs for " + std::string(spec.version));
    }
    for (const ServedMethod& method : served) {
        for (std::size_t slot = 0; slot < spec.slots.size(); ++slot) {
            const SlotSpec& expected = spec.slots[slot];
            if (expected.method != method.name) {
                continue;
            }
            bool words_differ = expected.words >= 0 && expected.words != method.words;
            if (words_differ || expected.struct_return != method.struct_return) {
                throw std::logic_error(std::string(spec.version) + "::" + std::string(method.name) +
                                       " is declared with a different stack shape than its slot");
            }
            table[slot] = method.function;
        }
    }
    if constexpr (!kOverloadsReversed) {
        restore_declared_order(spec, table);
    }
    return table;
}

} // namespace fumarole::steamclient
