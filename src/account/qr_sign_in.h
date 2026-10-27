#pragma once

#include "account/token_store.h"
#include "cm/client.h"

#include <chrono>
#include <filesystem>

namespace fumarole::account {

// Signs in by the Steam mobile app's QR code (IAuthentication BeginAuthSessionViaQR), keeping the
// PNG at `png_path` current until the user approves or `give_up_after` passes.
class QrSignIn {
  public:
    QrSignIn(cm::Client& client, std::filesystem::path png_path);

    StoredAccount run(std::chrono::minutes give_up_after);

  private:
    cm::Client& client_;
    std::filesystem::path png_path_;
};

} // namespace fumarole::account
