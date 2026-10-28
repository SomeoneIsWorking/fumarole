# Signed-in CM session, licences and tickets: shared by the CLI and the Windows steamclient.
add_library(fumarole_session STATIC
    config/config.cpp
    kv/key_values.cpp
    fs/atomic_file.cpp
    net/http_client.cpp
    cm/web_socket.cpp
    cm/directory.cpp
    cm/client.cpp
    account/token_store.cpp
    account/session.cpp
    account/product_info.cpp
    account/licences.cpp
    account/tickets.cpp
    account/auth_tickets.cpp
)
target_include_directories(fumarole_session PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fumarole_session
    PUBLIC fumarole_steam_protobufs lucent::lucent
    PRIVATE CURL::libcurl ZLIB::ZLIB)

if(WIN32)
    target_sources(fumarole_session PRIVATE platform/wine.cpp)
    target_compile_options(fumarole_session PRIVATE /W4)

    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_steamclient_name steamclient64)
    else()
        set(_steamclient_name steamclient)
    endif()
    add_library(steamclient SHARED
        steamclient/exports.cpp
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
        steamclient/app_ticket_methods.cpp
    )
    set_target_properties(steamclient PROPERTIES OUTPUT_NAME ${_steamclient_name} PREFIX "")
    target_link_libraries(steamclient PRIVATE fumarole_session)
    target_compile_options(steamclient PRIVATE /W4)

    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        # One launcher serves both bitnesses; it runs as the "Steam process" a game's steam_api
        # looks for.
        add_executable(fumarole_launch WIN32 launcher/main.cpp)
        set_target_properties(fumarole_launch PROPERTIES OUTPUT_NAME fumarole-launch)
        target_link_libraries(fumarole_launch PRIVATE advapi32 shell32)
        target_compile_options(fumarole_launch PRIVATE /W4)
    endif()
    return()
endif()

add_library(fumarole_core STATIC
    crypto/symmetric.cpp
    account/qr_image.cpp
    account/qr_sign_in.cpp
    account/steam_login.cpp
    content/manifest.cpp
    content/chunk.cpp
    content/platform.cpp
    content/depots.cpp
    content/content_service.cpp
    content/cdn.cpp
    content/depot_download.cpp
    content/install_store.cpp
    content/installer.cpp
    content/verifier.cpp
)
target_link_libraries(fumarole_core
    PUBLIC fumarole_session
    PRIVATE CURL::libcurl ZLIB::ZLIB PNG::PNG PkgConfig::QRENCODE OpenSSL::Crypto lucent::zip
            liblzma::liblzma zstd::libzstd_static)
target_compile_options(fumarole_session PRIVATE -Wall -Wextra)
target_compile_options(fumarole_core PRIVATE -Wall -Wextra)

add_executable(fumarole cli/main.cpp)
target_link_libraries(fumarole PRIVATE fumarole_core)
target_compile_options(fumarole PRIVATE -Wall -Wextra)
