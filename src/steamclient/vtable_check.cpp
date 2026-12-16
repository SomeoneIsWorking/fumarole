// steamclient_vtable_check: builds the vtable of every interface version the steamclient serves,
// as a game's request would, and lists each whose served method disagrees with its slot. Exit 0
// when all build.
#include "steamclient/served.h"
#include "steamclient/vtable.h"

#include <cstdio>
#include <stdexcept>
#include <string>

int main() {
    int failed = 0;
    int built = 0;
    for (const fumarole::steamclient::InterfaceSpec* spec :
         fumarole::steamclient::known_interfaces()) {
        try {
            fumarole::steamclient::build_vtable(*spec,
                                                fumarole::steamclient::served_methods(*spec));
            ++built;
        } catch (const std::logic_error& error) {
            std::fprintf(stderr, "%s\n", error.what());
            ++failed;
        }
    }
    std::printf("%d interface versions built, %d failed\n", built, failed);
    return failed == 0 ? 0 : 1;
}
