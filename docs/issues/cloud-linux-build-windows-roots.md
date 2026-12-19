# A Linux build's cloud files go to the Windows roots

Status: open.

Found 2026-12-19 on Fedora: `fumarole launch 736260` (Baba Is You's Linux build, Steam's install)
synced its Auto-Cloud files under `%WinAppDataRoaming%Baba_Is_You/`, which `cloud/cloud_paths`
maps only to the Wine prefix's Windows folders. The Linux build reads its save from
`~/.local/share/Baba_Is_You`, so a native run neither gets the cloud copy nor uploads its own.
macOS builds have the same gap.

Proper fix: Steam's `ufs/rootoverrides` from app info (a Windows root mapped to `LinuxHome`,
`LinuxXdgDataHome`, `MacAppSupport`, ... with `addpath` and `useinstead`) and the Linux and macOS
roots themselves in `CloudPaths`, chosen by the build's OS.
