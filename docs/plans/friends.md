# Friends

## In games

Status: built 2026-12-16. Served in `SteamFriends005` to `018`, and the probe reads the account's
13 friends with their names (`docs/project-state.md`). No game has yet been seen showing friends.

Asked 2026-12-16 by openSU's coordinator on Fedora, for the user (openSU plan 100): games see no
friends, since fumarole's steamclient answers `GetFriendCount` with 0 and `HasFriend` with false.

Build the friend list in the steamclient from the Steam connection it already holds:

1. The friends list Steam's CM sends (`ClientFriendsList`), with each entry's relationship.
2. `GetFriendCount(flags)` and `GetFriendByIndex`, `HasFriend`, `GetFriendRelationship`.
3. `GetFriendPersonaName` and `GetFriendPersonaState` from the friends' persona states;
   `GetFriendGamePlayed` too.
4. `PersonaStateChange_t` callbacks as friends' states arrive.
5. Served in every `ISteamFriends` version fumarole serves, with slots checked as before.

Proof: a small test program calling the flat API shows the account's real friend count and names,
and one game shows friends, in a scratch prefix on Fedora.

Next: a game seen showing friends. Devil May Cry 5 calls `GetFriendCount`. Its next run, the
dmc5-turbo issue 0011 spec in the shared prefix, should log `GetFriendCount(...) -> 13` in
fumarole.log. Risk of Rain 2 stops before its menu ([issue](../issues/ror2-steamworks-startup-failure.md)).
A fresh prefix cannot start DMC5 yet ([issue](../issues/fresh-prefix-dxsetup-ends-run.md)).

## For a program that shows them

Status: built 2026-12-23, `fumarole friends session` ([doc](../friends.md)), for openSU's Friends screen
(openSU plan 100): the list with picture, state, game and what they do in it, live; the way into a friend's
game; messages.

Shown on Fedora with one sign-in on 2026-12-23: 13 friends listed after 1.4 s, 12 with a picture that
downloads, all with a last-seen time, and two of them turning online in a game by themselves right after.
Steam sends states only after `ClientChangeStatus`; without it every friend reads offline, as the
steamclient's friends do.

Not shown yet: a message sent or received, a `join` from a real friend, `show`, and how the account looks
from another Steam client while a session runs as `invisible`.
