#include "account/web_login.h"

#include <steammessages_auth.steamclient.pb.h>

#include <chrono>
#include <stdexcept>
#include <string>

namespace fumarole::account {

namespace {

constexpr auto kCallTimeout = std::chrono::seconds(20);

} // namespace

WebLogin web_login(Session& session, const StoredAccount& account) {
    CAuthentication_AccessToken_GenerateForApp_Request request;
    request.set_refresh_token(account.refresh_token);
    request.set_steamid(session.steam_id());
    cm::Packet reply = session.client().call_service("Authentication.GenerateAccessTokenForApp#1",
                                                     request, true, kCallTimeout);
    if (reply.eresult() != cm::kResultOk) {
        throw std::runtime_error("GenerateAccessTokenForApp failed with EResult " +
                                 std::to_string(reply.eresult()));
    }
    auto response = reply.parse<CAuthentication_AccessToken_GenerateForApp_Response>();
    if (response.access_token().empty()) {
        throw std::runtime_error("GenerateAccessTokenForApp gave no access token");
    }
    // Steam's own cookie joins the two with "||", percent-encoded.
    return {session.steam_id(),
            std::to_string(session.steam_id()) + "%7C%7C" + response.access_token()};
}

} // namespace fumarole::account
