# Agent instructions

Follow [SKILL.md](SKILL.md) for project authority, source retention and evidence.

## Repositories are one group

daemonarchy, daemonarchy-src, daemonarchy-ports, daemonarchy-desktop, omarchy
and omarchy-freebsd make up one product and are treated as a group. A decision
made for one applies to them all: branching, merging, tagging, releasing,
withdrawing, closing superseded work and policy changes. When you act on one
repository, apply the same action to the others or record why it does not apply.

## Main first, then cherry-pick to release branches

Every change lands on `main` first, in every repository of the group, for
1.7 and later. To ship a change in a 1.7 or later release, cherry-pick it from
`main` onto that release branch (`git cherry-pick -x`). Never commit to such a
release branch alone. If one was changed directly, merge it back into `main`
straight away.

**Exception: 1.6.x (operator, 2026-12-23).** From that date 1.6.x comes only
off the `release/1.6.x` branches: fixes for 1.6.x are made and released there
directly, and are not required to land on `main` or to be cherry-picked from
it. `main` is 1.7 only and does not have to carry 1.6.x changes. Port a 1.6.x
fix to `main` only when 1.7 needs it too.

## Monorepo development (1.7 and later) and 1.6.x maintenance

All ongoing development (Daemonarchy 1.7 and later) takes place in the
monorepo **`jordanhubbard/daemonarchy`**. The source import is complete; kernel,
base, drivers, desktop and third-party packages now share this Bazel workspace.
The sibling Daemonarchy repositories (`daemonarchy-src`, `daemonarchy-ports`,
`daemonarchy-desktop`, and `omarchy-freebsd`) retain historical source and
`1.6.x` maintenance; all new development for later releases belongs in this
monorepo. Only `1.6.x` releases use the pre-monorepo multi-repository layout.
(`jordanhubbard/omarchy` is an upstream Omarchy mirror with customizations and
is outside the scope of Daemonarchy.)

<!-- CODEGRAPH_START -->
## CodeGraph

The monorepo is indexed with CodeGraph (operator, 2026-12-23). When a `.codegraph/`
index exists, use `codegraph explore` or the CodeGraph MCP before grep or file reads
to understand or locate code. Run `tools/codegraph/setup.sh` on a host to build or
sync its index (`--install` installs the pinned version, `--status` only reports).
The index is local to each host and git-ignored; CodeGraph is a developer tool that
is pinned in that script, not imported into the monorepo.
<!-- CODEGRAPH_END -->
