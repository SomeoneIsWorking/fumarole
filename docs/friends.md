# Friends (`fumarole friends session`)

The signed-in account's friends as they stand and change, the way into the game one plays, and
conversations with them, for a program that shows them. What a running game is told of friends is
`docs/steamclient.md`.

| Part | Owns |
|---|---|
| `account/friends.*` | The friends list and its changes (`ClientFriendsList`). |
| `account/personas.*` | Name, picture, state, game, lobby and rich presence of users (`ClientPersonaState`). |
| `account/game_join.*` | The words that join a user's game. |
| `account/messages.*` | Steam's `FriendMessages` service: recent messages, sending, what comes in, what is unread. |
| `account/message_parts.*` | What a message in Steam's markup is made of: words, pictures, emoticons, stickers, links. |
| `cli/friends_command.*` | The session and its JSON. |
| `cli/session_input.*` | A session's lines on stdin, shared with `workshop session`. |

## The session

`fumarole friends session [--as online|away|invisible]` signs in at once and runs until the end of its
input. Each line on stdin is a command as a JSON array of words; results are JSON objects, one per line
on stdout, messages on stderr.

`--as` is how the account is shown to its friends while the session runs, `invisible` by default: Steam
sends friends' states only to an account that has said how it is shown, and takes `invisible` for that.

| Command | Answer |
|---|---|
| `["list"]` | `friends`: all of them |
| `["show","online"]` | `shown`; also `away`, `invisible` |
| `["messages","<id>"]` | `messages`: up to 50 recent ones, oldest first |
| `["send","<id>","<text>"]` | `sent`: the message as Steam took it |
| `["unread"]` | `unread`: `friends` with messages the account has read on no device, each its `id` and `count` |
| `["read","<id>","<time>"]` | `read`; Steam and the account's other devices are told that this friend's messages up to that time (Unix seconds, a message's own) were read |

Commands are answered in order, each with its answer or one `error` line. Between the answers the session
says by itself, once it has listed the friends:

| Line | |
|---|---|
| `friend` | a friend who changed, or a new one, whole |
| `gone` | an `id` that is no longer a friend |
| `message` | a message that came, or one the account sent on another device (`mine`) |
| `seen` | the `id` of a friend whose messages were read on another device |

A friend, in `friends` and in `friend`:

| Field | |
|---|---|
| `id` | Steam id, a string |
| `name` | |
| `avatar` | the picture's web address, empty for none |
| `state` | `offline`, `online`, `busy` or `away` |
| `playing` | in a game, one Steam sells or not |
| `app_id`, `game` | the game's app, 0 for one Steam does not sell, and its name |
| `doing` | the plain `status` of the game's rich presence; the localised one (`steam_display`) is not read |
| `join` | the words the game takes on its command line to join them; empty when Steam gives no way in |
| `last_seen` | Unix seconds, 0 when Steam does not say |

`join` is the rich presence's `connect`, or `+connect_lobby <id>` for a lobby. It comes from another
person: `connect` with control characters or longer than Steam's 256 bytes is no way in. Pass the words to
`fumarole launch <app> -- ` as separate arguments.

A message is `id` (whose conversation it is in), `mine`, `time` (Unix seconds), `ordinal` (order within a
second) and `text`, the whole of it in words. One that is more than words also has `parts`, in order, each a `kind` and
`text`:

| `kind` | `text` | Besides |
| --- | --- | --- |
| `text` | the words | |
| `emoticon`, `sticker` | its name on Steam | |
| `link` | the words of the link | `url` |
| `picture` | its file's name, or empty | `url`, `thumbnail` (or empty), `width` and `height` in pixels (0 when Steam does not say) |

A picture is always at one of Steam's own hosts over https; one anywhere else is a link.

Exit status: 0 at the end of input, 1 when Steam's connection is lost, 2 wrong arguments, 75 Steam refuses
sign-ins for now, 77 the sign-in has ended or there is none.

## Check it

`ctest --test-dir build/agent -R game_join` checks the way in. `fumarole friends session` with
`["list"]` on stdin checks the rest on one sign-in.

The markup of pictures, emoticons and stickers is read as Steam's own clients are known to write it. Not yet seen in a real
message: the account it was tried on (2026-12-31, 12 messages in 13 conversations) has only words.
