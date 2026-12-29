# Steam Cloud (`src/cloud/`, `src/userdata/`, `src/cli/app_cloud.*`)

Owns an app's Steam Cloud files for the signed-in account: where each lives on this machine, the
sync with the cloud by Steam's rules, the launch and exit signals, and the backups taken before
anything is replaced or deleted. The decisions behind it are in `docs/plans/cloud-upload.md`.

## Layout

- `userdata/<appid>/local`: the app's user data folder (`ISteamUser::GetUserDataFolder`).
- `userdata/<appid>/remote`: the app's `ISteamRemoteStorage` files, at their cloud names
  (`userdata/app_user_data.h`).
- Auto-Cloud files (`ufs/savefiles` in app info; cloud paths like
  `%WinAppDataRoaming%Upload Labs/savegame.dat`) live where the game reads them, in its Wine prefix
  (`launch/wine_prefix.*`): `%WinAppDataRoaming%`, `%WinAppDataLocal%`, `%WinAppDataLocalLow%`
  under the prefix user's `AppData`, `%WinMyDocuments%` (`Documents`), `%WinSavedGames%`
  (`Saved Games`), `%GameInstall%` the install folder (`cloud/cloud_paths.*`). Folders Wine has not
  made yet are made when a file is placed.
- `userdata/<appid>/cloud.vdf`: the change number and, per cloud path, the SHA-1, timestamp and
  size at the last sync.
- `userdata/<appid>/backups/<UTC time>-change<n>/`: `cloud/<path>` and `local/<path>` copies taken
  before fumarole replaced or deleted them, with Steam's listing in `listing.vdf`. Kept; nothing
  prunes it.

## Which local files belong to the cloud (`save_locations.*`, `cloud_paths.*`)

Every file in `remote`, and every file a Windows `savefiles` rule matches: root folder + `path`
(`{64BitSteamID}` and `{Steam3AccountID}` filled in), names matching `pattern` (`*`, `?`,
case-insensitive), subfolders when `recursive`. Steam's `steam_autocloud.vdf` marker never is.

## Cloud calls (`cloud_service.*`)

- List: `Cloud.GetAppFileChangelist#1` (`synced_change_number` 0) returns every file and
  `current_change_number`; a path is `path_prefixes[path_prefix_index]` + `file_name`.
- Download: `Cloud.ClientFileDownload#1` gives the URL and headers for a GET; a `file_size` below
  `raw_file_size` means a one-entry ZIP; the result must match the listed size and SHA-1.
- Upload batch: `Cloud.BeginAppUploadBatch#1` (machine name `fumarole`, the logon's
  `client_instance_id`, the installed build, every upload and delete), per file
  `Cloud.ClientBeginFileUpload#1` (sent uncompressed: `file_size` = `raw_file_size`), each block
  request sent with its method (EHTTPMethod), URL, headers verbatim and the given byte range, then
  `Cloud.ClientCommitFileUpload#1` (committed as failed when a block failed: Steam refuses an
  uncommitted file later); deletes `Cloud.ClientDeleteFile#1` (`is_explicit_delete`); then
  `Cloud.CompleteAppUploadBatchBlocking#1` with the batch's EResult.
- Signals: `Cloud.SignalAppLaunchIntent#1` before the game starts (its pending operations of other
  machines are logged and passed on; when Steam holds the launch for them with EResult 108
  TooManyPending, the intent is sent again with `ignore_pending_operations`, Steam's "Play
  anyway"), `Cloud.SignalAppExitSyncDone#1` after the post-exit sync,
  `Cloud.ClientConflictResolution#1` when the player settled a conflict.

## Sync rule (`cloud_sync.*`)

For each cloud path (cloud files not synced to Windows, or forgotten, are left alone):

- Local and cloud SHA-1 equal: current.
- Changed here (SHA-1 differs from the record, a new file, or gone) and not in the cloud: uploaded,
  or deleted in the cloud. The cloud counts as changed only when its change number moved since the
  record, and then only for files whose SHA-1 differs from the record.
- Gone here counts as a delete only in the exit sync (`--exited`, `SyncOptions::after_session`),
  when the game has just run. Before a session nothing deleted the file (a new or rebuilt prefix,
  a moved data dir), so a file the cloud holds is downloaded again.
- Changed only in the cloud: downloaded (mtime set to the cloud timestamp), or removed here.
- Changed on both sides, or different where the record says neither changed: a conflict. While any
  conflict is unsettled nothing moves either way; the sync reports each with both timestamps.
  `--keep local` or `--keep cloud` settles all of them for the app, as Steam's dialog does.

Downloads come eight at a time into `cloud-incoming` beside the record, one per SHA-1, and only when all are there does any
save here change; after a failure the next sync fetches what is missing.
With `--no-cloud-upload` local changes and deletes are only reported.
Before an upload or delete the cloud copy of every affected file is downloaded into a backup;
before a download or removal overwrites a local file that was never synced, the local copy is.
After the batch the cloud is listed again: each upload must read back with its SHA-1, each delete
must be gone, and the record takes the new change number.

## Flow

- `fumarole launch <appid>`: sign in, `SignalAppLaunchIntent` (sent again past another machine's
  pending work, as above), sync; conflicts stop the launch (exit
  status 3). Any other sync failure (a refused upload, a lost connection) is a warning and the game
  starts with the files already here, as Steam's "play anyway"; a failed exit sync is a warning too,
  and the launch exits with the game's status. The launch's client instance id is kept in `userdata/<appid>/launch.vdf`. Then Wine
  runs and the host waits for it, syncs on the session it signed in with and sends `SignalAppExitSyncDone`,
  then forgets the id. A session that no longer answers after the game (a machine that slept, Steam's
  restart) is replaced by a new logon asking for the same client instance (`client_instance_id`). A
  game that crashes still gets the post-exit sync.
- `fumarole launch <appid> --json`: the same before the game; prints the Wine command with
  `pending_remote_operations`, or the conflicts as `{"app_id":..,"cloud_conflicts":[{"path",
  "local_time","cloud_time"}]}` with status 3. The caller runs the game, then
  `fumarole cloud <appid> --exited`, which continues the launch's client instance the same way.
- `fumarole cloud <appid> [--no-cloud-upload] [--keep local|cloud] [--exited] [--json]`: one sync.
  With `--json` it prints the conflicts as `launch --json` does (status 3), and nothing when the
  sync completes.
- Cloud file names match case-insensitively (`cloud_sync.cpp` `cloud_key`): Steam lists them
  lowercased, while a game creates its save folder in any case (`SavedGames/DustAET`). The
  listing, the files here and the sync record pair by the lowercased name; a file keeps the
  cloud's spelling when the cloud has it.
- `fumarole cloud <appid> --backup DIR`: every persisted cloud file and the listing into
  `DIR/<UTC time>-change<n>/`; read-only on the cloud.

The steamclient serves `ISteamRemoteStorage` from `remote` (`docs/steamclient.md`); a game's
writes stay there until the host's post-exit sync.

## Check it

On Upload Labs (3606890), whose cloud is backed up in `scratch/cloud-backup/3606890`:
`fumarole cloud 3606890 --keep cloud` logs `savegame.dat: local copy backed up to ...` and
`downloaded` for `savegame.dat`, `schematics/X.dat` and `X1.dat`, placed under the prefix's
`AppData/Roaming/Upload Labs`; the game then opens on the player's lab instead of the tutorial.
After a run, `fumarole cloud 3606890 --exited` logs `cloud copy backed up`,
`uploaded, N bytes`, `read back from the cloud, SHA-1 ... matches` and `exit sync done sent`.
`tools/fumarole_tools/wine_run.py 3606890 --host` runs plain `fumarole launch`; its `wine.log` shows
`Wine exited with 0`, `client instance N asked for, Steam gave N` and the post-exit sync.
