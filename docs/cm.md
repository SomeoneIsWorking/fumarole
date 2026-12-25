# CM client (`src/cm/`)

Owns the connection to a Steam connection manager (CM).

- Server: first `websockets` entry from `ISteamDirectory/GetCMListForConnect` (VDF format), as
  `wss://<endpoint>/cmsocket/`. TLS is the channel encryption; WebSocket CMs have no
  `ChannelEncrypt` handshake.
- Frame: `u32 emsg | 0x80000000`, `u32 header length`, `CMsgProtoBufHeader`, body. Non-protobuf
  frames are ignored with a debug line.
- `EMsg::Multi` carries `CMsgMulti`; a non-zero `size_unzipped` means a gzip body. Inside are
  `u32 length` + frame records, dispatched recursively.
- Routing on the reader thread: a packet whose `jobid_target` names a live `Job` goes to that job
  (a job may receive several packets, as PICS does with `response_pending`); otherwise to a
  one-shot `expect()` and to the `on()` handler for its EMsg. `DestJobFailed`, which has no body,
  fails its job.
- Service calls set `target_job_name` (`Service.Method#1`) and go out as
  `ServiceMethodCallFromClientNonAuthed` (before logon) or `ServiceMethodCallFromClient`.
- Calls Steam routes to an app's back end (the leaderboard service) go out through
  `call_for_app`, which sets the header's `routing_appid`; without it they fail with EResult 8.
- After logon the header carries the session's steam id and session id; the reader sends
  `ClientHeartBeat` on the interval from the logon response.
- The reader thread blocks every signal (`cm/reader_thread.*`), so a stop signal reaches the thread that waits
  for the game, and the socket is close-on-exec, so no child holds it.
- On a transport error the connection closes, every waiting job and expectation fails, and later
  sends throw. It is logged as `connection lost` unless the session sent its last message with
  `send_last` (the `ClientLogOff`), after which the server's close is expected (debug line only).

Check it: `fumarole auth` logs `[cm] connected to <server>` and writes the QR within a second.
Debug channel `cm` (`FUMAROLE_DEBUG=cm`) logs unhandled EMsgs.
