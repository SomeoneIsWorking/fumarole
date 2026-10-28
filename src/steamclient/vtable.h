#pragma once

#include "steamclient/interface_spec.h"
#include "steamclient/steam_types.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

// Steamworks interfaces are MSVC C++ objects: on x86 every method is thiscall (`this` in ECX,
// arguments on the stack, popped by the callee); on x64 the one Microsoft convention applies.
#if defined(_M_IX86)
#define FUMAROLE_THISCALL __thiscall
#else
#define FUMAROLE_THISCALL
#endif

namespace fumarole::steamclient {

class Client;

// An interface object as a game sees it: the vtable pointer first, then fumarole's own fields.
struct Interface {
    const void* const* vtable = nullptr;
    Client* client = nullptr;
    const InterfaceSpec* spec = nullptr;
};

// A method fumarole answers, with the ABI shape its C++ signature implies.
struct ServedMethod {
    std::string_view name;
    const void* function = nullptr;
    int words = 0;
    bool struct_return = false;
};

namespace detail {

// x86 stack words, the unit of the slot tables, on either build: a pointer is one word on x86.
template <class T>
inline constexpr int kStackWords =
    std::is_pointer_v<T> ? 1 : static_cast<int>((sizeof(T) + 3) / 4);

template <class T> struct IsReturned : std::false_type {};
template <class T> struct IsReturned<Returned<T>*> : std::true_type {};

} // namespace detail

// Served methods are free functions taking the interface object first; a struct return is spelled
// `Returned<T>* f(Interface*, Returned<T>* out, ...)`.
template <class R, class... Args>
ServedMethod serve(std::string_view name, R(FUMAROLE_THISCALL* function)(Interface*, Args...)) {
    return ServedMethod{name, reinterpret_cast<const void*>(function),
                        (0 + ... + detail::kStackWords<Args>), detail::IsReturned<R>::value};
}

// The vtable for `spec`: served methods by name, every other slot a stub that records the gap
// and returns zero (false, null, 0); a served name the version lacks is skipped. Throws if a
// served method's ABI shape differs from its slot.
std::vector<const void*> build_vtable(const InterfaceSpec& spec,
                                      std::span<const ServedMethod> served);

// Every interface version fumarole can hand out.
std::span<const InterfaceSpec* const> known_interfaces();

} // namespace fumarole::steamclient
