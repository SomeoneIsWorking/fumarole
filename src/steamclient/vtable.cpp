#include "steamclient/vtable.h"

#include "steamclient/app_ticket_spec.h"
#include "steamclient/client.h"
#include "steamclient/interface_specs.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace fumarole::steamclient {

namespace {

constexpr auto kKnown = [] {
    std::array<const InterfaceSpec*, std::size(specs::kAll) + 1> all{};
    for (std::size_t i = 0; i < std::size(specs::kAll); ++i) {
        all[i] = specs::kAll[i];
    }
    all.back() = &specs::kSteamAppTicket;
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

template <const InterfaceSpec& Spec, std::size_t Slot, std::size_t... I>
const void* unserved_entry(std::index_sequence<I...> /*words*/) {
    if constexpr (Spec.slots[Slot].struct_return) {
        return reinterpret_cast<const void*>(&unserved_returning<Spec, Slot, I...>);
    } else {
        return reinterpret_cast<const void*>(&unserved<Spec, Slot, I...>);
    }
}

template <const InterfaceSpec& Spec, std::size_t... Slot>
std::vector<const void*> unserved_table(std::index_sequence<Slot...> /*slots*/) {
    return {unserved_entry<Spec, Slot>(
        std::make_index_sequence<static_cast<std::size_t>(
            Spec.slots[Slot].words - (Spec.slots[Slot].struct_return ? 1 : 0))>())...};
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
        bool placed = false;
        for (std::size_t slot = 0; slot < spec.slots.size(); ++slot) {
            const SlotSpec& expected = spec.slots[slot];
            if (expected.method != method.name) {
                continue;
            }
            if (expected.words != method.words || expected.struct_return != method.struct_return) {
                throw std::logic_error(std::string(spec.version) + "::" + std::string(method.name) +
                                       " is declared with a different stack shape than its slot");
            }
            table[slot] = method.function;
            placed = true;
        }
        if (!placed) {
            throw std::logic_error(std::string(spec.version) + " has no method " +
                                   std::string(method.name));
        }
    }
    return table;
}

} // namespace fumarole::steamclient
