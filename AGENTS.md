# Agents in this repo

- fumarole belongs to openSU: it is openSU's Steam layer, and openSU builds on it (for example
  its friends screen). Its work is done by the openSU coordinator session or a subagent of it;
  no standalone fumarole session is started (decided 2026-12-16).
- Test sign-in runs are scheduled one at a time by that agent, so runs do not trip over each other;
  fumarole follows what Steam allows: one PC at a time per account, several games on it at once
  ([plan](docs/plans/one-fumarole-agent.md)).
- Work in progress builds in its own worktree; the build trees `wine_run` stages from hold
  committed `main`.
