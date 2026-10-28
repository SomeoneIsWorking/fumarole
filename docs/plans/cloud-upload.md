# Cloud upload

Status: built (`docs/cloud.md`); upload is the default, as in Steam (`--no-cloud-upload` turns it
off).

## Decisions (user, 2026-10-29): follow Steam's own client wherever it has a rule

1. When to upload: the host, after Wine exits, not the steamclient DLL. The host holds the
   account's session and survives a game crash. `fumarole launch` waits for Wine and syncs; with
   `--json` the caller (openSU) runs `fumarole cloud <appid> --exited` after the game exits.
2. Conflicts: Steam's rule, decided by change number. Changed only locally: upload. Changed only
   in the cloud: download. Changed on both sides: touch neither copy, report the conflict and let
   openSU ask the player (keep local or keep cloud), as Steam's conflict dialog does; the CLI
   settles it with `--keep local|cloud`, and Steam is told the choice
   (`Cloud.ClientConflictResolution`).
3. Deletions: a game's deletes are mirrored to the cloud, as Steam does.
4. Launch signalling: `Cloud.SignalAppLaunchIntent` before the game and
   `Cloud.SignalAppExitSyncDone` after the post-exit sync, as Steam does.
5. Auto-Cloud placement first: Auto-Cloud files live in the app's Wine prefix where the game
   reads them, and uploads read them from there.
6. Before every upload and every delete the cloud copy goes to the app's backup store
   (`userdata/<appid>/backups`, kept), as does a local copy a download would overwrite.
7. Upload by default, as Steam does, once the plain host launch and `--keep local` are proven;
   `--no-cloud-upload` turns it off. The post-exit sign-in continues the launch's client instance
   (`client_instance_id` at logon) if Steam allows it.

## Calls (`steammessages_cloud.steamclient.proto`)

`Cloud.BeginAppUploadBatch#1`, per file `Cloud.ClientBeginFileUpload#1`, the block requests as
given, `Cloud.ClientCommitFileUpload#1` (also after a failed transfer, as failed: Steam refuses
later uploads of an uncommitted file; steam-bus `CloudUtils.UploadFileAsync`),
`Cloud.ClientDeleteFile#1`, `Cloud.CompleteAppUploadBatchBlocking#1`, then a fresh listing whose
SHA-1s must match what was sent.
