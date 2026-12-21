# Agent instructions

Follow [SKILL.md](SKILL.md) for project authority, source retention and evidence.

## Repositories are one group

daemonarchy, daemonarchy-src, daemonarchy-ports, daemonarchy-desktop, omarchy
and omarchy-freebsd make up one product and are treated as a group. A decision
made for one applies to them all: branching, merging, tagging, releasing,
withdrawing, closing superseded work and policy changes. When you act on one
repository, apply the same action to the others or record why it does not apply.

## Main first, then cherry-pick to release branches

Every change lands on `main` first, in every repository of the group. `main`
always contains all changes for all releases. To ship a change in a release,
cherry-pick it from `main` onto that release branch (`git cherry-pick -x`).
Never commit to a release branch alone. If a release branch was changed
directly, merge it back into `main` straight away.

## Monorepo transition (planned 1.7 and later vs 1.6.x)

All ongoing development (Daemonarchy 1.7 and later) takes place in the
monorepo **`jordanhubbard/daemonarchy`**. After their final pre-monorepo
synchronization, the sibling Daemonarchy repositories (`daemonarchy-src`,
`daemonarchy-ports`, `daemonarchy-desktop`, and `omarchy-freebsd`) direct all
new changes to `jordanhubbard/daemonarchy`; only `1.6.x` releases remain on
the pre-monorepo multi-repository layout. (`jordanhubbard/omarchy` is an
upstream Omarchy mirror with customizations and is outside the scope of
Daemonarchy.)

<!-- CODEGRAPH_START -->
## CodeGraph

When a `.codegraph/` index exists, use `codegraph explore` or the CodeGraph MCP
before grep or file reads to understand or locate code. Without an index, use
normal tools; do not create one unless the operator requests it.
<!-- CODEGRAPH_END -->
