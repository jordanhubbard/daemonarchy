# CodeGraph index for developers and agents (tooling)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `tools/codegraph/setup.sh` and its test `tools/codegraph/setup_test.sh` (a stand-in `codegraph` on `PATH`: version pin, install refusal, init versus sync, status); the policy is in `AGENTS.md` (operator, 2026-12-23).
- **Related:** [monorepo taxonomy](monorepo-taxonomy.md)

The monorepo is large (thousands of imported components), so developers and agents locate code by symbol with CodeGraph before using grep or reading files.
It is a developer tool and not part of the product: it is not imported into the monorepo (a large Node tree, and `pkgs/` has no Node runtime), only pinned.

- `tools/codegraph/setup.sh` builds the index (`codegraph init`) or syncs it (`codegraph sync`) and prints its status; `--install` installs the pinned version with
  npm when the installed one differs; `--status` only reports. The pinned version is `CODEGRAPH_VERSION` at the top of the script.
- The index is `.codegraph/` at the repository root. It is local to each host and git-ignored (`.gitignore`); it is neither committed nor shared, so every
  host and every worktree builds its own.
- The script does not change CodeGraph's telemetry setting.
- Use: `codegraph explore "<symbol or question>"` and `codegraph node <symbol-or-file>`, or the CodeGraph MCP server where a client has it.

Not covered: nothing here says the index is kept current automatically; run `setup.sh` (a sync) after a pull.
