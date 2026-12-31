# Signed-in CM session, licences and tickets: shared by the CLI and the Windows steamclient.
add_library(fumarole_session STATIC
    config/config.cpp
    kv/key_values.cpp
    fs/atomic_file.cpp
    fs/read_file.cpp
    fs/relative_path.cpp
    crypto/hex.cpp
    crypto/sha1.cpp
    net/gunzip.cpp
    net/http_client.cpp
    cm/web_socket.cpp
    cm/directory.cpp
    cm/reader_thread.cpp
    cm/client.cpp
    account/token_store.cpp
    account/logon_refusal.cpp
    account/refresh_token.cpp
    account/stored_sign_in.cpp
    account/session.cpp
    account/app_info_store.cpp
    account/pics_answer.cpp
    account/product_info.cpp
    account/licences.cpp
    account/tickets.cpp
    account/auth_tickets.cpp
    account/dlc.cpp
    account/friends.cpp
    account/game_join.cpp
    account/message_parts.cpp
    account/messages.cpp
    account/personas.cpp
    account/web_login.cpp
    stats/stats_files.cpp
    stats/user_stats.cpp
    stats/leaderboards.cpp
    workshop/published_files.cpp
    workshop/item_store.cpp
    workshop/uploaded_file.cpp
    cloud/local_store.cpp
    cloud/cloud_file_io.cpp
)
target_include_directories(fumarole_session PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fumarole_session
    PUBLIC fumarole_steam_protobufs lucent::lucent
    PRIVATE CURL::libcurl MbedTLS::mbedcrypto ZLIB::ZLIB)

if(ANDROID)
    target_sources(fumarole_session PRIVATE net/tls_roots_android.cpp)
else()
    target_sources(fumarole_session PRIVATE net/tls_roots_default.cpp)
endif()

# Depot content and Workshop items downloaded: shared by the CLI and the steamclient, whose game
# may subscribe to an item while it runs.
add_library(fumarole_content STATIC
    crypto/symmetric.cpp
    content/manifest.cpp
    content/chunk.cpp
    content/content_service.cpp
    content/cdn.cpp
    content/depot_download.cpp
    content/manifest_fetch.cpp
    content/nearby_source.cpp
    workshop/item_sync.cpp
    fs/file_lock.cpp
    fs/random_access_file.cpp
)
target_link_libraries(fumarole_content
    PUBLIC fumarole_session
    PRIVATE MbedTLS::mbedcrypto ZLIB::ZLIB lucent::zip liblzma::liblzma zstd::libzstd_static)

if(WIN32 OR FUMAROLE_MACOS_STEAMCLIENT OR FUMAROLE_LINUX_STEAMCLIENT)
    if(WIN32)
        target_sources(fumarole_session PRIVATE platform/wine.cpp)
    endif()
    set(_warnings -Wall -Wextra)
    target_compile_options(fumarole_session PRIVATE ${_warnings})
    target_compile_options(fumarole_content PRIVATE ${_warnings})

    if(FUMAROLE_MACOS_STEAMCLIENT OR FUMAROLE_LINUX_STEAMCLIENT)
        set(_steamclient_name steamclient)
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_steamclient_name steamclient64)
    else()
        set(_steamclient_name steamclient)
    endif()
    add_library(steamclient_objects OBJECT
        steamclient/client.cpp
        steamclient/connection.cpp
        steamclient/callbacks.cpp
        steamclient/gap_log.cpp
        steamclient/vtable.cpp
        steamclient/served.cpp
        steamclient/client_methods.cpp
        steamclient/user_methods.cpp
        steamclient/apps_methods.cpp
        steamclient/utils_methods.cpp
        steamclient/friends_methods.cpp
        steamclient/game_server_methods.cpp
        steamclient/app_ticket_methods.cpp
        steamclient/user_stats_methods.cpp
        steamclient/leaderboard_methods.cpp
        steamclient/remote_storage_methods.cpp
        steamclient/published_file_methods.cpp
        steamclient/ugc_methods.cpp
        steamclient/workshop_items.cpp
        steamclient/workshop_queries.cpp
        steamclient/remote_storage_state.cpp
        steamclient/networking_methods.cpp
        steamclient/input_methods.cpp
        steamclient/inventory_methods.cpp
        steamclient/networking_identity.cpp
    )
    set_target_properties(steamclient_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(steamclient_objects PUBLIC fumarole_content)
    target_compile_options(steamclient_objects PRIVATE ${_warnings})
    add_library(steamclient SHARED steamclient/exports.cpp steamclient/drm_shim.cpp)
    target_link_libraries(steamclient PRIVATE steamclient_objects)
    if(WIN32)
        # Readying the SteamStub game a game's own launcher starts, as fumarole-launch does.
        target_sources(steamclient PRIVATE
            steamclient/child_start.cpp
            launcher/steamstub_start.cpp
            launcher/process_inject.cpp
            launcher/active_process.cpp
            launcher/report.cpp
            launch/pe_image.cpp)
        target_link_libraries(steamclient PRIVATE advapi32)
    endif()
    # Builds every served interface's vtable: a served method whose stack shape disagrees with
    # its slot otherwise throws only when a game asks for that version.
    add_executable(steamclient_vtable_check steamclient/vtable_check.cpp)
    target_link_libraries(steamclient_vtable_check PRIVATE steamclient_objects)
    target_compile_options(steamclient_vtable_check PRIVATE ${_warnings})
    # A method writing more than an old version's games have room for corrupts their stack.
    add_executable(steamclient_out_size_check steamclient/out_size_check.cpp)
    target_link_libraries(steamclient_out_size_check PRIVATE steamclient_objects)
    target_compile_options(steamclient_out_size_check PRIVATE ${_warnings})
    set_target_properties(steamclient PROPERTIES OUTPUT_NAME ${_steamclient_name} PREFIX "")
    target_compile_options(steamclient PRIVATE ${_warnings})
    if(WIN32)
        # A game's view of the friends list through its own steam_api's flat API.
        add_executable(friends_probe probe/friends_probe.cpp)
        target_compile_options(friends_probe PRIVATE ${_warnings})
        # A 2010 steam_api's calls on SteamClient010, slot by slot.
        add_executable(old_client_probe probe/old_client_probe.cpp)
        target_compile_options(old_client_probe PRIVATE ${_warnings})
    endif()

    if(FUMAROLE_LINUX_STEAMCLIENT)
        # Export only the Steam entry points, and carry the C++ runtime inside: a game may load
        # its own zlib, curl or older libstdc++, which must bind to neither these nor ours.
        set(_exports "${CMAKE_CURRENT_SOURCE_DIR}/steamclient/linux_exports.map")
        target_link_options(steamclient PRIVATE
            "LINKER:--version-script=${_exports}" "LINKER:--no-undefined"
            -static-libstdc++ -static-libgcc)
        set_target_properties(steamclient PROPERTIES LINK_DEPENDS "${_exports}")
        target_link_options(steamclient_vtable_check PRIVATE -static-libstdc++ -static-libgcc)
        target_link_options(steamclient_out_size_check PRIVATE -static-libstdc++ -static-libgcc)
        # `fumarole launch` points the game's ~/.steam/sdk64 (sdk32) at linux64/ (linux32/) here
        # (src/launch/steam_host_linux.cpp).
        set(FUMAROLE_LINUX_STAGE_DIR "" CACHE PATH "The host build's linux/ directory")
        if(FUMAROLE_LINUX_STAGE_DIR)
            if(CMAKE_SIZEOF_VOID_P EQUAL 8)
                set(_linux_stage "${FUMAROLE_LINUX_STAGE_DIR}/linux64")
            else()
                set(_linux_stage "${FUMAROLE_LINUX_STAGE_DIR}/linux32")
            endif()
            add_custom_command(TARGET steamclient POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${_linux_stage}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "$<TARGET_FILE:steamclient>" "${_linux_stage}")
        endif()
        return()
    endif()

    if(FUMAROLE_MACOS_STEAMCLIENT)
        # Export only the Steam entry points: the static zlib, curl and mbedTLS inside would
        # otherwise be visible to a game that loads its own copies.
        target_link_options(steamclient PRIVATE
            "LINKER:-exported_symbol,_CreateInterface" "LINKER:-exported_symbol,_Steam*")
        # `fumarole launch` puts it where the game's libsteam_api.dylib looks: Steam's path, which
        # fumarole answers (src/launch/native_launch.cpp), with steamclient.dylib in it.
        set(FUMAROLE_MACOS_STAGE_DIR "" CACHE PATH "The host build's macos/ directory")
        if(FUMAROLE_MACOS_STAGE_DIR)
            add_custom_command(TARGET steamclient POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${FUMAROLE_MACOS_STAGE_DIR}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "$<TARGET_FILE:steamclient>" "${FUMAROLE_MACOS_STAGE_DIR}")
        endif()
        return()
    endif()

    # The launcher runs as the "Steam process" a game's steam_api looks for. The 32-bit build
    # (fumarole-launch.exe) serves ordinary games of both bitnesses; the 64-bit build
    # (fumarole-launch64.exe) runs a 64-bit SteamStub game, which needs a same-bitness launcher to
    # inject fumarole's steamclient into it (docs/plans/steamstub-signed-shell.md).
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(_launcher_name fumarole-launch)
    else()
        set(_launcher_name fumarole-launch64)
    endif()
    add_executable(fumarole_launch WIN32
        launcher/main.cpp
        launcher/report.cpp
        launcher/windows_host.cpp
        launcher/install_scripts.cpp
        launcher/script_file.cpp
        launcher/script_registry.cpp
        launcher/dotnet_on_wine.cpp
        launcher/registry_string.cpp
        launcher/msi_registration.cpp
        launcher/process_inject.cpp
        launcher/steamstub_start.cpp
        launcher/launch_job.cpp
        launcher/active_process.cpp
        launcher/start_channel.cpp
        launcher/steam_folder.cpp
        launcher/session_display.cpp
        launcher/popcap_prefix.cpp
        launcher/registry_link.cpp
        launch/popcap_wrapper.cpp
        fs/read_file.cpp
        launch/pe_image.cpp
        launch/wine_file_marker.cpp
        kv/key_values.cpp)
    set_target_properties(fumarole_launch PROPERTIES OUTPUT_NAME ${_launcher_name})
    target_link_libraries(fumarole_launch PRIVATE advapi32 shell32 user32 msi ntdll)
    target_link_options(fumarole_launch PRIVATE -municode)
    target_include_directories(fumarole_launch PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(fumarole_launch PRIVATE ${_warnings})

    # What the launcher does in the prefix for PopCap's wrapper, on made-up games.
    add_executable(popcap_prefix_check
        launcher/popcap_prefix_check.cpp
        launcher/popcap_prefix.cpp
        launcher/registry_string.cpp
        launcher/registry_link.cpp
        launcher/report.cpp
        launch/popcap_wrapper.cpp
        fs/read_file.cpp)
    target_link_libraries(popcap_prefix_check PRIVATE advapi32 user32 ntdll)
    target_include_directories(popcap_prefix_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(popcap_prefix_check PRIVATE ${_warnings})

    # What the launcher writes from a game's own install script, on a made-up one.
    add_executable(script_registry_check
        launcher/script_registry_check.cpp
        launcher/script_registry.cpp
        launcher/registry_string.cpp
        launcher/script_file.cpp
        launcher/report.cpp
        kv/key_values.cpp)
    target_link_libraries(script_registry_check PRIVATE advapi32)
    target_include_directories(script_registry_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(script_registry_check PRIVATE ${_warnings})

    # The start check a game asks of the Steam client, asked of the launcher's channel.
    add_executable(start_channel_check
        launcher/start_channel_check.cpp
        launcher/start_channel.cpp
        launcher/report.cpp)
    target_include_directories(start_channel_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(start_channel_check PRIVATE ${_warnings})

    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        # Has Steam make a game's program, through Valve's own 32-bit client library.
        add_executable(fumarole_make_program
            program_maker/main.cpp
            program_maker/valve_library.cpp
            program_maker/steam_folder_keys.cpp
            launcher/registry_string.cpp
            account/token_store.cpp
            fs/atomic_file.cpp)
        set_target_properties(fumarole_make_program PROPERTIES OUTPUT_NAME fumarole-make-program)
        target_link_libraries(fumarole_make_program PRIVATE lucent::lucent advapi32 psapi)
        target_link_options(fumarole_make_program PRIVATE -municode)
        target_include_directories(fumarole_make_program PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_compile_options(fumarole_make_program PRIVATE ${_warnings})
    endif()

    # `fumarole launch` takes the Windows binaries from `windows/` beside the host executable.
    set(FUMAROLE_WINDOWS_STAGE_DIR "" CACHE PATH "The host build's windows/ directory")
    if(FUMAROLE_WINDOWS_STAGE_DIR)
        foreach(_target steamclient fumarole_launch fumarole_make_program)
            if(TARGET ${_target})
                add_custom_command(TARGET ${_target} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E make_directory "${FUMAROLE_WINDOWS_STAGE_DIR}"
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "$<TARGET_FILE:${_target}>" "${FUMAROLE_WINDOWS_STAGE_DIR}")
            endif()
        endforeach()
    endif()
    return()
endif()

add_library(fumarole_core STATIC
    fs/folder_copy.cpp
    cloud/save_locations.cpp
    cloud/cloud_paths.cpp
    cloud/cloud_service.cpp
    cloud/cloud_backup.cpp
    cloud/cloud_sync.cpp
    cloud/launch_record.cpp
    account/qr_image.cpp
    account/qr_sign_in.cpp
    account/steam_login.cpp
    content/platform.cpp
    content/depots.cpp
    content/install_move.cpp
    content/install_removal.cpp
    content/install_store.cpp
    content/installer.cpp
    content/installs.cpp
    content/redistributables.cpp
    content/steam_client.cpp
    content/steam_installs.cpp
    content/steam_libraries.cpp
    content/updates.cpp
    content/verifier.cpp
    launch/launch_option.cpp
    launch/wine_prefix.cpp
    launch/wine_file_marker.cpp
    launch/pe_image.cpp
    launch/child_process.cpp
    launch/fna_route.cpp
    launch/popcap_wrapper.cpp
    launch/prefix_update.cpp
    launch/wine_build.cpp
    launch/dll_overrides.cpp
    launch/wine_desktop.cpp
    launch/wine_launch.cpp
    launch/prefix_session.cpp
    launch/session_gate.cpp
    launch/steam_only.cpp
    launch/valve_client.cpp
    launch/made_programs.cpp
    launch/piped_child.cpp
    launch/program_maker.cpp
    launch/steamstub_shell.cpp
    launch/stop_catcher.cpp
    launch/process_group.cpp
    launch/native_launch.cpp
    launch/steam_host.cpp
    platform/program.cpp
)
if(APPLE)
    target_sources(fumarole_core PRIVATE launch/steam_host_macos.cpp)
    target_link_libraries(fumarole_core PRIVATE "-framework CoreFoundation")
elseif(ANDROID)
    target_sources(fumarole_core PRIVATE launch/steam_host_android.cpp)
else()
    target_sources(fumarole_core PRIVATE launch/steam_host_linux.cpp)
endif()
if(ANDROID)
    target_sources(fumarole_core PRIVATE platform/program_android.cpp platform/diagnostics_android.cpp)
else()
    target_sources(fumarole_core PRIVATE platform/program_posix.cpp platform/diagnostics_default.cpp)
endif()
target_link_libraries(fumarole_core
    PUBLIC fumarole_content
    PRIVATE lucent::wine_prefix CURL::libcurl ZLIB::ZLIB PNG::PNG Qrencode::Qrencode MbedTLS::mbedcrypto)
target_compile_options(fumarole_session PRIVATE -Wall -Wextra)
target_compile_options(fumarole_content PRIVATE -Wall -Wextra)
target_compile_options(fumarole_core PRIVATE -Wall -Wextra)

add_executable(fumarole cli/main.cpp cli/app_cloud.cpp cli/arguments.cpp
    cli/account_commands.cpp cli/cloud_command.cpp cli/install_commands.cpp cli/launch_command.cpp cli/launch_session.cpp
    cli/installs_here.cpp
    cli/steam_made_game.cpp
    cli/library_command.cpp
    cli/prefix_command.cpp cli/workshop_command.cpp cli/friends_command.cpp cli/session_input.cpp)
target_link_libraries(fumarole PRIVATE fumarole_core)
target_compile_options(fumarole PRIVATE -Wall -Wextra)
if(FUMAROLE_STANDALONE AND NOT APPLE AND NOT ANDROID)
    target_link_options(fumarole PRIVATE -static-libstdc++ -static-libgcc)
endif()
