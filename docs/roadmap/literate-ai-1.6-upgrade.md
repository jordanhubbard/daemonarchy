# Literate AI 1.6.0 controller adoption

- **Status:** completed
- **Owning queue item:** [LITAI-160-001](active-work.md#x-litai-160-001-adopt-literate-ai-160-across-daemonarchy-and-16x-repositories)
- **Completion / archival evidence:** [published v1.6.0 release](https://github.com/jordanhubbard/literate-ai/releases/tag/v1.6.0) wheel verification, reviewed Standard lifecycle rebind, refreshed Component locks, and agent entrypoint audit recorded in [this adoption record](literate-ai-1.6-upgrade.md); the missing native test receipt and operator documentation-review attestation remain explicitly reported.

Status: published `v1.6.0` controller runtime installation and Standard
lifecycle rebind complete on 2026-12-28 (Work ID `LITAI-160-001`). This does
not qualify a native OS release or synthesize a passing test receipt.

The selected upstream artifact is the published **1.6.0** wheel from the
[v1.6.0 release](https://github.com/jordanhubbard/literate-ai/releases/tag/v1.6.0),
superseding the earlier `v1.6.0-dev.1` pre-release wheel and the 1.5.2 binding
on `main`:

| Input | Identity |
| --- | --- |
| Release tag | `v1.6.0` (`d22d14b692f59e6487819b63ee1454a8b7824db6`) |
| Wheel | `literate_ai-1.6.0-py3-none-any.whl` |
| Wheel SHA-256 | `2de1caffc003773e303c4f1e21eb440ccf623344e74bb3dbe80a35a288284d5b` |
| Installed distribution identity | `sha256:f78651ab253831e7c27f2993c35364d6b634ec42cb53125bd5f9c983b12748ba` |
| Standard policy identity | `sha256:a5ca0d6d13daff0199f218c5e4af723a2cec87b927e75dd3a731c511b5d85ac7` |
| Reviewed rebind plan (`main`) | `sha256:ba677193f792b3785055a8be61d87d7c3c611553168737697bc70b40a0d60b76` |

## What this adoption pass updates

1. **Standard lifecycle rebind:** `litai project lifecycle rebind-standard`
   applied with `--apply --authorize-rebind`, updating
   `lifecycle_driver.framework_distribution_identity` in `literate.project.json`
   from 1.5.2 (`f7d67c22...`) to published 1.6.0 (`f78651ab...`) while
   preserving the Standard policy and `daemonarchy-retained-native` receipt
   policy. Re-running `rebind-standard` reports `change_required=false`.
2. **Component locks:** `litai lock` refreshed the stale `components/release`
   lock and resolution audit; `litai lock --check` passes for all eight
   Components (`current=true`).
3. **Agent entrypoints:** added thin provider delegates (`AGENT.md`,
   `CLAUDE.md`, `.cursor/rules/literate-ai.mdc`, `agents/openai.yaml`) pointing
   to `SKILL.md` so `litai project agent-entrypoints .` reports `ready=true`.
4. **Documentation authority hygiene:** repaired roadmap lifecycle headers,
   missing index reachability, and the broken relative link in
   `docs/roadmap/build-environment-policy-20261228.md` so
   `tests/docs-lifecycle.py`, `tests/docs-release-sync.py`, and
   `litai project validate` pass their structural checks.
5. **1.6.x sibling repositories:** the active 1.6.x branches across the
   pre-monorepo repository group (`daemonarchy@release/1.6.3`,
   `daemonarchy-src@release/1.6`, `daemonarchy-ports@release/1.6.3`,
   `daemonarchy-desktop@release/1.6`, and native onboarding of
   `omarchy-freebsd@release/1.6`) are brought onto `literate-ai 1.6.0` in their
   own reviewed branches/PRs without touching published tags or artifact bytes.

## Honest gate state

- Accepted-source membership and `verification/current.json` remain
  `stale-until-rebuild` / missing until a real native FreeBSD lifecycle run is
  promoted; `litai verify` continues to report the missing receipt gate honestly.
- Editing documentation intentionally invalidates the human-attested
  `literate-ai:authority-reviewed` marker in
  [design-traceability.md](../architecture/design-traceability.md) until an
  operator reviews the change and runs `litai project documentation-review . --record`.
