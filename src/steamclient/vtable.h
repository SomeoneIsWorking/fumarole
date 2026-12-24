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
#if defined(_WIN32) && defined(__i386__)
#define FUMAROLE_THISCALL __thiscall
#else
#define FUMAROLE_THISCALL
#endif

namespace fumarole::steamclient {

// Whether a method pops its own stack arguments: MSVC's x86 thiscall does; Itanium's i386 and
// every 64-bit convention leave them to the caller.
#if defined(_WIN32) && defined(__i386__)
inline constexpr bool kCalleePopsArguments = true;
#else
inline constexpr bool kCalleePopsArguments = false;
#endif

// Whether a class return travels through a hidden pointer the method pops itself: Itanium i386
// (a Linux game's 32-bit build) returns every class that way, with `ret $4`.
inline constexpr bool kCalleePopsStructPointer = sizeof(void*) == 4 && !kCalleePopsArguments;

} // namespace fumarole::steamclient

namespace fumarole::steamclient {

// How a method returns a class such as CSteamID. MSVC: through a hidden pointer after `this`,
// which the method fills and returns. Itanium (macOS x86_64 and arm64, Linux): a trivially
// copyable class of at most 16 bytes comes back in registers.
#ifdef _WIN32
inline constexpr bool kHiddenStructReturn = true;
#else
inline constexpr bool kHiddenStructReturn = false;
#endif

// The slot tables hold MSVC's order, which puts a class's overloads of one name together, the last
// declared first. Itanium keeps the declaration's order.
#ifdef _WIN32
inline constexpr bool kOverloadsReversed = true;
#else
inline constexpr bool kOverloadsReversed = false;
#endif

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
inline constexpr int kStackWords = std::is_pointer_v<T> ? 1 : static_cast<int>((sizeof(T) + 3) / 4);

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

// A method returning a class, written once in the MSVC shape,
// `Returned<T>* f(Interface*, Returned<T>* out, ...)`, and served in the platform's shape:
// as written on Windows, as `T f(Interface*, ...)` elsewhere. Its slot keeps the MSVC words.
template <auto F> struct ReturningByValue;
template <class T, class... Args,
          Returned<T>*(FUMAROLE_THISCALL* F)(Interface*, Returned<T>*, Args...)>
struct ReturningByValue<F> {
    static T call(Interface* self, Args... args) {
        Returned<T> out{};
        F(self, &out, args...);
        return out.value;
    }
    static ServedMethod method(std::string_view name) {
        return ServedMethod{name, reinterpret_cast<const void*>(&call),
                            1 + (0 + ... + detail::kStackWords<Args>), true};
    }
};

template <auto F> ServedMethod serve_returning(std::string_view name) {
    if constexpr (kHiddenStructReturn) {
        return serve(name, F);
    } else {
        return ReturningByValue<F>::method(name);
    }
}

// The vtable for `spec`: served methods by name, every other slot a stub that records the gap
// and returns zero (false, null, 0); a served name the version lacks is skipped. Throws if a
// served method's ABI shape differs from its slot.
std::vector<const void*> build_vtable(const InterfaceSpec& spec,
                                      std::span<const ServedMethod> served);

// Every interface version fumarole can hand out.
std::span<const InterfaceSpec* const> known_interfaces();

} // namespace fumarole::steamclient
