#include "cm/client.h"

#include "cm/directory.h"

#include <steammessages_clientserver_login.pb.h>

#include <lucent/log.h>

#include <zlib.h>

#include <cstring>
#include <exception>
#include <stdexcept>

namespace fumarole::cm {

namespace {

std::uint32_t read_u32(std::string_view bytes, size_t offset) {
    if (offset + 4 > bytes.size()) {
        throw std::runtime_error("CM frame truncated");
    }
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, 4);
    return value;
}

void append_u32(std::string& out, std::uint32_t value) {
    char bytes[4];
    std::memcpy(bytes, &value, 4);
    out.append(bytes, 4);
}

std::string gunzip(const std::string& data, size_t expected) {
    std::string out(expected, '\0');
    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        throw std::runtime_error("inflateInit2 failed");
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    stream.avail_in = static_cast<uInt>(data.size());
    stream.next_out = reinterpret_cast<Bytef*>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    int rc = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (rc != Z_STREAM_END || stream.total_out != expected) {
        throw std::runtime_error("CMsgMulti payload did not inflate to its declared size");
    }
    return out;
}

constexpr std::uint64_t kAnonymousDesktopSteamId = 0x0110000100000000ULL;

} // namespace

Packet Job::next(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    if (!ready_.wait_for(lock, timeout, [this] {
            return !packets_.empty() || !failure_.empty();
        })) {
        throw std::runtime_error("CM job timed out");
    }
    if (packets_.empty()) {
        throw std::runtime_error("CM job failed: " + failure_);
    }
    Packet packet = std::move(packets_.front());
    packets_.pop_front();
    return packet;
}

void Job::deliver(Packet packet) {
    {
        std::lock_guard lock(mutex_);
        packets_.push_back(std::move(packet));
    }
    ready_.notify_all();
}

void Job::fail(const std::string& reason) {
    {
        std::lock_guard lock(mutex_);
        failure_ = reason;
    }
    ready_.notify_all();
}

Client::Client() {
    std::string last_error;
    for (const std::string& endpoint : websocket_servers()) {
        try {
            socket_ = std::make_unique<WebSocket>("wss://" + endpoint + "/cmsocket/");
            server_ = endpoint;
            break;
        } catch (const std::exception& failure) {
            last_error = failure.what();
            lucent::warn("cm", "{}", last_error);
        }
    }
    if (!socket_) {
        throw std::runtime_error("no CM server accepted a connection: " + last_error);
    }
    lucent::info("cm", "connected to {}", server_);
    reader_ = std::thread([this] {
        reader_loop();
    });
    CMsgClientHello hello;
    hello.set_protocol_version(kProtocolVersion);
    send(EMsg::ClientHello, hello);
}

void Client::stop() {
    stop_ = true;
    if (reader_.joinable()) {
        reader_.join();
    }
}

Client::~Client() {
    try {
        stop();
        fail_all("client closed");
    } catch (...) {
        // Only allocation failure or a broken runtime gets here; end as a throwing destructor
        // would.
        std::terminate();
    }
}

void Client::on(EMsg emsg, Handler handler) {
    std::lock_guard lock(mutex_);
    handlers_[emsg] = std::move(handler);
}

void Client::on_lost(std::function<void()> handler) {
    std::lock_guard lock(mutex_);
    on_lost_ = std::move(handler);
}

std::future<Packet> Client::expect(EMsg emsg) {
    std::lock_guard lock(mutex_);
    if (closed_) {
        throw std::runtime_error("CM connection is closed: " + failure_);
    }
    auto it = expectations_.emplace(emsg, std::promise<Packet>());
    return it->second.get_future();
}

CMsgProtoBufHeader Client::session_header() {
    std::lock_guard lock(mutex_);
    CMsgProtoBufHeader header;
    header.set_steamid(steam_id_ == 0 ? kAnonymousDesktopSteamId : steam_id_);
    header.set_client_sessionid(session_id_);
    return header;
}

void Client::send(EMsg emsg, const google::protobuf::MessageLite& body) {
    send_frame(emsg, session_header(), body);
}

void Client::send(EMsg emsg, const CMsgProtoBufHeader& header,
                  const google::protobuf::MessageLite& body) {
    send_frame(emsg, header, body);
}

void Client::send_frame(EMsg emsg, const CMsgProtoBufHeader& header,
                        const google::protobuf::MessageLite& body) {
    if (closed_) {
        throw std::runtime_error("CM connection is closed: " + failure_);
    }
    std::string header_bytes = header.SerializeAsString();
    std::string frame;
    append_u32(frame, static_cast<std::uint32_t>(emsg) | kProtoMask);
    append_u32(frame, static_cast<std::uint32_t>(header_bytes.size()));
    frame += header_bytes;
    frame += body.SerializeAsString();
    socket_->send(frame);
}

void Client::send_last(EMsg emsg, const google::protobuf::MessageLite& body) {
    closing_ = true;
    send(emsg, body);
}

std::shared_ptr<Job> Client::register_job(CMsgProtoBufHeader& header) {
    auto job = std::make_shared<Job>();
    std::lock_guard lock(mutex_);
    std::erase_if(jobs_, [](const auto& entry) {
        return entry.second.expired();
    });
    std::uint64_t id = next_job_id_++;
    jobs_[id] = job;
    header.set_jobid_source(id);
    return job;
}

std::shared_ptr<Job> Client::start_job(EMsg emsg, const google::protobuf::MessageLite& body) {
    CMsgProtoBufHeader header = session_header();
    auto job = register_job(header);
    send_frame(emsg, header, body);
    return job;
}

Packet Client::call(EMsg emsg, const google::protobuf::MessageLite& body,
                    std::chrono::milliseconds timeout) {
    return start_job(emsg, body)->next(timeout);
}

Packet Client::call_for_app(EMsg emsg, std::uint32_t app_id,
                            const google::protobuf::MessageLite& body,
                            std::chrono::milliseconds timeout) {
    CMsgProtoBufHeader header = session_header();
    header.set_routing_appid(app_id);
    auto job = register_job(header);
    send_frame(emsg, header, body);
    return job->next(timeout);
}

Packet Client::call_service(std::string_view method, const google::protobuf::MessageLite& request,
                            bool authenticated, std::chrono::milliseconds timeout) {
    CMsgProtoBufHeader header = session_header();
    header.set_target_job_name(std::string(method));
    auto job = register_job(header);
    send_frame(authenticated ? EMsg::ServiceMethodCallFromClient
                             : EMsg::ServiceMethodCallFromClientNonAuthed,
               header, request);
    return job->next(timeout);
}

void Client::notify_service(std::string_view method, const google::protobuf::MessageLite& request) {
    CMsgProtoBufHeader header = session_header();
    header.set_target_job_name(std::string(method));
    send_frame(EMsg::ServiceMethodCallFromClient, header, request);
}

void Client::start_heartbeat(std::chrono::seconds interval) {
    std::lock_guard lock(mutex_);
    heartbeat_interval_ = interval;
    last_heartbeat_ = std::chrono::steady_clock::now();
}

void Client::reader_loop() {
    while (!stop_) {
        try {
            if (auto frame = socket_->receive(std::chrono::milliseconds(200))) {
                handle_frame(*frame);
            }
            bool beat = false;
            {
                std::lock_guard lock(mutex_);
                auto now = std::chrono::steady_clock::now();
                if (heartbeat_interval_.count() > 0 &&
                    now - last_heartbeat_ >= heartbeat_interval_) {
                    last_heartbeat_ = now;
                    beat = true;
                }
            }
            if (beat) {
                CMsgClientHeartBeat heartbeat;
                send(EMsg::ClientHeartBeat, heartbeat);
            }
        } catch (const std::exception& failure) {
            failure_ = failure.what();
            closed_ = true;
            if (closing_) {
                lucent::debug("cm", "connection closed after log off: {}", failure_);
            } else {
                lucent::error("cm", "connection lost: {}", failure_);
            }
            fail_all(failure_);
            std::function<void()> lost;
            {
                std::lock_guard lock(mutex_);
                lost = on_lost_;
            }
            if (lost) {
                lost();
            }
            return;
        }
    }
}

void Client::handle_frame(std::string_view frame) {
    std::uint32_t raw = read_u32(frame, 0);
    auto emsg = static_cast<EMsg>(raw & ~kProtoMask);
    if ((raw & kProtoMask) == 0) {
        lucent::debug("cm", "ignoring non-protobuf EMsg {} ({} bytes)",
                      static_cast<std::uint32_t>(emsg), frame.size());
        return;
    }
    std::uint32_t header_size = read_u32(frame, 4);
    if (8 + static_cast<size_t>(header_size) > frame.size()) {
        throw std::runtime_error("CM header larger than frame");
    }
    Packet packet;
    packet.emsg = emsg;
    if (!packet.header.ParseFromArray(frame.data() + 8, static_cast<int>(header_size))) {
        throw std::runtime_error("malformed CMsgProtoBufHeader");
    }
    packet.body.assign(frame.substr(8 + header_size));

    if (emsg == EMsg::Multi) {
        auto multi = packet.parse<CMsgMulti>();
        std::string payload = multi.size_unzipped() > 0
                                  ? gunzip(multi.message_body(), multi.size_unzipped())
                                  : multi.message_body();
        size_t offset = 0;
        while (offset < payload.size()) {
            std::uint32_t size = read_u32(payload, offset);
            offset += 4;
            if (offset + size > payload.size()) {
                throw std::runtime_error("CMsgMulti entry truncated");
            }
            handle_frame(std::string_view(payload).substr(offset, size));
            offset += size;
        }
        return;
    }
    dispatch(std::move(packet));
}

void Client::dispatch(Packet packet) {
    std::shared_ptr<Job> job;
    Handler handler;
    std::promise<Packet> promise;
    bool expected = false;
    {
        std::lock_guard lock(mutex_);
        // Set here, not by the logon's waiter: messages in the same batch send with this header.
        if (packet.emsg == EMsg::ClientLogOnResponse && packet.header.client_sessionid() != 0) {
            steam_id_ = packet.header.steamid();
            session_id_ = packet.header.client_sessionid();
        }
        if (packet.header.has_jobid_target() && packet.header.jobid_target() != kNoJob) {
            auto it = jobs_.find(packet.header.jobid_target());
            if (it != jobs_.end()) {
                job = it->second.lock();
            }
        }
        if (!job) {
            auto expectation = expectations_.find(packet.emsg);
            if (expectation != expectations_.end()) {
                promise = std::move(expectation->second);
                expectations_.erase(expectation);
                expected = true;
            }
            auto it = handlers_.find(packet.emsg);
            if (it != handlers_.end()) {
                handler = it->second;
            }
        }
    }
    if (job) {
        job->deliver(std::move(packet));
        return;
    }
    if (handler) {
        handler(packet);
    }
    if (expected) {
        promise.set_value(std::move(packet));
        return;
    }
    if (!handler) {
        lucent::debug("cm", "unhandled EMsg {} eresult {}", static_cast<std::uint32_t>(packet.emsg),
                      packet.eresult());
    }
}

void Client::fail_all(const std::string& reason) {
    std::map<std::uint64_t, std::weak_ptr<Job>> jobs;
    std::multimap<EMsg, std::promise<Packet>> expectations;
    {
        std::lock_guard lock(mutex_);
        jobs.swap(jobs_);
        expectations.swap(expectations_);
    }
    for (auto& [id, weak] : jobs) {
        if (auto job = weak.lock()) {
            job->fail(reason);
        }
    }
    for (auto& [emsg, promise] : expectations) {
        promise.set_exception(std::make_exception_ptr(std::runtime_error(reason)));
    }
}

} // namespace fumarole::cm
