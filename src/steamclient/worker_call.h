#pragma once

#include "steamclient/client.h"

#include <lucent/log.h>

#include <exception>
#include <string>
#include <utility>

namespace fumarole::steamclient {

// Runs `request(service, connection)` on the session's worker with what `service` gives, and
// completes the returned call with its payload, or with `failed` when not signed in or the request
// throws.
template <class Service, class Payload, class Request>
SteamAPICall worker_call(Interface* self, Service* (Connection::*service)(), int callback,
                         Payload failed, std::string what, Request request) {
    Connection& connection = self->client->connection();
    Callbacks& callbacks = self->client->callbacks();
    SteamAPICall call = callbacks.start_call();
    connection.run_on_worker([&connection, &callbacks, service, call, callback, failed,
                              what = std::move(what), request = std::move(request)] {
        Payload payload = failed;
        try {
            if (Service* answering = (connection.*service)()) {
                payload = request(*answering, connection);
            } else {
                lucent::warn("steamclient", "{}: not signed in", what);
            }
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "{} failed: {}", what, failure.what());
        }
        callbacks.complete_call(call, callback, payload);
    });
    return call;
}

} // namespace fumarole::steamclient
