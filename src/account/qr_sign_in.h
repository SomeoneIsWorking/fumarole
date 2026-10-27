#pragma once

#include "account/token_store.h"
#include "cm/client.h"

#include <chrono>
#include <filesystem>
#include <memory>

namespace fumarole::account {

// Signs in by the Steam mobile app's QR code (IAuthentication BeginAuthSessionViaQR), keeping the
// PNG at `png_path` current until the user approves or `give_up_after` passes. The auth session
// lives on Steam's side, so polling continues on a new CM connection when one is dropped.
class QrSignIn {
  public:
    explicit QrSignIn(std::filesystem::path png_path);

    StoredAccount run(std::chrono::minutes give_up_after);

  private:
    cm::Client& connection();

    std::unique_ptr<cm::Client> client_;
    std::filesystem::path png_path_;
};

} // namespace fumarole::account
