---
id: 7
title: Agents' game runs wait for each other and stage only committed builds
status: planned
created: 2026-12-16
---

# Agents' game runs wait for each other and stage only committed builds

## The request

The user, 2026-12-16 (Fedora, relayed by the Fedora coordinator through the openSU coordinator).
Several agents ran games on this machine at the same time that day, and they got in each other's
way: the shared prefix, `wineserver -k`, sign-ins on the one account, and one agent's uncommitted
build being staged into another agent's runs. Each clash needed pauses relayed by hand and spoiled
runs. The user wants the tools to prevent this, so no hand coordination is needed.

## What to build

1. **Account lock.** A maintainer run holds an exclusive `flock` on one file in fumarole's state
   dir from before its sign-in until its game exits. The lock dies with the process. It applies in
   every prefix, since the account is what the runs share.
   - A second run waits up to `--wait SECONDS`, with a sensible default.
   - When the wait runs out, the run is refused with the holder's PID, app id, start time and
     command line.
   - The lock goes at the single owner of these sign-ins, after a check of everything in fumarole
     that signs in.
2. **Clean build.** `wine_run` refuses to stage a steamclient from a build tree whose source tree
   is dirty, unless `--allow-dirty-build` is passed. It logs the commit each staged binary was
   built from; the build records that commit.

Proof: two `wine_run`s started at once, where the second waits and then runs; and a dirty tree
that is refused.
