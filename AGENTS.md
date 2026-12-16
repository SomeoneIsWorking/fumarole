# Agents in this repo

- fumarole belongs to openSU: it is openSU's Steam layer, and openSU builds on it (for example
  its friends screen). Its work is done by the openSU coordinator session or a subagent of it;
  no standalone fumarole session is started (decided 2026-12-16).
- Sign-in runs go one at a time through that agent: Steam allows one playing session per
  account, and fumarole keeps that rule ([plan](docs/plans/one-fumarole-agent.md)).
- Work in progress builds in its own worktree; the build trees `wine_run` stages from hold
  committed `main`.
