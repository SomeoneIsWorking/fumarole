---
id: 7
title: One fumarole agent serves every session and schedules the sign-in runs
status: in effect
created: 2026-12-16
---

# One fumarole agent serves every session and schedules the sign-in runs

## The request

On 2026-12-16 several agents on Fedora ran fumarole games at once and got in each other's way:

- the shared prefix and `wineserver -k`;
- one Steam account signed in by several runs;
- one agent's uncommitted build staged into another agent's runs.

The user's answer, given on Fedora that day and relayed by the openSU coordinator: the sessions
share one fumarole agent, the subagent of openSU's coordinator. fumarole itself stays shared, used
by every session.

## How it works

- Other sessions do not run fumarole games themselves. A session that needs a fumarole run, such
  as the Fedora session's Devil May Cry 5 runs, asks through openSU's coordinator, which passes the
  request to the fumarole agent.
- The fumarole agent schedules every run that signs in to the account, its own included, one at a
  time.
- Work in progress builds in its own worktree and build trees. The shared trees (`build/agent`,
  `build/windows-x64`, `build/windows-x86`), which `wine_run` stages from, hold committed `main`
  only.
- No account lock or build-stamp check is added to the tools.
- fumarole follows what Steam itself allows (the user, 2026-12-16): one account plays on one PC at a
  time, and several games on that PC at once, as Steam's own client permits. Games side by side
  (plan concurrent-games-one-prefix) stays.
