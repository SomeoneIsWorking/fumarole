# Auto-Cloud files are not placed in the Wine prefix

Observed: Upload Labs (3606890) keeps its save through Auto-Cloud
(`%WinAppDataRoaming%Upload Labs/savegame.dat`, `schematics/X.dat`, `X1.dat`). `fumarole launch`
pulls them into `userdata/3606890/remote/%WinAppDataRoaming%Upload Labs/`, but the game reads
`AppData\Roaming\Upload Labs` in its Wine prefix, so it starts at the tutorial instead of the
player's lab.

Expected: like Steam, place each Auto-Cloud file at its root (`%WinAppDataRoaming%` -> the
prefix's `users/<user>/AppData/Roaming`, `%WinMyDocuments%`, `%WinAppDataLocal%`,
`%WinAppDataLocalLow%`, `%GameInstall%`, `%WinSavedGames%`) before the game starts, with the same
never-overwrite-a-local-change rule as the store, and read them back from there for an upload.

Owner: `src/cloud/cloud_sync.*` (placement) with the prefix path from `src/launch/wine_launch.*`.
The root names a game uses are in its app info `ufs/savefiles`.
