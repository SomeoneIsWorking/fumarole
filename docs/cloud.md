# Steam Cloud (`src/cloud/`, `src/userdata/`)

Owns an app's Steam Cloud files for the signed-in account: reading the cloud, the local store a
game reads and writes, and what was last synced. fumarole never writes to the cloud; uploading
is not built (see `docs/plans/cloud-upload.md`).

## Layout (`userdata/app_user_data.h`)

Under the data directory, like Steam's `userdata/<account>/<app>` for the one signed-in account:

- `userdata/<appid>/local`: the app's user data folder (`ISteamUser::GetUserDataFolder`).
- `userdata/<appid>/remote`: the local cloud store. A file sits at its cloud path: an
  `ISteamRemoteStorage` file (no path prefix) at its name, an Auto-Cloud file under its prefix
  directory (`%WinAppDataRoaming%Upload Labs/savegame.dat`).
- `userdata/<appid>/cloud.vdf`: the change number and, per cloud path, the SHA-1, timestamp and
  size last synced.

## Reading the cloud (`cloud_service.*`)

- List: `Cloud.GetAppFileChangelist#1` with `synced_change_number` 0 returns the whole list and
  `current_change_number`. A file's path is `path_prefixes[path_prefix_index]` + `file_name`;
  `raw_file_size`, `sha_file` (raw SHA-1), `time_stamp` (Unix seconds), `platforms_to_sync`
  (ERemoteStoragePlatform bits, Windows = 1) and `persist_state` (0 persisted, 1 forgotten,
  2 deleted).
- Download: `Cloud.ClientFileDownload#1` gives `url_host`, `url_path`, `use_https` and
  `request_headers` for an HTTP GET. A `file_size` below `raw_file_size` means the body is a
  one-entry ZIP. `encrypted` files are refused. The result must have the listed size and SHA-1.

## Pull (`cloud_sync.*`)

`fumarole launch` pulls before Wine starts (also with `--json`); `fumarole cloud <appid>` pulls
alone. Files not synced to Windows and forgotten files are skipped. For each other file, with
"unchanged here" meaning the local file still has the recorded SHA-1 (or is absent and was never
synced):

- local SHA-1 equals the cloud's: current, recorded.
- changed here, cloud unchanged since the record: kept (`changed here, not uploaded`).
- changed here and in the cloud: a conflict; the local file is kept and the cloud copy not fetched.
- otherwise: downloaded (atomically, mtime set to the cloud timestamp) and recorded.
- deleted in the cloud: removed here only if unchanged here.

A local file that was never synced is never overwritten. The record's change number is Steam's
`current_change_number` at the pull.

## The game's view (`local_store.*`, `docs/steamclient.md`)

`ISteamRemoteStorage` is served from `remote`, minus `%Prefix%` directories. Writes, deletes and
forgets change only the local store; at shutdown the steamclient logs how many files the game
changed. Auto-Cloud files are pulled into the store but not placed where the game looks for them
in the Wine prefix (see `docs/issues/autocloud-placement.md`).

## Back up

`fumarole cloud <appid> --backup DIR` copies every persisted cloud file to `DIR/files/<path>`
(SHA-1 checked) with the listing in `DIR/listing.vdf`. Read-only on the cloud.

## Check it

`fumarole launch 1794680 --json` logs `SaveData: downloaded, 161054 bytes` and the pull summary
`cloud change 35, 1 files listed: 1 downloaded`; the game's log then shows
`GetFileSize(SaveData) -> 161054 (cloud store)`, `FileRead(SaveData) -> 161054 bytes` and its own
`FileWriteAsync(SaveData, ...) -> true (local cloud store)`. The next pull reports that file as
`changed here, not uploaded`.
