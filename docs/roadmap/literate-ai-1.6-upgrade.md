# Literate AI 1.6.0 controller upgrade

- **Status:** completed
- **Owning queue item:** [LITAI-160-001](active-work.md#x-litai-160-001-select-literate-ai-160-for-17-development)
- **Completion / archival evidence:** [Exact wheel installation and reviewed lifecycle rebind](literate-ai-1.6-upgrade.md); the three independent project gates remain failed as recorded there.

Status: runtime installation and Standard lifecycle rebind complete,
2026-12-26. Work ID LITAI-160-001. This does not qualify a native release or
close the separate [T2 audio/camera work](t2-linux-compatibility.md).

The selected upstream artifact is the **1.6.0 wheel** from the
[v1.6.0-dev.1 developers release](https://github.com/jordanhubbard/literate-ai/releases/tag/v1.6.0-dev.1).
It is not a final stable v1.6.0 release tag. The published wheel was downloaded
unchanged and checked against the release's SHA-256 before installation:

| Input | Identity |
| --- | --- |
| Wheel | `literate_ai-1.6.0-py3-none-any.whl` |
| Wheel SHA-256 | `ee77b34b8a87184c45dac1683909646733904125db2912e5483ae8b5d66ddcfe` |
| Embedded framework source revision | `bcd7d398891075db47ad5d77316d246ed452511e` |
| Installed distribution identity | `sha256:64e84e524c9b69f806124406f6ca8ddb5e7873e91a95f8b49cff705d087dbce6` |
| Reviewed rebind plan | `sha256:06f73fcabdae83e02c41c7d83a5ceb8f62fa0061286b414dbcc9eea56e3db793` |

The wheel was first installed into an isolated environment with Python 3.15.3.
The existing host installation was then upgraded from 1.5.2, preserving its
launcher and keeping a copy of the prior environment for recovery. `litai
--version` reports 1.6.0 and `pip check` reports no broken requirements. The CLI
continues to label its embedded publication status unverified; the downloaded
artifact's digest check is not a replacement publication attestation.

The supported `litai project lifecycle rebind-standard` plan was inspected and
applied with `--apply --authorize-rebind`. It changes only
`lifecycle_driver.framework_distribution_identity` in `literate.project.json`:
the Standard policy and complete test-receipt policy are unchanged. A new plan
using the upgraded host CLI reports `change_required=false`. Accepted-source
membership and receipts remain stale until the selected lifecycle rebuilds
them; none was created from the prior kernel logs.

`litai project validate` and `litai work record LITAI-160-001` still reject the
pre-existing BOOT-001 prose in its completion-prerequisite field. `litai verify`
reports the same authority/receipt failures and stale release Component lock.
Those failures were not suppressed, and no gate is reported as passing merely
because the runtime upgraded. The queue records the work manually after the
work-record command failed.

The [developer guide](../../HACKING.md#literate-ai-what-it-is-and-whether-you-need-it)
has the pinned controller install procedure. The native T2 worker continues to
build with Bazel 9.3.3; installing a controller framework does not qualify a
FreeBSD framework environment. This selection applies to 1.7 monorepo work;
archived sibling repositories and 1.6.x release branches retain their existing
authority and published artifacts.
