# Workshop (`src/workshop/`, `fumarole workshop`)

An app's Steam Workshop items for the signed-in account: subscriptions, search, details, the items'
files on this device, and what the running game is told about them.

| Part | Owns |
|---|---|
| `workshop/published_files.*` | Steam's `PublishedFile` service: subscribed items, search, details, subscribe, unsubscribe, votes; an uploaded file by its UGC handle (`Cloud.GetFileDetails`). |
| `workshop/item_store.*` | The record of the subscribed items and where each one's files are. |
| `workshop/item_sync.*` | Bringing the files to the subscriptions: downloads, updates, removals. |
| `cli/workshop_command.*` | The commands and their JSON. |
| `steamclient/workshop_items.*`, `workshop_queries.*`, `ugc_methods.cpp`, `published_file_methods.cpp` | `ISteamUGC` and `ISteamRemoteStorage`'s published-file calls (`docs/steamclient.md`). |

## On disk

`<data>/workshop/<appid>/items.vdf` records each subscribed item: title, Steam's version, the version
that is here whole, its size and update time. Files are in `content/<item>/` beside it. An item Steam
keeps as one uploaded file (`file_url`, "legacy" in Steamworks) is `content/<item>/<handle>_legacy.bin`.
Steam's own `steamapps/workshop` is neither read nor changed.

An item's `hcontent_file` is a manifest of the app's Workshop depot: `depots/workshopdepot` in app info,
or the app id. It downloads with the depot code games install with (`docs/content.md`), so an update
fetches only changed chunks and an interrupted one resumes. The record says "not here" before an item's
files are touched, and only a finished download says otherwise.

An item switched off with `disable` stays subscribed and up to date, but the games on this device are not told
of it, as with Steam's own switch: some games load every subscribed item. It is kept in the record, so it is
this device's alone.

An item leaves the disk when it is no longer subscribed, and only when Steam's list was complete.

A sync runs in `fumarole workshop sync` and after `subscribe` and `unsubscribe`. `fumarole launch` only
records the subscriptions and removes what is no longer subscribed, on the sign-in it already has: an
item can be gigabytes, and a launch shows no progress. A caller that wants items current before a game
starts runs `sync` first. A failure there is a warning, not a failed launch.
`sync.lock` in the app's folder keeps two syncs apart, and a launch leaves the record of an app that is
being synced as it is; a Windows game's lock and the host's do not see
each other.

## Commands

`fumarole workshop <command>`. Results are JSON objects, one per line on stdout; messages are on stderr.

| Command | Prints | Signs in |
|---|---|---|
| `installed <appid>` | `items`, from the record of the last sync | no |
| `list <appid>` | `items`: the subscriptions, newest first | yes |
| `sync <appid>` | `changed`, `progress` lines, then `synced` | yes |
| `search <appid> [--text T] [--tag T]... [--sort S] [--page N] [--count N]` | `items`: one page | yes |
| `item <id>...` | `items`: full details | yes |
| `subscribe <appid> <id>...` | as `sync` | yes |
| `unsubscribe <appid> <id>...` | as `sync` | yes |
| `enable <appid> <id>...`, `disable <appid> <id>...` | `items`, from the record | no |
| `session` | what each command read from stdin prints | once |
| `stop` (in a session) | `synced` with `stopped` for each sync it ends or drops, nothing without one | no |

- `--sort`: `trend` (over 7 days; the default), `top`, `new`, `updated`, `subscribed` (most subscribers)
  or `text` (best match; the default with `--text`). `--count` is 30 by default, 100 at most; pages start
  at 1. Repeated `--tag`s must all match.
- Item ids and Steam ids are strings, as they do not fit a JSON number.

`session` serves a page that stays open, on one sign-in made by the first command that needs one. Each
line on stdin is a command as a JSON array of words, `["search","294100","--text","map"]`. Commands are
answered in order, each but `stop` with exactly one `items`, `changed` or `error` line, also while items
download. `sync`, `subscribe` and `unsubscribe` answer `changed` once Steam has the change; the folder
follows by itself, and its `progress` and `synced` lines come between the answers. A `stop` lets the pieces that are on their way arrive first, which
takes some seconds on a slow line; commands are answered meanwhile. A change made during
a sync gets a round of its own after it; unsubscribing from the item that is downloading ends that
download at once.

A session ends at end of input, after the syncs it still has, with status 0; or with status 1 when
Steam's connection is lost: start a new one then.

Exit status: 0 done, 1 failed, 2 wrong arguments, 75 Steam refuses sign-ins for now (wait), 77 the
sign-in has ended (`docs/account.md`) or there is none. `sync` exits 0 with failed items listed in `synced`, and 1 when
`synced` has an `error`.

### `items`

```json
{"event":"items","app_id":294100,"page":1,"total":2,"items":[{"id":"818773962","app_id":294100, ...}]}
```

`total` is the number of matches, not of this page. For `item`, `app_id` is the first item's.

| Field | |
|---|---|
| `id`, `app_id`, `title` | |
| `subscribed` | the account is subscribed |
| `state` | on this device: `none` (nothing to download: a collection), `missing`, `outdated`, `installed` |
| `path` | the item's folder or its one file; empty when nothing is here |
| `installed_size`, `installed_updated` | bytes and update time of the version here, 0 without one |
| `enabled` | games on this device are told of it |
| `result` | Steam's EResult for the item: 1 is fine, 9 not found, 15 not allowed; the rest is empty then |
| `description` | plain text; the short one in `search` and `list` |
| `preview_url`, `previews` | the main picture; further pictures (web addresses) |
| `creator` | Steam id of the author |
| `collection`, `children` | a collection, and the ids in it; an item's `children` are the items it requires |
| `tags` | names |
| `size`, `created`, `updated` | bytes and Unix seconds of Steam's current version |
| `subscribers`, `votes_up`, `votes_down`, `score` | `score` is 0 to 1 |

`installed` prints the first seven fields only.

### `changed`, `progress`, `synced`, `error`

```json
{"event":"changed","app_id":294100,"subscribed":["818773962"],"unsubscribed":[]}
{"event":"progress","app_id":294100,"item":"818773962","title":"...","bytes_done":1048576,"bytes_total":4194304,"bytes_per_second":2097152}
{"event":"synced","app_id":294100,"downloaded":["818773962"],"removed":[],"failed":[{"id":"1","title":"...","reason":"..."}],"stopped":false,"again":false,"error":""}
{"event":"error","message":"..."}
```

`progress` comes about once a second; its bytes are of all items the sync fetches, unpacked, and the rate
is of the compressed bytes that arrive. `downloaded` holds new and updated items. `stopped` is a sync
ended before its last item; what it left resumes at the next one. `again` says another round for the app
follows. `error` is empty, or why the sync could not be done at all.

## In the game

The game reads the record the launch left, so its subscribed items, their states and folders answer at
once and without a connection. What it subscribes to or asks for with `DownloadItem` is downloaded while
it runs and posted as `ItemInstalled_t` and `DownloadItemResult_t`. An item it unsubscribes from leaves
its list; the files go at the next sync, as the game may have them open.

Not served: creating, updating and deleting items, favourites, playtime tracking, and in-game
subscriptions made on another device while the game runs.

## Check it

`ctest --test-dir build/agent` runs `workshop_item_store`. `fumarole workshop session` with a few
commands on stdin checks the service on one sign-in.
