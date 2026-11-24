#pragma once

#include "steamclient/interface_spec.h"

namespace fumarole::steamclient::specs {

// Interface versions that a game asks for and that interface_specs.h's decompiles never showed.
// Written here rather than in the generated file, which flat_api.py rebuilds from its decompiles.
//
// Each slot comes from the game's own 32-bit steam_api.dll and not from an SDK header: the
// export's RVA (llvm-readobj --coff-exports), then the thunk's `movl 0xNN(%eax), %eax` after it
// loads the vtable (llvm-objdump -d), slot = 0xNN / 4. The stack words are the `pushl 0xNN(%ebp)`
// arguments the thunk forwards. When the dll gets a Ghidra decompile, add the game to flat_api.py's
// inputs instead: the generated table then carries the version and its entry here goes.

// Celeste's steam_api.dll (SDK 1.4x, SteamClient017, through CSteamworks.dll) asks for
// SteamUtils009, the version that added IsVRHeadsetStreamingEnabled and
// SetVRHeadsetStreamingEnabled to 008: its thunks give slots 0-29, the same as SteamUtils010's
// first 30, RunFrame at slot 14 having no flat export to show it.
inline constexpr SlotSpec kSteamUtils009Slots[] = {
    {"GetSecondsSinceAppActive", 0, false},
    {"GetSecondsSinceComputerActive", 0, false},
    {"GetConnectedUniverse", 0, false},
    {"GetServerRealTime", 0, false},
    {"GetIPCountry", 0, false},
    {"GetImageSize", 3, false},
    {"GetImageRGBA", 3, false},
    {"GetCSERIPPort", 2, false},
    {"GetCurrentBatteryPower", 0, false},
    {"GetAppID", 0, false},
    {"SetOverlayNotificationPosition", 1, false},
    {"IsAPICallCompleted", 3, false},
    {"GetAPICallFailureReason", 2, false},
    {"GetAPICallResult", 6, false},
    {"RunFrame", 0, false},
    {"GetIPCCallCount", 0, false},
    {"SetWarningMessageHook", 1, false},
    {"IsOverlayEnabled", 0, false},
    {"BOverlayNeedsPresent", 0, false},
    {"CheckFileSignature", 1, false},
    {"ShowGamepadTextInput", 5, false},
    {"GetEnteredGamepadTextLength", 0, false},
    {"GetEnteredGamepadTextInput", 2, false},
    {"GetSteamUILanguage", 0, false},
    {"IsSteamRunningInVR", 0, false},
    {"SetOverlayNotificationInset", 2, false},
    {"IsSteamInBigPictureMode", 0, false},
    {"StartVRDashboard", 0, false},
    {"IsVRHeadsetStreamingEnabled", 0, false},
    {"SetVRHeadsetStreamingEnabled", 1, false},
};
inline constexpr InterfaceSpec kSteamUtils009{"ISteamUtils", "SteamUtils009", kSteamUtils009Slots};

// The same dll's STEAMREMOTESTORAGE_INTERFACE_VERSION014: slots 0-54, in the order and with the
// stack words of STEAMREMOTESTORAGE_INTERFACE_VERSION016's first 55, which adds the local file
// change and write batch methods after them.
inline constexpr SlotSpec kSteamRemoteStorage014Slots[] = {
    {"FileWrite", 3, false},
    {"FileRead", 3, false},
    {"FileWriteAsync", 3, false},
    {"FileReadAsync", 3, false},
    {"FileReadAsyncComplete", 4, false},
    {"FileForget", 1, false},
    {"FileDelete", 1, false},
    {"FileShare", 1, false},
    {"SetSyncPlatforms", 2, false},
    {"FileWriteStreamOpen", 1, false},
    {"FileWriteStreamWriteChunk", 4, false},
    {"FileWriteStreamClose", 2, false},
    {"FileWriteStreamCancel", 2, false},
    {"FileExists", 1, false},
    {"FilePersisted", 1, false},
    {"GetFileSize", 1, false},
    {"GetFileTimestamp", 1, false},
    {"GetSyncPlatforms", 1, false},
    {"GetFileCount", 0, false},
    {"GetFileNameAndSize", 2, false},
    {"GetQuota", 2, false},
    {"IsCloudEnabledForAccount", 0, false},
    {"IsCloudEnabledForApp", 0, false},
    {"SetCloudEnabledForApp", 1, false},
    {"UGCDownload", 3, false},
    {"GetUGCDownloadProgress", 4, false},
    {"GetUGCDetails", 6, false},
    {"UGCRead", 6, false},
    {"GetCachedUGCCount", 0, false},
    {"GetCachedUGCHandle", 1, false},
    {"PublishWorkshopFile", 8, false},
    {"CreatePublishedFileUpdateRequest", 2, false},
    {"UpdatePublishedFileFile", 3, false},
    {"UpdatePublishedFilePreviewFile", 3, false},
    {"UpdatePublishedFileTitle", 3, false},
    {"UpdatePublishedFileDescription", 3, false},
    {"UpdatePublishedFileVisibility", 3, false},
    {"UpdatePublishedFileTags", 3, false},
    {"CommitPublishedFileUpdate", 2, false},
    {"GetPublishedFileDetails", 3, false},
    {"DeletePublishedFile", 2, false},
    {"EnumerateUserPublishedFiles", 1, false},
    {"SubscribePublishedFile", 2, false},
    {"EnumerateUserSubscribedFiles", 1, false},
    {"UnsubscribePublishedFile", 2, false},
    {"UpdatePublishedFileSetChangeDescription", 3, false},
    {"GetPublishedItemVoteDetails", 2, false},
    {"UpdateUserPublishedItemVote", 3, false},
    {"GetUserPublishedItemVoteDetails", 2, false},
    {"EnumerateUserSharedWorkshopFiles", 5, false},
    {"PublishVideo", 9, false},
    {"SetUserPublishedFileAction", 3, false},
    {"EnumeratePublishedFilesByUserAction", 2, false},
    {"EnumeratePublishedWorkshopFiles", 6, false},
    {"UGCDownloadToLocation", 4, false},
};
inline constexpr InterfaceSpec kSteamRemoteStorage014{
    "ISteamRemoteStorage", "STEAMREMOTESTORAGE_INTERFACE_VERSION014", kSteamRemoteStorage014Slots};

// And its STEAMUGC_INTERFACE_VERSION010: slots 0-73, each method's words those of
// STEAMUGC_INTERFACE_VERSION016, which inserts methods among them; CreateQueryAllUGCRequest is the
// one 016 splits into a page and a cursor overload.
inline constexpr SlotSpec kSteamUGC010Slots[] = {
    {"CreateQueryUserUGCRequest", 7, false},
    {"CreateQueryAllUGCRequest", 5, false},
    {"CreateQueryUGCDetailsRequest", 2, false},
    {"SendQueryUGCRequest", 2, false},
    {"GetQueryUGCResult", 4, false},
    {"GetQueryUGCPreviewURL", 5, false},
    {"GetQueryUGCMetadata", 5, false},
    {"GetQueryUGCChildren", 5, false},
    {"GetQueryUGCStatistic", 5, false},
    {"GetQueryUGCNumAdditionalPreviews", 3, false},
    {"GetQueryUGCAdditionalPreview", 9, false},
    {"GetQueryUGCNumKeyValueTags", 3, false},
    {"GetQueryUGCKeyValueTag", 8, false},
    {"ReleaseQueryUGCRequest", 2, false},
    {"AddRequiredTag", 3, false},
    {"AddExcludedTag", 3, false},
    {"SetReturnOnlyIDs", 3, false},
    {"SetReturnKeyValueTags", 3, false},
    {"SetReturnLongDescription", 3, false},
    {"SetReturnMetadata", 3, false},
    {"SetReturnChildren", 3, false},
    {"SetReturnAdditionalPreviews", 3, false},
    {"SetReturnTotalOnly", 3, false},
    {"SetReturnPlaytimeStats", 3, false},
    {"SetLanguage", 3, false},
    {"SetAllowCachedResponse", 3, false},
    {"SetCloudFileNameFilter", 3, false},
    {"SetMatchAnyTag", 3, false},
    {"SetSearchText", 3, false},
    {"SetRankedByTrendDays", 3, false},
    {"AddRequiredKeyValueTag", 4, false},
    {"RequestUGCDetails", 3, false},
    {"CreateItem", 2, false},
    {"StartItemUpdate", 3, false},
    {"SetItemTitle", 3, false},
    {"SetItemDescription", 3, false},
    {"SetItemUpdateLanguage", 3, false},
    {"SetItemMetadata", 3, false},
    {"SetItemVisibility", 3, false},
    {"SetItemTags", 3, false},
    {"SetItemContent", 3, false},
    {"SetItemPreview", 3, false},
    {"RemoveItemKeyValueTags", 3, false},
    {"AddItemKeyValueTag", 4, false},
    {"AddItemPreviewFile", 4, false},
    {"AddItemPreviewVideo", 3, false},
    {"UpdateItemPreviewFile", 4, false},
    {"UpdateItemPreviewVideo", 4, false},
    {"RemoveItemPreview", 3, false},
    {"SubmitItemUpdate", 3, false},
    {"GetItemUpdateProgress", 4, false},
    {"SetUserItemVote", 3, false},
    {"GetUserItemVote", 2, false},
    {"AddItemToFavorites", 3, false},
    {"RemoveItemFromFavorites", 3, false},
    {"SubscribeItem", 2, false},
    {"UnsubscribeItem", 2, false},
    {"GetNumSubscribedItems", 0, false},
    {"GetSubscribedItems", 2, false},
    {"GetItemState", 2, false},
    {"GetItemInstallInfo", 6, false},
    {"GetItemDownloadInfo", 4, false},
    {"DownloadItem", 3, false},
    {"BInitWorkshopForGameServer", 2, false},
    {"SuspendDownloads", 1, false},
    {"StartPlaytimeTracking", 2, false},
    {"StopPlaytimeTracking", 2, false},
    {"StopPlaytimeTrackingForAllItems", 0, false},
    {"AddDependency", 4, false},
    {"RemoveDependency", 4, false},
    {"AddAppDependency", 3, false},
    {"RemoveAppDependency", 3, false},
    {"GetAppDependencies", 2, false},
    {"DeleteItem", 2, false},
};
inline constexpr InterfaceSpec kSteamUGC010{"ISteamUGC", "STEAMUGC_INTERFACE_VERSION010",
                                            kSteamUGC010Slots};

inline constexpr const InterfaceSpec* kLegacy[] = {&kSteamUtils009, &kSteamRemoteStorage014,
                                                   &kSteamUGC010};

} // namespace fumarole::steamclient::specs
