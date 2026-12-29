#include "cloud/save_locations.h"
#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <algorithm>
#include <charconv>
#include <cstring>
#include <limits>

// ISteamRemoteStorage: the app's Steam Cloud files, served from fumarole's local cloud store,
// which `fumarole launch` brings up to the cloud before the game starts. Writes stay local.
namespace fumarole::steamclient {

namespace {

using StreamHandle = std::uint64_t;

constexpr std::uint64_t kNoQuota = 0;

cloud::LocalStore& store(Interface* self) {
    return self->client->cloud_store();
}

std::string_view name_of(const char* name) {
    return name != nullptr ? std::string_view(name) : std::string_view();
}

// A write failing on disk reports false to the game rather than unwinding through its frames.
bool write_file(Interface* self, const char* name, const void* data, std::size_t size) {
    if (name == nullptr || (data == nullptr && size > 0)) {
        return false;
    }
    bool written = false;
    try {
        written = store(self).write(name, std::string_view(static_cast<const char*>(data), size));
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "cloud write of {} failed: {}", name, failure.what());
    }
    return written;
}

bool FUMAROLE_THISCALL file_write(Interface* self, const char* name, const void* data,
                                  std::int32_t size) {
    bool written = size >= 0 && write_file(self, name, data, static_cast<std::size_t>(size));
    lucent::info("steamclient", "FileWrite({}, {} bytes) -> {} (local cloud store)", name_of(name),
                 size, written);
    return written;
}

std::int32_t FUMAROLE_THISCALL file_read(Interface* self, const char* name, void* data,
                                         std::int32_t size) {
    std::optional<std::string> bytes = store(self).read(name_of(name));
    if (!bytes || data == nullptr || size <= 0) {
        lucent::info("steamclient", "FileRead({}) -> 0 (not in the cloud store)", name_of(name));
        return 0;
    }
    std::size_t copied = std::min(bytes->size(), static_cast<std::size_t>(size));
    std::memcpy(data, bytes->data(), copied);
    lucent::info("steamclient", "FileRead({}) -> {} bytes (cloud store)", name_of(name), copied);
    return static_cast<std::int32_t>(copied);
}

SteamAPICall FUMAROLE_THISCALL file_write_async(Interface* self, const char* name, const void* data,
                                                std::uint32_t size) {
    bool written = write_file(self, name, data, size);
    lucent::info("steamclient", "FileWriteAsync({}, {} bytes) -> {} (local cloud store)",
                 name_of(name), size, written);
    Callbacks& callbacks = self->client->callbacks();
    SteamAPICall call = callbacks.start_call();
    callbacks.complete_call(
        call, kRemoteStorageFileWriteAsyncComplete,
        RemoteStorageFileWriteAsyncCompletePayload{written ? cm::kResultOk : cm::kResultFail});
    return call;
}

SteamAPICall FUMAROLE_THISCALL file_read_async(Interface* self, const char* name,
                                               std::uint32_t offset, std::uint32_t size) {
    std::optional<std::string> bytes = store(self).read(name_of(name));
    Callbacks& callbacks = self->client->callbacks();
    SteamAPICall call = callbacks.start_call();
    RemoteStorageFileReadAsyncCompletePayload payload{call, cm::kResultFileNotFound, offset, 0};
    if (bytes && offset <= bytes->size()) {
        std::string part = bytes->substr(offset, size);
        payload.result = cm::kResultOk;
        payload.read = static_cast<std::uint32_t>(part.size());
        self->client->remote_storage().hold_read(call, std::move(part));
    }
    lucent::info("steamclient", "FileReadAsync({}) -> EResult {}, {} bytes (cloud store)",
                 name_of(name), payload.result, payload.read);
    callbacks.complete_call(call, kRemoteStorageFileReadAsyncComplete, payload);
    return call;
}

bool FUMAROLE_THISCALL file_read_async_complete(Interface* self, SteamAPICall call, void* data,
                                                std::uint32_t size) {
    std::optional<std::string> bytes = self->client->remote_storage().take_read(call);
    if (!bytes || data == nullptr || size < bytes->size()) {
        return false;
    }
    std::memcpy(data, bytes->data(), bytes->size());
    return true;
}

bool FUMAROLE_THISCALL file_forget(Interface* self, const char* name) {
    bool forgotten = store(self).forget(name_of(name));
    lucent::info("steamclient", "FileForget({}) -> {} (local only)", name_of(name), forgotten);
    return forgotten;
}

bool FUMAROLE_THISCALL file_delete(Interface* self, const char* name) {
    bool removed = store(self).remove(name_of(name));
    lucent::info("steamclient", "FileDelete({}) -> {} (local only)", name_of(name), removed);
    return removed;
}

bool FUMAROLE_THISCALL set_sync_platforms(Interface* self, const char* name,
                                          std::uint32_t /*platforms*/) {
    return store(self).exists(name_of(name));
}

std::uint32_t FUMAROLE_THISCALL sync_platforms(Interface* self, const char* name) {
    return store(self).exists(name_of(name)) ? cloud::kPlatformAll : 0;
}

StreamHandle FUMAROLE_THISCALL stream_open(Interface* self, const char* name) {
    return name != nullptr ? self->client->remote_storage().open_stream(name) : 0;
}

bool FUMAROLE_THISCALL stream_write_chunk(Interface* self, StreamHandle handle, const void* data,
                                          std::int32_t size) {
    return data != nullptr && size >= 0 &&
           self->client->remote_storage().append(
               handle,
               std::string_view(static_cast<const char*>(data), static_cast<std::size_t>(size)));
}

bool FUMAROLE_THISCALL stream_close(Interface* self, StreamHandle handle) {
    std::optional<std::pair<std::string, std::string>> stream =
        self->client->remote_storage().close_stream(handle);
    if (!stream) {
        return false;
    }
    bool written =
        write_file(self, stream->first.c_str(), stream->second.data(), stream->second.size());
    lucent::info("steamclient", "FileWriteStreamClose({}, {} bytes) -> {} (local cloud store)",
                 stream->first, stream->second.size(), written);
    return written;
}

bool FUMAROLE_THISCALL stream_cancel(Interface* self, StreamHandle handle) {
    return self->client->remote_storage().close_stream(handle).has_value();
}

bool FUMAROLE_THISCALL file_exists(Interface* self, const char* name) {
    bool exists = store(self).exists(name_of(name));
    if (self->client->first_call("FileExists " + std::string(name_of(name)))) {
        lucent::info("steamclient", "FileExists({}) -> {} (cloud store)", name_of(name), exists);
    }
    return exists;
}

bool FUMAROLE_THISCALL file_persisted(Interface* self, const char* name) {
    return store(self).persisted(name_of(name));
}

std::int32_t FUMAROLE_THISCALL file_size(Interface* self, const char* name) {
    std::optional<std::uint64_t> size = store(self).size(name_of(name));
    if (self->client->first_call("GetFileSize " + std::string(name_of(name)))) {
        lucent::info("steamclient", "GetFileSize({}) -> {} (cloud store)", name_of(name),
                     size.value_or(0));
    }
    return static_cast<std::int32_t>(
        std::min<std::uint64_t>(size.value_or(0), std::numeric_limits<std::int32_t>::max()));
}

std::int64_t FUMAROLE_THISCALL file_timestamp(Interface* self, const char* name) {
    return store(self).timestamp(name_of(name));
}

std::int32_t FUMAROLE_THISCALL file_count(Interface* self) {
    std::size_t count = store(self).files().size();
    if (self->client->first_call("GetFileCount")) {
        lucent::info("steamclient", "GetFileCount -> {} (cloud store)", count);
    }
    return static_cast<std::int32_t>(count);
}

const char* FUMAROLE_THISCALL file_name_and_size(Interface* self, int index, std::int32_t* size) {
    std::vector<cloud::StoredFile> files = store(self).files();
    if (index < 0 || static_cast<std::size_t>(index) >= files.size()) {
        if (size != nullptr) {
            *size = 0;
        }
        return "";
    }
    const cloud::StoredFile& file = files[static_cast<std::size_t>(index)];
    if (size != nullptr) {
        *size = static_cast<std::int32_t>(file.size);
    }
    return self->client->kept(file.name);
}

std::uint64_t app_quota(Interface* self) {
    std::string text = self->client->connection().app_info_value("ufs/quota");
    std::uint64_t quota = kNoQuota;
    std::from_chars(text.data(), text.data() + text.size(), quota);
    return quota;
}

// STEAMREMOTESTORAGE_INTERFACE_VERSION014 widened both counts from int32 to uint64.
constexpr int kFirstWideQuotaVersion = 14;

template <class Bytes> Bytes byte_count(std::uint64_t bytes) {
    constexpr std::uint64_t kMost = std::numeric_limits<Bytes>::max();
    return static_cast<Bytes>(std::min(bytes, kMost));
}

template <class Bytes>
bool FUMAROLE_THISCALL quota(Interface* self, Bytes* total, Bytes* available) {
    std::uint64_t limit = app_quota(self);
    std::uint64_t used = store(self).used_bytes();
    if (total != nullptr) {
        *total = byte_count<Bytes>(limit);
    }
    if (available != nullptr) {
        *available = byte_count<Bytes>(limit > used ? limit - used : 0);
    }
    return true;
}

bool FUMAROLE_THISCALL cloud_enabled_for_account(Interface* self) {
    return self->client->connection().signed_in();
}

// The app uses Steam Cloud when its app info gives it a quota.
bool FUMAROLE_THISCALL cloud_enabled_for_app(Interface* self) {
    bool enabled = app_quota(self) > 0;
    if (self->client->first_call("IsCloudEnabledForApp")) {
        lucent::info("steamclient", "IsCloudEnabledForApp -> {} (ufs quota from app info)",
                     enabled);
    }
    return enabled;
}

// The user's own setting is not changed by a game here.
void FUMAROLE_THISCALL set_cloud_enabled_for_app(Interface* /*self*/, bool /*enabled*/) {
}

// Nothing in the store changes under a running game.
std::uint32_t FUMAROLE_THISCALL local_file_change_count(Interface* /*self*/) {
    return 0;
}

bool FUMAROLE_THISCALL file_write_batch(Interface* /*self*/) {
    return true;
}

} // namespace

std::vector<ServedMethod> remote_storage_methods(const InterfaceSpec& spec) {
    return {
        serve("FileWrite", &file_write),
        serve("FileRead", &file_read),
        serve("FileWriteAsync", &file_write_async),
        serve("FileReadAsync", &file_read_async),
        serve("FileReadAsyncComplete", &file_read_async_complete),
        serve("FileForget", &file_forget),
        serve("FileDelete", &file_delete),
        serve("SetSyncPlatforms", &set_sync_platforms),
        serve("GetSyncPlatforms", &sync_platforms),
        serve("FileWriteStreamOpen", &stream_open),
        serve("FileWriteStreamWriteChunk", &stream_write_chunk),
        serve("FileWriteStreamClose", &stream_close),
        serve("FileWriteStreamCancel", &stream_cancel),
        serve("FileExists", &file_exists),
        serve("FilePersisted", &file_persisted),
        serve("GetFileSize", &file_size),
        serve("GetFileTimestamp", &file_timestamp),
        serve("GetFileCount", &file_count),
        serve("GetFileNameAndSize", &file_name_and_size),
        interface_version(spec) < kFirstWideQuotaVersion
            ? serve("GetQuota", &quota<std::int32_t>)
            : serve("GetQuota", &quota<std::uint64_t>),
        serve("IsCloudEnabledForAccount", &cloud_enabled_for_account),
        serve("IsCloudEnabledForApp", &cloud_enabled_for_app),
        serve("SetCloudEnabledForApp", &set_cloud_enabled_for_app),
        serve("GetLocalFileChangeCount", &local_file_change_count),
        serve("BeginFileWriteBatch", &file_write_batch),
        serve("EndFileWriteBatch", &file_write_batch),
    };
}

} // namespace fumarole::steamclient
