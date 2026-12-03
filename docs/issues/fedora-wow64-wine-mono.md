# Fedora's system Wine cannot load wine-mono into a 32-bit process

Status: open (host packaging; not fumarole code).

Found 2026-12-04 on Fedora 45, `wine-11.22-1.fc45`, `wine-mono-11.3.0-1.fc45`: `/usr/bin/wine` is
the wow64 build, whose `x86_64-unix/ntdll.so` has no system DLL path, while the old i386 build's
`ntdll.so` names `/usr/i686-w64-mingw32/sys-root/mingw/bin`. Fedora's wine-mono is unbundled, so
in a 32-bit .NET game (Dust, 236090) under the shared prefix:

    err:module:import_dll Library libgcc_s_dw2-1.dll (which is needed by
      L"Z:\\usr\\share\\wine\\mono\\wine-mono-11.3.0\\bin\\libmono-2.0-x86.dll") not found
    err:mscoree:load_mono Could not load Mono into this process

and the game exits before `steamclient.dll` loads. A prefix with upstream wine-mono's MSI
(`C:\windows\mono`, preferred over the shared install) loads it. GE-Proton bundles its own.

Running `wine_run` with the default system Wine also updates the shared prefix to that Wine's DLLs;
the next GE-Proton launch updates it back.
