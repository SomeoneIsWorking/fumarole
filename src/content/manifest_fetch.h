#pragma once

#include "content/cdn.h"
#include "content/content_service.h"
#include "content/depots.h"
#include "content/manifest.h"

namespace fumarole::content {

// The depot's chosen manifest from the content servers, with clear names. Throws when Steam
// refuses it or sends another one.
Manifest fetch_manifest(ContentService& service, ServerPool& servers, const DepotChoice& depot,
                        const DepotKey& key);

} // namespace fumarole::content
