---
name: literate-ai
description: Maintain Daemonarchy product contracts and evidence while retaining its original FreeBSD implementation and release workflow.
metadata:
  author: "Daemonarchy maintainers <jordanhubbard@users.noreply.github.com>"
---
# Working on Daemonarchy

Start with [the documentation index](docs/README.md).
Read `PROJECT.md`, [the active queue](docs/roadmap/active-work.md),
[the architecture and acceptance map](docs/architecture/design-traceability.md),
and the selected Component contract before changing product behavior.
`HACKING.md` owns native build/test procedures;
`ROADMAP.md` summarizes feature direction.

Specifications record intended behavior. Existing source remains implementation
and release authority during this adoption. A discrepancy is work to reconcile,
not permission to delete or regenerate implementation. No conversion-stage or
native execution qualification is implied by the project manifest.

Use `litai project tracker inspect` and `litai project guidance --operation develop`
for the forge/policy, `litai work record` for new stable work IDs, and
`litai project validate` for authority validation. Run `litai verify` and report
all missing lifecycle, lock, receipt or documentation gates honestly. Native
FreeBSD/VM/hardware results must come from their actual workers and exact
artifacts; a macOS metadata check cannot replace them.

For release decisions, follow [the gate inventory](docs/release-gates.md).
Framework development validation and missing framework receipts are not product
publication blockers. Do not repeat an unchanged passing qualification or add
an extra prerequisite absent a retained gate and its applicable input change.
Keep unknown bug-discovery history explicit; do not fabricate success or credit
a newly written regression fixture as an earlier gate's bug discovery.
The operator clarified that no documented discovery history is sufficient for
removal. Such checks are not publication prerequisites, even when their lifetime
effectiveness is unknown. Do not reintroduce them through another stage name.

**Exception: regression gates (operator decision, 2026-12-11).** A release must
improve on the previous release in every respect, with no functional
regressions. Gates that compare a release with the previous one are exempt from
the discovery-history rule, because a working regression gate is expected never
to fire. They block publication: the boot-media layout comparison
(`scripts/media-layout.py`), feature parity with the previous release, and a
physical boot of the exact images on every machine the previous release booted.
"Untested" or a support limitation cannot waive hardware that worked in the
previous release. 1.6.0 was withdrawn for regressions none of these caught.

Preserve published tags and artifact bytes. Keep signing keys, credentials,
private worker addresses and raw debugging evidence out of committed authority.
Do not add source indexing unless the operator explicitly chooses it.
Document remaining lifecycle integration in the queue; never synthesize a passing
receipt or conversion status from historical logs.
