add_library(fumarole_core STATIC
    config/config.cpp
    kv/key_values.cpp
    crypto/symmetric.cpp
    net/http_client.cpp
    cm/web_socket.cpp
    cm/directory.cpp
    cm/client.cpp
    account/token_store.cpp
    account/qr_image.cpp
    account/qr_sign_in.cpp
    account/steam_login.cpp
    account/session.cpp
    account/product_info.cpp
    account/licences.cpp
    account/tickets.cpp
)
target_include_directories(fumarole_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fumarole_core
    PUBLIC fumarole_steam_protobufs lucent::lucent
    PRIVATE CURL::libcurl ZLIB::ZLIB PNG::PNG PkgConfig::QRENCODE OpenSSL::Crypto)
target_compile_options(fumarole_core PRIVATE -Wall -Wextra)

add_executable(fumarole cli/main.cpp)
target_link_libraries(fumarole PRIVATE fumarole_core)
target_compile_options(fumarole PRIVATE -Wall -Wextra)
