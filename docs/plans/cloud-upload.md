# Cloud upload

Status: designed, not built; waiting for the user's decisions below before anything writes to a
user's Steam Cloud. `fumarole launch --cloud-upload` refuses until then.

## What uploading needs (Cloud service, `steammessages_cloud.steamclient.proto`)

1. `Cloud.BeginAppUploadBatch#1`: `appid`, `machine_name`, `files_to_upload`, `files_to_delete`,
   `client_id`, `app_build_id` -> `batch_id`, `app_change_number`.
2. Per file, `Cloud.ClientBeginFileUpload#1`: `appid`, `filename` (cloud path), `file_size` and
   `raw_file_size` (equal: sent uncompressed), `file_sha` (raw SHA-1), `time_stamp`,
   `platforms_to_sync`, `cell_id`, `can_encrypt` false, `upload_batch_id` -> `block_requests`
   (host, path, https, `http_method`, headers, `block_offset`/`block_length` or
   `explicit_body_data`). Each block is sent as given (headers verbatim), then
   `Cloud.ClientCommitFileUpload#1` (`transfer_succeeded`, `appid`, `file_sha`, `filename`) ->
   `file_committed`. A begun file is committed even when its transfer failed, as failed; Steam
   refuses later uploads of an uncommitted one (steam-bus `CloudUtils.UploadFileAsync`).
3. Deletes: `Cloud.ClientDeleteFile#1` with `upload_batch_id`.
4. `Cloud.CompleteAppUploadBatchBlocking#1` (`appid`, `batch_id`, `batch_eresult`).
5. List again and record the new `current_change_number` and SHA-1s in `cloud.vdf`.

Also part of Valve's flow: `Cloud.SignalAppLaunchIntent#1` (returns pending operations of
another machine still running or uploading the app) and `Cloud.SignalAppExitSyncDone`. They tell
other devices this machine is playing.

## Conflict rules

The base is `cloud.vdf`: the change number and per-file SHA-1 of the last sync.

- Before uploading, list again. Same change number: nothing changed in the cloud; upload the
  files whose local SHA-1 differs from the record.
- Different change number: for each file to upload, compare the cloud SHA-1 with the record.
  Unchanged in the cloud: upload. Changed in both places: a conflict. Steam's client asks the
  player (local or cloud, showing both timestamps and the machine name) and reports the choice
  with `Cloud.ClientConflictResolution`; timestamps inform the choice, they do not decide it.
- A file deleted locally that is unchanged in the cloud goes in `files_to_delete`.

## Decisions for the user

1. When to upload: in the steamclient at the game's shutdown (the DLL then needs SHA-1 and the
   upload calls; a game killed hard never uploads), or on the host after the game exits (`launch`
   waits for Wine instead of replacing itself with it, and openSU's `--json` path runs
   `fumarole cloud <appid> --push` afterwards).
2. Conflicts: ask (needs a UI path through openSU), keep local, keep cloud, or never overwrite a
   changed cloud file (stop and report).
3. Deletions: propagate a game's `FileDelete` to the cloud, or keep cloud files until deleted in
   Valve's client.
4. Send `SignalAppLaunchIntent`/`SignalAppExitSyncDone` (other devices see this machine playing),
   or not.
5. Auto-Cloud files: upload only after they are placed in the Wine prefix
   (`docs/issues/autocloud-placement.md`).
