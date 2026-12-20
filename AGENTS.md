# Agent instructions

Follow [SKILL.md](SKILL.md) for project authority, source retention and evidence.

## Repositories are one group

daemonarchy, daemonarchy-src, daemonarchy-ports, daemonarchy-desktop, omarchy
and omarchy-freebsd make up one product and are treated as a group. A decision
made for one applies to them all: branching, merging, tagging, releasing,
withdrawing, closing superseded work and policy changes. When you act on one
repository, apply the same action to the others or record why it does not apply.

## Main first, then cherry-pick to release branches (1.6 and earlier)

For the 1.6.x line and earlier, every change lands on `main` first, in every
repository of the group. `main` always contains all changes for all releases.
To ship a change in a release, cherry-pick it from `main` onto that release
branch (`git cherry-pick -x`). Never commit to a release branch alone. If a
release branch was changed directly, merge it back into `main` straight away.

## 1.7 lives on `release/1.7.x`

Operator decision (2026-12-20): the monorepo merge of `daemonarchy-src` and
`daemonarchy-ports` into `daemonarchy`, and all 1.7 work after it, happens on
`release/1.7.x` in `daemonarchy`. `main` is left alone: do not mirror or merge
1.7 work into it. Open pull requests against `release/1.7.x`, not `main`. The
"main first" rule above does not apply to 1.7 work. `daemonarchy-src`,
`daemonarchy-ports`, `daemonarchy-desktop` and `omarchy-freebsd` keep working on
their `main` until the monorepo cutover, and their 1.6.x branches and published
tags are never touched by the merge.

<!-- CODEGRAPH_START -->
## CodeGraph

When a `.codegraph/` index exists, use `codegraph explore` or the CodeGraph MCP
before grep or file reads to understand or locate code. Without an index, use
normal tools; do not create one unless the operator requests it.
<!-- CODEGRAPH_END -->
