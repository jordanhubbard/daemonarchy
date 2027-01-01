# Active work

For current monorepo development, start with `ROADMAP.md`
and `HACKING.md`. The queue below retains stable
work IDs and historical release execution records; an older release heading
is not the development branch or current build procedure. The unreleased
monorepo release is tracked by REL170-001, with MONO-001, BOOT-001, INSTALL-001
and DIST-002 carrying separate implementation and acceptance work.


The release-goal ledger for the Literate AI release policy is [release-goals.json](release-goals.json).

[PROJECT.md](https://github.com/jordanhubbard/daemonarchy/blob/main/PROJECT.md) owns product goals and completeness.
Checkboxes below are execution status, not substitutes for test receipts.

**Status (2026-12-24) lines** were added by an audit of stale items: they record paths that no longer exist on `main` (with the PR that removed them) and subjects retired in 1.7. Items without such a line were not re-audited; the original text of every item is kept. State of 1.7 on main: [release-1.7.0.md](release-1.7.0.md#status-on-main-2026-12-24).

## HELP-170: help built into the desktop

Offline guide and handbook in the Learn menu, built from `docs/help` and `docs/handbook`. Prototype in place; menu quick help, allowlisted live
actions, developer pages and verification on a running desktop are open. Design: [builtin-help-1.7.md](builtin-help-1.7.md).

## Omabooth verification follow-up, 2026-12-25

The T2 camera branch adds Omabooth, a product package rule and repeatable
application checks (`pkgs/multimedia/omabooth/README.md`). The
[controller smoke record](../../verification/omabooth-controller-smoke-20261225.json)
records macOS Qt application execution only. The
[FreeBSD verification record](../../verification/omabooth-freebsd-20261225.json)
adds successful standalone Qt builds, demo tests, actual Hyprland rendering and
BCE/uvideo module builds. Real camera capture fails: Qt cannot start its stream,
and direct V4L2 streaming receives no frames after successful negotiation. The
branch was merged on 2026-12-28 (#1196) at the operator's order for the
desktop install trials, with the camera NOT working and not hardware-verified:
the real-camera gate still fails until the hardware failure is resolved; the
demo generator is not camera acceptance. Full product-package and PipeWire/libudev
runtime qualification remain open. The existing BOOT-001 roadmap dependency
error still blocks the LitAI authority and receipt gates. The accompanying
[T2 speaker/jack investigation](apple-t2-audio.md) confirms an unbound Apple audio
function and missing Linux ALSA/PCI provider implementations; no built-in audio
success is claimed.

## 1.3.1 release execution, 2026-10-24

All previously open Daemonarchy product, source, and ports pull requests are
merged into their respective `main` branches. The [current GitHub branch audit](../../verification/branch-merge-audit-1.3.1-development.json)
finds all 76 non-main branch heads ancestral to `main` across those three
repositories and no open PRs in any of the five Daemonarchy repositories.
The [earlier landing inventory](../../verification/contribution-inventory-1.3.1-development.json)
retains review-head details; a formal release contribution sweep is still
required. Retained worktrees and development evidence remain available.

Source `main` at `d63d77f4` includes the MacBook and early-network work plus
FreeBSD CURRENT through `a3d1d4e8`. Its exact native world, kernel and release
set builds passed. Ports `main` at `b7857842` contains all fork branch
histories and adds a Broadcom SDPCM event BSSID fix verified by native
Poudriere testport to the earlier `7e417dae` tree. The selected official
package snapshot does not include the newest
upstream ports changes; [the refresh record](../../verification/freebsd-current-refresh-20261024-development.json)
explains the dependency and conflict review. The `1600029` jail bulk on madmax
is in progress, with failed earlier attempts retained for audit. Keep all
source, ports, checkout and package revisions pinned through the final image
run. Product `main` at `33ff0108`
contains merged release notes, policy and the hardware-record identity fix.
The ISO worker and public feed controllers use a separate clean product
checkout pinned to `cdeb3434`; the final tag can include the later release
documentation while the physical test record identifies the ISO source.

The [earlier checkout development record](../../verification/checkout-catalog-1.3.1-final-development.json)
binds signed source and ports seed packages to the then-selected `main` heads,
including ports `7e417dae`. An isolated native `pkg` client authenticated and
installed those three packages, rejected the old key, and materialized both
exact shallow Git trees. The
[initial versioned checkout feed](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-amd64-1.3.1)
is public with 11 verified assets for the earlier ports pin. The
[replacement feed](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-amd64-1.3.1-r2)
selects `b7857842` with 11 matching public asset digests, and a native FreeBSD
`pkg` client authenticated its public catalogue. The
desktop source is pinned to `ec2a0082` until qualification permits a stable
`v1.3.1` tag.

The operator confirmed on October 24 that all pre-production checks passed on
the Intel 16-inch MacBook Pro and waived only an additional physical acceptance
rerun against the final public 1.3.1 ISO. The earlier 1.1.1 S3 and debugger
observations remain historical results for that image, not current release
blockers. No final-ISO physical boot or hardware-rooted T2 attestation is
claimed. See the [scoped decision](../../verification/macbook-release-decision-1.3.1.json)
and [acceptance record](../testing-macbookpro16-1-1.3.1.md). At this October 24
checkpoint, the new image had not yet been assembled. `daemon.local` was
selected as the independent final-ISO bhyve installation and boot test target.
The new package signing key has a separately
held encrypted recovery copy with a verified restore. The production boot signing
key and certificate are staged on the native worker with root-only access;
the final signed bundle was pending at this checkpoint. The signed application
feed, public ISO, retained native build evidence, artifact integrity and
publication checks are release gates whose final outcome belongs to the public
release record. The MSI early kernel boot remains unqualified and is not
claimed by the MacBook release notes.

`litai verify` currently fails its declared receipt gate because
`verification/current.json` is absent. The 1.3.1 release gate separately checks
current LitAI authority and locks, then requires a hashed native build record,
signed artifacts, image identity and the scoped MacBook release decision. That native
record binds actual source, ports, signing and ISO results without asserting a
passing LitAI lifecycle receipt. Issues #11 and #39 have explicit 1.3.1
deferrals and 1.4.0 milestones; the complete LitAI release graph remains open.
No historical log is a substitute for a current native result or LitAI receipt.
The dated development entries below retain the status observed at their own
artifact revisions. The October 24 operator confirmation supersedes their
then-open MacBook physical checks as a 1.3.1 publication gate; it does not
rewrite those observations as tests of the final ISO.

### [x] ADOPT-001 — Establish product-wide Literate AI authority

- **Priority:** P1
- **Owner:** project requirements and Component contracts
- **Direction:** Adopt Literate AI across the whole Daemonarchy product in stages while retaining source, native tests and release history.
- **Conclusion:** Author in-place project goals, logical Component contracts and acceptance mapping; automatic quarantine conversion is blocked-no-driver and is not applied.
- **Depends on:** none
- **Implementation:**
  - [x] Declare seven goals and eight Component contracts with public integration boundaries.
  - [x] Map every retained test file, external repository selections and published 1.1.1 assets.
  - [x] Reconcile root guidance, documentation reachability and the feature overview.
- **Evidence:**
  - [x] `litai project validate .` passes; eight `host` contract locks are current.
  - [x] Root and retained-boundaries skills pass static schema/security/license/quality evaluation.
  - [x] All 119 original non-Markdown files except the deliberately updated ignore policy retain their original bytes and executable modes.
  - [x] `litai verify` reports authority/locks passing and the expected missing native receipt; no acceptance is fabricated.
  - [x] [Adoption PR #10](https://github.com/jordanhubbard/daemonarchy/pull/10) security check passed on c517c4c; the final closure commit must pass again before merge.

Evidence: `verification/adoption-checks.json`. Native execution and release enforcement belong to ADOPT-002, not this completed-authority scope.

### [ ] ADOPT-002 — Qualify retained native execution and release enforcement

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** native lifecycle integration and framework boundary
- **Direction:** Integrate existing FreeBSD build, test, signing and release procedures without transferring source authority.
- **Conclusion:** Do not enable framework execution or publication until exact mixed source/assets, worker/toolchain, privileged cleanup, artifact custody and current receipt paths are demonstrated; the installed candidate provides the retained handler, while the actual product profile and native acceptance remain unfinished.
- **Depends on:** ADOPT-001
- **1.5.0 scope (re-scoped 2026-11-03):** only the delivered, ticked work below: the retained-handler audit and the first-binding and Standard-rebind records. The native half moved to [ADOPT-003](#adopt-003-qualify-retained-native-execution-and-release-enforcement-deferred-half-of-adopt-002) (1.5.1) with its unticked boxes; nothing was ticked in the move. The long record that follows the checklist is the evidence state of that deferred half.
- **1.4.1 audit (2026-10-30):** partly (1 of 4), blocked on the Literate AI framework; not needed for the image; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#adopt-002).
- **Implementation:**
  - [x] Audit the retained execution handler on current framework main and reconcile [framework issue #22](https://github.com/jordanhubbard/literate-ai/issues/22): the issue was reopened because authorized execution still unconditionally refuses. Actual execution qualification remains open below.
  - [x] Record the first reviewed Standard binding and the combined native-first-binding checkpoint ([first binding](../../verification/standard-first-binding-development.json), [integration](../../verification/native-first-binding-integration-development.json)); these are preparation, not native execution or acceptance.
  - Moved to ADOPT-003 (1.5.1), unticked: bind the actual FreeBSD target, action inventory, external inputs, privileged cleanup and protected signer; qualify current native receipts, artifact custody and release enforcement.

Next action (deferred half, ADOPT-003): bind the actual source/ports compiler, sysroot, input closure and
native action inventory to executable retained profiles and earn installed native
admission. The [first-binding checkpoint](../../verification/standard-first-binding-development.json)
now records an exact reviewed Standard configuration apply on the controller using
qualified framework `73311c69`; all seven existing receipt requirements, 43 historical
evidence files, the default CLI and active workspace selection are preserved. The
same plan identity passed five real installed CLI operations on a disposable
FreeBSD product copy, and all 13 installed contract cases pass. At that
checkpoint, [framework PR #108](https://github.com/jordanhubbard/literate-ai/pull/108)
was a draft; it was subsequently consolidated into merged PR #110. Its isolated
CLI established lifecycle planning only. This binding is not native execution,
SDK/pkg/ISO admission or release
qualification. Current authority and all eight host contract locks pass after an explicit lock/audit refresh; the configured project receipt remains missing. A read-only retained-harness plan now reports
`retained_harness.not_adopted`; this first-binding wheel does not expose
`project adopt-original`. The next candidate combined this repair with
in-place native admission from [framework PR #87](https://github.com/jordanhubbard/literate-ai/pull/87),
then author/admit the actual product profiles. The combined `e90cbadb` candidate
now passes full controller regression (2,035 passes, 70 skips, no failures), clean
wheel qualification, 18 installed FreeBSD binding cases and real installed
controller/FreeBSD binding plus metadata-only original-adoption probes. The
[combined checkpoint](../../verification/native-first-binding-integration-development.json)
preserves the first probe's documentation-review refusal and its corrected result.
The reviewed Standard rebind is now applied: only the driver changes, with all
seven receipt requirements, 44 evidence files and the default CLI preserved.
Current authority and all eight host contract locks pass with the new binding;
full verification still reports the missing native receipt. No lock mutation was
needed. The public reviewed original-adoption plan is now applied at source
revision `dbd3420`: all 272 tracked source entries preserve their bytes/modes;
only original-adoption evidence, authority metadata and its runtime mutex are
added. The mutex is explicitly ignored afterward; authored authority JSON remains
tracked. [Framework PR #109](https://github.com/jordanhubbard/literate-ai/pull/109)
retained the combined candidate at that checkpoint; it was later consolidated
into PR #110.

Next author the real FreeBSD source/binary/toolchain action inventory as a complete
retained manifest/profile and use the public `build`/`test --retained-project`
route. The legacy `project retained-harness readmit` command now reports missing
`.literate/legacy-lift-shift.json`; it is not an original-project initializer and
no legacy conversion metadata will be synthesized. Metadata-only original
adoption does not grant execution or acceptance; the native lifecycle receipt
remains missing. A separate original-source loader test ISO now passes native
payload/runtime audits and disposable UEFI installation/reboot; see TESTISO-001.
Preserve original source placement and earn lifecycle admission.

The [SDK runtime candidate](../../verification/native-sdk-public-development.json)
now has a separate [framework contribution #110](https://github.com/jordanhubbard/literate-ai/pull/110).
That contribution merged on October 23 with its hosted matrix passing.
PRs #87, #108 and #109 were closed as superseded by it. On October 24 the
controller's clean framework checkout was fast-forwarded to `d17881fa0`, but
its installed `litai` still reports `90d5b6e9`. The Daemonarchy project still
selects its earlier framework distribution identity, and `litai verify` still
fails the configured native receipt gate. An exact installed candidate and real
FreeBSD retained profile must be qualified before changing that authority.
Exact code `f65e0c62` passes 2,046 controller tests with 70 skips and no failures,
clean wheel qualification and offline FreeBSD installation of 37 distributions.
Its source fixtures supply project discovery and local Git routing; installed
native fixture checks ended at their 1,800-second deadline after nine observed
passes; the 40-case batch is incomplete. A separate real SSH source acquisition and
capture check passes without routing mocks. A real canonical project now passes
installed FreeBSD CLI validation with its 16-kind default receipt policy preserved;
canonical build/test acceptance remains open. These preparation checks do not
admit the actual compiler/sysroot, product lifecycle or ISO. Next bind the complete
actual retained profiles and earn native admission; all 24 release rows remain open.

A subsequent real installed FreeBSD/KVM attempt now completes native library-SDK
production, project validation, reviewed original-source adoption and retained
planning with the default 16-kind receipt policy preserved. Separate checks refuse
missing host-execution acknowledgement and missing exact retained-plan
authorization. Earlier authored capability, ignored-output and unsorted-case
refusals remain retained; their corrections do not relax the framework guards.
The supervised preparation and execution attempt ended after 951.990 seconds with
`retained_project.execution_failed`: the SDK command scope rejects an import or
loader override. The retained runner projects `LD_LIBRARY_PATH` from its reviewed
captured runtime directory, while the SDK scope rejects that key unconditionally;
that installed candidate retained both behaviors.
[Framework issue #118](https://github.com/jordanhubbard/literate-ai/issues/118)
owns their fail-closed composition. The subsequent repair binds the complete
captured loader projection to live dependency and command owners, preserving
ambient-injection, shadowing, drift and revocation refusal. Exact code `4eab5e25`
passes all 2,198 controller cases (2,128 passes, 70 declared skips), its clean
wheel qualification and the complete 223-test framework host lifecycle with
independent acceptance and a current framework receipt. Published review head
`cb648dc9` has the same source/test trees; its exact CI remains pending. Offline
FreeBSD installation verifies all 37 distributions. Ten installed context cases
and a fresh canonical native CLI replay are now terminal. All ten installed
context cases pass with 469 production modules verified from the installed prefix.
The real public CLI replay passes native SDK production, original-source adoption,
retained planning and both separate authorization refusals, then times out during
authorized execution at its unchanged 3,600-second deadline. Partial compiled
products and three original test results do not establish a completed receipt or
independent admission. Framework issue #117 owns the performance repair.
The [renewal checkpoint](../../verification/native-sdk-runtime-context-development.json)
keeps that preparation separate from unearned consumer, compiler/sysroot, product
and release admission. All 24 release obligations remain open.

A separate successful read-only plan under cProfile took 68.762 seconds and
recorded 41,930 stat calls plus four installed-distribution observations. This is
diagnostic evidence with profiling overhead, not a release performance benchmark.
[Framework issue #117](https://github.com/jordanhubbard/literate-ai/issues/117)
owns bounded observation/revalidation work with tamper and revocation guards
preserved. No performance fix or lifecycle pass is claimed.

The [current-framework preparation record](../../verification/framework-c345e652-native-preparation.json)
binds clean framework source `c345e652`, an exact wheel and seven passing
Linux ARM64 captured-runtime cases. The wheel copy has the same SHA-256 on the
FreeBSD build host, but an isolated no-dependency install cannot start the CLI
because `referencing` is absent. It is neither a complete dependency install
nor a native product receipt. Install from an exact FreeBSD dependency closure,
then run the real public retained build and test path before updating product
lifecycle authority.

- **Evidence:**
  - [x] The retained-handler audit and the binding records above exist and are linked; they state that native execution, receipts and release enforcement are not earned.
  - Moved to ADOPT-003 (1.5.1): actual installed CLI accepts retained native execution (see that item).

### [ ] ADOPT-003 — Qualify retained native execution and release enforcement (deferred half of ADOPT-002)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from ADOPT-002 and deferred from 1.5.0 by operator decision, 2026-11-03; blocked on the framework; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** native lifecycle integration and framework boundary
- **Direction:** As ADOPT-002: integrate existing FreeBSD build, test, signing and release procedures without transferring source authority. The evidence state is the long record under ADOPT-002 ("Next action").
- **Depends on:** ADOPT-002
- **Implementation:**
  - [ ] Bind the actual FreeBSD target, action inventory, external inputs, privileged cleanup and protected signer.
  - [ ] Qualify current native receipts, artifact custody and release enforcement.
- **Evidence:**
  - [ ] Actual installed CLI accepts retained native execution; source and binary invalidation works; native tests and artifact hashes are current; failed or omitted evidence blocks publication; existing release workflow is reproduced.

### [ ] UI-001 — Deliver measured retro installer visualizers

- **Release:** 1.4.1 (carried from 1.4.0 headline feature; [A15 in the 1.4 ledger](1.4-coverage-ledger.md#acceptance-rows).)
- **Priority:** P1 (raised from P2 on 2026-10-26 by operator direction)
- **Owner:** installer and desktop Components
- **Direction:** Use colorful Winamp-inspired ANSI animation to show useful installation stage, disk, package and network activity.
- **Operator direction (2026-10-26, Jordan Hubbard, owner):** A real MacBookPro16,1 installation of 1.3.1 gave almost no visible progress: the screen said the installation was still running and then showed nothing until it ended. The retained log stops while pkg extracted package 976 of 1188. For 1.4 the install screen must give "dazzling and impressive visuals" and is a headline feature, while staying truthful: never invent a completion percentage. The screen must be continuously alive with real activity in every stage (disk throughput and IOPS, network, per-core CPU, memory, ZFS/GELI where cheap), show a stage timeline with elapsed time per stage, scroll the package names pkg reports with count/total, and draw a spectrum and scope from real I/O rates with 256-color gradients, the Daemonarchy logo and smooth animation at bounded CPU. Plain mode, reduced motion, small terminals, 16-color/VT100 fallback, serial/SSH output and resize must keep working; the FreeBSD vt(4) console is the primary target. The graphical installer (LIVE-001) must show the same stages and metrics from one producer.
- **Operator direction, laptops without function keys (2026-10-26):** The Touch Bar MacBookPro16,1 has no physical F-keys, so it cannot switch vt(4) consoles with Alt+F1–F8; this is common on laptops. Nothing a user needs may depend on F-keys or console switching: the log, diagnostics and a shell must be reachable from the install screen while the installation keeps running, console-approved remote debugging must keep running from the configurator through the installation (the operator had to leave the listener to start the install, which ended SSH observation), and instructions that rely on Alt+F2 or similar need a non-F-key path. The operator then chose tmux's model and default keys for this: windows and panes, a status line listing windows, the `Ctrl-b` prefix, `%` `"` `o` arrows `x` `z` `c` `n` `p` `0-9` `&` `w` `[` `?`, `d` that never detaches or kills, `C-b C-b` for a literal prefix, `exit` closing a shell pane; window 0 is the progress view and cannot be closed while installing; small terminals are zoom-only; plain/serial mode keeps line output.
- **Operator direction, charm and sound (2026-10-27, Jordan Hubbard, owner):** "We want a lot of pizazz — Daemonarchy 1.4 needs to be a lot more charming and interesting to watch through all phases of installation and also be willing to use sounds liberally", and "animations should make noise". Every phase gets charm while staying truthful: the loader splash, the configurator's screens, network bring-up, the firmware step, the disk confirmation, each install stage, completion, the first boot and the live desktop. Transitions, an animated banner and mascot, stage-change flourishes, a celebratory completion and attract-mode animation only where the wait is genuine; graceful fallbacks keep the 16-color, serial/plain and reduced-motion paths. Sounds are tied to real events (stage start and finish, package milestones with a ticker blip, network results, the disk-commit warning, errors, the completion fanfare, a boot chime), with an optional ambient/chiptune layer driven by the same measured rates as the spectrum. Sounds are generated procedurally (no third-party samples) and played through FreeBSD OSS without blocking; the image loads the sound drivers. Controls: an on-screen mute/volume indicator, `C-b m` and `C-b +`/`C-b -` (listed in `C-b ?`), a configurator option and a loader default (`daemonarchy.sound=on|off|quiet`). Silence is automatic on serial/headless consoles, in unattended CIDATA installs unless requested, and without an audio device; a sound failure never affects the install. The graphical installer plays the same sounds from the same event stream. UEFI has no reliable audio, so the loader gets visual charm only, in daemonarchy-src.
- **Conclusion:** Drive animation from actual progress while retaining plain output, diagnostics, reduced motion and terminal compatibility. Run the real tmux (already in the desktop package closure; about 4 MiB with libevent and utf8proc) as a locked-down session on the console and over SSH rather than reimplement a terminal multiplexer: it emulates shells correctly, maps colors to what the outer terminal declares (16 on vt(4)), and its copy mode and resize handling are mature. Serial-class terminals keep the direct screen without tmux.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: implemented and on the SDK; physical sound and MacBook runs open; statistics header in progress. [Detail](release-1.4.1-audit.md#ui-001).
- **Implementation:**
  - [ ] Prototype multiple styles from recorded events; implement stage-aware presentation; validate on physical console and SSH/serial.
  - **Implementation checkpoint:** [Draft PR #21](https://github.com/jordanhubbard/daemonarchy/pull/21) retains a dashboard that now reads bounded incremental observations and offers bars, spectrum and scope styles, pin/sequence-checked acquisition events, explicit waiting/failure, plain output, reduced motion and resize handling. Storage milestones and archive counts advance only after their native commands succeed; pkg download reports and processing positions remain distinct from verified transaction completion. Twelve controller and twelve native FreeBSD/PTY checks pass, including small terminals, 16/256 colors, signal cleanup and backlog drain. [Scoped evidence](../../verification/installer-progress-development.json) retains exact source hashes and limits; the intentional retained source baseline is refreshed.
  - **Recorded replay checkpoint:** A verbatim retained native pkg journal passes all three styles through real PTYs: 16 ordered events, eight archives and 29,831 verified bytes. Its input hash, journal hash and current retained imported database hash agree with the original signed acquisition result; replay produces no installer result. The expanded twelve-case controller and native suites pass, including rejection of backward package counts and changed totals. The existing controller workflow now triggers and runs these controls on renderer, installer hook and fixture changes. It does not perform a live fetch or installation.
  - **1.4 live install screen checkpoint:** `progress-model.py` is the one producer for the console screen and the graphical installer: stage timeline from `@@phase` and new `@@step NAME EPOCH` markers (partition, encrypt, pool now emit their own), `@@target` disk and pool, the pkg package ticker, and activity rates from kernel counters (`kern.cp_times`, `kern.devstat.all`, interface MIB, `vm.stats`, ARC, per-pool ZFS `nwritten`) without a subprocess per sample. The download stage, which had no measured meter in either installer on the LIVE-001 run (pkg prints only dots when not on a terminal; a 64-minute graphical install showed no fetch progress), now counts pkg's `Fetching NAME: ... done` lines against its package count and reports received bytes from pkg's event pipe (`pkg-events`, `@@fetch`). The screen draws a Winamp-style spectrum, a braille scope, exact activity lines, the measured counter and the logo, redraws only changed cells at up to 10 fps and backs off when drawing is slow. It runs as window 0 of a locked-down tmux session with tmux's default keys; splits and windows show the install log, diagnostics, remote debugging or a shell. Remote debugging can stay in the background from the configurator through the install, with console approval from the `C-b R` window or the installer menu. On vt(4) the screen uses its 16 colors and never 24-bit color, verified by feeding the real output (direct and through tmux) to sys/teken. A scrubbed real MacBook 1.3.1 log is the replay fixture. 36 controller cases (one native-only case skipped) pass on Linux and natively on FreeBSD 16 (Python 3.12, tmux 3.7c); as root the native real-pkg fetch case passes too, plus four native teken cases and the native background remote-debug and existing session tests. Recorded demos are in [docs/demos/installer-visuals](../demos/installer-visuals/README.md). [Development record](../../verification/installer-visuals-1.4-development.json).
  - **Charm and sound checkpoint (2026-10-27):** `progress-model.py` now derives an event stream from its observations (stage started and finished, packages reported with a milestone every 50, warning, acquisition failure, a genuine wait of 20 seconds without a report, the installer's result); the console screen and the graphical installer animate and sound only on those events. `sound.py` synthesizes 17 cues and an ambient chiptune layer (oscillators, noise and envelopes; no samples) and plays them through OSS from one per-user player process that front ends reach with non-blocking datagrams; it loads `snd_hda`/`snd_uaudio` with `kldload -n` when root, and the live image loads `snd_uaudio`. Modes are `on`, `quiet` (the moments that matter) and `off`; `daemonarchy.sound` in the loader environment, `DAEMONARCHY_SOUND`, a `sound=` answer in a CIDATA file and the configurator's new Sound option choose it; serial and headless consoles, unattended installs and missing devices are silent and the indicator says why. The install screen shows the state at the bottom right and in tmux's status line, takes `m`, `+`, `-` and `a` directly and `C-b m`, `C-b +`, `C-b -`, `C-b a` in tmux; it adds a curtain opening, stage cards, sparkles on finished stages, a milestone banner, a ticker note per package, a banner glint and logo drift whose speed is the measured activity, a mascot whose trident keeps time with it and who announces a genuine wait, and fireworks with a fanfare held four seconds (any key skips) only for a successful result. `charm.py` gives the configurator a boot chime with an idle logo and mascot animation on the welcome screen, typed-in screen titles with a whoosh, a sparkling mark and sound per network and firmware check (`nb_hook_result`), a pulsing disk-commit warning with a klaxon and a confirmation sound. The installed system gets `daemonarchy_greeting` (a boot chime, and on first boot an animated welcome; an 8 kHz raw fallback needs no Python) and `daemonarchy.sound` from the installer choice; the live desktop plays a greeting chime; the GTK installer plays the same cues through the same `Director`, adds mute and volume controls (muting, or a mode chosen in the session, becomes the installed `daemonarchy.sound` through the backend's `sound` answer) and CSS keyframe flashes for stage starts, the disk warning and the result. The loader splash is open [source PR #36](https://github.com/jordanhubbard/daemonarchy-src/pull/36) (`daemonarchy_splash=YES|static|NO`). 54 cases of `tests/installer-progress.py`, `tests/installer-charm.sh`, 21 of `tests/live-installer.py` and `tests/vt-console-colors.py` pass on Linux and natively on FreeBSD 16 (Python 3.12, tmux 3.7c); on FreeBSD 16 the player opened `/dev/dsp0` and sound(4) reported `userland -> feeder_root(s16le:1.0) -> feeder_rate(22050 -> 48000) -> feeder_matrix(1.0ch -> 2.0ch)` for it. Recorded demos with their audio tracks and previews of every sound are in [docs/demos/installer-visuals](../demos/installer-visuals/README.md) and [docs/demos/installer-sounds](../demos/installer-sounds/README.md). [Development record](../../verification/installer-charm-1.4-development.json). No image was built and nothing was heard on an exact image.
  - **live4 image checkpoint (2026-10-27, [record](../testing-1.4-live4-20261027.md)):** The first 1.4 image with our own kernel and loader (daemonarchy-src `74f81f1949d5`) and this charm code, unsigned. Under QEMU the vt installer started the player with an HDA device; from `ttyu0`, `sound status` was `off (serial console)` and no second player started. Nothing was heard, because the audio backend was null. **The loader splash never draws.** The loader's Lua has no `table` or `math` library, so `splash.lua` fails inside its `pcall`. The fix is on daemonarchy-src `fix/splash-loader-libs` and is not merged.
  - **live5 candidate checkpoint (2026-10-28, [record](../testing-1.4-live5-20261028.md)):** An unsigned release candidate built from merged sources (daemonarchy-src `b582921ee928`, product `2066e62`). The loader splash now draws: a video-only QEMU console shows the wordmark, mascot and tagline before the menu. The image's 20 loader Lua files pass the stdlib guard, and `base.txz` carries the same Lua, so an installed system gets it. Under QEMU the vt player ran with an HDA device while `ttyu0` stayed silent. Nothing was heard.
  - **Next action:** Build the 1.4 image with tmux in the live set, run a full installation on the physical vt(4) console (MacBookPro16,1 without F-keys, a 16:10 panel at terminus-b32) and in a bhyve VM with a serial console, record the screen and the timeline against the install log, and connect LIVE-001's GTK progress page to `InstallProgress`. On a machine with an audio device, record every phase's flourishes with their sound (and a serial, an unattended and a no-device run that stay silent), and review source PR #36 for the loader splash on a real loader console. UI-001 remains open.
- **Evidence:**
  - [ ] Useful readable metrics, genuine waiting/failure states, resize and reduced-motion behavior, bounded cost and native console demonstrations.
  - [ ] A full installation of the exact 1.4 image on the physical console, including the MacBookPro16,1 with no function keys, using only the tmux keys for the log, diagnostics, a shell and remote-debug approval.
  - [ ] The same stages and metrics in the graphical installer (LIVE-001) from `progress-model.py`.
  - [ ] Every phase's flourish and sound seen and heard on the exact 1.4 image with a real audio device (loader splash visual only), mute/volume/mode controls working, and serial, unattended and no-device runs silent with the install result unchanged ([A17](1.4-coverage-ledger.md#acceptance-rows)).

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/installer-progress.py` removed in #870; `tests/installer-charm.sh`, `tests/vt-console-colors.py` removed in #1131 (MONO-001, retired the 1.6-only trees from main); `tests/live-installer.py` removed in commit 8b1b1ab6eb (retired the live desktop and graphical installer). Still present on `origin/release/1.6.2`: `tests/installer-progress.py`, `tests/installer-charm.sh`, `tests/vt-console-colors.py`.

### [ ] PKG-001 — Implement the release package DAG and safe parallel transactions

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** package-engine Component
- **Direction:** Plan the complete release package closure and pursue parallel download and leaf-package installation.
- **Conclusion:** Use exact catalogue identities and one coordinator; graph independence alone does not establish safe script, database or file-side-effect concurrency.
- **Depends on:** none
- **Implementation:**
  - [x] Implement pinned catalogue dependency-graph collection and controller refusal checks. Preserve exact package/archive/manifest identities, repository selection, ABI/OSVERSION constraints and per-selection transitive closure; retain unresolved native version/solver requirements explicitly. [Collector contract](../package-dag.md).
  - [x] Compare actual native pkg dry-run plans with captured development graphs in fresh private databases. All 952 desktop and 960 NVIDIA package identities and imported dependencies match; native version-drift and omitted-transitive-package controls refuse. Sixteen controller/native checks pass. [Native checkpoint](../../verification/native-package-plan-development.json). Signed final inputs, actual installation and lifecycle admission remain open.
  - [x] Authenticate frozen public-key catalogues and verify package payloads through native pkg. The immutable 1.1.1 regression feed passes all 510 archives and independent GitHub hash/size checks; final-code seed replay and real wrong-key/signature/payload corruption controls pass. Twelve controller/native snapshot checks pass. [Signed-input checkpoint](../../verification/signed-package-snapshot-development.json). This does not select final 1.2 inputs or qualify installation/lifecycle admission.
  - **Parallel acquisition checkpoint:** The explicit version-2 signed-snapshot mode authenticates before scheduling, isolates each fetch database/cache and publishes ordered verified-byte progress. All 112 controller cases and all 40 process/snapshot controls on FreeBSD pass. Exact corrected source passes real pkg 2.8.4 on an eight-package immutable 1.1.1 subset: peak four overlapping fetches, byte-identical serial/parallel inventories, corrupt-payload/wrong-key/altered-signature refusal, successful fresh retry and unchanged host package database. The initial source-template refusal and its strict correction remain retained. This subset does not qualify final release inputs, installation or performance. [Scoped checkpoint](../../verification/parallel-package-fetch-development.json).
  - [ ] Capture complete real release catalogues and every supported selection; qualify native solver results, signature/hash verification and graph invalidation.
  - [ ] Implement coordinated bounded scheduling; publish structured progress; exercise retry, failures and recovery.
  - **Next action:** Integrate the qualified acquisition event contract with the shared transaction planner and installer/GUI. Designate complete final release catalogues and supported selections, then qualify full-input fetch and recovery. Installation scheduling, script/database/file conflicts and measured parallel installation remain open.
- **Evidence:**
  - [ ] Native dependency closure and integrity pass; real parallel installation improves measured time; side-effect conflicts, interruption and rollback are handled.


### [ ] PKG-002 — Self-host the installer's package closure for both architectures

- **Priority:** P1 (with INSTALL-PERF-001)
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#142](https://github.com/jordanhubbard/daemonarchy/issues/142)
- **Owner:** package-engine and release Components
- **Direction:** Stop depending on `pkg.FreeBSD.org` at install time. Publish the exact, signed, versioned package closure the installer needs for each architecture as Daemonarchy release feeds on GitHub, and keep the FreeBSD mirror only as a fallback.
- **Conclusion:** `latest` is a moving target, the mirror is a single external point of failure, and on aarch64 it does not carry `chromium` or `hyprland` at all, so the arm64 install cannot finish from it. Packages are already zstd-compressed (`tzst`) in both feeds, so compression is not a lever; delivery locality, count and parallelism are.
- **Depends on:** PKG-001 (exact catalogues and parallel acquisition); feeds INSTALL-PERF-001 step (2).
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Measure the closure. `scripts/package-mirror-plan.py` resolves the installer's fixed roots (`pkg bash sudo daemonarchy chromium octopkg wifi-firmware-kmod`) through the Daemonarchy feed and a FreeBSD catalogue in priority order, and reports per-source packages and bytes, unsatisfied roots, licences and a release-shard split. First result on 2026-10-30 for amd64 (`FreeBSD:16:amd64/latest`, application feed 1.4.0): 1,004 packages, 5.13 GiB of archives, 15.53 GiB installed; 811 packages and 3.47 GiB come from pkg.FreeBSD.org and fit one release shard under GitHub's limits (about 1,000 assets and 2 GiB per asset). On `FreeBSD:16:aarch64/latest` the roots `chromium` and `hyprland` are unsatisfied. The GPU-selected packages and the CUDA/`xwayland` addition are not in these roots yet. Test (on `release/1.6.x`).
  - [x] Add the GPU-selected, Wi-Fi, CUDA and per-machine roots. The amd64 closure now includes the fixed roots, `xwayland`, `vulkan-loader`, `mesa-dri` and every GPU, Wi-Fi and firmware package the ISO carries (resolved through the ISO's own catalogue, our application feed and `pkg.FreeBSD.org`): 1,221 packages, 5.76 GiB of archives, 17.87 GiB installed, of which 786 packages (3.49 GiB) are upstream and must be hosted, with nothing unsatisfied (measured 2026-10-30). The aarch64 selection is still open (ARCH-001).
  - [ ] Review redistribution licences for every package the feed would newly carry; exclude or link out anything that does not permit it.
  - [ ] Build the aarch64 packages upstream does not publish (at least `chromium`, `hyprland`) and qualify them; amd64-only kernel modules stay out of the arm feed.
  - [ ] **Mandatory release step.** Publish the closure as signed, versioned, non-latest feed releases per architecture (`packages-16-<arch>-<version>-upstream[-N]`, under 900 packages per shard), every asset compressed, signed on the build host with the release key, recorded in the release-inputs record (`closure_feeds`) and checked by `scripts/verify-release-assets.py --closure-assets/--published`; the ISO build refuses a missing, unsigned or non-resolving feed (`REQUIRE_PACKAGE_MIRROR=yes`, `scripts/check-closure-feed.sh`). **The amd64 shard is published (2026-10-30):** `packages-16-amd64-1.4.1-upstream`, 790 assets, 3,751,899,650 bytes, signed on the build host with the release key, a non-latest release (`daemonarchy-1.4.0` is still latest), verified by re-downloading and hashing every asset, and recorded in `verification/closure-feeds/`. It is a feed, not a release: no 1.4.1 image exists yet. Still open: copy the entry into the release-inputs record at release time, refresh the snapshot as a new tag if upstream moves before mastering, and the aarch64 closure. See the closure feed checklist in HACKING.md.
  - [x] Point the installer at that feed first and at pkg.FreeBSD.org only as the fallback: signed shards listed in the image's `package-mirror` file (`PACKAGE_MIRROR_URLS`) are preferred (priority 5 over FreeBSD's 0), a shard that does not answer is skipped, and `parallel-fetch` defaults to 16 connections for our feeds and 4 for pkg.FreeBSD.org, from the MSI measurements; the trace records the repository of every archive. Unit-tested; not yet run inside an installed image on the MSI or MacBook.
- **Evidence:**
  - [ ] An install on each architecture that uses only the self-hosted feed (FreeBSD mirror blocked), with unchanged signature/hash and installed-integrity checks and a working desktop.
  - [ ] Fallback and failure behaviour: feed unreachable, shard missing, wrong key, corrupt archive.
  - [ ] Fetch-phase time against the retained live8 baseline (2,565 s) on an equivalent link, so the gain is attributed to delivery and not to a smaller selection.

- **Status (2026-12-24):** Paths named above that are no longer on main: `scripts/package-mirror-plan.py`, `scripts/check-closure-feed.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `scripts/package-mirror-plan.py`, `scripts/check-closure-feed.sh`.

### [ ] GUI-001 — Deliver a colorful fast graphical package manager

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. 1.5.0 shipped the packaged first part, but the graphical manager had no real-desktop install, update or remove evidence; see [the published notes](../release-1.5.0.md#what-is-not-done-and-why).
- **Owner:** desktop and package-engine Components
- **Direction:** Provide the same useful visual progress and parallel execution in graphical package management, contributing a port if a new application is needed.
- **Conclusion:** Evaluate the current manager; share the transaction engine and progress semantics rather than build a competing planner.
- **Depends on:** PKG-001
- **1.5.1 acceptance:** verify native GTK input and responsive install/update/remove plans on an installed desktop, including signed feed display, accurate progress, failure and retry, before replacing OctoPkg in the menu.
- **1.4.1 audit (2026-10-30):** not started; octopkg is the current graphical package manager; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#gui-001).
- **Implementation:**
  - [x] Evaluate extension path: OctoPkg has no plan object, no parallel acquisition, no event hook and does not show feed signatures, so a new application sharing `parallel-fetch` and the progress model is the plan. [Design](../gui-package-manager.md) (written; nothing implemented yet).
  - [x] Ship the first application and `ports-mgmt/daemonarchy-pkg` in 1.5.0; the published release notes scope it as partial.
  - [ ] Qualify responsive install/update/remove plans and visuals on a real installed desktop, then select it in the menu.
- **Evidence:**
  - [ ] Actual native UI, input, shared plan identity, accurate progress, failure/retry and packaging tests pass.

### [ ] SRC-001 — Establish owned FreeBSD source builds and packages

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** release and diagnostics Components; daemonarchy-src fork
- **Direction:** Build modified FreeBSD-CURRENT from the owned source fork, retaining upstream provenance and coherent kernel/world/source package selections.
- **Conclusion:** Introduce clean exact-commit native builds with isolated objects/staging, GENERIC and diagnostic profiles, pkgbase and installer-set outputs, bounded jobs and verifiable build records. Do not install on build workers or publish unsigned development outputs as releases.
- **Depends on:** ADOPT-002 for framework execution and release qualification
- **1.5.0 scope (re-scoped 2026-11-03):** only the two delivered, ticked controller and capture boxes. The native qualification, first baseline build and VM/signing qualification moved to [SRC-002](#src-002-qualify-native-freebsd-source-builds-and-packages-deferred-half-of-src-001) (1.5.1) with their unticked boxes and the evidence notes they carry; nothing was ticked in the move.
- **1.4.1 audit (2026-10-30):** partly (2 of 6); the 1.4.1 base was built by a hand pipeline in 3,518 s incremental; controller run open; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#src-001).
- **Implementation:**
  - [x] Author the native plan/build/verify controller in [source PR #4](https://github.com/jordanhubbard/daemonarchy-src/pull/4); 11 refusal/custody tests pass locally, in CI and on FreeBSD.
  - [x] Prepare optional filemon/meta-mode capture and immutable per-phase snapshots in source revision `a2f44e0b96c0`; seventeen controller checks pass locally and in controller CI. The declared worker bootstrap now enables owner-only filemon access and its unprivileged readiness inspection passes; all 26 current controller/bootstrap checks pass on FreeBSD. Full traced-build execution remains unqualified.
  - Moved to SRC-002 (1.5.1), unticked: native end-to-end build/package/verify qualification; the first baseline world/kernel/package/set build; VM boot, installer set admission, jail/module matching, signing and rollback.
- **Evidence:**
  - [ ] The controller and capture tests named in the two boxes above pass as recorded (source PR #4, source revision `a2f44e0b96c0`). Not re-run for the 1.5.0 re-scope; the earlier recorded result is not re-verified here.
  - Moved to SRC-002 (1.5.1): exact source/config/toolchain/log/artifact identities, failure refusal checks and native package output.

### [ ] SRC-002 — Qualify native FreeBSD source builds and packages (deferred half of SRC-001)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from SRC-001 and deferred from 1.5.0 by operator decision, 2026-11-03; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release and diagnostics Components; daemonarchy-src fork
- **Direction:** As SRC-001: clean exact-commit native builds with isolated objects and staging, pkgbase and installer-set outputs, bounded jobs and verifiable build records.
- **Depends on:** SRC-001, ADOPT-003
- **Implementation:**
  - [ ] Complete native end-to-end build/package/verify qualification. The quiet traced run reached completed set generation but failed metadata capture on a 39 MB source-archive record. The bounded streaming correction passes 30 native checks and captures the actual record; an independent audit verifies 537 artifacts and all eight sets. [Outcome evidence](../../verification/native-traced-build-quiet-result.json) preserves the original failure; full lifecycle acceptance remains open.
  - [ ] Produce the first baseline world/kernel/package/set build and retain identities. The 12-job GENERIC build at `92276fc76c65` passed world, kernel and pkgbase, then failed its first set-staging attempt. An isolated replay of the exact 219-header install passed; the root cause remains unproven. An exact-plan resume retained the failure and completed sets; 533 artifacts byte-verify and all eight MANIFEST set hashes independently verify. The source archive audit found all 138 symlinks dereferenced and build-user ownership; an isolated corrected source archive now matches every Git file and symlink with root ownership. ISO and native acceptance remain open. Its [plan and scope](../source-builds.md) are retained.
  - [ ] Qualify VM boot, installer set admission, matching jail/external modules, signing and rollback before production selection.
- **Evidence:**
  - [ ] Exact source/config/toolchain/log/artifact identities and failure refusal checks; native package output; VM/hardware results remain separate.

### [ ] DEBUG-001 — Qualify earlier wired network debugging for 1.2

- **Current release scheduling:** The complete network bootloader, `mountroot>`, early-kernel and panic transport, and MSI built-in-NIC capture belong to DEBUG-003 as **1.4 P0**. Prior release artifacts and the development history below retain their original scope.

- **Priority:** P0 — next-release blocker
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics and verified-boot Components
- **Direction:** Implement and qualify loader and early-kernel network debugging using a supported hard-wired NIC. The product and its runtime qualification are FreeBSD-only; implementation proceeds while parent CI is pending.
- **Conclusion:** Existing GENERIC networking facilities do not establish loader-to-early-kernel transport; design source-fork, trust and crash coverage before claiming support.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly (1 of 6), blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-001).
- **Source implementation:** [daemonarchy-src issue #6](https://github.com/jordanhubbard/daemonarchy-src/issues/6), owned by SRC-DEBUG-001. The first phase provides an authenticated, bounded UEFI console and controller; ordinary loader input retains show/set/boot semantics. It must preserve local recovery and explicitly report the firmware-to-kernel coverage gap.
- **Current source evidence:** [source PR #7](https://github.com/jordanhubbard/daemonarchy-src/pull/7) now contains the integrated console/controller. Native FreeBSD build and initial OVMF VM checks pass: authenticated show/set/boot, reconnect and replay refusal, output retry/ACK reflection, shared-NIC TFTP kernel loading, bounded RX pressure, missing-NIC normal boot and missing-peer local keyboard boot. A separate login/SSH observation confirms the remote kernel boot. Physical firmware/NIC, shared-netboot and injected firmware faults remain unqualified; this is not release acceptance.
- **Fault hardening:** Native scripted SNP/boot-service callback checks pass timeouts, late/error completion, shutdown quarantine, receive/allocation errors and polling/ownership bounds under address/undefined-behavior sanitizers. They reproduced and fixed frame-size overflow. The native ELF boot path now refuses an active/quarantined NIC; actual failed-firmware handoff remains unqualified. The latest binary repeats UEFI network/recovery checks, and its loader boot ID and MAC match the kernel environment/native NIC. EFI bootinfo errors now propagate, with native production-code tests for map/allocation/exit/retry/success paths. A production-parser fixture and actual UEFI NFS transfer reproduce and fix fragment theft: 8192-byte reads now complete with debugging active, and NFS kernel boot independently reaches a FreeBSD login. The latest EFI repeats adversarial session, TFTP/queue-pressure and remote boot/SSH checks. Runtime-map failure recovery, alternate exec paths and physical firmware remain unqualified.
- **Handoff identity renewal:** Source `f45d86b21143` and its exact rebuilt EFI pass native sanitizer export-failure controls and actual two-e1000 UEFI/kernel identity checks. Independent SSH verifies that the boot ID, selected debug NIC and local/peer addresses survive handoff. Both owned guests shut down successfully with original disks preserved. The [identity checkpoint](../../verification/loader-network-identity-development.json) retains the separate failed transfer: a `net0` file request reused the cached `net1` connection. [Source issue #11](https://github.com/jordanhubbard/daemonarchy-src/issues/11) owns unit-specific selection and live debug lifetime; fixing the unit comparison alone would close the active console NIC. The subsequent ownership checkpoint below records that repair and its scoped renewals. Early-kernel transport and physical firmware remain open.
- **Network ownership repair:** The [ownership checkpoint](../../verification/loader-network-ownership-development.json) records stable physical owners, separate raw debug sockets, driver/unit-aware ordinary access, close accounting, explicit protocol restoration and interface-bound DHCP cache reuse. Three native owner/cache suites and three native parser/SNP/bootinfo suites pass under sanitizers; 62 controller cases pass with four declared skips. The exact new EFI passes cross-NIC and same-NIC TFTP, two revocation/restart cycles, adversarial sessions, 112 queue-pressure drops with working control, fragmented 8192-byte NFS reads and NFS kernel boot. Four independent SSH observations match boot IDs/MACs; all six final owned guests shut down successfully. The NFS debug address remains metadata rather than active kernel networking. The source work has merged; native SDK admission, physical firmware, early-kernel transport and release acceptance remain open.

- **Panic transport baseline and recovery repair:** The
  [baseline checkpoint](../../verification/netgdb-panic-baseline-development.json)
  binds the actual kernel and matching full/debug symbols to ELF build ID
  `8139e27d002dc81d7f3a342d74ecc346e2787bb3`. An isolated guest refuses non-panic
  NetGDB entry, resumes locally and connects over e1000 after a controlled panic.
  The first Linux GDB client lacks the FreeBSD ABI; no successful native debugger
  inspection is claimed. Peer closure reaches debugnet but leaves NetGDB polling.
  [Source issue #12](https://github.com/jordanhubbard/daemonarchy-src/issues/12)
  owns the missing finish callback and single teardown owner. Its source repair
  is in progress; a changed native kernel and successful inspection, detach and
  peer-close/local recovery remain required. The FreeBSD client is prepared.
  Both guests and owned tunnels are stopped, with original disks preserved.
  The protocol remains unauthenticated and panic-only; physical NIC, pre-driver
  and continuous early-kernel transport qualification remain open.

- **Native debugger baseline:** The [FreeBSD client checkpoint](../../verification/netgdb-native-baseline-development.json)
  now passes actual e1000 NetGDB register and panic-memory reads, a kernel
  backtrace, enumeration of 100 threads and orderly detach with matching ELF
  symbols. Independent serial control verifies return to DDB, local register
  inspection, pager recovery and reset. Both guests exit zero before their
  deadlines. Two debugger re-entry messages and the absent source-text paths
  are retained observations. This uses the unmodified retained `bdcfeac3e1cb`
  kernel baseline, not repair `791ac20a21ad`. Build and qualify that candidate's
  peer-close recovery next; native netdump, physical NIC and early-kernel
  activation remain open.

- **Implementation:**
  - [x] Inspect loader/kernel transport foundations: EFI Simple Network Protocol and standalone UDP exist; an interactive loader network stub does not. Current NetGDB explicitly requires a panic and an initialized supported NIC. Firmware networking stops at `ExitBootServices`; boot flags do not establish an early network debugger. This is source-backed scope discovery, not runtime qualification.
  - [ ] Qualify an explicitly selected loader command/console stub, including environment inspection/update and kernel boot over the reviewed wired transport.
  - [ ] Qualify existing NetGDB/netdump operation with the selected native NIC and exact symbols, preserving the panic-only limitation until separately resolved.
    The linked native Netdump baseline now passes for the private e1000 VM and
    exact kernel. Next: inspect driver-ready activation and the pre-driver coverage
    boundary; retain the separate physical NIC and authenticated transport gates.
  - [ ] Implement and qualify early-kernel driver/transport activation and debugger entry; retain the loader handoff identity and document the remaining pre-driver gap.
  - [ ] Define transport and authorization boundaries; select supported NICs and matching symbols; implement and qualify the explicit debug profile.
- **Evidence:**
  - [ ] Actual early boot and crash traffic is retained on a controller with documented unsupported phases and protected private state.

### [ ] HW-001 — Close remaining physical hardware qualification gaps

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** desktop, compatibility and diagnostics Components
- **Direction:** Keep unresolved GPU, radio, boot and restart behavior explicit while extending physical acceptance.
- **Conclusion:** HP desktop/application acceptance passed. On the MacBook, a refreshed graphics package and T2 keyboard test kernel reached a visible desktop and accepted a password; the pointer worked after initial lag. A private BCM4364 driver and board firmware joined WPA2, obtained DHCP and reached the gateway, and the desktop Wi-Fi panel connected. The operator confirmed on October 24 that all Intel 16-inch MacBook Pro pre-production checks passed and waived a final-ISO physical rerun. Earlier preview gaps and failures remain historical observations on their original images, not current 1.3.1 publication blockers. The final public ISO has no claimed physical run or hardware-rooted T2 attestation. Other hardware platforms and future driver improvements remain tracked here. See [preview evidence](../testing-macbookpro16-1-wifi-preview-20261022.md) and the [release decision](../../verification/macbook-release-decision-1.3.1.json).
- **ASRock availability:** The operator reports the RTX system still hangs in firmware and cannot enter setup or the boot menu, even with other USB devices disconnected and the keyboard directly attached. Firmware recovery is pending; no current Daemonarchy boot or physical acceptance result can be obtained from it. Keep R12-11 open.
- **MSI video:** The October 18 recording ends readable output at `atrtc0: Warning: Couldn't map I/O.` before the display blanks, with no visible panic. The second video confirms the RTC-disable/panic flags and advances to `sc0 failed to probe on isa1` before blanking, without a visible panic. Repeated Intel SPMC constraint-format warnings motivated a `debug.acpi.disabled="spmc"` comparison, which the operator reports made no difference; the exact installer artifact remains unidentified. The [analysis](../testing-1.1-hardware-observations.md#msi-startup-video-reviewed-2026-10-18) records the movie identity, observed scope and source-backed diagnostic; no default quirk or fix is qualified.
- **MSI current report, October 23:** ACPI enabled still produces an early reset without a visible panic; disabling it produces a missing-APIC panic and debugger entry. The operator confirms the MSI Raider 18 HX/RTX 5080, latest pre-1.3 ISO and `APIC: Could not find any APICs`; exact artifact filename/hash and current BIOS remain unrecorded. [The source-backed diagnostic](../testing-1.1-hardware-observations.md#msi-acpi-on-reset-and-acpi-off-apic-panic-reported-2026-10-23) explains why ACPI-off can also remove MADT-based APIC discovery. The operator confirms the proposed ACPI-on/SMP-disabled and panic-retention settings were already tried without changing the reset; do not request that repeat. Loader networking is implemented only through firmware handoff; continuous early-kernel capture remains unfinished. No boot fix is claimed.
- **Depends on:** none
- **1.5.1 carry-over from published 1.5.0:** retain exact final-image identities for the RTX Spark boot failure, MSI and MacBook physical runs, the MacBook Wi-Fi link-down retest and channel-1 handshake, Windows/Steam real desktop use, and Aquamarine hotplug, resume, lid and VT-switch checks. Record each as pass, fail or explicitly unrun; a prior build does not qualify the final image.
- **1.4.1 audit (2026-10-30):** partly: the standing hardware evidence log; closes only when every case runs on the final image. [Detail](release-1.4.1-audit.md#hw-001).
- **Implementation:**
  - [ ] Retain exact hardware and artifact scope; investigate known failures without conflating transport loss and reboot; qualify actual rendering, wireless and recovery.
- **Evidence:**
  - [ ] Native/operator results identify exact hardware and build, with unresolved or unrun cases remaining open rather than waived into passing.

### [ ] RELEASE-001 — Deliver a qualified Literate AI release workflow in 1.4

- **GitHub issue:** [#11](https://github.com/jordanhubbard/daemonarchy/issues/11)

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** whole product, release and acceptance
- **Direction:** Finish the retained backlog and publish a future release entirely through qualified Literate AI execution across the owned repositories. The original 1.2.0 milestone was not published; 1.3.1 records the intervening development but uses its separately verified native release workflow.
- **Conclusion:** This remains a 1.4 goal. Its existence proof must include actual native build, complete declared testing, artifact custody and publication; authority-only adoption, waived backlog, or the 1.3.1 native release cannot close it.
- **Depends on:** ADOPT-002,UI-001,PKG-001,GUI-001,DEBUG-001,HW-001,SRC-001,COMP-001 (full release program, now RELEASE-002); for the 1.5.0 scope below: none beyond the delivered work
- **1.5.0 scope (re-scoped 2026-11-03):** acceptance is the delivered 1.4.x release gate (`scripts/release-check-1.4.py`, `tests/release-check-1.4.py`), the release-media sync, and the prepare/fill tooling (`scripts/prepare-release.py`, `scripts/fill-release.py`, `tests/release-prepare-fill.py`). The rest (upstream FreeBSD platform and retained execution support, a release run entirely through Literate AI, every inherited backlog obligation) moved to [RELEASE-002](#release-002-run-a-release-entirely-through-qualified-literate-ai-execution-deferred-rest-of-release-001) (1.5.1); nothing was ticked in the move.
- **1.4.1 audit (2026-10-30):** partly (2 of 4), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#release-001).
- **Implementation:**
  - [x] Inventory current roadmap and queue obligations in [the 1.2.0 completion ledger](release-1.2.0.md), including inherited Bluetooth, enterprise Wi-Fi, dual-boot, bhyve and physical trust/graphics gaps.
  - [x] Keep release media and documentation in sync: [`release/current.json`](../../release/current.json) records the latest published release and all its image types and asset digests; `scripts/release-current.py` updates and checks it against GitHub; `tests/docs-release-sync.py` runs in the release-controls workflow and fails on a current-state document that names an older release as current, an older image name, checksum or size, or an unreleased version as available. HACKING.md's release step 3 is the checklist. The 1.4.0 publication must pass it ([ledger row A16](1.4-coverage-ledger.md)).
  - [ ] The 1.4.x release gate `scripts/release-check-1.4.py` passes on the release record. Its test `tests/release-check-1.4.py` passes (run 2026-11-03), but the gate itself refuses until `verification/release-1.5.0.json` exists and the signed assets are present; that is the release step, not yet done.
  - [x] The release preparation and fill tooling (`scripts/prepare-release.py`, `scripts/fill-release.py`) and `tests/release-prepare-fill.py`, `tests/release-asset-names.py` pass (run for this re-scope, 2026-11-03).
  - Moved to RELEASE-002 (1.5.1), unticked: contribute and qualify upstream FreeBSD platform and retained execution support; bind private native workers and VM supervision; complete backlog implementations and acceptance; run the exact final release through Literate AI and verify publication.
- **Evidence:**
  - [x] `tests/docs-release-sync.py`, `tests/version-sync.py` and the gate tests above pass on this tree.
  - Moved to RELEASE-002 (1.5.1): every inherited backlog obligation has direct completion evidence; native and virtual/physical acceptance match exact final artifacts; full LitAI verification and release gates pass; published new release and immutable assets are verified.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/release-prepare-fill.py` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `tests/release-prepare-fill.py`.

### [ ] RELEASE-002 — Run a release entirely through qualified Literate AI execution (deferred rest of RELEASE-001)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from RELEASE-001 and deferred from 1.5.0 by operator decision, 2026-11-03; blocked on the framework; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** whole product, release and acceptance
- **Direction:** As RELEASE-001: publish a release entirely through qualified Literate AI execution across the owned repositories.
- **Depends on:** RELEASE-001, ADOPT-003, SRC-002, COMP-001, UI-001, PKG-001, GUI-001, DEBUG-001, HW-001
- **Implementation:**
  - [ ] Contribute and qualify upstream FreeBSD platform and retained execution support; bind private native workers and VM supervision; complete backlog implementations and acceptance; run the exact final release through Literate AI and verify publication.
- **Evidence:**
  - [ ] Every inherited backlog obligation has direct completion evidence; native and virtual/physical acceptance match exact final artifacts; full LitAI verification and release gates pass; published new release and immutable assets are verified.

### [ ] REL162-001 — Release 1.6.2 with the daemonarchy-base image and the post-1.6.1 fixes

- **Priority:** P0
- **Release target:** 1.6.2
- **Release:** 1.6.2 (operator decision, 2026-12-17; see [the 1.6.2 plan](release-1.6.2.md))
- **Owner:** whole product, release and acceptance
- **Direction:** Cut a `daemonarchy-base` image (developer tools such as `sudo`, `git` and `bazel`, no desktop) for x86 and arm, carry the post-1.6.1 fixes, and release 1.6.2 before 1.7 work continues. 1.7 deliverables then start from the base ISO.
- **Depends on:** SIGN-001
- **Implementation:**
  - [x] `release/1.6.2` branched in `daemonarchy` and `daemonarchy-ports` with six cherry-picked fixes.
  - [ ] The base image type and its configuration-controlled package list, on `main` and then `release/1.6.2`.
  - [ ] Builders prepared (jail from the pinned sets, ports tree, feed) for amd64 and aarch64.
  - [ ] x86 and arm base ISOs mastered from `release/1.6.2`.
- **Evidence:** none yet. Nothing in this item has been built or released.

### [x] LITAI-160-001 — Adopt Literate AI 1.6.0 across Daemonarchy and 1.6.x repositories

- **Priority:** P1
- **Release target:** 1.7
- **Owner:** project authority, lifecycle binding and repository onboarding
- **Direction:** Install the published `v1.6.0` wheel (`d22d14b692f59e6487819b63ee1454a8b7824db6`), rebind Standard lifecycle drivers, refresh Component locks, complete agent entrypoint shims, and adopt `omarchy-freebsd` across the monorepo and active 1.6.x branches without fabricating native test receipts or operator documentation-review attestations.
- **Implementation:**
  - [x] Verified and installed published `literate_ai-1.6.0-py3-none-any.whl` (`2de1caffc003773e303c4f1e21eb440ccf623344e74bb3dbe80a35a288284d5b`).
  - [x] Rebound `daemonarchy` `main` Standard lifecycle driver to `sha256:f78651ab253831e7c27f2993c35364d6b634ec42cb53125bd5f9c983b12748ba` (plan `sha256:ba677193f792b3785055a8be61d87d7c3c611553168737697bc70b40a0d60b76`), refreshed `components/release` lock, added thin agent entrypoint delegates, and repaired roadmap doc headers/links.
  - [x] Applied 1.6.0 adoption pass across active 1.6.x branches (`daemonarchy@release/1.6.3`, `daemonarchy-src@release/1.6`, `daemonarchy-ports@release/1.6.3`, `daemonarchy-desktop@release/1.6`, `omarchy-freebsd@release/1.6`).
- **Evidence:** [literate-ai-1.6-upgrade.md](literate-ai-1.6-upgrade.md). Missing native receipt (`verification/current.json`) and operator `authority-reviewed` attestation remain explicitly reported.

### [ ] REL170-001 — Plan 1.7: Bazel, Nix and Docker, and a departure from FreeBSD

- **Priority:** P0
- **Release target:** 1.7
- **Release:** 1.7 (operator decision, 2026-12-16: 1.7 is no longer compatible with FreeBSD; the 1.6 series is the last FreeBSD-derived branch; see [the 1.7 plan](release-1.7.0.md))
- **Owner:** whole product, every repository
- **Direction:** Rebuild Daemonarchy on Bazel and Nix, with Docker installed by default and package caches as a first-class service.
- **Goals:**
  - [x] LITAI-152 / [LITAI-160-001](#x-litai-160-001-adopt-literate-ai-160-across-daemonarchy-and-16x-repositories): adopt published Literate AI 1.6.0 across the monorepo and active 1.6.x repositories (superseding 1.5.2; see [literate-ai-1.6-upgrade.md](literate-ai-1.6-upgrade.md)).
  - [ ] BAZEL-001: all build scripts and harnesses ported entirely to Bazel, including poudriere for ports and `make` for src, with the Bazel cache and best practices; all `make`-based scripts and build machinery deleted.
  - [ ] NIX-001: all package management on Nix; Nix tools in the src repository in place of `pkg`, which becomes simple shims over Nix packages. An upstream survey is in [the Nix gap analysis](nix-gap-analysis.md). Thin end-user `pkg` and `make` shims over `nix-env` and Bazel (`overlay-1.7/`, tested with recording mocks by `tests/make-pkg-shims.sh`; mapping in [the shim page](../make-pkg-shims.md)) are written; they have not run against a real Nix profile or a Bazel tree, and the installer's `pkg -r` flow, `pkg query` and `pkg repo` have no shim.
  - [ ] NIX-002: Nix fully integrated with jails. A first amd64 jail-sandbox trial is in [the Nix FreeBSD trial](nix-freebsd-trial-20261217.md); it is partial.
  - [ ] NIX-003: every component is a Nix package.
  - [ ] DOCKER-001: Linux cgroups in the Linuxulator; native `docker` and its infrastructure ported and installed by default from its own package. A source survey and proposed order of work are in [the Docker gap analysis](docker-gap-analysis.md); nothing is implemented.
  - [ ] RELENG-170: release building entirely on Bazel and Nix. A staged plan is in [the release engineering plan](releng-bazel-nix-plan.md); nothing is implemented.
  - [ ] BUILD-002: incremental builds are first class. See the same plan; nothing is implemented.
  - [ ] CACHE-001: first-class package cache services with mDNS discovery for peer-to-peer package content caching on local networks. A design is in [the package cache design](package-cache-design.md); phase 1 (a verified peer-fetch library with tests) is implemented; discovery, serving and installer wiring are not.
  - [x] 5BSD-001: thorough investigation of [5BSD](https://github.com/5BSD) security and SDK, with a recommendation on integrating them into 1.7. The recommendation in [the 5BSD evaluation](5bsd-evaluation.md) was accepted by the operator on 2026-12-17 (no module was built or run).
  - [ ] 5BSD-002: source comparison of 5BSD's Linux emulation with ours, [recorded here](linux-emulation-5bsd-comparison.md). Open: a `linux64` Bazel module (P0), then importing the 5BSD capabilities listed there, each built on an amd64 farm worker and booted in QEMU.
- **Evidence:** none yet.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/make-pkg-shims.sh` removed in #1157. The `overlay-1.7/usr/sbin/pkg` prototype and `scripts/gen-pkg-names.py` were removed in #1157 in favour of the C++ dnix `pkg` shim, and `tools/mkviews/mkviews.lua` was replaced by C++ `//tools/mkviews:mkviews` in the same PR. poudriere, `pkg(8)` and `make` are not build tools in 1.7. State of the goals: [release-1.7.0.md](release-1.7.0.md#status-on-main-2026-12-24).

### [x] REL161-001 — Release 1.6.1 with no functional regression against 1.5.1

- **Priority:** P0
- **Release target:** 1.6.1
- **Release:** 1.6.1 (operator decision, 2026-12-11: 1.6.0's images were withdrawn and 1.6 restarts from `daemonarchy-1.5.1`; see [the 1.6.1 plan](release-1.6.1.md))
- **Owner:** whole product, release and acceptance
- **Direction:** Improve on 1.5.1 in every respect. Carry forward only boot-independent 1.6 work, retire the live desktop and graphical installer, restore Raspberry Pi 4 USB boot, and add a separate Raspberry Pi 5 image.
- **Depends on:** SIGN-001
- **Implementation:**
  - [x] Branch `release/1.6.1` from `daemonarchy-1.5.1` with the media-layout and feature-parity gates in `master-release.sh`.
  - [x] Operator-signed 1.6.1 boot bundle without the 1.6.0 loader's 1792 MiB staging reservation.
  - [x] Network bring-up before the MacBook firmware sources; the firmware download shown as a download with progress.
  - [x] Raspberry Pi 4 UEFI firmware on the aarch64 ESP and copied to the installed ESP.
  - [x] Separate aarch64 Raspberry Pi 5 image (`PLATFORM_BOARD=pi5`, rpi5-uefi v0.3 under its upstream names), copied to the installed ESP on a Pi 5, required by `verify` and listed in the release tooling.
  - [x] `daemonarchy` package reporting 1.6.1, with its package and checkout feeds (`*-1.6.1-r4`).
  - [x] Release record, notes and checkout catalogues for the exact images ([notes](../release-1.6.1.md), `verification/1.6.1/` (`verification/1.6.1/parity.md`)).
- **Evidence:**
  - [x] `master-release.sh verify` passes on the exact images, and `parity` passes. The MacBookPro16,1, MSI Raider 18 HX, Pi 4 and Pi 5 installed and ran release candidates; the operator accepted those for the final images on 2026-12-16 (hardware (`verification/1.6.1/hardware.md`)).

The [subsequent October 22 refresh](../../verification/upstream-refresh-2026-10-22-night.json)
confirms sources remain current at `775e421dc38f`; source PR #9 still has four
passing Linux cross-builds and two queued macOS cells. [Ports PR #18](https://github.com/jordanhubbard/daemonarchy-ports/pull/18)
is merged at `72c758ea367d`, importing 44 upstream commits through
`a7c9a97bae26` across 172 paths. All 64 downstream blobs/modes and the complete
downstream binary delta are preserved; the imported delta exactly matches
upstream. Its 141 whitespace diagnostics match the upstream patch files verbatim.
Native changed-port builds and clean bulk qualification remain unrun.

The [final October 22 refresh](../../verification/upstream-refresh-2026-10-22-final.json)
confirms the owned source mirror still matches upstream at `775e421dc38f`.
Source PR #9 retains four passing Linux cross-builds and two queued macOS cells;
its integration remains pending. [Ports PR #17](https://github.com/jordanhubbard/daemonarchy-ports/pull/17)
is merged at `702e0e3cc491`, importing two further upstream commits through
`e4abbf95f5b8`: the new optique port and octave-forge-drafting 0.2.4.
All seven changed paths match upstream exactly; all 64 downstream blobs/modes
and the complete downstream binary delta are preserved. Whitespace checks pass.
Native changed-port builds and clean bulk qualification remain unrun. Active
workspaces and published release pins retain their preceding selections.

The [latest October 22 refresh](../../verification/upstream-refresh-2026-10-22-late.json)
keeps sources current at `775e421dc38f`. Source PR #9's exact-head run now has
all four Linux cross-builds passing; both macOS cells remain queued, so source
integration is still pending. [Ports PR #16](https://github.com/jordanhubbard/daemonarchy-ports/pull/16)
is merged at `e132ac13a895`, importing another 27 upstream commits through
`4df6b05e0803` across 57 paths, including Keycloak security fixes and PowerDNS
Recursor updates. All 64 downstream blobs/modes and the complete downstream
binary delta are preserved; the imported delta exactly matches upstream.
Six whitespace warnings match the original upstream patch files. Native builds,
active workspace selections and published release inputs remain unchanged.

The [evening October 22 refresh](../../verification/upstream-refresh-2026-10-22-evening.json)
adds three source commits through `775e421dc38f` and 14 ports commits through
`ca96d11f77ad`. The owned source mirror matches upstream exactly. [Source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
now retains 98 upstream commits plus the existing mandoc/libz bootstrap repair
at `b051901b0ff1`. Fresh exact-head [cross-build run 39818544271](https://github.com/jordanhubbard/daemonarchy-src/actions/runs/39818544271)
is pending; the preceding head's four passing Linux cells and two queued macOS
cells do not qualify this new head. [Ports PR #15](https://github.com/jordanhubbard/daemonarchy-ports/pull/15)
is merged at `17bebe849ef2`, updating 586 upstream paths, including Unbound
security fixes and Chromium. All 64 downstream blobs and modes, the complete
downstream binary delta and the exact upstream import are preserved. Ports has
211 whitespace warnings identical to upstream; patch bytes remain unchanged.
Source whitespace checks pass. Native world/kernel, changed-port and clean bulk
qualification remain open. Active development workspace selections and published
release inputs are unchanged.

The [preceding October 22 refresh](../../verification/upstream-refresh-2026-10-22-followup.json)
adds one source commit through `c7523e8cfbd0` and 15 ports commits through
`9517a531083e`. The source mirror is current; [source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
now retains 95 upstream commits and the existing mandoc bootstrap dependency
repair at `4b64fb49d22e`. Exact-head [cross-build run 39802806112](https://github.com/jordanhubbard/daemonarchy-src/actions/runs/39802806112)
is pending, so source integration remains open. [Ports PR #14](https://github.com/jordanhubbard/daemonarchy-ports/pull/14)
is merged: 41 upstream paths changed, all 64 downstream blobs and modes and the
complete downstream delta are preserved. Both imports match their upstream
deltas exactly and pass whitespace checks. Ports has no hosted workflows;
native changed-port and clean bulk builds remain unrun. Active workspace and
published release selections are unchanged. The preceding checkpoint below
retains its historical revision and test scope.

The [October 22 upstream checkpoint](../../verification/upstream-refresh-2026-10-22.json)
records the latest conflict-free ports import: 21 further commits through
`38ef2e0cd3e6`, merged in [ports PR #13](https://github.com/jordanhubbard/daemonarchy-ports/pull/13)
at `bb2dac41b789`. All 64 downstream paths retain their blobs and modes, the
complete downstream delta is preserved, and the imported delta exactly matches
upstream. Fifteen whitespace warnings inside verbatim upstream patch files are
retained; no hosted workflows are configured for the ports repository. The
preceding six-commit import remains recorded separately. Source tracking is
current at `ad0f86694157`; [source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
retains 94 commits pending integration plus a scoped bootstrap repair at
`883295fb6aa`. The earlier exact-upstream run failed its ARM64 Ubuntu 24.04
`mandoc` link while zlib was still compiling. [Source issue #10](https://github.com/jordanhubbard/daemonarchy-src/issues/10)
records the missing graph edge. All four Linux cross-build cells now pass on the
repair in run `39776145660`; both macOS cells remain queued, so source integration
remains pending. Active workspace selections are unchanged. Native changed-port
tests, clean bulk builds, coherent final input admission and the remaining R12-18
requirements stay open.

The [ordinary network context checkpoint](../../verification/loader-network-context-development.json)
adds source `17872b0d6b4`: failed DHCP/RARP setup now refuses stale parameters
from another interface, and a new configuration without MTU removes the stale
published value. Both failures are reproduced before repair. The production
native sanitizer fixture passes, and a complete verified `983b4315ec01` source
baseline plus the pinned change builds the new EFI. Actual cross-NIC TFTP,
same-NIC revocation/restart and small/fragmented NFS with kernel loading pass.
Three independent kernel observations match boot IDs and NIC identities; the
NFS debug IP remains metadata only. All four owned guests shut down normally.
The controller passes 62 cases with four native-only skips; authority and all
five explicit FreeBSD locks pass. Source PR #7 is now merged; native SDK,
compiler admission, physical firmware, early-kernel transport and final release
qualification remain open.

The [native NetGDB recovery checkpoint](../../verification/netgdb-peer-close-development.json)
qualifies exact kernel `791ac20a21ad` from a clean native GENERIC build
(609.905 seconds; 610.475 supervised), with matching kernel/full/debug build IDs.
FreeBSD GDB 15.1 reads registers, actual panic memory, a panic backtrace and 104
threads. Two orderly detach sessions return to DDB, including a renewed complete
version-output check after retaining a harness truncation failure. A third client
exits without detach: captured FINISHED now reaches generic GDB termination,
restores mbuf zones and returns to DDB. Local registers and reset work after the
close; non-panic refusal and local continue also pass. Both owned VMs exit zero
before deadline and all disks are retained. [Source issue #12](https://github.com/jordanhubbard/daemonarchy-src/issues/12)
was implemented and natively qualified on PR #7, now merged into source `main`.
Physical NICs, Netdump, authenticated kernel sessions, continuous early-kernel
transport, compiler/SDK admission and release acceptance remain open.


The [native Netdump baseline](../../verification/netdump-native-baseline-development.json)
now passes on the same exact `791ac20a21ad` kernel with matching full symbols.
A pinned upstream `netdumpd` receiver builds natively in 0.93 seconds; the owned
VM's controlled panic sends a 165,371,904-byte minidump with valid header parity.
Native `kgdb` reads the full kernel version, panic pointer/string and backtrace,
and enumerates 100 threads. Independent reconstruction of all 116,076 data
messages from the packet capture reproduces the received core's SHA-256 exactly,
with no gaps or overlapping unique data. The receiver exits zero and both bounded
guests stop before deadline with all backing disks read-only. Initial CLI-option
and driver-text harness failures remain retained. This is a private-wire VM
baseline: physical NICs, authenticated kernel sessions, continuous early-kernel
activation, compiler/SDK admission and final release acceptance remain open.

The [debugnet pool-readiness repair](../../verification/debugnet-pool-readiness-development.json)
now reproduces an earlier-panic safety defect: the original allocator activation
replaces global mbuf pointers even when its reserved pools are absent. The candidate
returns `ENXIO` before changing ownership and propagates refusal without finishing
an inactive pool. All seven absent/partial combinations, retry and complete cycles
pass in sanitized controller and native FreeBSD function fixtures. The controller
suite passes 62 cases with four native-only skips; style checks and hosted controller
CI pass. [Source issue #14](https://github.com/jordanhubbard/daemonarchy-src/issues/14)
and [merged PR #15](https://github.com/jordanhubbard/daemonarchy-src/pull/15) retain this
repair. A fresh native checkout reached its 300-second bound; its remaining owned
Git child is stopped and all partial files/logs are retained. A clean, unused cold
canonical checkout then reaches exact `7a4b58c717bc` in 2.13 seconds after process,
cwd, mount/export and Git audits, preserving its old revision and index. Primary
refs/HEAD are unchanged. The full native kernel now builds in fresh objects with
four jobs and unchanged 2400-second supervision, within the 3 GiB write budget
and 40 GiB physical host reserve. Earlier bare-repository and checkout failures
remain retained. The [exact kernel and early guard checkpoint](../../verification/debugnet-early-kernel-development.json)
now passes its clean GENERIC build in 521.803 supervised seconds. All three
products share build ID `38821cf580ffed76cdffc9109ee84bd6f5f4d71a` and transfer
hashes reverify. A direct boot-time DDB call before driver initialization returns
`ENXIO` with ten inspected allocator/saved-state words unchanged; registers and
ordinary boot then pass, with independent UUID, kernel and NIC observations.
The guest shuts down normally before deadline. The same-guest completion of a
truncated serial continue request remains recorded. The [ready-kernel NetGDB renewal](../../verification/debugnet-ready-recovery-development.json)
passes two detach sessions and one abrupt peer closure, with three allocator
restorations and local DDB recovery. The [Netdump renewal](../../verification/debugnet-ready-netdump-development.json)
passes on the same exact kernel: native postmortem reads the panic and 100 threads,
and reconstruction of all 165,330,944 core bytes from the private-wire capture
matches the received dump hash. Both test pairs stop before their deadlines.
Continuous early-kernel networking, authentication, physical NIC and final
source/compiler/product admission remain open.

The [standalone NetGDB contribution patch](../contributions/netgdb-peer-close.md)
applies to current upstream and passes its style checker. It remains unsubmitted
pending human review and native qualification on that exact upstream base;
the downstream runtime also contains three guarded mbuf pullup calls absent
upstream. Preserve this distinction when contributing or refreshing source.

The [isolated native public SDK checkpoint](../../verification/native-sdk-isolated-cli-development.json)
now passes exact framework wheel `4ed7e5a1` in 575.845 supervised seconds, within
the unchanged 3,600-second authorized execution budget. The real public CLI
builds the original consumer, passes three tests, documentation and two withheld
acceptance cases, and admits a local-runtime receipt. All 28 retained records
reverify from current CAS bytes. The accepted app fails without the reviewed
loader context; both authorization refusals remain intact. The owned source
server exits zero, and six binding controls pass in this new prefix. All ten installed
context controls pass with zero skips; all 469 production modules resolve from
the installed prefix. This does not admit the source-built
compiler, actual FreeBSD source SDK, packages, product receipt, ISO or release.
The [Windows/descriptor composition](../../verification/composed-framework-qualification-development.json)
now passes the complete controller regression (2,206 selected, 2,135 passing,
71 declared skips) and exact installed Linux wheel qualification, including
changed-payload refusal. Its fresh FreeBSD prefix installs offline, initializes,
and passes six binding controls. Its [real public CLI renewal](../../verification/native-sdk-composed-cli-development.json)
now passes in 573.597 supervised seconds: three original tests and two independent
acceptance cases pass, the local-runtime receipt is admitted, all 28 retained
records reverify from current bytes, and the owned source server exits zero.
All ten installed context controls now pass in 625.485 supervised seconds,
with zero skips and 469 installed production modules verified. Native Windows passes preflight,
environment, compile, lint, OpenSpec and documentation checks, then its wheel
check refuses missing Git objects in the qualification partial clone before unit
testing. The failed run is retained. Fetching the complete Git object closure
reduces 4,142 missing objects to zero, and connectivity verification passes.
The renewed native gate then refuses newly reported critical/high DOMPurify
advisories before wheel or unit tests. [Framework issue #120](https://github.com/jordanhubbard/literate-ai/issues/120)
owns the compatible 3.4.17 transitive-lock update and native gate renewal; no audit
exception is added. Production Python source is unchanged.
The first complete host lifecycle refuses a generated frontend BigInt error
without a candidate receipt. Fresh complete regeneration with the same configured
model now passes 228 tests and independent acceptance in 1,595.584 seconds.
Supported promotion yields current parent receipt `0e2f897c8b6e`; the original
failure remains retained. The compatible DOMPurify 3.4.17 repair passes clean
controller audit and documentation checks without exceptions. The full native
Windows gate on patched composition `23d0b678` reached its unchanged
5400-second limit during wheel qualification. Its finite supervisor terminated
the process tree; the unit suite did not start. The failed workspace and wheel
remain retained for targeted profiling; no native Windows gate pass is claimed.
The [targeted import investigation](../../verification/framework-project-import-development.json)
now finds 39 optional URI parser constructions during ordinary project CLI startup.
The parent repair in [draft framework PR #122](https://github.com/jordanhubbard/literate-ai/pull/122)
defers MAC validation imports until its command is selected; strict schema rejection
still passes through the actual CLI. Two focused and seven CycloneDX cases pass;
repository lint, formatting, authority and declared framework verification pass.
A single unprofiled Windows baseline/deferred import pair takes 7.48/2.91 seconds
with installed bytes unchanged. Profile times include substantial overhead; neither
measurement proves complete wheel qualification. Exact candidate `8f1b7df6` is staged
for a fresh canonical Windows checkout with its original 5400-second gate bound;
Git hydration and connectivity now pass with zero missing objects, preflight passes,
and the live gate is creating its dedicated environment. The primary checkout and
failed preceding workspace remain preserved.
The [patched-wheel public CLI renewal](../../verification/native-sdk-postaudit-cli-development.json)
also passes on a fresh FreeBSD allocation with exact framework `23d0b678`:
536.095 supervised seconds, three original tests, two independent acceptance
cases and all 28 retained records reverified. Its 3600-second authorization limit
is unchanged. A separate tree-alias case now observes real hard-link inode equivalence and
exact symbolic-link text from its live producer. Its [public CLI tree lifecycle](../../verification/native-sdk-tree-public-cli-development.json)
now passes in 535.622 seconds: three original tests, two independent acceptance
cases, all 28 receipt records reverified and a clean owned-server exit. Its scope
is local-runtime; the completed run reports SDK admission false. All ten exact patched installed context controls also pass in 592.634 seconds,
with zero skips and 469 installed production modules verified. The separate
[real source-package C diagnostic](../../verification/source-compiler-relocation-development.json)
now preserves 28 symbolic aliases and nine hard links and compiles/runs after
retiring its initial compiler/sysroot path. Actual loader and linker-input
observations remain within the declared resources. Live source-producer/SDK
admission and complete per-unit package provenance remain open.

No compiler SDK, product receipt, ISO or release admission follows from these
partial checks.

The optional-import framework CI passes 2179 selected unit cases (2090 passes,
89 declared skips) and documentation checks, then correctly refuses the stale
lifecycle-driver pin. Reviewing the sole changed TCB import location through the
canonical command records `4ec3013bae99`; documentation authority passes and the
old receipt becomes stale. Exact framework `191887c0` then passes its complete
230-test configured host lifecycle with independent acceptance in 1664.006 seconds.
Its receipt is canonically promoted and committed in `bd76625f`; driver review and
framework verification pass. The final receipt commit has new
hosted CI is queued. The Windows gate remains bound to preceding `8f1b7df6`;
its result cannot qualify later project metadata.

The [native worker investigation](../../verification/native-sdk-worker-investigation-development.json)
now profiles the installed descriptor candidate for a deliberate 300-second
execution window. File closes consume 134.537 self seconds and stat calls
109.699 seconds. A bounded syscall trace sees some closes take up to 249 ms;
read-only kernel samples identify the vnode batch/mutex path. A root-owned
periodic security scan is concurrently traversing the worker filesystems; it is
left running and kernel settings are unchanged. The same 1,235 current wheel
members yield identical identities in fresh observations: 7.7–8.4 seconds on the
primary role and 0.18–0.20 seconds in a disposable aligned FreeBSD VM. The
kernels, filesystems and load differ; this is diagnostic evidence of a worker
bottleneck, not a controlled speedup attribution. The isolated offline install
and project initialization pass. Its unchanged-budget canonical SDK command
was live at that checkpoint and has now passed as recorded above. The ten installed
context controls have now passed as recorded above.
Windows/descriptor composition is isolated for fresh full regression and later
exact-wheel/lifecycle renewal. The missing product receipt and release gates
remain open.

The [descriptor-read checkpoint](../../verification/native-sdk-descriptor-read-development.json)
records framework code `4ed7e5a1`, published with qualification at `9b834cde`.
Its uninterrupted regression passes 2,132 cases with 70 declared skips; the exact
clean Linux wheel passes. Six binding controls pass from the installed FreeBSD
prefix, including open-boundary symlink refusal. The complete configured host
lifecycle passes 228 tests and independent acceptance; its receipt is promoted
through the supported command and verifies current. The real installed FreeBSD
SDK replay timed out at its unchanged 3,600-second command budget
(4,103.472 seconds supervised total). The owned source server exited zero;
no native SDK admission was earned. Profile the installed descriptor candidate
before another canonical replay.
This does not admit the actual compiler/sysroot or Daemonarchy lifecycle. A new
passing public replay, installed context controls and Windows composition are required before landing
the parent contribution. The preceding checkpoint retains its older artifact and
233-test receipt scope.

The [observer performance checkpoint](../../verification/native-sdk-observation-performance-development.json)
records the exact `760bfa09` wheel, 2,131 controller passes with 70 declared
skips, clean Linux wheel qualification and a complete 233-case configured host
lifecycle with a current framework receipt. The subsequent installed FreeBSD
canonical public SDK build still times out at the unchanged 3,600-second
execution budget (4,162.132 seconds total), despite passing its preparation and
authorization refusal controls. Its owned source server exits successfully.
Canonical native admission remains unearned; profile actual authorized execution
before claiming the observer optimization resolves that release blocker.

### [ ] COMP-001 — Model complete FreeBSD source and ports trees as Components

- **Framework issues:** [#74](https://github.com/jordanhubbard/literate-ai/issues/74), [#93](https://github.com/jordanhubbard/literate-ai/issues/93), [#234](https://github.com/jordanhubbard/literate-ai/issues/234), [#235](https://github.com/jordanhubbard/literate-ai/issues/235): complete native trees as Component catalogs, internal aliases through SDK admission, catalog and pinned-input ceilings at src and ports scale, and per-unit link-aware packages.
- **Detailed plan:** [Complete source/ports Component coverage](freebsd-components.md)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** source and ports Component inventories; framework retained native lifecycle
- **Direction:** Represent all of /usr/src and all of /usr/ports as Literate AI Components, not opaque external trees.
- **Conclusion:** Require complete pinned tree ownership, native build-unit and port-origin contracts, target/options variants, dependency composition and honest per-component evidence while preserving upstream implementation authority.
- **Depends on:** SRC-001, ADOPT-002
- **1.4.1 audit (2026-10-30):** partly (4 of 11), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#comp-001).
- **Implementation:**
  - [x] Record complete-tree coverage, component granularity, variant and dependency requirements in G8 and the release Component contract; file framework issue #74.
  - [x] Retain pinned-tree diagnostic inventories and nine portable discovery checks; [producer/result identities](../../verification/native-tree-discovery.json) record candidate ownership separately from canonical admission.
  - [x] Observe the native `bin/ls` directory closure with explicit amd64/host contexts, shared Makefile inputs and cycle/failure refusal; [scope and identities](../../verification/native-dirdeps-observation.json) retain its diagnostic limits. The first full sweep exposed unqualified extra-directory/context parsing errors. The corrected collector preserves those paths and returned query output; eleven portable checks and a native two-seed probe pass their observation/refusal expectations. Re-observe full coverage and reconcile stale declarations with actual build actions before canonical binding. Full native catalog/action resolution remains open.
  - [x] Author and lock the first original header/parser/utility contracts in the source fork, apply reviewed in-place original authority and bind the installed Standard lifecycle. [Current checkpoint](../../verification/original-source-authority.json) keeps three registered/locked units separate from zero admitted units and zero qualified per-unit packages. Explicit FreeBSD/pkg Flavors resolve; the HP's isolated development CLI validates `/usr/src`. Compiler/runtime admission, complete ownership, execution and system framework renewal remain open.
  - [ ] Admit every source/build/support input and ports origin through canonical Component catalogs and locks; reject missing or ambiguous ownership.
  - [ ] Connect native actions and conditional dependencies to retained execution, receipts and the exact release closure.
  - [ ] Qualify the [first native source composition proof](freebsd-components.md#first-native-source-composition-proof): compile original application/library source with admitted compiler resources, headers and sysroot; run original tests and independent cases; produce per-unit pkg products; observe actual invalidation and relocated VM installation/recovery. Exported precompiled-helper and package-format fixtures retain their narrower custody/integration scope.
  - [ ] Acquire the [observed bootstrap compiler closure](freebsd-components.md#bootstrap-compiler-closure), including native linker-script references, with explicit seed provenance and input budgets; prove relocated sysroot resolution before treating it as an admitted compiler SDK. The retained read-only inventory is diagnostic evidence only.
  - [ ] Qualify internal alias provenance through the canonical native SDK producer, materialization and consumer owners; framework [issue #93](https://github.com/jordanhubbard/literate-ai/issues/93) tracks the current regular-file-only SDK boundary separately from retained input custody.
- **Evidence:**
  - [ ] Full selected trees have zero unowned inputs, all origins are represented, and catalogued/admitted/built/accepted states remain distinct.
  - [ ] Changed source, options, dependencies, toolchain or artifact invalidates the applicable receipts; exact native release closure passes installed framework and runtime qualification.

### [ ] PERF-001 — Execute native Components and substantially accelerate ISO builds

- **Detailed plan:** [Native Component execution and build performance](build-performance.md)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release build graph, native Component lifecycle and build-system Flavors
- **Direction:** After establishing the source/ports graph, use LitAI to execute literal Components and substantially improve FreeBSD ISO build and packaging time; replacing make with Bazel, Buck2 or another suitable system is authorized.
- **Conclusion:** Measure the current native baseline, establish complete package/provenance/dependency coverage, and choose execution, caching, incremental and packaging changes from evidence. Preserve exact output correctness and native acceptance; a wrapper or renamed executor is insufficient.
- **Depends on:** COMP-001
- **1.4.1 audit (2026-10-30):** partly: a retained baseline of the real 1.4.1 build now exists (verification/build-baselines/); the rest proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#perf-001).
- **Implementation:**
  - [ ] Capture baseline phase, action, packaging and end-to-end timings with exact inputs and resource limits.
  - [ ] Admit source/ports graph units as canonical executable Components with versioned pkg products and full provenance/dependency information.
  - [ ] Compare and implement supported native or alternative build execution, caching, parallelism and packaging strategies.
  - [ ] Demonstrate materially faster clean, unchanged and changed-component ISO workflows without missing rebuilds or weakening acceptance.
- **Evidence:**
  - [ ] Same-target baseline/optimized measurements retain source, configuration, toolchain, cache/resource state, action counts, output hashes and test results.
  - [ ] Native Component invalidation, per-unit pkg provenance, complete dependency closure, packaging, ISO installation and rollback remain correct.

### [ ] PERF-002 — Coordinate all Daemonarchy repositories through Literate AI workers in 1.4.0

- **Framework issues:** [#4](https://github.com/jordanhubbard/literate-ai/issues/4), [#5](https://github.com/jordanhubbard/literate-ai/issues/5), [#235](https://github.com/jordanhubbard/literate-ai/issues/235), [#236](https://github.com/jordanhubbard/literate-ai/issues/236), [#67](https://github.com/jordanhubbard/literate-ai/issues/67): production DAG dispatch and shared LAN caches, remote native package construction, tree-aware worker transport and the FreeBSD cache keying that two physical workers need.
- **GitHub issue:** [#39](https://github.com/jordanhubbard/daemonarchy/issues/39); [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from the 1.4.0 milestone on 2026-11-04).
- **Detailed plan:** [1.4.0 cross-repository build and release graph](release-1.4.0.md).
- **Priority:** P1 for 1.4.0; outside the 1.3.1 release and 1.3.2 MSI acceptance paths.
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** LitAI native lifecycle, owned source/ports/desktop/compatibility forks and product release integration.
- **Direction:** Select exact commits across all owned release-input repositories, resolve their complete native build/test/package/release dependency graph, and schedule ready actions across multiple physical machines with LitAI's parallel workers and a shared verified artifact cache. Treat ports and packages as build artifacts; evaluate Bazel incremental builds, remote cache/execution and other suitable tools. FreeBSD make and Poudriere are optional executors.
- **Fork authority:** The owned FreeBSD source and ports forks are in scope for any 1.4 build, ports, package, ABI or cache integration changes needed to deliver this flow. Keep their native contracts and reviewable FreeBSD CURRENT refreshes; land changes in each fork's main before the release selection is locked.
- **Conclusion:** LitAI must coordinate cross-release reuse of unchanged builds, binaries, packages and release inputs; fine-grained input custody and invalidation; resource-bounded distributed concurrency; test receipts, package provenance and exact release publication. A single opaque wrapper around the legacy build and distribution pipeline does not meet this item.
- **Depends on:** ADOPT-002, COMP-001, DEV-001, PERF-001.
- **1.4.1 audit (2026-10-30):** not started, blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#perf-002).
- **Implementation:**
  - [ ] Bind product, source, ports, desktop and FreeBSD compatibility fork revisions, plus any selected owned Omarchy input, in one reviewed release plan with upstream ancestry and target/options/toolchain identities.
  - [ ] Implement authoritative dependency, package, ABI and cache metadata at the source and ports producers where needed; qualify and merge the fork changes, rather than inferring a complete graph from an outer wrapper alone.
  - [ ] Admit complete relevant Component/action ownership and conditional dependencies. Key cached outputs by source subtrees and shared inputs, port metadata, generated inputs, toolchain/sysroot, relevant target ABI, build-time dependency contents, runtime ABI/version constraints, command and environment; retain exact OSVERSION and package versions as provenance, and repair missing graph edges before admitting a cache hit.
  - [ ] Separate actual build-time inputs from runtime-only dependencies. For a changed OSVERSION or runtime package, qualify reuse of unchanged userland payloads against the selected ABI, version constraints, package scripts and native application behavior; retain the exact payload digest and new receipt. Rebuild changed headers, static inputs, kernel modules or incompatible/uncertain cases. Exercise the 1.1.1-to-1.3.1 Chromium/CEF case.
  - [ ] Execute and cache native source, tests, binaries, ports packages, feeds, boot products and ISO inputs through LitAI workers on multiple physical machines. Share verified immutable artifacts, avoid duplicate actions and race-free package database or protected signer access. Select Bazel, remote cache/execution or another incremental executor by equivalent native correctness and measured speed.
  - [ ] Compare clean, unchanged and changed-input single-machine and distributed workflows against the 1.3.1 baseline, qualify native/VM/physical results on exact assets, and publish a verified 1.4.0 release from the selected plan.
- **Evidence:**
  - [ ] Per-repository locks, zero unowned selected inputs, complete dependency and package closures, correct invalidation and verified cross-release reuse are retained. Unchanged action keys cause no recompilation; missing edges refuse reuse.
  - [ ] Compatible base/runtime-dependency version changes requalify and reuse unchanged userland payloads without recompilation; incompatible ABI, changed build inputs or failing native tests rebuild the correct closure.
  - [ ] The 1.3.1 Chromium/CEF regression is eliminated in an admitted 1.4 run: unchanged release inputs compile no packages, compatible base/runtime version changes requalify and reuse both browser payloads, and changed build inputs or incompatible ABI rebuild only the affected closure. On equivalent build/package/sign/ISO gates and worker pool, finish a compatible update at least 4x faster and an unchanged rerun at least 10x faster than a clean rebuild. Record wall-clock time, cache bytes and every decision; duplicate full builds on additional machines do not satisfy this item.
  - [ ] At least two physical machines run independent native actions concurrently from one plan and shared verified cache within recorded resource budgets; duplicate-key, failure, retry and serialization controls pass.
  - [ ] Measured full release creation and unchanged repeat are materially faster without omitted tests or packages, and the tagged ISO, signed feeds, receipts and scoped hardware evidence agree on exact bytes.

### [ ] DEV-001 — Provide an operator-ready native Component development system

- **Disposable worker implementation:** The versioned QEMU supervisor owns its
  child and finite lifetime and exposes only fresh, context-bound read-only
  inspections through a private socket. Its FreeBSD root relay keeps QMP on the
  controller. Twelve controller checks pass. The separate
  [native checkpoint](../../verification/native-qemu-worker-development.json)
  boots the actual FreeBSD guest, verifies three fresh root-relay inspections
  and refuses replay, wrong-plan and control-field requests. It uses an operator
  fixture context. A subsequent supervisor interruption cleanly powers off the
  guest, syncs buffers, records QEMU exit zero and removes the inspection socket;
  both owned processes are confirmed gone. Native automatic expiry and installed
  lifecycle qualification remain required. See the
  [worker runbook](../native-qemu-worker.md).

- **Preceding candidate renewal:** Framework `587ad3f1` passes a fresh Python 3.11 full
  regression and its exact committed installed-wheel gate. The isolated native
  FreeBSD installation verifies all 37 distributions, the 1,212-member framework
  identity, unchanged Standard policy, Ed25519, SQLite and the numeric secondary
  account. The [checkpoint](../../verification/native-development-cli-587ad3f1.json)
  preserves the refused manifest-less invocation and successful explicit-manifest
  retry. Hosted CI, installed original-source lifecycle, SDK admission and physical
  workspace cut-over remain open.

- **Source SDK baseline:** A separate owned KVM FreeBSD guest now runs the pinned
  native make build as an unprivileged account with four jobs, eight guest CPUs,
  16 GiB RAM and a 160 GiB disk. `buildworld` completes with exit 0 in 7,930.977
  seconds, with its retained log hash independently checked and the pinned source
  worktree still clean. Kernel compilation then passes in 600.195 seconds,
  package generation in 352.074 seconds and release object preparation in 0.471
  seconds. Installer-set staging then passes in 469.502 seconds. The complete
  producer exits zero in 9,357.606 seconds and records 537 artifacts; an independent
  unprivileged verification rechecks every artifact, phase log and installer
  manifest reference. A separate streaming archive audit matches all 114,710
  tracked members and 138 symlinks against exact Git blob identities, executable
  modes and root ownership, without extracting the archive. Package payload
  acceptance, SDK admission, ISO creation, boot testing and performance qualification remain
  open. The installed source lifecycle attempt separately exposed disabled
  UFS ACL support; the verified mount correction and retry retain the failed
  attempt. [Checkpoint](../../verification/native-sdk-build-development.json).

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release Component, source and ports forks, native framework lifecycle
- **Direction:** Make the complete source and ports Component build, test, package, ISO creation and installation system available on the operator development workstation at /usr/src and /usr/ports, managed by Literate AI.
- **Conclusion:** Preserve the running desktop and existing data; deploy editable fork checkouts and the qualified framework, then prove unchanged and changed-input incremental builds, tests, package provenance, ISO creation and installation against exact native inputs. Checkout availability alone does not complete this work.
- **Depends on:** COMP-001, PERF-001
- **1.4.1 audit (2026-10-30):** partly (5 of 12), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#dev-001).
- **Parallel migration:** [Workspace and executor comparison](native-workspace.md).
  The operator prioritizes a common `litai-dev` interface and substantial elapsed
  time reduction over preserving old build interfaces. Establish an independent
  `/usr/daemonarchy` hierarchy and wrap selected native make targets first;
  choose Bazel or another executor using equivalent native measurements.
  **Next action in progress:** deploy the reviewed ports metadata from
  [ports PR #7](https://github.com/jordanhubbard/daemonarchy-ports/pull/7) through
  a new exact workspace selection, then connect source/ports retained build
  profiles to the installed common CLI;
  qualify real target execution before selecting the cut-over.
- **Source prototype:** [Five-owner retained profile](../../verification/native-source-profile.json)
  at source commit `0d7583758a2f9eadc83fd5077ec2957522cbc9ab` passes both source CI
  runs. Installed native execution has produced selected compiled products;
  terminal run evidence, original privileged tests, independent acceptance and
  per-unit packages remain open. Preserve the running build-worker overlay and
  the operator's preceding preview selection. Framework #84 owns the separately
  measured strict-SBOM overhead; its repair needs full and installed/native renewal.
- **Subsequent build-worker preview:** framework `ca604c00` passes the complete
  local regression (1,855 passed, 42 skipped) and seven installed native SBOM
  checks. The [preview record](../../verification/native-development-preview-ca604c00.json)
  binds its canonical wheel, reviewed source rebind and corrected native profile.
  All 62 source-controller checks pass on FreeBSD. The source lifecycle is
  finished with captured CLI exit 2 after 2,037.584 seconds. Compilation and
  documentation have empty stderr; original tests report 23 passes and one
  root-required skip. The lifecycle correctly refuses the unauthorized skip;
  independent acceptance, source/ports package admission and cut-over remain
  open. Framework #85 owns scoped secondary-test-user access.
- **Qualified controller renewal:** framework `d6070ba5` passes the full
  regression (1,865 passed, 42 skipped) and installed-wheel qualification. Its
  [renewal record](../../verification/native-development-preview-d6070ba5.json)
  binds the verified controller dependency wheelhouse and reviewed source
  rebind. Native dependency production completed with exit 0 in 991.19 seconds;
  the verified 37-distribution closure bootstraps on the native worker and the
  disposable guest. Installed native checks report 29 passes, one optional
  source-corpus skip and no failures. Three warm input verifications have a
  median of 9.227105 seconds versus 19.794351 seconds for the baseline; this
  is not a whole-build comparison. The guest also verifies installed module
  bytes and real Ed25519 signing. Seven isolated
  native ACL checks cover selected reads, denied unrelated/new-file access,
  denied writes, revocation and exact original ACL restoration. This backend
  probe does not implement framework grants or complete original acceptance.
  A subsequent [original-suite guest probe](../../verification/original-native-suite-guest-probe.json)
  passes all 24 reviewed cases with no skips, including privileged deallocation
  and both unprivileged cases. It transfers the retained native products and
  uses guest base tools. The failed first probe exposed default-deny inheritance
  inside writable fixtures; the second scopes writable inheritance to that
  subtree and restores all pre-existing ACLs exactly. This remains a manual
  capability probe, not installed framework grants or lifecycle admission.
- **Installed candidate renewal:** Framework `6e370033` passes the complete
  controller regression (1,912 passes, 86 skips), exact clean-commit wheel gate
  and isolated native installation with 37 verified distributions. Native module
  bytes, Standard policy, signing and SQLite match. All 24 original source cases
  pass with no skips, including both previously denied launchers. All 11
  independent acceptance observations match their declared exits and exact stream
  hashes, including the expected invalid-input failure. Cleanup succeeds, the
  prefix ACL is root-only again and no nullfs mounts remain. The retained
  local-runtime receipt is admitted and all 34 records verify. This is not a
  canonical Standard lifecycle receipt, SDK, pkg or release qualification. The
  [checkpoint](../../verification/native-development-cli-6e370033.json) preserves
  that boundary. No physical workstation selection changes.
- **Installed prefix access gap:** The preceding `587ad3f1` framework run compiles
  the reviewed source and builds its documentation, then passes 22 of 24 original
  cases. Two unprivileged launchers fail before their test bodies because the
  allocation prefix remains private mode 0700. Mount cleanup succeeds; independent
  acceptance and admission are not reached. The scoped upstream repair passes
  16 native source-level checks, including integrated receipt handling with a
  protocol-peer allocation. The renewed installed candidate now reports all 24
  original cases and all 11 independent checks passed, with successful cleanup
  and retained local-runtime admission. Canonical SDK and package admission remain open.
  [Development evidence](../../verification/native-prefix-search-development.json)
  preserves the failed command identities and distinguishes the repair probe
  from actual installed qualification.
- **Secondary access development:** [Framework PR #87](https://github.com/jordanhubbard/literate-ai/pull/87)
  now contains the numeric identity and descriptor ACL backend; full local
  regression passes (1,879 passed, 51 skipped). A live allocation-bound source
  prototype passes all 24 original cases and restores permissions and account
  state. The captured SDK has 352 directories and 28 links, so a separate
  read-only-view capability probe now supplies the selected integration direction.
  Its kernel flags, rejected writes, alias reads and cleanup pass. With the
  complete byte-verified SDK mounted readonly, all 24 original cases also pass
  with no skips, using two permission resources and two readonly/nosuid mounts.
  Original compiled programs/body, accounts and cleanup remain verified. The
  launcher is probe-generated; reviewed root/unprivileged dependency observations,
  installed lifecycle integration and receipt/package admission remain open.
  [Development evidence](../../verification/native-secondary-access-development.json)
  separates published backend code from the private source probes.
  The later local framework checkpoint `d3b8c278` passes eleven native source-level
  checks without skips in 797.989 seconds, including local orchestration,
  secondary-account access, independent acceptance, cleanup-bound admission and
  payload use after run retirement. That lifecycle fixture uses a protocol-peer
  inspector. A separate allocation-owner probe now uses fresh process and QMP
  observations of the actual supervised guest, verifies two inspections of the
  same instance and refuses insufficient lifetime with permanent revocation.
  Neither result qualifies an installed distribution or reusable provisioner.
  Source checkpoint `dcac180c844` prepares the original suite for reviewed runtime
  and product views and explicit unprivileged-user selection; 62 controller checks
  pass with four native-only skips. Its selected native profile is not yet run.
- **Historical framework evidence:** [69 native retained-project checks pass](../../verification/native-retained-acceptance.json) at checkpoint `567e0f8a4092`. Its full regression, installed-wheel qualification and public runtime/receipt integration were pending at that checkpoint. The newer runtime and source-level results above retain their separate scopes; complete native wheel-smoke and product lifecycle qualification remain open.
- **Implementation:**
  - [x] Prepare conventional editable source and ports checkouts, framework tooling and a documented operator entry point. [Native checkpoint](../../verification/operator-development.json): `/usr/src` is current at the reviewed source-fork commit, and isolated `litai-dev` validates it with the exact bound framework wheel. The stable CLI remains installed; complete lifecycle remains open.
  - [x] Deploy independent source/ports checkouts, control, objects, staging,
    packages, cache and evidence below `/usr/daemonarchy`. The
    [workspace checkpoint](../../verification/native-workspace.json) verifies the
    same exact selection on both native roles and separate ZFS storage outside
    boot environments; all eight workspace checks pass on each FreeBSD host.
  - [ ] Qualify regular upstream imports without wrapper edits throughout upstream
    source directories. The independent-Git fixture passes fetch/pin preservation;
    full native refresh and selection/cut-over acceptance remain open.
  - [x] Probe actual make targets for the original parser/utility and the LZ4 port
    in isolated outputs. The PIE library variant links correctly; default upstream
    port checks and native pkg creation pass. Preserve the first link failure.
    The original 24-case source ATF inventory now records 23 passes and one
    root-required skip; privileged and independent acceptance remain open.
    These direct-make diagnostics are not installed LitAI target qualification.
  - [x] Install the exact candidate wheel on both native roles and validate
    both reviewed projects and all five native locks in separate review checkouts.
    The [candidate checkpoint](../../verification/native-development-cli.json)
    records dependency/import smoke checks, preserved active selection and
    missing receipts. This qualifies metadata availability, not target execution.
  - [ ] Expose selected source and ports targets through the same installed
    `litai-dev` build/test/package interface; retain native make as the first
    execution bridge and compare candidate action executors honestly.
  - [ ] Designate and exercise cut-over with equivalent output/acceptance,
    clean/warm/change timings and rollback to the preceding workspace selection.
  - [ ] Admit native source and ports units, dependencies and versioned packages into the installed Literate AI lifecycle.
  - [ ] Run clean, unchanged and changed-input build/test/package/ISO workflows with isolated outputs and demonstrate installation and recovery.
- **Evidence:**
  - [x] Native checkout identities and cleanliness, installed CLI and discoverable commands are verified on the operator workstation.
  - [ ] Complete Component ownership and dependency closure, exact provenance, correct incremental invalidation, actual tests and package outputs pass.
  - [ ] Measured ISO creation and actual installation/recovery evidence match the exact source and ports selections.

### [x] TESTISO-001 — Prepare the 1.2 hardware test ISO before physical qualification

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** release assembly and source/ports integration
- **Direction:** Produce an isolated exact-input test ISO carrying the reviewed fixes before asking the operator to run hardware qualification.
- **Conclusion:** Prepare and qualify assembly independently of final release publication; physical acceptance is downstream of the test artifact.
- **Depends on:** DEBUG-001
- **1.4.1 audit (2026-10-30):** done with evidence (both boxes); closed by the audit. [Detail](release-1.4.1-audit.md#testiso-001).
- **Loader selection:** [Exact live-only EFI/Lua selection](../../verification/test-loader-selection.json)
  is prepared and hash-checked against committed source and native development
  evidence. Eight controller/native staging and selection controls pass, including
  hardlinked jail preservation and signed-payload conflict refusal. Native exact
  bundle preparation passes. Native assembly now produced `daemonarchy-1.2-test1-amd64.iso`
  (SHA256 `146d0a7127472f1d2e8c05cedc2d54e6c91c1aa0988c5cc8506b03d12fbc7aaa`).
  Actual EFI boot payload, installer sets, live kernel, embedded packages and full
  live-runtime audit pass. Disposable UEFI install/reboot qualification passed,
  including exact installed ABI/kernel and all three stock loader copies. The
  live-shutdown WITNESS lock-order warning remains an explicit known observation.
  [Artifact record](../../verification/test-iso-1.2-test1.json) binds these results.
  This explicitly requested preview uses retained original-source assembly;
  canonical native lifecycle admission and final release qualification remain open.
- **Implementation:**
  - [x] Allocate a private per-run ISO staging directory; preserve preceding artifacts; bind exact loader, kernel/world sets, jail, ports, modules and checkout selections; coordinate native dispatch with active worker ownership.
- **Evidence:**
  - [x] Retain staging isolation/refusal controls, input identities, native assembly results and ISO hash; announce readiness only after a real test artifact exists. Keep hardware and final 1.2 release obligations open.

Patched composition `23d0b678` is undergoing exact Linux wheel renewal while its
native Windows gate continues. Completed SDK/PTY guest work is retired by normal
shutdown before the original deadline; QEMU exits zero and the original disks,
prefixes and raw evidence remain retained. Wheel and subsequent native guest
renewal are serialized to preserve the 40 GiB backing-volume reserve; no cache or
evidence deletion is performed. This is resource scheduling, not a gate waiver.

The [iflib debugnet ownership correction](../../verification/iflib-debugnet-ownership-development.json)
addresses another prerequisite found during the resumable-debugger audit.
Production START changes receive allocator pointers and batching, but END leaves
them changed; the multi-list loop also repeats list zero. The original callback
fails three sanitizer controls on macOS and FreeBSD. The candidate passes exact
pointer/batching restoration across repeated sessions and every receive list.
Exact kernel/recovery renewal, ring-buffer provenance and non-panic resume remain
open; no panic-only guard is removed. Source issue #16 owns this correction.
The exact `4f46a741fb2` candidate kernel passes its clean GENERIC build in
526.747 supervised seconds with four jobs and unchanged 2400-second supervision.
All three products share build ID `0a71d6f0677d45edf987fbd288d58febd07a949a`;
build evidence and transfers reverify by hash. A new bounded private-wire pair
has handed off through the loader. Before/during/after live allocator inspection
and ordinary recovery renewal remain required.

The optional-import Windows full gate on preceding `8f1b7df6` is now terminal:
it times out in wheel qualification after 5400.328 seconds, before unit tests.
Its supervisor terminates the owned process tree and preserves all temporary
evidence. Earlier compile, lint and documentation checks passed. This is a failed
qualification, not a later-metadata or release result; inspect retained wheel
stages before another complete attempt without widening the bound.

The [live iflib recovery check](../../verification/iflib-debugnet-live-recovery-development.json)
now passes three native sessions on the exact repaired kernel: two detachments
and one abrupt client exit. Before/during/after memory reads prove allocator
restoration, cleared saved/active state and the original batching setting;
registers and reset work after peer closure. Native GDB sees 104 threads. Both
owned VMs stop normally within their original bounds. Real-NIC coverage is one
2048-byte receive list; Netdump renewal and non-panic resume remain unqualified.

The [iflib-kernel Netdump renewal](../../verification/iflib-debugnet-netdump-development.json)
passes with native panic/version/backtrace and 104-thread inspection. Independent
reconstruction from 116,400 captured data messages covers all 165,834,752 bytes
without gaps or overlap and matches the received core hash. Both bounded VMs
stop cleanly. The new ESP omits unselected modules/firmware and shares immutable
product files by verified read-only inode; retained cases are preserved. This
completes the scoped VM recovery renewal, while buffer provenance, non-panic
resume, authentication, physical NIC and final lifecycle admission stay open.

The [preserved Windows fixture diagnostic](../../verification/framework-windows-validation-diagnostic.json)
separates an 11.172-second stale-review refusal from successful initialized-project
validation in 9.187 seconds (6.206 seconds inside the operation). Manifests and
installed module bytes stay unchanged. These single ordered observations do not
identify the full gate bottleneck or qualify its wheel. Next: retain per-operation
wheel-smoke timings and investigate the expensive native stages.

The [Windows wheel timing follow-up](../../verification/framework-windows-wheel-timing-development.json)
is implemented in [framework PR #124](https://github.com/jordanhubbard/literate-ai/pull/124):
each native gate attempt selects a unique report, and completed spans replace
atomically. Partial-write integrity fails against the original writer and passes
on macOS and real Windows. Eight focused tests and driver review pass. Exact
`46c14963` now runs complete configured host lifecycle renewal under its existing
3600-second bound. Its receipt is not promoted, and final full native qualification
remains open; report files do not establish a passing gate.

### [ ] HW-002 — Diagnose MacBook installer interruption and qualify storage recovery

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** installer and diagnostics Components with native FreeBSD storage
- **Direction:** Resolve the reproduced Apple ANS2 fatal storage event before MacBook hardware acceptance for the next release.
- **Conclusion:** Package registration and progress do not establish completion; preserve the interrupted target and controller evidence, then qualify a storage correction and complete native installation and desktop acceptance.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: the fix is in the 1.4.0 and 1.4.1 sources; closes with the fresh MacBook install's integrity record. [Detail](release-1.4.1-audit.md#hw-002).
- **Implementation:**
  - [x] Reproduce and isolate the ANS2 fatal I/O and implement a tested correction. The fault is the driver releasing command IDs before the CQ head doorbell acknowledges their completions; see daemonarchy-src PR 34 and docs/testing-macbookpro16-1-nvme-20261026.md.
  - [ ] Select the correction into the source integration branch, then repeat fresh-image installation, package integrity and hardware checks with a release kernel that contains it.
- **Evidence:**
  - [ ] 2026-10-22 physical reproduction, exact cached package recovery under four trackers, and full integrity after a forced power-off are recorded in docs/testing-macbookpro16-1-installer-20261022.md. Instrumented Navi14 tests isolate a graphics-queue initialization boundary. A 2026-10-23 FreeBSD-current review produced an isolated native-compiling NVMe candidate with upstream reset recovery, but it is not selected or hardware qualified. Storage cause, false-success explanation and complete hardware acceptance remain open.
  - [x] 2026-10-26: the ANS2 fatal status (CSTS.CFS) reproduces in seconds with raw random writes at queue depth 4 or more, on both the 1.1.1 and 1.3.1 kernels, so it is not a 1.3.1 regression. Acknowledging each completion through the CQ head doorbell before its command ID can be reused, and never repeating an unchanged doorbell write, passed 2.4M QD-8 and 4.8M QD-48 random writes, the original 3-round stress, and 5 rounds over all 1,906 cached packages, with no recovery events. The machine now boots that kernel by default. Recorded in docs/testing-macbookpro16-1-nvme-20261026.md; fresh-image installation and the false-success explanation remain open.

### [ ] HW-003 — Acquire and install required laptop firmware

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** installer and compatibility Components with native FreeBSD driver integration
- **Direction:** Support laptops that need device-specific firmware during installation, including a MacBook whose macOS installation was wiped.
- **Conclusion:** Firmware acquisition is part of installer completion when a selected built-in device requires it; a network panel cannot compensate for an unattached driver or absent firmware.
- **Depends on:** HW-001
- **1.4.1 audit (2026-10-30):** partly, blocked on hardware; the fresh MacBook install and the offline path are the evidence. [Detail](release-1.4.1-audit.md#hw-003).
- **Implementation:**
  - [ ] Identify required firmware and board configuration from the actual PCI/device and driver identity; select an online source with verifiable provenance or operator-supplied local media, including an Apple recovery-image path for BCM4364 without installed macOS.
  - [ ] Verify integrity and model match before copying into the target, retain source and digest evidence without private data, and make acquisition retryable without repeating disk partitioning or package installation.
  - [ ] Install firmware in the driver's expected target path, enable its loading at boot, and check actual device attachment, scan, association, traffic and reconnect after reboot; report a clear incomplete-device result when the driver or firmware is unavailable.
- **Evidence:**
  - [ ] Fresh physical MacBook installation proves acquisition and rebooted BCM4364 operation; offline-media and failure/retry cases pass. A private diagnostic module attaches BCM4364/4 to net80211 and returns access points on repeated physical scans using B3 firmware, `bali-HRPN-u` board data, the Apple seed footer, CLM and TxCap blobs. Earlier physical WPA2 association, DHCP and gateway traffic passed on the installed system, but the 2026-10-23 installer session lost data traffic while the driver ignored a firmware link-down event and continued reporting association. An experimental link-loss change did not pass DHCP testing and was rolled back; see docs/testing-macbookpro16-1-wifi-preview-20261022.md. Fresh-image loading, stable reconnect after reboot, maintainable driver integration and installer firmware acquisition remain open. Manually staged files do not qualify redistribution.
  - [ ] Offline acquisition candidate, controller-tested only: the MacBook firmware step reads the internal APFS disk (never mounted or written) or a second FAT/UFS stick mounted read-only, ahead of the Ethernet download. Both use the same file pins and provenance, and Apple files stay off the public ISO. Physical proof of 7-Zip APFS reads from the FreeBSD disk device and of the stick search is still required; see docs/application-note-macbookpro16-1.md.
  - [ ] An isolated signed-handoff candidate now offers Apple recovery download or local-image import in the MacBook installer menu, verifies the private stage before disk writes, records provenance in the target, and binds the four board-file hashes to both signed boot and runtime inventories. FreeBSD's existing veriexec hook allows an ordinary read of a mismatched registered file; the candidate policy patch denies that read. The pinned native policy kernel and both EFI loaders built with disposable credentials. A separate OVMF Secure Boot guest booted the patched policy kernel and reported `EAUTH` for a tampered registered firmware file; identities and limits are in docs/testing-macbookpro16-1-firmware-handoff-20261023.md. Physical firmware acquisition, stable Wi-Fi traffic, rebooted driver attachment and physical enforcement are still required. This candidate is not release qualification.

  - [ ] On October 23, a kernel-matched diagnostic module on the installed MacBook completed WPA, DHCP, 60 gateway probes and 27 access-point entries; a Wi-Fi-only route returned eight Internet probes after releasing a stale wired address. Roaming briefly dropped carrier and recovered. The installer candidate now clears a disconnected wired lease before selecting the wireless gateway; its targeted test passes on Linux and native FreeBSD. A fresh installation, packaged-driver reboot and sustained traffic remain open.

### [ ] DEBUG-002 — Preserve approved hardware-debugging sessions across reboot

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics and installer Components
- **Direction:** Support repeated hardware bring-up cycles without deleting the previous grant or requiring fresh approval of the same agent.
- **Conclusion:** Retain private approval and host identity on installed storage; refresh runtime generation, refuse unknown keys on background resume and preserve explicit revocation.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: native fixtures pass on FreeBSD; physical unattended resume unproven; the boot resume now logs every step. [Detail](release-1.4.1-audit.md#debug-002).
- **Implementation:**
  - [ ] Implement and natively exercise durable resumption, legacy adoption, boot-console startup and explicit Unpair; verify on the physical MacBook.
  - [ ] Show the installed desktop's remote-debugging state in its menu bar while a grant or listener is active. Include whether the agent is connected, the listener address/port, and a clear path to revoke access; update promptly after reboot, disconnect and Unpair. The rescue menu is hidden once the desktop is up, so it cannot serve as the only local status display.
- **Evidence:**
  - [ ] Native real-SSH persistence, existing lifecycle and delayed-network console fixtures pass. Physical reboot retains the same agent approval and host identity; manual Resume works. One reboot resumed unattended SSH about fifteen seconds into boot, but a later boot reached the desktop with the listener inactive until manual Resume. The 60-second network retry limit is a plausible cause, not yet proven by boot timing. A retry-while-approved correction passes native console tests, including simulated readiness after 60 seconds. The watcher previously exited after its first successful listener start, leaving a later listener failure without recovery; a continuous-watch correction passes the console fixture on Linux and native FreeBSD, including simulated listener loss and explicit revocation. Neither correction has passed a fresh physical reboot yet. Desktop menu-bar status is physically visible; packaged-image integration remains pending.
  - [ ] A desktop status candidate publishes only grant, listener, connected-agent, address and port fields to a world-readable runtime file. The native real-SSH fixture passes approval, SFTP, disconnect, reboot suspension, resume and Unpair status transitions. On October 23, the updated helper and network panel were live-installed on the MacBook with the retained grant intact; the public status named both IP addresses and the listener, QML formatting passed, and the restarted desktop shell answered IPC. The operator confirmed that the visible menu shows the remote-debugging section, listener address and Unpair control. Control actions and reboot behavior still need physical checks. The installed desktop package remains 1.1.1 after its Wi-Fi setup failure.
  - [ ] The installed debugger now retains the active Wi-Fi profile and wireless parent with the root-only pairing grant. On the MacBook, a live update saved a mode-0600 profile matching the active configuration, then recreated `wlan0`, completed WPA and reacquired DHCP after a controlled wireless teardown while Ethernet and the approved listener stayed active. Public-status publication also saved the profile automatically. A full reboot over Wi-Fi awaits the packaged driver in the new ISO; the live USB still needs a durable medium for cross-reboot state.

### [ ] DEBUG-003 — Deliver bidirectional loader, mountroot and panic network debugging for 1.4

- **GitHub issue:** [#33](https://github.com/jordanhubbard/daemonarchy/issues/33), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04); source [#21](https://github.com/jordanhubbard/daemonarchy-src/issues/21), still in the daemonarchy-src 1.4.0 milestone.
- **Release scope:** [Current 1.4 plan](release-1.4.0.md) supersedes the [earlier 1.3.2 plan](release-1.3.2.md). Preserve the published 1.3.1 ISO, tags, feeds, signing material, source and native evidence. Historical product #27 closed after prerequisites merged; complete-feature acceptance remains open here.
- **Priority:** P0
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The published 1.5.0 image has the trace foundations, but loader, mountroot and panic control did not pass the complete native and physical matrix; see [its release limits](../release-1.5.0.md#what-is-not-done-and-why).
- **Owner:** diagnostics, owned FreeBSD source and release integration
- **Direction:** Provide explicitly enabled plain wired console control without SSH, a new key or pairing from boot blocks/loader through a forced `mountroot>` prompt, early startup and deliberate panic. Include kernel/module selection, variables and Lua, bounded polled bidirectional transport, retained last-stage output after reset and orderly native-NIC takeover.
- **Conclusion:** A preloaded NIC kernel module does not supply loader networking or establish the early transport. Loader-only output, inventory and initialized-driver NetGDB do not satisfy the MSI reset use case.
- **Depends on:** DEBUG-001 prerequisites; actual hardware reports for physical NIC/backend admission. Loader, VM mountroot and panic work proceed independently of the MSI report. Firmware SNP must never be called after `ExitBootServices`.
- **1.4.1 audit (2026-10-30):** not started beyond foundations, blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-003).
- **Preflight evidence:** Existing [inventory](../../verification/earlynet-131-inventory-development.json) and [USB report persistence](../../verification/earlynet-usb-report-development.json) retain their original scope and hashes. Neither captures kernel logs.
- **Native VM progress:** The [October 26 native run](1.4-coverage-ledger.md#october-26-native-debug-003-run) passed 8 of 10 bhyve cases on source `4bfe2344af74`. The [rerun on source `fd259a1787ab`](../testing-1.4-network-debug-20261026.md) (merged source PR #33) then passed the three open cases on their first attempt: `d1-loader-ops` with a TFTP `net0:/kernel` load, `d3-handoff-vtnet` with the rootconf marker, and the two-NIC `d3-early-em` with a pre-driver panic and DDB over the e1000 early transport. These are VM backends only. Physical NICs, the MSI built-in NIC, anything before `SI_SUB_KMEM`, downloaded module selection and release acceptance stay open, and the passing cases from the first run have not been repeated on the new build.
- **Implementation:**
  - [ ] Specify protocol/CLI and implement plain-mode activation, remote commands, variables and local Stop/recovery.
  - [ ] Implement bounded direct UDP staging, TFTP pulls, disk/staged kernel/module boot and downloaded Lua execution through standard loader APIs.
  - [ ] Identify the actual NIC/backend from retained reports, implement kernel-owned polled transport and loader handoff, and exercise remote input/output at a forced `mountroot>` prompt.
  - [ ] Qualify deliberate pre-driver/later panic, hard-reset retention, normal boot, transport faults and safe native-driver takeover; package the controller and separate 1.4 diagnostic image in isolated output roots.
- **Evidence:**
  - [ ] Complete the plan's native/UEFI loader, boot-block, forced-mountroot, panic, disk-boot, fault and recovery matrix with exact artifact identities and the earliest covered stage stated honestly.
  - [ ] Retain independent pre-driver panic/reset captures, successful normal boot and actual MSI built-in-NIC evidence.
- **Reset-surviving boot trace (MSI):** The MSI's RTL8125 has no early kernel backend, so a [hardware trace stick](../boottrace.md) records each SYSINIT, device probe/attach, config hook, mountroot and panic in the UEFI variable `DaemonarchyBootTrace` before the step runs (opt-in `debug.boottrace=1`; coarse by default within a `QueryVariableInfo` byte budget, `debug.boottrace.from=N` zooms in). The loader files each boot's trace on the stick's `DATRACE` partition and boots the next queued experiment unattended; `tools/windows/read-boottrace.ps1` is the Windows fallback. The loader change also accepts UNDI 3.1 ROMs reporting minor version 0x10 (the MSI's RTL8125). The [first MSI run](../testing-1.4-boottrace-20261027.md#first-physical-run-msi-raider-18-hx-ai-ami-e1824ims317) proved the loop on AMI E1824IMS.317 but found only 55 KiB of NVRAM free; 64-byte breadcrumbs and an 8–16 KiB reserve now fit about 250 steps from `SI_SUB_CONFIGURE` in that space (QEMU with a store filled to 52 KiB). The dedicated image is tracked as DEBUG-004. Preserve controller logs on loss; do not repeat exhausted ACPI/SMP/panic tunable comparisons or infer a reset cause from silence.

### [ ] ARCH-001 — Add aarch64 as a second supported architecture for 1.4.0

- **GitHub issue:** [#62](https://github.com/jordanhubbard/daemonarchy/issues/62), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** release integration, owned FreeBSD source and ports, installer and desktop packaging
- **Direction:** Build, package, install and boot Daemonarchy for aarch64 alongside amd64 from the same selected source, ports, desktop and compatibility revisions. Use virtual machines as the qualifying test bed now; enlist Apple M1-M4 laptops as test machines only after the virtualized image passes its matrix.
- **Conclusion:** Each architecture keeps its own artifacts, feeds, timings and evidence; amd64 results never qualify aarch64. Virtualized acceptance qualifies only virtualized operation, and a laptop result is scoped to its exact model and execution mode (hosted VM or bare metal).
- **Depends on:** PERF-002, DEBUG-003
- **Implementation:**
  - [x] Inventory aarch64 build, ABI and package gaps in the selected source and ports closure, and add aarch64 as a typed variant in the release input graph. The read-only [aarch64 inventory](../aarch64.md) lists the blocking gaps: the desktop closure (Hyprland, Chromium, `mise`, `edk2@bhyve`), no aarch64 DRM KMS, amd64-only source build tooling and diagnostic kernel, and the loader entropy fallback. The release graph keys every unit on one [architecture variant](../release-input-graph.md#architecture-variants). The product build, installer and release asset check are architecture-aware without a native aarch64 run.
  - [ ] Build world, kernel, signed aarch64 package feeds and an aarch64 UEFI installer image under the same LitAI custody, cache and graph rules as amd64. Native progress, outside LitAI custody so far: world and the GENERIC kernel are built at `d63d77f4`, and `poudriere testport` of `x11-wm/hyprland` passed with ports#28 at ports `3e782916` ([record](../aarch64.md#worker-record-native-kernel-jail-and-hyprland-2026-10-26)). A native bulk of the image package closure then built 580 packages and fetched 463. One failed: `x11-themes/aether`, whose npm cache has no FreeBSD arm64 bindings. It used [ports#30](https://github.com/jordanhubbard/daemonarchy-ports/pull/30), which drops `chromium` and `aether` on aarch64 and is still open. From that bulk came an unsigned development feed (360 payloads) and an unsigned `daemonarchy-1.3.1-aarch64-dev.iso` (`6d6f1fe3…`), built by the unmodified `build-iso.sh` from `d63d77f4` release sets. The ISO boots under QEMU/EDK2 to the installer menu ([record](../aarch64.md#worker-record-native-bulk-unsigned-feed-and-uefi-iso-2026-10-27)). No signed or published feed or image exists, and nothing here is under LitAI custody.
  - **1.4.1 staging (2026-10-30):** the chain now exists at the 1.4.1 base and is staged, not published ([record](../aarch64.md#worker-record-aarch64-staging-at-the-post-14-base-2026-10-30)). Sets at `daemonarchy-src` `303b3646270f` (8 minutes, incremental); ports at `daemonarchy-ports` `0e8fb88350c7` (the amd64 `main` pin lacks the aarch64 fixes); a bulk that built 12 of 13 packages (`x11-themes/aether` still fails); a signed application feed (496 payloads), a signed checkout feed and a signed closure shard (552 upstream packages, 3.26 GB); and `daemonarchy-1.4.1-aarch64.iso`. The first aarch64 install ran to completion under QEMU with HVF and the installed system booted: 23 checks passed and 2 failed as expected (no KMS driver for SDDM; the public feed is unpublished). It found and fixed two installer defects: `chromium` was selected where no package exists ([#167](https://github.com/jordanhubbard/daemonarchy/pull/167)), and `parallel-fetch` crashed on the live image's Python without sqlite3 ([#176](https://github.com/jordanhubbard/daemonarchy/pull/176), which also affected amd64). Remaining: operator approval to publish the feeds, a release image built with the closure mirror gate and tested against the public URLs, a KMS driver for virtio-gpu, and the virtualized matrix.
  - [ ] Install the initial aarch64 worker: a FreeBSD arm64 VMware guest on an Apple silicon Mac from the operator-supplied, checksum-verified arm64 `dvd1` ISO; admit it as the native aarch64 build host and first test target. The [bring-up plan](../aarch64.md#worker-bring-up-freebsd-arm64-under-vmware-on-apple-silicon) gives sizing, the 15.1-RELEASE `dvd1` to selected-16 step and the separate test guests. The guest is installed from 15.1, and a verified 16.0-CURRENT snapshot (20261019, `041802b362aa`) is staged and activated in boot environment `be16`, with 15.1 kept for rollback ([record](../aarch64.md#worker-record-151-to-160-current-in-a-boot-environment-2026-10-26)). The guest now runs the native GENERIC kernel built at `d63d77f4`, from be16 alone; 15.1 is gone. Its `16aarch64` jail was built from the same source ([record](../aarch64.md#worker-record-native-kernel-jail-and-hyprland-2026-10-26)). It passes the `native/worker-template.json` checks. Release-graph admission is still to be defined: `native/inspect-worker-allocation.py` serves only QEMU-supervised workers. The 200G disk is below the 400 GiB sizing.
  - [ ] Run install, boot, upgrade, rollback, desktop and network-debug cases in separate aarch64 VMware guests.
  - [ ] After the virtualized matrix passes, enlist M1-M4 Mac laptops for the execution modes they can actually support, recording model, firmware and mode.
- **Evidence:**
  - [ ] Native aarch64 build, package, signature and ISO records with exact artifact identities, separate from amd64.
  - [ ] Retained aarch64 VM install/boot/upgrade/rollback/desktop/debug matrix results, failures included.
  - [ ] Scoped per-model Apple silicon laptop records, if and when enlisted, with any unsupported mode stated honestly.

- **Status (2026-12-24):** Paths named above that are no longer on main: `native/worker-template.json`, `native/inspect-worker-allocation.py` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `native/worker-template.json`, `native/inspect-worker-allocation.py`.

### [ ] LIVE-001 — Offer a live desktop from the installer media without touching the disk

- **GitHub issue:** [#67](https://github.com/jordanhubbard/daemonarchy/issues/67), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installer, live image and desktop packaging
- **Direction:** Add a boot option that starts a minimal Daemonarchy desktop entirely from the ISO and RAM, matching what the FreeBSD installer media already offers. It must show whether the desktop boots on the target hardware and provide enough application surface to run the complete installation graphically instead of on the TUI.
- **Conclusion:** The live set is deliberately minimal: compositor, terminal and a graphical installer front-end over the existing install engine and configuration file, not the full application set. The read-only ISO root is made usable without unionfs: /etc, /usr/local/etc, /root and /home are copied into tmpfs at boot, and GPU payloads are added only on tmpfs layers mounted with -o union, which can add files but never replace ISO files. A unionfs probe over the ISO's /etc stopped a FreeBSD 16-CURRENT host during pw's password database rename (crash dump pending), so unionfs is not used. GPU modules come from the ISO repository, so no network is required. Nothing is written to any disk until the operator starts an installation, and a failed desktop start falls back to the TUI installer. The live account has passwordless sudo: the operator decided on 2026-10-26 that a live demo and installer controlled entirely by the person at the keyboard is not a server install, so no password prompt is needed.
- **Depends on:** PERF-002
- **1.4.1 audit (2026-10-30):** partly: shipped in 1.4.0; the exact-image run with disk digests is a mastering step. [Detail](release-1.4.1-audit.md#live-001).
- **Implementation:**
  - [ ] Install a minimal live desktop package set into the image at build time and move the 2 GiB budget from the raw ISO to the published .xz asset. The .xz budget is in place (#70); the live set, trim and package checks are in draft PR #74 and await a native image build.
  - [ ] Add a loader menu entry and live rc path: tmpfs copies of /etc, /usr/local/etc, /root and /home, GPU module selection from the ISO repository, an unprivileged live user and automatic desktop start with fallback to the TUI installer.
  - [ ] Provide a graphical installer front-end that writes the same install configuration and renders the installer's @@progress stream.
  - [ ] Keep pool import, disk swap and every disk write disabled on the live path until an installation is confirmed.
  - Controller implementation and stub tests for the remaining items are in draft PR #74; none is checked until exact-image native evidence exists.
  - First native preview ([record](../testing-1.4-live-desktop-20261026.md)): raw ISO 3,504,902,144 bytes, `.xz` 1,573,059,812 bytes; the runtime audit passed; under bhyve the live boot, the no-supported-GPU fallback and the TUI default left the target disk unchanged. Desktop rendering, the graphical installation and the compositor-failure branch need QEMU/VirGL.
  - QEMU/VirGL on madmax ([record](../testing-1.4-live-desktop-virgl-20261027.md)): live1 fell back because of a module-extraction defect. Rebuilt live2 (`358b16b`) rendered Hyprland and the graphical installer, passed the forced compositor-failure fallback and network-page parity, left the target unchanged in every live boot, and completed a graphical whole-disk install that boots to the installed desktop. Operator ruling: firmware without a SecureBoot variable counts as Secure Boot off; `secureboot_detect_enforcement` now says so instead of refusing, and an unknown value is still refused (`tests/secureboot-options.sh`).
  - live4 development candidate ([record](../testing-1.4-live4-20261027.md)): under bhyve the live boot by menu entry 2 and the TUI default left the target unchanged, as in live1 to live3. **`T` no longer selects the live desktop:** src#35's "Boot Trace" entry also aliases `t`/`T`, and the menu runs the Boot Trace entry. One of the two aliases must change.
  - live5 candidate ([record](../testing-1.4-live5-20261028.md)): **`T` selects the live desktop again** (src#41 moved Boot trace to `i`). Under bhyve the TUI default and the live boot by `T` left the target unchanged, and the live boot fell back to the TUI without a supported GPU. A full unattended bhyve install passed. On the installed system the bhyve framebuffer has no DRM driver, so #107's path held: the `nodriver` marker was present, SDDM stayed off and the rescue log gave the reason. The rescue menu clears the reason from `ttyv0` within about 15 s. The installed system also has `daemonarchy_clock` (#106) with its `cron.d` entry.
- **Evidence:**
  - [ ] Exact-image VM runs reaching the live desktop and completing a graphical installation, with before/after disk digests proving the live path wrote nothing until install.
  - [ ] Fallback to the TUI installer when the compositor cannot start, and the TUI installer default unchanged.
  - [ ] Scoped physical live-desktop records per tested machine, including the MacBookPro16,1.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/secureboot-options.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `tests/secureboot-options.sh`.

### [ ] NET-001 — Make the installer network bring-up proactive and robust

- **GitHub issue:** [#80](https://github.com/jordanhubbard/daemonarchy/issues/80), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installer, live image and unattended install
- **Direction:** Before any disk change, find every wired, USB-tethering and wireless adapter (including devices still waiting for firmware), probe all wired ports for DHCP concurrently with bounded timeouts, choose the primary connection, prove DNS with direct lookups (DHCP servers, then Cloudflare, Google and Quad9, then a user server that must answer), make the clock usable, load missing firmware, and bring up Wi-Fi; Wi-Fi first when no cable works.
- **Conclusion:** One shared pipeline (network-bringup) serves the text configurator, the live graphical installer and unattended CIDATA installs. DNS is proven by a record lookup sent to the server, never by ICMP. A usable clock is no earlier than the image build and inside the signing certificate validity; network time is tried before the manual clock. Every step is bounded, retryable, reported in plain language and logged; unattended installs honor net_* answers and fail with a clear message instead of prompting.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: implementation and tests pass; the exact-image matrix and the MacBook Wi-Fi-first run are open. [Detail](release-1.4.1-audit.md#net-001).
- **Implementation:**
  - [ ] Shared `network-bringup` library and step runner (discover, dhcp, dns, clock, firmware, wifi-prepare, Wi-Fi join), sourced by the configurator and run by `launch` for CIDATA installs; the configurator's network screen shows its findings and offers a primary override, a DNS server entry and a rerun. Verified DNS that replaced broken DHCP DNS is pinned on the installed system with `supersede domain-name-servers`. Code-level only: `tests/network-bringup.sh` exercises every step against shimmed FreeBSD commands in hosted CI.
  - [ ] The live desktop's graphical backend (LIVE-001) calls the same steps instead of its own DHCP and Wi-Fi commands.
  - [x] The Apple T2 internal link is not a network adapter. On T2 Macs (MacBookPro16,1) bridgeOS appears as `cdce(4)` on USB `05ac:8233` (`Apple T2 Controller`, fixed MAC `ac:de:48:00:11:22`) with a `ueN` interface that always has a link and never a DHCP server; the T2's own services, Touch ID's BiometricKit among them, answer on IPv6 link-local there (the T2 is `fe80::aede:48ff:fe33:4455`). Discovery recognizes it by `net.ue.N.%parent` and that cdce's USB vendor and product (the number varies with attach order; the MAC is only a logged cross-check), leaves it out of the adapter list, DHCP probes, primary choice and DNS, stops any boot-time dhclient on it, removes IPv4 and brings it up `inet6 -ifdisabled auto_linklocal`, and says so in the discovery report. Code-level only: `tests/network-bringup.sh` covers a T2 link that attached as `ue1` beside a USB Ethernet `ue0` and an Apple iPhone tethering `cdce`, and an unexpected MAC.
- **Evidence:**
  - [ ] Exact-image VM matrix: several NICs with only one offering DHCP, DHCP DNS broken, public DNS blocked with a user resolver, ICMP blocked, a wrong clock fixed by NTP and then by hand, and an unattended CIDATA run, with the retained network-check logs.
  - [ ] The MacBookPro16,1 BCM4364 path on physical hardware: offline firmware first, Wi-Fi-first ordering with no cable, then DNS and clock over Wi-Fi.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/network-bringup.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `tests/network-bringup.sh`.

### [ ] DEBUG-004 — Ship a hardware bring-up trace image for developers and agentic researchers

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics, owned FreeBSD source and release integration
- **Direction:** Master a separate hardware bring-up / trace image (daemonarchy-hwtrace-VERSION-amd64.img) beside the install/live ISO: boottrace kernel and modules, the boottrace loader with the unattended experiment cycle as its only behaviour, /boot/d presets, a rescue root that saves dmesg/sysctl/pciconf/devinfo/acpidump to DATRACE when a boot reaches init, and the DATRACE queue/trace partition.
- **Conclusion:** Unattended cycling cannot coexist with the install ISO's interactive menu, so the trace loop is its own image type; the standard ISO keeps at most the interactive single traced boot.
- **Depends on:** DEBUG-003
- **1.4.1 audit (2026-10-30):** partly; a developer tool; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-004).
- **Implementation:**
  - [ ] build-hwtrace-image.sh on the FreeBSD builder; tools/boottrace/stick.py for queues and traces; release-asset handling when published
  - `daemonarchy-hwtrace-1.4.0-dev3-amd64.img` (`f4aec0e6…`, unsigned) was built by main's `build-hwtrace-image.sh` from the live4 ISO and that ISO's kernel and loader (daemonarchy-src `74f81f1949d5`). Its serial copy under QEMU/OVMF filed a `configure_first` hang as INCOMPLETE and a normal boot to init with DUMPS, then stopped ([record](../testing-1.4-live4-20261027.md)).
  - `daemonarchy-hwtrace-1.4.0-dev6-amd64.img` (`be39683c…`, unsigned, empty queue) was built by main's `build-hwtrace-image.sh` from the live5 ISO and its kernel and loader (daemonarchy-src `b582921ee928`, including the raw-block writes). Its serial copy under QEMU/OVMF filed a `configure_first` hang as INCOMPLETE and a normal boot to init with DUMPS through `SLOTS.MAP`, then stopped ([record](../testing-1.4-live5-20261028.md)).
  - 1.5.0 network hand-over ([record](../testing-1.5-trace-mvp-20261031.md)): a boot that reaches init brings up wired DHCP, starts sshd on 2222 for the key on the stick (`KEYS/authorized_keys`), records the address on DATRACE and holds for a bounded time before the loop continues. Passes four QEMU/OVMF scenarios; not yet run on hardware.
- **Evidence:**
  - [ ] QEMU/OVMF multi-boot checks with a crowded NVRAM store; physical MSI Raider iterations

### [ ] GPU-001 — Qualify cross-vendor GPU diagnostics and a Daemonarchy showcase

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** desktop and physical hardware qualification
- **Direction:** Add glmark2 diagnostics and a visually impressive Daemonarchy showcase with exact renderer evidence on AMD, NVIDIA and the Intel MacBook under FreeBSD.
- **Conclusion:** Planned 1.4 work; software fallback is diagnostic only and physical GPU qualification remains pending.
- **Depends on:** LIVE-001
- **1.4.1 audit (2026-10-30):** partly: daemonarchy-gpu-report added with real MSI evidence; frame times and the AMD and MacBook runs are open. [Detail](release-1.4.1-audit.md#gpu-001).
- **Release / tracking:** [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4); [issue #101](https://github.com/jordanhubbard/daemonarchy/issues/101); acceptance row A18. DEBUG-003 remains P0.
- **Implementation:**
  - [ ] Select retained packages where possible; record renderer/vendor/driver/API and measured FPS/frame times; SuperTuxKart is an optional existing alternative.
  - [ ] Identify the actual selected GPU on hybrid hardware; retain exact-image/package identities and settings. Software fallback never qualifies acceleration.
- **Evidence:**
  - [ ] Pending exact-image AMD, NVIDIA and Intel MacBook physical FreeBSD checks, explicit software-fallback classification and retained logs/visual evidence.

### [ ] NET-002 — Boot with the first usable connected interface without waiting for disconnected Ethernet

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installed-system networking and compatibility integration
- **Direction:** Trace installed boot separately from installer NET-001; skip missing/no-carrier interfaces and race bounded candidate DHCP safely.
- **Conclusion:** Source-level diagnosis (FreeBSD 16 `libexec/rc`, `sbin/devd`, `sbin/dhclient`; not yet a timestamped trace from an installed machine): with the installed `ifconfig_DEFAULT="DHCP"`, rc.d/netif only brings ports up and devd(8) starts `dhclient` on each `LINK_UP`. devd runs actions one at a time, and a foreground dhclient on a port with a link but no DHCP server (the MacBookPro16,1 `ue0` case, which on 2026-10-28 proved to be the T2 controller's internal USB link rather than an Ethernet port; see below) keeps sending DISCOVERs for its 60-second `timeout` before it backgrounds, so later `LINK_UP` events, such as `wlan0` associating, wait behind it. Meanwhile rc.d/defaultroute waits up to `defaultroute_delay` (30 s) because a DHCP port has a carrier but no default route exists. A port with no carrier costs at most `defaultroute_carrier_delay` (5 s); an absent port costs nothing. Separately, each dhclient-script adds a default route if none exists and rewrites resolv.conf, so concurrent leases publish in arrival order with no ownership. `ntpd -g` (`ntpd_sync_on_start`) and `netwait` (disabled) do not block boot. Implemented at code level (installer + `daemonarchy-netselect`); exact-image and physical timing evidence is pending, and no speedup is claimed yet.
- **Depends on:** NET-001 (shared installer semantics; installed-boot diagnosis is a separate boundary).
- **1.4.1 audit (2026-10-30):** partly (4 of 6); boot-time evidence from the fresh installs is open. [Detail](release-1.4.1-audit.md#net-002).
- **Release / tracking:** [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4); [issue #102](https://github.com/jordanhubbard/daemonarchy/issues/102), related to [#80](https://github.com/jordanhubbard/daemonarchy/issues/80); acceptance row A19. DEBUG-003 remains P0.
- **Implementation:**
  - [x] First usable connected interface wins; serialize route/DNS publication, bound offline boot and retain failed-candidate diagnostics. DHCP and Wi-Fi installs add `background_dhclient="YES"` (no dhclient holds devd or rc), and the dhclient enter/exit hooks hand every lease result to `/usr/local/libexec/daemonarchy-netselect`, the only publisher of the default route and `/etc/resolv.conf`. It checks each lease outside its lock (gateway by ARP after one ping, as NET-001; DNS by a direct `drill` from the lease address, where any rcode proves the server reachable, so no ICMP or public endpoint is required), then under `lockf` records it and elects: class 3 (gateway + DNS) > 2 (gateway) > 1 (lease only); the first interface at the best class keeps ownership, only a strictly better class replaces it, and a devd `LINK_DOWN` or an ended lease fails over at once. Losers keep their address and background dhclient for late-link recovery but never publish. Static installs are unchanged, and a default route DHCP does not manage is left alone. Timestamped events with seconds since boot, the first-usable time and failed candidates are logged to `/var/log/daemonarchy-net.log`; `daemonarchy-netselect status` shows the per-boot state. Code-level only: `tests/installed-boot-network.sh` runs in hosted CI against shimmed FreeBSD commands (with real `timeout` and `flock`) and, when `DHCLIENT_SCRIPT` names FreeBSD's dhclient-script, the hooks inside the real script.
  - [x] The MacBookPro16,1 `ue0` is the Apple T2 internal link (`cdce0: <Apple Inc. Apple T2 Controller>` on USB `05ac:8233`, MAC `ac:de:48:00:11:22`), not Ethernet: it has a link, never a DHCP server, and carries the T2's IPv6 link-local services (Touch ID, HW-004). Every install now adds `/usr/local/libexec/daemonarchy-t2link`, a devd `attach` rule keyed on `cdce` with vendor `0x05ac` and product `0x8233` (never on an interface name), and `/usr/local/etc/rc.conf.d/network/daemonarchy-t2link`, which `load_rc_config network` sources so that, whatever its `ueN` number, the link gets `ifconfig_ueN="up"` and `ifconfig_ueN_ipv6="inet6 -ifdisabled auto_linklocal"`: `ifconfig_DEFAULT="DHCP"` no longer starts dhclient there, neither from rc.d/netif nor from devd's `LINK_UP` rule. The attach action stops any dhclient on the link, removes IPv4 and enables IPv6 link-local. `daemonarchy-netselect` ignores any lease reported for the link, drops an old candidate record for it, never elects it, and `status` reports it. `tests/installed-boot-network.sh` covers detection with the T2 at `ue1`, the rc.conf.d fragment against network.subr's `ifconfig_IF`/`ifconfig_DEFAULT` lookup, the devd rule, the attach action (dhclient, IPv4, IPv6, other interfaces untouched, no interface appearing, unexpected MAC) and netselect exclusion and status.
  - [x] Declared budgets: a candidate check takes at most 3 s (ping 1 s, then concurrent DNS queries 2 s each, at most 3 servers); boot waits at most 10 s for the first owner (`defaultroute_delay="10"`) and 5 s when no DHCP port has a carrier (`defaultroute_carrier_delay="5"`), so a fully offline boot waits at most 10 s; a late lease or link is used after login without blocking boot. A lock wait is bounded at 15 s.
  - [ ] Retain timestamped installed rc/DHCP traces from the exact image and prove offline boot meets its budget.
- **Evidence:**
  - [ ] Pending exact-image multi-NIC, absent/no-carrier Ethernet, Wi-Fi-only, late link, competing DHCP and offline boot timing tests, with boot-to-usable times against the 1.3.1 baseline. No VM or physical run has exercised the netselect change; the MacBookPro16,1 boot still needs a physical run.
  - [x] 2026-10-28, MacBookPro16,1 (installed 1.3.1 with the T2 NVMe kernel, no reboot): with the files from this change installed by hand, `daemonarchy-t2link is` accepted `ue0` (`cdce0`, USB `05ac:8233`) and rejected the USB Ethernet `ue1` (`axe0`, `05ac:1402`); FreeBSD's own `network.subr` then reported `dhcpif ue0` false with `ifconfig_getargs ue0` = `up` and the IPv6 arguments `inet6 -ifdisabled auto_linklocal`, while `ue1` and `wlan0` kept DHCP; `service dhclient quietstart ue0` (devd's `LINK_UP` action) exited 1 without starting a client; `daemonarchy-t2link configure ue0` stopped the boot-time dhclient on `ue0` only and brought up `fe80::aede:48ff:fe00:1122%ue0`; the T2 answered at `fe80::aede:48ff:fe33:4455%ue0`; `daemonarchy-netselect status` showed `owner: none` and the T2 line. `ue1` kept its lease, route and the SSH session throughout. Not yet exercised: the devd `attach` rule firing on a real attach (cdce was not detached) and a boot with the files in place.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/installed-boot-network.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `tests/installed-boot-network.sh`.

### [ ] HW-004 — T2 Touch ID login through fprintd

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 image does not provide Touch ID login; transport testing on a Mac without enrolled fingers cannot qualify PAM, SDDM or hyprlock.
- **Owner:** MacBook hardware support: security/t2-touchid port, installed-system networking (daemonarchy-t2link) and PAM integration
- **Direction:** Let a MacBookPro16,1 (and other Apple T2 Macs) accept a macOS-enrolled finger for login, sudo, SDDM and hyprlock through stock fprintd and pam_fprintd, using KaiT2en's t2-touchid bridge over the T2 internal link's IPv6 link-local BiometricKit service and libfprint's virtual storage device.
- **Conclusion:** Transport works on FreeBSD: on 2026-10-28 the security/t2-touchid package (KaiT2en commit 16b58080ebc8, [ports PR #33](https://github.com/jordanhubbard/daemonarchy-ports/pull/33)), started by hand on the MacBookPro16,1, found ue0 by USB 05ac:8233, reached the T2 at fe80::aede:48ff:fe33:4455%ue0, opened BiometricKit (RemoteXPC port 59602 advertised it on 49166; sensor reset, readiness and FDR calibration load in 4-8 s, the first attempt after idle twice timing out with EAGAIN before a retry succeeded), and the Secure Enclave answered for macOS uids 501-503: SKS_LOCK_STATE 0x15, PROVISIONING_STATE 5, USER_IDENTITIES empty, GET_FREE_IDENTITY_COUNT 0, REQUEST_MAX_IDENTITY_COUNT 5, GET_ENABLED_FOR_UNLOCK 0; the daemon found no enrolled finger in uids 501-520. That is the expected locked or empty inventory: this MacBook has no macOS. Login by finger requires fingers enrolled under macOS (the bridge never enrolls, it only binds a SEP identity to a FreeBSD account) and the before-first-unlock gate: the SEP keeps its biometric keybag locked, and reports an empty inventory, until the macOS account password has unlocked it once since the T2 last powered on. The daemon was left stopped and not enabled; PAM, SDDM and the lock screen are unchanged. The enabling procedure in docs/application-note-macbookpro16-1.md is untested end to end.
- **Depends on:** NET-002
- **1.4.1 audit (2026-10-30):** not in the image, blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#hw-004).
- **Implementation:**
  - [ ] security/t2-touchid in daemonarchy-ports pins upstream 16b58080ebc8542d7b11486a45722350f277ed33 (GPL-3.0-or-later with the 7(b) attribution term, LICENSE installed) and patches it for FreeBSD: libinput Esc monitoring is Linux-only (dropped elsewhere; a prompt ends on a match or the 10 s window), /sys and ip(8) discovery become net.ue/dev.cdce sysctls and ndp(8), /proc/net/if_inet6 becomes ifconfig inet6, /proc/net/unix becomes sockstat -luw, SO_BINDTODEVICE is Linux-only (the link-local scope id selects the interface); the systemd units become rc.d t2_touchid (t2_touchid_enable=NO by default), which also runs fprintd with FP_VIRTUAL_DEVICE_STORAGE and --no-timeout because D-Bus activation cannot pass the variable; libfprint gains a default-on VIRTUAL option (-Ddrivers=all) so the virtual_device_storage driver exists. The product side (daemonarchy-t2link, NET-001/NET-002) keeps the T2 link IPv6 link-local only with no DHCP.
- **Evidence:**
  - [ ] 2026-10-28 MacBookPro16,1 transport test with the package installed and the daemon run by hand (application note, Touch ID section); amd64 poudriere build of security/t2-touchid, security/libfprint and security/fprintd on the fast builder. Pending: a Mac with macOS-enrolled fingers and an unlocked SEP, fprintd-list/fprintd-verify through the virtual device, then PAM for login, sudo, SDDM and hyprlock, suspend/resume and T2 power-loss behavior.

### [ ] WORKER-001 — Run long builds on durable SSH-controlled remote workers

- **Priority:** P1 for 1.4.0
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** remote worker (tools/worker), its release payload and the builder hosts
- **Direction:** Move job supervision onto each builder so multi-hour builds run with no client connected, and control them only over SSH with forced-command keys.
- **Conclusion:** Design and implementation notes are in docs/remote-worker.md: recipes from the repository, checkpointed steps, pause/drain/resume/cancel/retry, per-key roles, no new listener, no signing keys on workers. The worker, the client, the rc.d service and the sample recipes are implemented in tools/worker with hosted tests. They are deployed on the amd64 builder, the KVM-hosted builder guest and the aarch64 worker, which have run sample workloads only, including reboot recovery on the aarch64 worker ([record](../testing-remote-worker-20261028.md)). No real build has run through the worker.
- **Release / tracking:** 1.4.0. Ships on the media, off by default; the project's own builds use the same worker and recipes.
- **Depends on:** None; complements PERF-002 (LitAI workers could submit to it).
- **1.4.1 audit (2026-10-30):** partly (3 of 9); recipes and media install open; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#worker-001).
- **Implementation:**
  - [x] Implement daemonarchy-worker and daemonarchy-remote (POSIX sh + jq) with the rc.d service, keys.conf roles, forced-command authorized_keys, the recipe format and the sample and sample-long recipes, with hosted tests of every state transition, refused actions per role, path confinement, a simulated reboot with auto-resume and a disconnecting `log -f` (tests/remote-worker.sh in CI).
  - [ ] Recipes for real builds: src-world-kernel is written but has not run; hwtrace-image is not written; the sudoers-listed root wrappers are not implemented.
  - [ ] Install the worker on the 1.4 media off by default (rc.d disabled, no keys), with `enable`, `key add/remove` and `disable`; document it in getting-started.md and HACKING.md.
  - [ ] Add release-sets, live-iso, poudriere-bulk and vm-qualify recipes.
- **Evidence:**
  - [x] Sample workloads on the three builders: `sample` submitted, completed and fetched with hashes verified on each; `sample-long` on the amd64 builder survived a client disconnect during `log -f`, then pause/resume, drain/resume, cancel and retry from the cancelled step; the forced-command key got no shell, PTY, forwarding, sftp or scp.
  - [ ] On the amd64 FreeBSD builder, a real src-world-kernel job survives client disconnect, drain/resume and a builder reboot mid-step, and refuses actions outside each key's role.
  - [x] A builder rebooted mid-step auto-resumes its job: sample-long on the aarch64 worker, recovered after a graceful `shutdown -r` and after an ungraceful `reboot -q` using the per-boot id in /var/run, with the interrupted step rerun and earlier steps kept.
  - [ ] The candidate image installs the worker and leaves it disabled; enabling it on an installed system and adding a key works as documented.
  - [ ] A full candidate is built through the worker alone.

- **Status (2026-12-24):** The subject of this item, `tools/worker` (the POSIX sh and jq `daemonarchy-worker` and `daemonarchy-remote`), `tests/remote-worker.sh` and its workflow, was retired from main in #1157 and replaced by the C++ farmd (mesh, replicated job ledger and takeover: #1128); `docs/remote-worker.md` is marked historical. The tree is still on `origin/release/1.6.2`. The unticked boxes below are not carried to 1.7.

### [ ] INSTALL-PERF-001 — Make exact-image installation at least 10x faster

- **Priority:** P0
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#134](https://github.com/jordanhubbard/daemonarchy/issues/134)
- **Owner:** installer and package-engine Components
- **Direction:** Measure the exact 1.4.1 package path, remove bulk network transfer from the install critical path, then safely parallelize remaining acquisition and transaction work.
- **Conclusion:** Baseline first on the MSI, MacBookPro16,1 and a VM. Carry the authenticated closure on local media where possible; preserve exact package identities, signed-feed verification, transaction safety, recovery and working-desktop acceptance.
- **Depends on:** PKG-001
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] **Network speed first.** The download is the long pole (2,565 s of 2,747 s on the live8 run; hours on real hardware). `pkg fetch -d` runs one transfer at a time; fetch the whole resolved closure with bounded parallel workers from a signed feed we control (PKG-002), measure per-archive time and concurrency in the trace, and treat the fetch phase as the primary 10x lever before any scheduler work. Compare against the retained baseline on an equivalent link.
  - [x] **Parallel fetch in the installer.** `parallel-fetch` runs bounded `pkg fetch` workers (default 8, `DAEMONARCHY_FETCH_WORKERS`) on the dry-run plan against the cache `pkg install` reads, so pkg still verifies every archive; failed archives retry singly with exponential backoff, deterministic errors stop at once, and the serial fetch remains the fallback (its fixed 10 s sleep is now exponential). Measured on daemon.local against pkg.FreeBSD.org, one run each: firefox + kdenlive (304 packages, 890 MiB) took 498 s with one worker and 95 s with eight (5.2x, mean concurrency 6.0); half the batches at eight workers saw a transient mirror error and were retried. One giant archive bounds the gain: with `llvm19` (269 MiB) in the set it ran 114 s on its own connection, so a 59-package set improved far less. Verified on real FreeBSD with real pkg and unit tests with a fake pkg; **not yet run inside the installer on the MSI or MacBook.** Splitting very large archives across connections needs ranged requests and is the next step (PKG-002's own feed).
  - [x] **Installer trace.** Every installation writes a microsecond-resolution trace of timed events (phases, storage and filesystem operations, base extraction, package downloads and unpacks, device events, network/disk/CPU samples and network probes) with `scripts/install-trace-summary.py` to read it; see [install-trace.md](../install-trace.md). Unit-tested from real FreeBSD counter output; a physical-hardware run to confirm every parser and the pkg unpack event names is still open.
  - [ ] **Install weight.** Act on [install-weight-vs-omarchy.md](../install-weight-vs-omarchy.md): Omarchy v4.0.6 installs about 918 packages (7.9 GiB installed, against our 1,189 and 16.8 GiB) mostly up front but from local media, so delivery, not selection, is the gap; trim the defaults that exceed Omarchy's (all-language OCR data, full .NET SDK, per-script CJK fonts, Intel media driver on non-Intel machines, full Nerd font) and offer heavy applications as a choice.
  - [ ] Retain equivalent per-phase baselines; carry the selected authenticated closure on the ISO or attached cache; fetch any remainder through bounded authenticated acquisition; parallelize only independently safe extraction while serializing package registration and conflicting side effects; measure and qualify the exact candidate.
  - [ ] Compare the exact Daemonarchy and Omarchy default installation
    manifests, not just elapsed time: retain package identities, dependency
    closure, archive and installed bytes, package categories, default/optional
    selections and the marginal cost of Daemonarchy-only packages. Reproduce
    Omarchy's 10-15 minute path under a recorded link/cache context or retain
    its authoritative install plan and measurements when equivalent execution
    is unavailable. Use the comparison to distinguish delivery latency from a
    materially larger selected system before trimming or redesigning transport.
  - **Measurement checkpoint:** `scripts/installer-measurements.py` binds a terminal installer diagnostic bundle and log to the exact image, package selection/catalogue, physical or virtual worker, storage, link speed and cache mode. It reports content-identified stage durations, package counts and pkg event-pipe bytes without granting installation or release acceptance. Portable refusal checks cover incomplete stages, inconsistent terminal state, ambiguous context, repeated clocks and evidence overwrite. Native baselines remain open.
  - **Recovered live8 observation:** The retained 1.4.0 VM disk was reopened through a disposable copy-on-write overlay and its terminal diagnostics, native repository databases, installed manifest, integrity logs and desktop evidence were retained without changing the source disk. `scripts/installer-baseline-context.py` joined all 1,189 installed package identities to the native catalogues, replacing the post-install-refreshed `Daemonarchy` DB with the immutable catalogue inside the exact ISO and preserving the installer's reviewed `Daemonarchy-Dependencies` annotation. The content-identified observation is 2,747 seconds total: 2,565 fetch, 141 package install and 32 finish; 784 measured network archives transferred 3,778,340,358 bytes, while the complete selected closure is 5,553,478,434 archive bytes and 16,847,424,955 installed bytes. The original run did not measure its host link, so `link_condition_known` is false and this is not one of the required equivalent-link baselines. See the [development record](../../verification/installer-live8-recovered-baseline-development.json).
- **Evidence:**
  - [ ] At least 10x lower total install time on both physical machines against retained same-machine baselines, exact VM regression, unchanged signature/hash and installed-integrity checks, working desktop, and safe refusal/recovery for missing or corrupt cache, interruption, low disk, and transaction failure.
  - [ ] Content-identified Omarchy/Daemonarchy manifest comparison accounts for
    package-count and byte deltas by category and identifies how much of the
    observed hours-versus-minutes gap comes from selection size, delivery,
    extraction/registration and post-install work.

- **Status (2026-12-24):** Paths named above that are no longer on main: `scripts/install-trace-summary.py`, `scripts/installer-measurements.py`, `scripts/installer-baseline-context.py` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `scripts/install-trace-summary.py`, `scripts/installer-measurements.py`, `scripts/installer-baseline-context.py`.

### [ ] GAME-001 — Add playable classic arcade games to the installer

- **Priority:** P1 (1.4.1)
- **Release:** 1.4.1
- **GitHub issue:** [#137](https://github.com/jordanhubbard/daemonarchy/issues/137)
- **Owner:** installer Component with LIVE-001 graphical integration
- **Direction:** Offer at least four (aiming for five or six) small playable classic-arcade homages during a running installation, including a Space Invaders-style fixed shooter, through the installer's text and graphical experience. Four distinct games are the minimum because they are what proves the SDK's plugin design for the installer.
- **Conclusion:** Consume the versioned VISUAL-SDK-001 renderer, input and audio plugin contracts while installation remains authoritative; ship only original names, code, artwork and generated sound, with no ROMs or copied assets.
- **Depends on:** VISUAL-SDK-001; integrate with LIVE-001 and do not weaken INSTALL-PERF-001.
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Select and document a legally safe portfolio of at least four
    mechanics (aiming for five or six), including the fixed shooter. Build one bounded shared game
    runtime over common renderer, input and audio interfaces.
  - [ ] Add launch, suspend, resume and exit paths that return immediately to
    live progress. Critical prompts and terminal outcomes interrupt or end play
    without losing the progress/log stream.
  - [ ] Preserve small-terminal, 16-color, reduced-motion, mute, no-audio,
    serial, SSH and unattended behavior; hide or explicitly refuse games where
    input or presentation cannot be isolated safely.
  - [ ] Package and crash-isolate the games on the image with bounded CPU,
    memory and storage so game failure cannot change the installation result.
- **Progress:** four original games (Hordeshot, Shatter, Rockdrift, Wyrm) are the first installer extensions ([EXT-001](#ext-001-installer-extensions-menu-sdk-windows-signed-compressed-feed)): not on the ISO, downloaded from a signed compressed feed when chosen from the Extensions menu and run in their own windows, hash-verified, capability-scoped and failure-isolated, stopped by the install screen when the installation finishes or fails or a pairing request needs the operator, and suspended while another window shows ([installer-extensions.md](../installer-extensions.md)). Verified on Linux and on FreeBSD 16.0-CURRENT (a plugin started as root runs as `nobody`, unable to write or fork). Not verified: play on a `vt(4)` console or real hardware, the feed published on GitHub, or the exact-image runs the evidence below requires.
- **Evidence:**
  - [ ] Exact-image native FreeBSD runs launch every game during different
    network, disk, package and finish stages and preserve installation integrity
    and desktop results equal to a no-game control.
  - [ ] vt(4), graphical installer, tmux input ownership, resize, 16-color,
    reduced-motion, mute/no-device, prompt preemption and crash recovery pass.
  - [ ] Measured CPU, memory and elapsed-time overhead is bounded with no
    material INSTALL-PERF-001 regression; asset/license provenance and an audit
    for absent third-party ROMs/assets are retained.

### [ ] EXT-001 — Installer extensions: menu, SDK windows, signed compressed feed

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#161](https://github.com/jordanhubbard/daemonarchy/issues/161)
- **Owner:** installer and release Components
- **Direction:** Generalise the games into installer extensions: install-time plugins that do work inside the installer when the user chooses them. The installer gets an Extensions menu; every run has its own tmux-compatible window; extensions are downloaded from GitHub at install time, never carried on the ISO.
- **Conclusion:** The installation stays authoritative: extensions never read or change progress, prompts or the outcome, and the installation preempts them. Distribution is compressed, content-identified and signed with the repository key the image already pins, verified before anything runs.
- **Depends on:** VISUAL-SDK-001; the package-repository signing key already pinned on the image.
- **Completion prerequisites:** none
- **Implementation:**
  - [x] SDK windows (open, close, resize, select, list, title, with resize and close events), host-mediated and bounded, with tmux, inline-panel and refusing backends ([visual-sdk.md](../visual-sdk.md)).
  - [x] The Extensions menu (name, description, size, source, network needed), reachable from the welcome/options screen, the progress screen and tmux; every run in its own window; the games as its first category ([installer-extensions.md](../installer-extensions.md)).
  - [x] Bundle format, compressed index, signing and verification (size, SHA-256, signature, bounded decompression, safe extraction, manifest against the signed index), the builder and the staging tool, and fetch with time and bytes in the install trace ([extension-feed.md](../extension-feed.md)).
  - [x] The four games out of the ISO and into the feed.
  - [ ] Publish the staged feed (`extensions-16-amd64-1.4.1`, `extensions-16-aarch64-1.4.1`) as non-latest releases signed with the release key, and record its asset table.
  - [ ] Decide and, if wanted, build an SDK form layer so `gum` prompts can be replaced one screen at a time (see the decision in installer-extensions.md).
- **Evidence:**
  - [ ] An install from the exact image against the published feed: choose a game, see the download and verification, play it in its own window, the install result unchanged; once with the network blocked, showing the offline message; once with a corrupted bundle, refused.
  - [ ] The same on the MSI and the MacBookPro16,1, on the `vt(4)` console and over SSH.

### [ ] EXT-002 — Sandboxed Lua extensions for content we did not write

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. 1.5.0 shipped the API 1.5 Lua runtime and fish-tank source, but exact-image sandbox and published-feed play evidence remains open.
- **Owner:** installer Component with the visual SDK
- **Direction:** Let the installer run an extension whose code is not ours (a community toy or game published from a release page) without trusting it: a Lua entry file in a real sandbox, loaded through the same manifest, signed feed, menu, windows and preemption as the Python extensions. Retire the "not a sandbox for hostile code" caveat for this kind of content.
- **Conclusion:** Additive to 1.4.1: SDK API 1.5 only adds `Audio.blip` and the `.lua` entry type; the four Python games, the feed and the trust model are unchanged. GAME-001's four games are already the shipped Python games; this is not a second games portfolio.
- **Depends on:** EXT-001, VISUAL-SDK-001.
- **Completion prerequisites:** none
- **Implementation:**
  - [x] The Lua runtime: 64x40 pixel surface, process-isolated sandbox with limits, host-validated protocol, held-key input, the `.lua` manifest rules, `Audio.blip` and the player's `blip` message, and the fish tank as the first Lua extension, with tests ([sandboxed-extensions.md](../sandboxed-extensions.md)).
  - [ ] `cap_enter` in the child on FreeBSD, and confirm `flua`, `RLIMIT_AS` and the root-to-`nobody` drop on the exact image.
  - [ ] Publish the fish tank in the feed; an authoring guide; decide whether third-party content uses a separate signing key from the package repository.
  - [ ] A read-only "progress" capability, if wanted.
- **Evidence:**
  - [ ] An escape-attempt suite and a runaway/flood suite run on the exact image as root, showing the extension dies as a failed result and the install is unchanged.
  - [ ] The fish tank played from the published feed on a `vt(4)` console, over SSH and in tmux.

### [ ] VISUAL-SDK-001 — Extract a reusable installer visual SDK and plugin runtime

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#139](https://github.com/jordanhubbard/daemonarchy/issues/139)
- **Owner:** installer and desktop Components
- **Direction:** Extract the shared rendering, effects, input and audio presentation surface into a supported standard SDK, then load installer animations, visualizers and games as versioned plugins.
- **Conclusion:** Keep installation state and privileged operations outside the SDK; plugins consume immutable observations through capability-scoped APIs, are preemptible and failure-isolated, and the SDK must work in a non-installer host. The installer must use the SDK for all of its own visualization (welcome, progress, animations, effects and prompts' presentation), so the installer is the SDK's first and most demanding consumer: no installer-private renderer, graphics/effects implementation or parallel presentation tree may remain beside it. A third-party widget or graphical toolkit may be an SDK backend or host integration, but it is not an exemption from the public capability and lifecycle contracts.
- **Depends on:** UI-001, LIVE-001
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Specify a versioned public API for scenes, layout, palette and terminal
    capability negotiation, animation timelines, transitions, particles and
    effects, text and graphical drawing, resize, reduced motion, input actions
    and non-blocking audio cues. Keep progress mutation, target writes, root
    operations and installer-private state out of the API.
  - [ ] Package the SDK independently with API documentation, compatibility and
    deprecation policy, examples and an ordinary non-installer sample host. The
    vt/ANSI and graphical backends must implement the same capability model;
    small/16-color terminals, serial/headless contexts and mute/no-device modes
    remain explicit rather than silently approximated.
  - [ ] Define content-identified, versioned plugin manifests and discovery,
    compatibility negotiation and load/start/suspend/resume/preempt/stop
    lifecycle operations for animation/effect, visualizer and game plugins.
    Search roots are explicit and trusted; the privileged installer never
    imports ambient or user-controlled executable content into its process.
  - [ ] Isolate plugin failure and bound CPU, memory, frame rate, storage, input
    and audio ownership. Critical prompts, diagnostics, failure and completion
    preempt content immediately. Unsupported API versions, undeclared
    capabilities, malformed assets and path escapes refuse without affecting
    the host.
  - [ ] Migrate installer visuals and the GAME-001 portfolio to the SDK and
    plugin contracts without keeping a parallel installer-private rendering
    tree. Preserve original asset/code/license provenance and independently
    owned package and uninstall boundaries.
- **Progress:** SDK 1.4 is in the tree ([visual-sdk.md](../visual-sdk.md)): capability negotiation, canvas and screens (overlay and alternate screen), layout, motion and effects, input actions, audio cues, scenes, the plugin runtime, arcade helpers, host-mediated windows (open, close, resize, select, list, title), `ansi` helpers, a sample host that is not the installer, and 43 unit tests. The install screen, its flourishes, the welcome frame and the logo, the log and diagnostics views and the Extensions menu all draw through it; `tests/installer-sdk-audit.py` allows only the listed remaining escape sites and fails on new ones. The remaining `gum` prompt presentation, optional `ttfx` welcome effect, install-log colour prefix and live-desktop GTK installer are transitional extraction gaps, not accepted permanent exceptions ([installer-extensions.md](../installer-extensions.md)); each must move behind an SDK backend/host contract or be removed before VISUAL-SDK-001 completes. Verified on Linux and (SDK, plugin, window and installer-extension suites) on FreeBSD 16.0-CURRENT; not on a `vt(4)` console, serial or SSH on real hardware.
- **Evidence:**
  - [ ] Native FreeBSD exact-image tests prove plugin discovery, version and
    capability refusal, lifecycle/preemption, resize and backend changes, input
    isolation, crash/timeout/resource-limit recovery and immutable installer
    progress across vt(4), tmux/SSH and the graphical installer.
  - [ ] An independently installed non-installer consumer renders representative
    animations and effects through the public SDK; packaging, upgrade
    compatibility, documentation and complete uninstall pass independently of
    the installer.
  - [ ] Exact-image comparison retains install integrity and completion with
    bounded SDK/plugin CPU, memory, storage and elapsed-time overhead and no
    material INSTALL-PERF-001 regression.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/installer-sdk-audit.py` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `tests/installer-sdk-audit.py`.

### [ ] BUILD-001 — Cut FreeBSD source, ports, ISO and release-cycle time 10x with Literate AI

- **Framework issues:** [#234](https://github.com/jordanhubbard/literate-ai/issues/234), [#235](https://github.com/jordanhubbard/literate-ai/issues/235), [#236](https://github.com/jordanhubbard/literate-ai/issues/236), [#74](https://github.com/jordanhubbard/literate-ai/issues/74), [#93](https://github.com/jordanhubbard/literate-ai/issues/93), [#4](https://github.com/jordanhubbard/literate-ai/issues/4), [#5](https://github.com/jordanhubbard/literate-ai/issues/5), [#67](https://github.com/jordanhubbard/literate-ai/issues/67) (see [the plan](release-1.5.1.md#framework-issues-for-the-140-gaps)); the framework tracks them under its 1.4.0 work.
- **Detailed plan:** [1.5.1 plan: build speed and framework-executed goals](release-1.5.1.md#build-speed-and-framework-executed-goals-deferred-from-150)
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release engineering, native Component lifecycle and the framework boundary
- **Direction:** Decrease the time to compile all of FreeBSD src, FreeBSD ports and the ISO mastering process using every applicable Literate AI feature, upgrade Literate AI to version 1.4 (top of tree) in daemonarchy, daemonarchy-src and daemonarchy-ports (daemonarchy-desktop is already bound; no other repository), gated on framework 1.4.0 because COMP-001, PERF-002, DEV-001 and RELEASE-001 depend on it, and improve the entire release engineering cycle by 10x.
- **Conclusion:** Baselines come first and are recorded with where they were measured. The 10x target applies to the end-to-end cycle from "main frozen" to "published and verified", on equivalent gates and with no omitted test, package or signature. It is delivered by the mechanisms of ADOPT-002, COMP-001, PERF-001, PERF-002, DEV-001 and SRC-001 (verified cache and incremental native builds, parallel workers, scripted key windows, parallel QA), which stay open and keep their own acceptance. 1.4.2 did not deliver any build-efficiency gain: none of those items ran natively under Literate AI in 1.4.2.
- **Depends on:** ADOPT-002, COMP-001, SRC-001, DEV-001, PERF-001, PERF-002 (framework issues [#74](https://github.com/jordanhubbard/literate-ai/issues/74) and [#93](https://github.com/jordanhubbard/literate-ai/issues/93) gate COMP-001)
- **Implementation:**
  - [ ] Record the baselines named in the plan, each with host, revision, vCPU, memory, clean or incremental, and run count; mark every figure the repository has no measurement for.
  - [ ] Upgrade Literate AI to 1.4.0 in daemonarchy, daemonarchy-src and daemonarchy-ports through reviewed Standard rebinds, with the roadmap goal manifest and `Release target:` lines the framework requires; qualify each repository's `litai verify` afterwards. Prepared as read-only plans and a draft change; applied only once 1.4.0 exists.
  - [ ] Deliver the per-stage mechanisms with measured results against the plan's targets.
  - [ ] Measure the end-to-end cycle on a release rehearsal and a real release.
- **Evidence:**
  - [ ] Baseline records, per-stage and end-to-end results, and the 10x comparison on equivalent gates are retained with exact inputs; correctness (tests, signatures, artifact identity) is identical to the baseline cycle.

### [ ] DESKTOP-001 — Ship the desktop launchers and menu entries in the daemonarchy-desktop package

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 image still contains overlay-owned launchers; package ownership and upgrade delivery were not established.
- **Owner:** installer overlay and the daemonarchy-desktop repository (`x11-wm/daemonarchy` in daemonarchy-ports)
- **Direction:** Move the desktop-style launchers and menu entries that live in the installer overlay into the daemonarchy-desktop package, so users receive fixes through `pkg upgrade` without a new ISO.
- **Conclusion:** Today the overlay carries `daemonarchy-cudalab`, `daemonarchy-wine` and `daemonarchy-steam` (in `overlay/usr/local/bin/`), their `.desktop` files and SVG icons and the System > FreeBSD menu entries (`overlay/usr/local/share/daemonarchy-installer/`), while the desktop repository carries a different `omarchy-menu.jsonc` and `x11-wm/daemonarchy` installs that one. The installer places the overlay copies on the system, so a fix reaches users only with a new image. Which copy wins on a given system, and whether the overlay's wine, steam and cudalab entries and the README's statement that Linux-only applications are withheld until Linuxulator qualification agree, are not yet established.
- **Depends on:** the daemonarchy-desktop project binding and a port revision that pins the new desktop commit (daemonarchy-ports).
- **Implementation:**
  - [ ] Inventory every launcher, `.desktop` file, icon and menu entry in the overlay, the desktop repository and the port, and record which copy a fresh install and an upgraded system actually use.
  - [ ] Move the launchers, desktop entries, icons and menu entries into daemonarchy-desktop and have `x11-wm/daemonarchy` install them; remove the installer's overlay copies and their installer steps.
  - [ ] Move the tests with them (`tests/windows-launchers.sh`, `tests/cudalab-launcher.sh` and the Wine and Steam install checks) to run against the package contents, keeping the installer's integration checks.
  - [ ] Reconcile the Cudalab wording: the desktop repository already shows Cudalab only when its optional launcher is installed and withholds unqualified Linux applications from the menu, while the README says they are withheld until Linuxulator qualification. One statement, matching the shipped behavior, in the README, [the application policy](../freebsd-application-policy.md) and [the Windows apps note](../windows-apps.md).
- **Evidence:**
  - [ ] A fresh install delivers the launchers, entries and icons from the package, and a `pkg upgrade` of an existing system delivers a changed launcher without a new ISO; both are shown on exact artifacts.
  - [ ] The overlay copies are gone from the installer tree, the moved tests pass in the package's checks and the installer's, and the documentation states the Cudalab and Linux-application behavior once.

- **Status (2026-12-24):** Paths named above that are no longer on main: `overlay/usr/local/bin/`, `overlay/usr/local/share/daemonarchy-installer/`, `tests/windows-launchers.sh`, `tests/cudalab-launcher.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `overlay/usr/local/bin/`, `overlay/usr/local/share/daemonarchy-installer/`, `tests/windows-launchers.sh`, `tests/cudalab-launcher.sh`.

### [ ] NETUP-001 — Upgrade an installed system's base, kernel, modules and boot files over the network

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01 after the network-upgrade assertion was checked; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** installer, secure-boot maintenance and release engineering
- **Direction:** Let an installed system move from release N to N+1 with no ISO, including a change of FreeBSD snapshot or ABI: a signed, versioned base and kernel feed (pkgbase packages or a signed set bundle, published as GitHub release assets like the application feeds), the matching kernel-module packages, the signed Secure Boot boot bundle and module inventory, and the EFI loader and ESP files, applied through one supported command into a new ZFS boot environment with rollback.
- **Conclusion:** Today only application packages upgrade over the network. `daemonarchy-secureboot stage` and `activate` (`secureboot/maintenance.py`) are a development tool for same-snapshot boot maintenance, with a whitelist of known source commits, and the 1.1-era evidence is development-authority QEMU only. No base, kernel or pkgbase feed is published, a feed built for a newer OSVERSION is refused on an older base (`scripts/adopt-candidate-packages.sh`), and kernel-module packages are locked to the signed snapshot. See [the upgrade model](https://github.com/jordanhubbard/daemonarchy/blob/release/1.6.2/HACKING.md#the-upgrade-model-today).
- **Depends on:** SRC-001 (owned, repeatable base and pkgbase outputs) for any new-snapshot upgrade; not for a same-snapshot one.
- **Implementation:**
  - [ ] Decide the artifact: pkgbase packages in a signed feed, or a signed base-and-kernel set bundle; record the decision with the ABI and `OSVERSION` rules (what is a same-snapshot update, what needs a new base).
  - [ ] Publish it per release and architecture, signed with the pinned key, listed in the release record and verified by `scripts/verify-release-assets.py`.
  - [ ] One command (`daemonarchy upgrade`) that creates the boot environment first, installs base, kernel, matching module packages and boot files into it, checks the signed manifests, activates for the next boot only after every check passes, and leaves the running environment bootable; refuse and report on an OSVERSION or module mismatch rather than partial work.
  - [ ] Update the loader and ESP files and the signed manifests in the same transaction, including ZFS pool feature and boot-code compatibility checks.
  - [ ] Firmware sets that ship with the image (for example the Apple BCM4364 set) update or are explicitly out of the upgrade's scope, stated.
- **Evidence:**
  - [ ] A same-snapshot upgrade (for example 1.4.1 to 1.5.x, which share OSVERSION `1600029`) and a new-snapshot upgrade pass on exact published artifacts under enforced Secure Boot, ZFS and GELI, with the rollback exercised after an injected failure at each stage.
  - [ ] Documentation states which releases can upgrade without an ISO and which cannot.

- **Status (2026-12-24):** Paths named above that are no longer on main: `scripts/adopt-candidate-packages.sh` removed in #1131 (MONO-001, retired the 1.6-only trees from main). Still present on `origin/release/1.6.2`: `scripts/adopt-candidate-packages.sh`.

### [ ] NETUP-002 — Update trust over the network: package key and Secure Boot certificate rotation

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** release engineering and secure boot
- **Direction:** Let an installed system accept a new package-signing key and a new Secure Boot certificate from a signed, authenticated update, without reinstalling, keeping the old trust until the new one has been proven.
- **Conclusion:** The 1.3.1 rotation was handled by shipping a new image and a separate feed: [the rotation record](../package-repository-key-rotation-1.3.1.md) preserves the old feed for systems that trust the old key, and [secure-boot.md](../secure-boot.md#update-and-recovery-contract) says certificate rotation and a loader-protocol change need a separately qualified migration. No in-band trust update exists.
- **Depends on:** NETUP-001
- **Implementation:**
  - [ ] Design key rollover: the new public key is delivered signed by the old key (or by a threshold), the old key stays trusted until the new one has verified a feed, and a revoked key can be removed.
  - [ ] Secure Boot certificate rotation through the signed maintenance path, adding the replacement before switching, preserving OEM entries, with a tested revocation.
  - [ ] Record the custody and recovery requirements without putting any key in the repository.
- **Evidence:**
  - [ ] An installed system rotates its package key and its boot certificate over the network on exact artifacts, a feed signed only by a revoked key is rejected, and a failed rotation leaves the old trust working.

### [ ] NETUP-003 — Qualify upgrade paths on exact artifacts

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** release QA
- **Direction:** Make upgrade acceptance part of every release: install the previous published release, upgrade to the candidate through the supported path, and compare against a fresh install.
- **Conclusion:** No upgrade was accepted for 1.4.0 or 1.4.1 ([1.4.1 notes](../release-1.4.1.md#upgrading), which list image-based upgrade and rollback as not done). The last accepted application-package upgrade and rollback is the 1.1 record ([testing-1.1-upgrade.md](../testing-1.1-upgrade.md)), on development artifacts. The 1.5.0 release carries a rebuilt Wi-Fi module and a re-signed boot bundle on an unchanged snapshot, and no installed 1.4.1 system has been taken to it.
- **Depends on:** NETUP-001
- **Implementation:**
  - [ ] A scripted upgrade matrix in the QA tooling: previous release to candidate, amd64 and aarch64, plain and GELI, enforced and off Secure Boot, with failure injection (interrupted download, bad signature, module mismatch, power loss) and rollback.
  - [ ] Physical upgrade runs on the MSI and the MacBook for each release that claims an upgrade path.
- **Evidence:**
  - [ ] Retained upgrade records for each supported pair of releases on exact published bytes; a release that has no accepted upgrade path says so in its notes.

### [ ] FORK-001 — Let another developer fork the repositories and publish their own installer, packages and feeds

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** installer, release engineering and documentation
- **Direction:** Make the installer, package feeds, extension feed and release scripts configurable from one place, so a fork changes a small, documented set of values (owner and repository, feed tags, signing and pinned keys, checkout sources) instead of editing code, and write the fork guide.
- **Conclusion:** A fork is possible but not easy. The repository, feed URLs and some validation patterns are hard-coded to `jordanhubbard/daemonarchy` in the installer and image scripts, the pinned public key is a committed file, there is no fork guide, and the build needs a FreeBSD builder with poudriere. The checklist is in [Forking Daemonarchy](https://github.com/jordanhubbard/daemonarchy/blob/release/1.6.2/HACKING.md#forking-daemonarchy).
- **Depends on:** none for the guide; NETUP-001 for upgrade feeds of a fork.
- **Implementation:**
  - [ ] One configuration (owner, repository, feed tags, key paths, checkout remotes) read by `build-iso.sh`, the installer, `pkg-repo.sh`, the feed scripts and the release scripts; remove the hard-coded `jordanhubbard` URLs and the validation patterns that pin them.
  - [ ] A fork guide: generate keys, build the ports with poudriere, publish the feeds to the fork's GitHub releases, build and test an ISO, and what a fork does not inherit.
  - [ ] An example fork CI that runs the repository's static and documentation tests without the builder, and a dry-run of the publish scripts against a test repository.
  - [ ] State what a fork must keep (licenses, trademark notices, the Omarchy and FreeBSD credits).
- **Evidence:**
  - [ ] A clean fork under another GitHub account builds an installer, publishes signed feeds to its own releases, installs from them and upgrades from them, with no edit to source code beyond the configuration file; a test fails if a `jordanhubbard` URL reappears outside the configuration and documented defaults.

### [ ] SIGN-001 — One signing session per release: stop the key-window churn

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 notes describe the signing process, but `verification/release-1.5.0.json` does not contain the operator command count or signing wall-clock time required by this item's acceptance. Preserve the published record; demonstrate and record the one-session result on the next release.
- **Owner:** release engineering; parent and related item BUILD-001 ("improve the entire release engineering cycle by 10x")
- **Direction:** Make signing a single, planned operator action per release, with no key material ever handled by an agent.
- **Conclusion:** During 1.5.0 preparation the operator ran six key windows by hand. The cause was process and policy as much as security: three windows were avoidable, one was a genuine QA finding, and the rest were needed once the order was wrong. The record and options are in [the 1.5.0 plan](release-1.5.0.md#sign-001-one-signing-session-per-release). **Operator decision, 2026-11-03: option A**, a process rule (freeze signed inputs, finish QA, sign once). The published 1.5.0 release record lacks the count and timing needed to close this item; apply and measure option A for 1.5.1. Options B, C and D need a separate operator decision.
- **Depends on:** none (option A is a process, no code).
- **Implementation:**
  - [ ] Follow option A for the 1.5.1 signing: freeze every signed input (boot tree files, feeds, extension feeds, release label), finish QA, then sign once. The rule is documented in [HACKING.md](https://github.com/jordanhubbard/daemonarchy/blob/release/1.6.2/HACKING.md#one-signing-session-per-release) and [mastering-1.5.0.md](../mastering-1.5.0.md#one-signing-session-per-release-the-rule).
  - [ ] Record the operator signing command count and wall-clock time in the 1.5.1 release record.
  - Not in 1.5.0: options B (one manifest-driven window script), C (a signing service) and D (a simplified policy) remain recorded in the plan for a later release; any of them needs a new operator decision, and any code needs throwaway-key tests only (`tests/key-windows-design.sh`).
- **Evidence:**
  - [ ] The 1.5.1 release is signed in one signing session after inputs were frozen and QA finished, and its release record shows the operator command count and wall-clock time.
  - [ ] No agent read, copied, moved or printed key material in that release (the key-window design checks and the session record agree).

### [ ] TREE-001 — Browse /usr/src and /usr/ports on the system as nested HTML cards

- **Priority:** P3
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** Literate AI surfaces and the Daemonarchy source and ports Components
- **Direction:** Generate, on the installed system and with `litai`, an HTML tree explorer for `/usr/src` and `/usr/ports`: one nested card per directory with a top-level `index.html`, so a user can browse the trees offline.
- **Conclusion:** This is a new literate-ai surface, so an ADR comes first. Research summary (2026-11-03): today literate-ai has six single-file, project-scoped views and no per-directory cards; its limits are 64 MiB, 256 bindings, 4096 records and 128 requests, which a tree of this size exceeds. It cannot be built into the signed checkout packages, because generating files there would dirty `git status` and force a signing window. It must therefore be generated on the system, on demand, outside the checkouts.
- **Depends on:** [COMP-001](#comp-001-model-complete-freebsd-source-and-ports-trees-as-components) and framework issue [#235](https://github.com/jordanhubbard/literate-ai/issues/235) (per-unit packages and tree-aware transport); LITAI-PKG-001 to have `litai` on the system.
- **Implementation:**
  - [ ] Write the ADR: the new view's contract, output location outside the checkouts, how it respects the framework limits (paging or sharding), and regeneration.
  - [ ] Implement the surface in literate-ai and the generation command; nested cards per directory and a top-level `index.html`.
  - [ ] Wire it to the installed system's `/usr/src` and `/usr/ports` checkouts without modifying them.
- **Evidence:**
  - [ ] On an installed image, the explorer is generated for both trees, `git status` of both checkouts stays clean, the limits are met or paged, and the output opens offline in a browser.

### [ ] MON-001 — Worker activity monitor and graphical package browser on the installer visual SDK

- **Priority:** P3
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** installer visual SDK (`daemonarchy_visual`) and release engineering
- **Direction:** A worker activity monitor (jobs and actions with progress, network and disk I/O) and a graphical package browser and inspector, both built on the `daemonarchy_visual` installer SDK.
- **Conclusion:** A worker telemetry feed has to exist first: job and action progress, network I/O and disk I/O per worker. Rendering today is terminal only. The package browser is separate from the GTK package manager of [GUI-001](#gui-001-deliver-a-colorful-fast-graphical-package-manager) and should share its plan and catalogue data, not duplicate them.
- **Depends on:** a worker telemetry feed (defined here as the first step); [VISUAL-SDK-001](#visual-sdk-001-extract-a-reusable-installer-visual-sdk-and-plugin-runtime); WORKER-001 for workers to observe.
- **Implementation:**
  - [ ] Define and implement the worker telemetry feed (job and action progress, network and disk I/O) with its schema and retention.
  - [ ] Build the worker activity monitor on `daemonarchy_visual`, terminal rendering first.
  - [ ] Build the graphical package browser and inspector on the same SDK, sharing GUI-001's catalogue and plan.
- **Evidence:**
  - [ ] The monitor shows live progress and I/O from real workers during a build; the browser lists and inspects packages from a signed feed; both run on the exact image.

### [ ] LITAI-PKG-001 — Ship Literate AI as a port and package so users run src/ports operations with litai

- **Priority:** P2
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** daemonarchy-ports and the Literate AI framework
- **Direction:** Provide literate-ai itself as a FreeBSD port and a package in the Daemonarchy feeds, so users can run source and ports operations with `litai` on their own system.
- **Conclusion:** Today litai is a developer runtime built side by side from a framework tag. Shipping it as a port makes TREE-001 and any user-run build usable. It follows the framework's own release (v1.3.1 is the latest) and the port rules of daemonarchy-ports.
- **Depends on:** a framework release suitable for packaging; daemonarchy-ports.
- **Implementation:**
  - [ ] Write the port (dependencies, license, plist) and build it for amd64 and aarch64.
  - [ ] Add it to the package feeds with the signed feed workflow and the installer's package lists, if the operator wants it in the default image.
  - [ ] Document the user-run `litai` operations on `/usr/src` and `/usr/ports`.
- **Evidence:**
  - [ ] `pkg install` of the package on an installed image runs `litai` successfully against the system's checkouts; the package is in the signed feed and its version is pinned to a framework release.

### [ ] MONO-001 — Merge src and ports into a unified modular monorepo in daemonarchy

- **Priority:** P0
- **Owner:** whole product, every repository
- **Direction:** Eliminate all distinction between src and ports for 1.7 by consolidating kernel, Linux ABI, Linux driver loader, drivers, core runtime, packages, desktop integration, profiles and image assembly into a single Bazel + Nix + Literate AI monorepo in daemonarchy.
- **Conclusion:** Phase 0/1 started on 2026-12-20 after operator confirmation of the five unification decisions (unified /usr prefix with compat symlinks, folding daemonarchy-desktop and omarchy-freebsd while fetching omarchy externally, amd64 + aarch64 targets, snapshot-only import archiving legacy repos for 1.6.x maintenance, and curated-then-complete package migration).
- **Depends on:** REL170-001
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Stand up unified //build/{rules,nix,toolchain,sysroot,cache,fetch} core with PkgOutputInfo, nix_pkg and nix_system_index; import //kernel (with //pkgs/kernel/linuxabi and //pkgs/kernel/linuxdrv KBI contract), //drivers/{native,linux} and //boot; migrate deduplicated //pkgs/<domain>/<name> closures, //profiles and //images; unify Literate AI 1.5.2 Component ownership and archive legacy 1.6.x split repos.
  - [x] Nix layer and world wiring of the import (slice `nix`, `build/gen_world_members.lua` (`--check`), `nixtool check` (`build/tools/check.cc`); see [import mechanics](monorepo-import-mechanics.md#slice-nix-and-the-world-wiring-glue-for-every-slice)); proposal for layout-independent Nix and cache keys: [component identity](component-identity-namespace.md) (design only, awaiting operator decision)
  - [ ] Import status of every FreeBSD base directory and what is left: [import status](monorepo-import-status.md)
  - [ ] Required closure and import priorities: the closure is the union of the `base` and `desktop` manifests; `build/closure/closure.py` (retired 2026-12-24; `//build/closure:check_targets` is the check that remains) reported where each root and `//:world` member stands (imported, in an open pull request, slice not landed, unconverted, left behind). Status at 2026-12-20 and the import order: [required closure](monorepo-closure.md). Decided by the operator on 2026-12-20: chromium (amd64) and epiphany (aarch64) ship in the first desktop closure; kernel-module ports go under `//drivers`; `daemonarchy-pkg` and `octopkg` are replaced by the shims, not imported; the Nix package manager comes from the `sysutils/nix` port; the import order is confirmed. Of 2,048 world-tier members, 632 are on main, 954 are in open pull requests (kernel modules, CTF tools, hostapd), 58 are left behind on purpose and 404 are not started (lib 181, sbin 89, usr.bin 41, bin 37, krb5 33, cddl 18, secure 5); 48 of 51 manifest roots are ports that are not yet converted.
  - [ ] Super-source tree and NixOS-style lockfiles (decided by the operator on 2026-12-20; specification and agent alignment checklist in [monorepo-supersource-architecture.md](monorepo-supersource-architecture.md)): retire the transitional `port_build` / `PortInfo` / `nix_port` (`/usr/local`) pipeline rather than shimming it with `src_port.bzl`; keep real C/C++/system/desktop third-party components unpacked and pre-patched directly in-tree (no opaque tarball+patch wrappers and no `git submodule` indirection) emitting `PkgOutputInfo` under unified `/usr`; prune language-ecosystem module wrappers (`py-*`, `p5-*`, `rubygem-*`) into digest-pinned lockfiles under `build/deps/` plus native overrides under `build/deps/overrides/`. Primary-source audit (`build/fetch/audit_supersource.py` -> [`monorepo-supersource-manifest.tsv`](monorepo-supersource-manifest.tsv)) classifies all 2,949 converted ports: 2,201 `prune_to_lockfile`, 54 `lockfile_with_override`, 23 `leaf_app_lockfile` (Cargo/Go leaf apps), and 671 `unpack_super_source`.
  - [ ] Default-enabled closure of base and desktop (operator 2026-12-21: no MTA and no `share/mk` by default): per-component table, owners, blocking dependencies and the items no open PR covers are in [default closure](default-closure.md), regenerated with `build/closure/default_closure.py`; tcp_wrappers is not needed by any default component.
- **Evidence:**
  - [ ] Pending: unified Bazel + Nix build/index tests and Phase 1 vertical slice on macOS/Linux/FreeBSD, followed by amd64 and aarch64 native kernel/package/ISO/Docker/driver QEMU and hardware acceptance receipts.

### [ ] BOOT-001 — Replace stand/ with a minimal EFI loader that boots Nix generations (amd64 and arm64)

- **Priority:** P0
- **Owner:** whole product (boot, kernel, installer, release signing)
- **Direction:** `stand/` is not imported into the monorepo. Replace it with a new minimal UEFI loader written in C with the hermetic clang (operator decision 2026-12-20: option B of [the boot path scoping](boot-path-replacement.md), in C), built by Bazel for `amd64` and `arm64`. It reads one boot entry per Nix generation from the EFI system partition, implements only the FreeBSD kernel handoff (ELF load, `modulep` metadata, kernel environment, EFI memory map, ACPI or FDT, framebuffer), and needs no ZFS reader because the generation-switching tool places each generation's kernel and modules on the partition. ZFS boot environments stay supported through `vfs.root.mountfrom`.
- **Conclusion:** The scoping document (read, counted and reasoned from `stand/` sources; nothing built or booted yet) puts the protocol core at about 10,000 to 12,000 of `stand/`'s 145,000 lines and estimates 4,000 to 7,000 lines of C for the new loader (an estimate). Option A (vendoring a native build of the current loader) is kept only as a time-boxed fallback. Third-party loaders cannot supply the handoff and only chainload `loader.efi`. Rust is not chosen: the plan restricts external ecosystems below `//build` and allows audited `no_std` Rust only under `//pkgs/kernel/linuxdrv` and `//drivers/linux`. Netboot, BIOS, i386, the Forth and Lua interpreters and UFS/ext2/cd9660/NFS/GELI readers are dropped.
- **Depends on:** MONO-001, SIGN-001
- **Acceptance decisions:** completion still requires the operator decisions listed in the scoping document (entry size and garbage collection, ZFS built in or preloaded, GELI, the boot-manifest signature scheme and verifier, firmware Secure Boot on the T2 MacBook, licence policy, which Linux drivers are preloaded). These are acceptance requirements, not work-ID dependency references.
- **Implementation:**
  - [ ] P0: specification of the entry format and the handoff, and the open decisions closed.
  - [ ] P1: amd64 loader in QEMU with a ZFS root mounted by name, as a `bazel test`.
  - [ ] P2: arm64 loader in QEMU with both ACPI and FDT.
  - [ ] P3: generation switch, rollback and failed-boot fallback.
  - [ ] P4: verified boot (kernel, modules and manifest) with release-step signing and a tamper-refusal test; keys stay off build hosts (SIGN-001).
  - [ ] P5: lab hardware (MSI Raider, MacBookPro16,1, Raspberry Pi 4 and 5); no Alt+Fn keys.
  - [ ] P6: the hardware bring-up experiment loop and network console on the new loader; retire the 1.6 loader.
- **Evidence:**
  - [ ] Pending: P1 to P6 receipts. Today only the scoping document exists.

### [ ] CRASH-001 — Opt-in anonymous issue filing for installation and runtime defects in Daemonarchy software

- **Priority:** P1
- **Owner:** installer, desktop, core runtime
- **Direction:** Offer two opt-ins, one at install time and one at run time, that file a GitHub issue against the `daemonarchy` monorepo when a hardware or software defect is met. Nothing is ever filed without the user's explicit confirmation of the specific report. Operator request, 2026-12-20.
  - **Installation:** the installer asks once whether it may file an issue if the installation crashes or fails, or hits a hardware defect. A second, separate opt-in files a report when a specific hardware platform installs successfully, so that success is measured as well as failure. Both are off by default and can be changed later.
  - **Runtime:** a Daemonarchy crash manager watches only software the Daemonarchy project provides. Software that comes from external sources is not covered. When a covered program crashes, a desktop pop-up asks the user to confirm filing an issue for that crash. Without the confirmation nothing leaves the machine.
  - **Anonymity:** every report is scrubbed of personally identifiable information and anonymised before filing. The user can see exactly what will be sent before confirming.
- **Conclusion:** Request recorded; no design or code exists yet. Operator decisions of 2026-12-20: reports are filed with the user's own GitHub account, so each report waits in a local review queue until the user has set up and authenticated that account; de-duplication and the privacy disclosure are part of the feature; the other proposals below are accepted. The channel is therefore decided; no relay and no credential ship with the system.
- **Depends on:** MONO-001, the Daemonarchy installer (replaces `bsdinstall`)
- **Completion prerequisites:** none
- **Decisions:**
  - Scrubbing method: build each report from an allowlist of fields (hardware and platform identifiers such as PCI and USB ids, DMI product and board names, firmware version, kernel and package versions, symbolised stack trace, error and exit codes) instead of removing sensitive text from free-form logs. Never attach core dumps, memory, environment, command lines, home paths, hostnames, user names, network addresses, serial numbers, MAC addresses or disk labels. Log excerpts, if any, pass the same allowlist and a redaction filter, and the redacted text is shown to the user.
  - Filing channel (decided): the user submits each report with their own GitHub account. Authenticating is an extra step, so every confirmed report is stored in a local queue for review, already scrubbed, and nothing is sent. When the user later signs in to GitHub, the queue is shown for a final review and each report is filed only after the user approves it. The user can edit or delete a queued report at any time, and the queue has a size and age limit. No GitHub credential and no relay are shipped.
  - Duplicate handling: file one issue per crash signature (program, version, build id, top stack frames) and add a count or a comment to an existing issue instead of opening a new one.
  - Success reports: one per hardware platform and release, not per boot, labelled so they can be counted and filtered apart from defects.
  - Crash scope: the crash manager is part of the Daemonarchy base system and covers only packages from the Daemonarchy namespace.
  - Privacy statement: a plain description of what is collected, shown at the opt-in and linked from the pop-up, is part of the feature.
- **Implementation:**
  - [ ] Specification: report schema, the field allowlist, the scrubber and the privacy statement, with the open decisions closed.
  - [ ] Scrubber library with tests that seed reports with PII (user and host names, paths, addresses, serial numbers, MACs, tokens) and fail if any survives.
  - [ ] Installer: the two opt-ins and the failure and success report flows, with a preview before sending.
  - [ ] Crash manager and desktop confirmation pop-up for Daemonarchy-provided programs only.
  - [ ] Local review queue, the later GitHub sign-in step and filing with the user's own account; duplicate handling (search for an existing issue with the same signature before filing).
  - [ ] Settings to review and revoke each opt-in.
- **Evidence:**
  - [ ] Pending: scrubber test results, installer and pop-up receipts on amd64 and aarch64, and a filed test issue. Today only this entry exists.

### [ ] INSTALL-001 — The Daemonarchy 1.7 installer: install Nix package sets onto a new system

- **Priority:** P0
- **Owner:** installer
- **Direction:** Replace `bsdinstall` and the 1.6 distribution-set and `pkg` install path with a Nix-only installer (operator decisions, 2026-12-20). The installer fetches a signed set in the [DIST-001](distribution-format.md) format from local peers, S3 or GitHub, verifies it, unpacks it into `/nix/store` on a ZFS pool with boot environments, creates generation 1, and writes a boot entry per generation for the BOOT-001 loader. Until that loader exists it installs the 1.6 loader as a marked interim. amd64 and aarch64 only; `bsddialog` stays as an optional UI library; the CRASH-001 opt-ins are stored but nothing is filed.
- **Design and status:** [The installer's Nix backend](nix-installer.md), section "The 1.7 installer (INSTALL-001)".
- **Depends on:** DIST-001, MONO-001 (for the final package set), BOOT-001 (for the loader)
- **Implementation:**
  - [x] Plan model: configuration, catalog, disk layout, boot entry format (provisional) and dry-run output, a pure library in `pkgs/sysutils/daemonarchy-install` (`tests/installer-plan.py`).
  - [x] Package installation on a scratch target: fetch and verify a set with `dist.py`, signature check against public keys, unpack, file layout, generation 1, boot entry, configuration files, accounts, resume and rollback of a failed install (`pkgs/sysutils/daemonarchy-install`, `tests/installer-apply.py`). The disk commands were recorded by these tests; PR 4 ran them on virtual disks (next item).
  - [x] Front ends: unattended (configuration file) and interactive console (plain or `bsddialog`), with the progress events `progress-model.py` reads (`tests/installer-frontend.py`). The `bsddialog` path was tested against a fake only.
  - [x] End-to-end installs of a small test set (built from the build host: kernel, boot files, base; signed with a throwaway key) onto a blank 12 GiB virtual disk, amd64 and aarch64, and a QEMU boot of each result to the login banner with the **interim 1.6 loader** (`tools/installer-e2e`). Not done: a 1.7 package set, the BOOT-001 loader, a working login (the root password is a placeholder), installing from a medium.
  - [x] Distribution manifests (DIST-002 schema): catalog `manifest` and `default`, manifests on the medium and at the sources by digest, the spec's selection rule, trust through the signed set that names the manifest digest (a standalone signature is optional; unsigned or unbound manifests need explicit confirmation), the install record (`manifests.py`, `tests/installer-manifests.py`, QEMU installs from `profiles/base` on amd64 and aarch64 with sets made by `mkdist.py`; see `nix-installer.md`). Components are not offered yet.
  - [x] Monorepo source tree and migration (operator decisions 2026-12-21): `<pool>/monorepo` at `/usr/src` from a signed set or a git clone, no ports dataset, compatibility links generated from the taxonomy map (old `/usr/src` paths inside the tree, kept out of `git status` through `.git/info/exclude`, never over existing or tracked paths), `migrate-source` for installed machines (survey, snapshot, rename to `pre-mono` read-only under `/usr/old`, never destroys) with `--dry-run` (`source.py`, `migrate.py`, `tests/installer-source.py`; QEMU installs and a migration on amd64 and aarch64, see `nix-installer.md`). Not done: a real monorepo set, git clone, a migration front end.
  - [ ] Switch the installer medium and release documents to it (`docs/installer-reference.md`, getting started) when an image carries a set.
- **Evidence:**
  - [x] `python3 tests/installer-plan.py` (29 tests) and `python3 tests/installer-apply.py` (23 tests, with a real signed DIST-001 set) and `python3 tests/installer-frontend.py` (20 tests) pass on Linux (Python 3.15.2), FreeBSD amd64 and FreeBSD arm64 (Python 3.12.16). Not yet run under Bazel (`//tests:installer_plan_py`, `installer_apply_py` and `installer_frontend_py` are registered).
  - [x] Real receipts, 2026-12-20: amd64 install on a FreeBSD 16.0-CURRENT amd64 VM (`mdconfig` vnode disk, pool `dtest`) then QEMU/KVM with OVMF on Linux: kernel `Trying to mount root from zfs:dtest/ROOT/default`, then `FreeBSD/amd64 (e2e-amd64) (ttyu0)` and `login:`. arm64 install on a FreeBSD arm64 VM then QEMU/hvf with edk2 on a Mac: the same, `FreeBSD/arm64 (e2e-arm64) (ttyu0)`. The first attempts failed on four defects (see `nix-installer.md`), fixed in PR 4.
  - [x] Manifest-driven receipts, 2026-12-21: `profiles/base` set made by `disttool set --partial` (3 of 16 roots built), install by manifest digest, tampered manifest refused (exit 2), boot to the login banner on amd64 (QEMU/KVM) and aarch64 (QEMU/hvf).
  - [ ] Not evidenced: a Bazel run of the installer tests; the interactive front end with a real `bsddialog`; an install onto real hardware.

- **Status (2026-12-24):** Paths named above that are no longer on main: `tests/installer-plan.py`, `tests/installer-apply.py`, `tests/installer-frontend.py`, `tests/installer-manifests.py`, `tests/installer-source.py` removed in #912 (INSTALL-001 F5, the C++ installer replaced the Python engine).

### [ ] DIST-002 — Distribution manifests are first class and drive every distribution closure

- **Priority:** P0
- **Owner:** release engineering, installer
- **Direction:** A release engineer defines any distribution as a manifest and gets its DIST-001 set from it with one command; the installer consumes manifests at installation time, prompts for one if the medium has no default, and can download manifests and sets at install time (operator, 2026-12-20). The required 1.7 closure is the union of the `base` and `desktop` manifests. Spec: [distribution manifests](distribution-manifests.md).
- **Conclusion:** The schema, validator, composition, manifest-to-set tool and the draft `base` and `desktop` manifests exist with 30 tests. The signature messages for manifests and sets are provisional until SIGN-001.
- **Depends on:** DIST-001, INSTALL-001
- **Implementation:**
  - [x] Manifest schema, validator, composition (`includes`, `exclude`, components, per-arch roots, build dependencies kept apart), digest identity.
  - [x] `disttool` (was `mkdist.py`): manifest to resolved closure to DIST-001 set; the set records the manifest digest; the installer's `daemonarchy-profiles/1` catalog is written from manifests.
  - [ ] Closure tool that produces the package index from Bazel and Nix outputs ([closure](monorepo-closure.md)).
  - [ ] Installer: read the choice list, prompt when there is no default, components by hardware, manifest and set download, manifest digest check, record the installed manifest.
  - [ ] Manifest signing and the final signature messages (SIGN-001).
  - [ ] A Bazel rule that builds a set from a manifest.
- **Evidence:**
  - [x] `build/tests/test_manifest.py`, 30 tests pass on Linux (Python 3.15.2). FreeBSD runs: pending.
  - [ ] Pending: an installer run that installs from a manifest-derived set on amd64 and aarch64.

### [ ] HW-T2-001 — Qualify Linux T2 transport, USB and native audio support

- **Priority:** P1
- **Owner:** compatibility
- **Direction:** Use Linux T2 drivers where native FreeBSD support is incomplete or slow, preserving recovery and native desktop interfaces.
- **Conclusion:** Native PCI/ALSA adapters execute the Linux T2 stack, and the operator confirms built-in speaker output from a native application. Sustained playback, headphone output, USB/input and camera acceptance remain open. See the [implementation and evidence](t2-linux-compatibility.md).
- **Depends on:** MONO-001
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Add binary PCI/PCM adapters and native newbus/sound(4) backends, version checks and busy-unload guards.
  - [x] Pin the unmodified T2 binary separately and audit actual imports/CRCs on native FreeBSD.
  - [x] Implement measured amd64 foreign mutex/spin/completion semantics, CRC and per-symbol architecture checks; pass host sanitizers, native VM and three physical test cycles with old-provider ABI refusal.
  - [x] Add IRQ-safe callback leases, draining unload and failed-initializer cleanup/refusal; verify races with host sanitizers and kernel fixture tests.
  - [x] Implement measured flags=0 Linux timers with independently advancing jiffies, callback leases, synchronous cancellation/shutdown and unload guards; pass host sanitizers, native guest and three physical fixture cycles.
  - [x] Implement measured ordered/unbound workqueues and module resource cleanup; pass controller/native sanitizers, disposable kernel guest and three physical fixture cycles, including exit-time draining and failed initialization.
  - [x] Retain primary/threaded IRQ callback arenas through synchronous native teardown; add CRC-bound mailbox MMIO, fail closed for unsupported number-only IRQ registration, and pass sanitizer/guest/physical fixture checks.
  - [x] Implement PCI ABI 2 regions, canonical sibling references and registration/probe cleanup with unload admission closure; pass sanitizers, native QEMU BAR/failed-probe tests and three physical read-only NVMe reference cycles.
  - [x] Replace unrestricted coherent allocation/mask trampolines with checked Core DMA ownership and native PCI bus_dma tags; pass sanitizers, Linux-target ELF QEMU DMA roundtrip and DMA-only retained-buffer unload refusal/retry, then physical native-owner denial checks.
  - [x] Implement measured virtual-page handles, streaming DMA/sync and SG ownership/rollback with native bus mappings; pass sanitizers, three native Bazel tests, high-memory/32-bit-mask QEMU transfers, streaming-only unload refusal/retry and physical ownership checks.
  - [x] Implement ALSA ABI 2 stream locks, PCM callback leases/reentry and PCI pre-remove/card lifetime; pass sanitizers, native guest and three physical mock-backend cycles. Real native sound I/O remains unqualified.
  - [x] Replace raw GFP/cache forwarding with measured heap/vmalloc/page ownership, realloc preservation, IRQ-safe allocation/cleanup reserves and deferred frees; pass header checks, sanitizers, four native Bazel tests, final guest and three physical fixture cycles.
  - [x] Fix Linux START/STOP mapping and native getptr locking; qualify real sound(4) DSP writes with a synthetic Linux PCM sink, exact 65,536-byte comparison, sleeping trigger, open-client unload refusal/resume and cleanup in a guest and three physical cycles.
  - [x] Pin the current split t2bce source and complete 6.12 headers separately; build all four modules twice with identical hashes, retain the explicit workqueue backport, and audit exact candidates on native FreeBSD without initialization. The new candidate has additional Core/DMA/USB/ALSA gaps and is not hardware-qualified.
  - [x] Implement checked, CRC-bound DMA pools with coherent device holds, cached IRQ-safe allocation/free, alignment/boundaries/zeroing, cleanup and retry. Pass controller/native sanitizers, native Bazel, guest EDU transfers and three physical fixture cycles; the split candidate now has 62 distinct missing kernel imports.
  - [x] Implement measured prepared wait queues and scheduling for the selected T2 uninterruptible waits, with exclusive ordering, wake-before-sleep retention, timeout arithmetic and code leases. Pass host sanitizers, native Bazel and guest/physical fixtures; 60 distinct kernel imports remain missing.
  - [x] Implement measured sparse IDA inclusive ranges, reuse, bounded IRQ-safe metadata and no-write module-exit cleanup. Pass controller/native sanitizers, eight native Bazel tests and guest/physical fixtures. The split DMA candidate now has 26 provider CRC matches and one placeholder; 60 distinct kernel imports remain missing.
  - [x] Implement measured dynamic SRCU domains, sleeping/nested readers, epoch grace periods, reader code leases and no-write exit cleanup. Pass controller/native sanitizers, nine native Bazel tests, guest and three physical fixture cycles. The split stack now has 55 distinct missing kernel imports.
  - [x] Implement measured monotonic high-resolution timers with IRQ-masked callbacks, manual/RESTART rearming, cancellation, code leases and self-free safety. Pass controller/native sanitizers, ten native Bazel tests, guest and three physical fixture cycles; 52 distinct kernel imports remain missing. Raw clock and T2 timestamp acceptance remain open.
  - [x] Implement SHA-bound x86 instruction profiles and native randomized canary binding without switching GS or disabling checks. Pass sanitizers, eleven native Bazel tests, a protected-frame CPU migration guest/physical probe and controlled guard-corruption failure in a separate guest. Real-driver profile registration and compiler/CPU gates remain open; 52 distinct kernel imports are still missing.
  - [x] Implement measured x86 fentry/return/RAX thunks and atomic-aware rescheduling, gated by SHA profiles and native Intel IBRS policy leases. Pass native sanitizers, twelve Bazel tests, guest refusal and three physical positive cycles on the new kernel; verify both disable guards/BUSY retention and restore policy. New-kernel desktop and module identities pass. The split stack has 48 distinct missing kernel imports; DMA still has a placeholder and an unqualified import.
  - [x] Implement bounded numeric/string logging and qualified string length; pass sanitizers, thirteen native Bazel tests and strict IRQ logging/PCM guest and physical fixtures. Register the exact external DMA helper profile and execute its unmodified initializer/exit three times with native IBRS leases, path/hash/policy refusals and unchanged native BCE ownership. All 33 DMA imports qualify; queue transfers and full-stack hardware acceptance remain open, with 48 distinct kernel imports missing.
  - [x] Implement a separate unslewed, suspend-excluding native counter and versioned thread/IRQ interface for `ktime_get_raw`; refuse missing native support before initialization. Pass exact wide-product math, sanitizers, fourteen native Bazel tests, guest ±400 ppm NTP proof, and physical IRQ/migration/hook and runtime/DSP/DMA-helper regressions on the new kernel. Verify desktop, module identities and original recovery hashes. Physical S3 and T2 firmware timestamp exchange remain open; 48 distinct imports remain missing.
  - [x] Implement six measured integer/list/string/MMIO utility bindings with Linux error precedence and fail-stop list corruption. Resolve lazy NX permissions on every wired RX page before IRQ entry; pass a four-page cold foreign fixture, two expected-corruption guests, sanitizers, fifteen native Bazel tests, and physical runtime/compiler/DSP/DMA-helper regressions. The stack now has 42 distinct missing kernel imports; hardware audio/camera gates remain open.
  - [x] Implement ALSA ABI 3 locked-period notifications, XRUN/suspend state, optional sync-stop and native DSP fault/reopen recovery. Pass host/native sanitizers, fifteen executed native Bazel tests and the corrected guest with exact playback and both fault cycles; 40 distinct kernel imports remain missing. Physical rerun is pending worker availability; real T2 audio remains unqualified.
  - [x] Implement ALSA ABI 4 selected headphone-jack state with native read-only controls, devd events and card-retained IRQ-safe deferred notifications. Pass controller/native sanitizers, fifteen native Bazel tests (one executed, fourteen cached) and exact-guest insert/remove events plus 2,000 IRQ-masked transitions, cleanup and PCM fault/playback regressions. There are now 38 distinct missing kernel imports; physical jack detection/routing remains unverified.
  - [x] Implement PCI ABI 4 cached IRQ vector identity, measured MSI/MSI-X mode flags and legacy IRQ preservation, allocation/lookup rollback and checked native MSI release. Pass controller/native sanitizers, fifteen native Bazel tests (one executed, fourteen cached), index validation and a PCIe-equipped guest with actual QEMU EDU INTx/MSI allocation plus IRQ-masked lookup and all PCM/jack regressions. Preserve the two failed minimal-topology guests; 37 distinct kernel imports remain missing. IRQ delivery/masking/synchronization and the physical rerun remain open.
  - [x] Implement CRC-bound Linux IRQ synchronization with a versioned native filter/queued-ithread barrier, borrowed cookie lifetime and Core-2 cohort gating. Pass host/native sanitizers, twenty race runs, eighteen native build targets, sixteen Bazel tests, old-kernel/legacy-binding/mixed-cohort refusals, repeated positive queue-gap and actual EDU INTx/MSI delivery tests, a deliberately regressed-kernel counterexample, and all PCM/jack/clock/ZFS regressions. Preserve the metadata-only restoration comparison failure and select the exact rerun artifact. There are still 37 distinct missing kernel imports; IRQ masking, MSI-X delivery and physical T2 acceptance remain open.
  - [x] Implement measured class and character-number namespaces with native read-only publication, dynamic-major/hash-alias allocation and module-owned cleanup. Pass header assertions, controller/native sanitizers, nineteen native targets, seventeen Bazel tests and repeated real ELF native publication/IRQ/GPL/exit/failed-init guest cycles plus all IRQ/audio/clock/ZFS regressions. There are 33 distinct missing kernel imports; actual devices, parent references, managed links and physical T2 acceptance remain open.
  - [x] Implement measured device creation/get/put/destroy with actual native read-only metadata/devfs anchors, retained class/parent storage, canonical PCI references, IRQ-safe deferred last-put disposal and module-owned cleanup. Pass pinned headers, controller/native sanitizers, twenty native build targets, eighteen Bazel tests and repeated actual Linux ELF devfs/IRQ/normal-exit/failed-init guest cycles plus namespace/IRQ/audio/clock/ZFS regressions. There are 30 distinct missing kernel imports; managed links, IRQ masking, USB integration and physical T2 acceptance remain open.
  - [x] Implement PCI 5 copied/leased prepare/suspend/resume/complete phases and the versioned ACPI completion hook before filesystems/users resume. Pass controller/native sanitizers, twenty-one native targets, nineteen Bazel tests, both old-kernel/PCI-4 refusals, real ELF/newbus failure/recovery cycles, an actual ACPI device-only cycle with stopped-user witness, PCI/ALSA hook unload/reload and all namespace/IRQ/audio/clock/ZFS regressions. Preserve the heap-limit build failure and corrected harness failures. Thirty distinct missing imports remain; actual device links, IRQ masking, USB and physical T2 acceptance are still open.
  - [x] Add and qualify native sibling dependency ordering and consumer-first detach as the next Linux-link prerequisite: cycle/cross-bus refusal, probe/reentry guards, nonwaiting allocation rollback, endpoint deletion, real newbus fixture reload and an actual ACPI cycle reversing default PCI order. Twenty-two native targets and nineteen cached regressions pass; the final kernel/guest pass. Linux device-link bindings and managed cleanup still remain among the thirty missing imports.
  - [x] Implement the measured opaque Linux device-link profile on Core 3/PCI 6: coalesced stateless and managed ownership, canonical endpoint retention, native PM/consumer-first unbind, dormant class clients, failed-probe/init and skipped-exit cleanup, and power/unload admission. Twenty-three native targets, full sanitizers, five audits and twenty tests (six executed/fourteen cached) pass; real Linux ELF/ACPI/class-client and both old-Core/kernel refusal guests pass. The missing kernel-import union is now twenty-eight. IRQ masking, CPU/user mappings, USB, full initialization and physical T2 acceptance remain open.
  - [x] Qualify Core 4/PCI 7 threaded MSI software masking/replay in the matching kernel and disposable guests. The native kernel/plan, twenty-three outputs, sanitizers, five audits and twenty tests pass; two full IRQ/ACPI/PCM/jack/clock/ZFS regression guests, exact old-Core/version and old-kernel/import refusals pass with cleanup. Retain canceled/cache attempts, transfer/index repairs and the initial interleaved-console assertion failure; the final harness explicitly redirects asynchronous trigger output. Hardware per-vector mask bits and physical T2 acceptance remain open. See the [scoped qualification evidence](t2-linux-compatibility.md#irq-masking-and-native-thread-replay-candidate-2026-12-27) and separate [installation hardware inventory](linux-driver-installation-inventory.md).
  - [x] Qualify the measured bool/int/ushort/charp load-time parameter profile, copied argument application before init and owned cleanup after callback drain. [Controller/native sanitizers, 24 native outputs, 22 tests and two complete ELF/IRQ/ACPI/PCM/jack/clock/ZFS guests pass](t2-linux-compatibility.md#owned-string-parameters-and-argument-application-2026-12-27), including poisoned exit, failed init, dry-run/CRC-zero/atomic refusal, full Core/Loader unload/reload and exact old-loader feature refusal. The missing-kernel union remains twenty-six; the previous charp zero table is now a real CRC-bound implementation.
  - [x] Qualify PCI 8/backend 6 write-combining mappings and preserve native prefetchable/64-bit BAR flags used by the real T2 audio binary. [Controller/native sanitizers, pinned-header checks, 24 outputs, 22 tests, actual PTE/device-backed BAR and full regression guest, provider reload and old-PCI version-refusal guest pass](t2-linux-compatibility.md#pci-write-combining-mappings-and-bar-attributes-2026-12-27). Failed fixture/harness attempts are retained; the actual missing-kernel union is now twenty-five. Complete-page canonical BAR mappings are the selected profile; full T2 initialization and physical acceptance remain open.
  - [x] Implement the portable USB HCD/URB runtime foundation with measured images, callback/device ownership, coherent buffer retention and cancellation/completion models. [Controller/native sanitizers, 25 native outputs, 24 tests, the actual six-argument ELF callback/full regression guest and exact old-loader refusal pass](t2-linux-compatibility.md#usb-hcd-runtime-foundation-and-six-argument-calls-2026-12-27). The USB kernel object is compile-only and excluded from staging; native USB bus integration is still unimplemented, so the actual missing-kernel union remains twenty-five.
  - [x] Qualify the native USB2 bus bridge with an actual relocated Linux ELF HCD and native USB client: coherent bulk/interrupt loopback, full/high-speed timing, endpoint-size negotiation, short/overflow/stall errors, timeout/in-flight cancellation, HCD re-add, provider priority and two full KLD reload cycles. [Native/controller sanitizers, 24 native tests, the full regression guest, exact old-Core import refusal and four real T2 noninitializing kernel audits pass](t2-linux-compatibility.md#native-usb-bus-and-linux-elf-transfers-2026-12-27). Five userspace binary audits have zero CRC errors and the missing-kernel union is eighteen. The initial fixture warnings and audit-reader size-limit failure are retained; the selected reruns pass. The USB provider/test remain manual targets; real T2 initialization, power integration and physical acceptance are open.
  - [ ] Complete remaining module-parameter interfaces: sysfs publication, additional operation types and native unsafe/hardware/debug/async-probe policy integration. The selected T2 load-time profile does not claim these capabilities.
  - [x] Replace Linux failure/device diagnostics with CRC-bound native BUG/fortify panics, KDB stack dumps and bounded named/severity logging. [Pinned signatures, controller/native sanitizers, 24 native tests, relocated Linux ELF IRQ calls, exact BUG/fortify panic guests, full regression and four real noninitializing kernel audits pass](t2-linux-compatibility.md#linux-failure-and-device-diagnostics-2026-12-27). The split stack has fourteen remaining kernel imports; including the older combined driver gives sixteen. Remaining placeholders, execution profiles and physical acceptance stay open.
  - [x] Qualify rate limiting, dynamic diagnostic metadata and canonical PCI driver/device names with measured byte images. [Controller/native ASAN/UBSAN, native TSAN, 24 native tests, Linux ELF IRQ-masked calls and native PCI name binding, the full regression, exact panic guests and four noninitializing real T2 kernel audits pass](t2-linux-compatibility.md#rate-limiting-dynamic-diagnostics-and-pci-names-2026-12-27). Twelve kernel imports remain in the split stack; including the older combined driver gives thirteen. Native Linux VFS, dynamic-debug activation, remaining mappings/profiles and physical acceptance stay open.
  - [x] Qualify hardened object spans and native process user copies with pinned Linux CRCs. [Controller/native sanitizers, native TSAN, 25 native tests, concurrent Linux ELF heap/RO/RW/stack process copies, fault/read-only/COW/IRQ/unload checks, the full regression, three exact-panic guests, old-Loader refusal and four noninitializing real T2 kernel audits pass](t2-linux-compatibility.md#hardened-user-copies-to-native-processes-2026-12-27). Ten split-stack kernel imports remain, eleven with the older combined driver; the audio mmap placeholder, file/CPU/PV profiles, full initialization and physical acceptance stay open.
  - [x] Qualify common memory/string helpers, bounded would-write snprintf and GPL-bound native monotonic time. [Controller/native ASAN/UBSAN, native TSAN, 25 compatibility tests, actual IRQ-masked Linux ELF calls, the full regression and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#common-memory-formatting-and-monotonic-time-helpers-2026-12-27). The split core still has unqualified usleep_range_state; ten missing kernel imports, the audio mmap placeholder, remaining profiles and physical acceptance stay open. Real debugfs publication is required by the current audio initializer.
  - [x] Qualify the T2 uninterruptible sleep-window profile with a rounded absolute minimum deadline and timer slack. [Controller/native sanitizers, 25 native tests, a leased Linux ELF callback measuring at least 5 ms, exact atomic-context panic, full regression and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#uninterruptible-t2-sleep-windows-2026-12-27). All five binary audits now have zero unqualified common Core imports; ten missing split-stack kernel imports, the audio mmap placeholder, remaining profiles and physical acceptance stay open.
  - [x] Implement the native read-only debugfs/file facet required by the audio initializer: real pseudofs publication, measured file helpers, owned/drained callbacks, tombstones through exit and nonblocking Loader registry operations. [Controller/native sanitizers, 26 compatibility tests, actual concurrent filesystem/process reads, seek/fault/revocation/mounted-unload and failed-init cleanup, full regression, old-Loader refusal and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#native-read-only-debugfs-and-file-helpers-2026-12-27). Five split-stack kernel imports remain, six including the older combined driver; CPU/PV/user mappings, the audio mmap placeholder, full initialization and physical acceptance stay open. The new facet remains manual and unpackaged.
  - [x] Qualify canonical Linux x86 cache-mode conversion and bit-preserving writecombine helpers. [Pinned-header signatures/struct ABI, controller/native sanitizers, 27 compatibility tests, actual IRQ-masked ELF calls, exact invalid-mode panic, full regression and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#canonical-x86-page-cache-protection-helpers-2026-12-27). Three split-stack kernel imports remain, four including the older combined driver; native user mappings, the audio mmap placeholder, CPU/PV/execution profiles, full initialization and physical acceptance stay open. These helpers do not authorize a mapping.
  - [x] Implement the IRQ-only paravirt table with callee-save assembly, real native masks, CPU-local thread ownership, balanced critical sections and fail-stop unsupported operations. [Controller/native sanitizers, 28 compatibility tests, actual Linux ELF register/IRQ/nesting tests on both guest CPUs, exact ownership/unknown-operation panics, oversized distant data refusal, old-Loader guard, full regression and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#native-paravirtual-irq-callbacks-2026-12-27). Two split-stack kernel imports remain, three including the older combined driver; CPU facts, user mappings, audio mmap, other PV/execution profiles, full initialization and physical acceptance stay open.
  - [x] Qualify the observed boot_cpu_data family comparison through a restricted native BSP prefix and per-use/final-relocation admission checks. [Pinned facts, controller/native sanitizers, 29 compatibility tests, native CPUID comparison from an IRQ-masked Linux ELF, unsupported raw-load and old-Loader refusal, full regression and four noninitializing T2 kernel audits pass](t2-linux-compatibility.md#restricted-native-bsp-cpu-family-view-2026-12-27). vm_iomap_memory is the split stack's one missing kernel import; older combined-only time, native user mappings/audio mmap, other CPU/PV/execution profiles, full initialization and physical acceptance remain open. This is not a complete Linux CPU-info object.
  - [x] Qualify mapping resource retention prerequisites: stable owner IDs, coherent DMA pins/deferred frees, PCI user holds and owned cache-matched BAR pins. [Controller/native sanitizers, 30 tests, actual Linux ELF and real guest BAR/DMA retention, pre-remove/power refusal, corrected full regression, old-Loader guard and four noninitializing T2 audits pass](t2-linux-compatibility.md#mapping-resource-retention-prerequisites-2026-12-27). The failed tail-call fixture and corrected artifact are retained separately. vm_iomap_memory, dma_mmap_attrs, real VMA/user-pager integration, remaining profiles, full initialization and physical acceptance remain open; no user mapping is qualified by these primitives.
  - [x] Qualify the owned transient VMA facade and native process pager for vm_iomap_memory/dma_mmap_attrs. [Pinned headers, controller/native sanitizers, 31 tests, actual Linux ELF DMA/WC BAR mappings across close/fork/retired free, pre-exit unload refusal, deterministic Core callback-return ordering, repeated provider reload, full regression, old-Loader refusal and four noninitializing T2 audits pass](t2-linux-compatibility.md#owned-vma-facade-and-native-process-mappings-2026-12-27). Retain the strict-compile and initial fixture export/failed-load-cleanup failures. The split stack has no missing kernel imports or placeholders after sibling exports; actual execution/firmware profiles, ALSA mmap integration, cross-module BAR ownership, full initialization and physical acceptance remain open.
  - [x] Qualify actual split-module relocation and no-device initializer execution with SHA-bound instruction profiles and native mitigation leases on a dedicated physical virtualization host. [Four modules relocate; DMA/core/audio initialize, VHCI returns the independently checked no-device deferral, both modes reverse unload, and the TCG mitigation refusal passes](t2-linux-compatibility.md#real-split-cohort-execution-harness-no-device-qualification). The failed earlier harness expectation and nested-VMM attempt remain retained; do not repeat nested-VMM startup on the shared build worker.
  - [x] Correct measured ALSA hardware-field offsets, qualify S24-in-32 conversion and preserve the native six-channel matrix. [34 native tests, sanitizer checks and a fresh full KVM regression with three exact-byte DSP modes pass; all five physical T2 PCMs now publish and Speaker opens at S32 stereo/48 kHz](t2-linux-compatibility.md#measured-pcm-geometry-s24-containers-and-six-channel-layout-2026-12-27). Physical playback remains stalled; coordinated native detach is qualified separately below.
  - [x] Qualify native PCI client quiesce before parent busy checks. [34 native tests, sanitizers, an old-provider negative guest and five DSP cycles in the full corrected guest pass; first physical full-cohort/provider cleanup returns all owners and leases to zero](t2-linux-compatibility.md#coordinated-native-pci-and-pcm-detach-2026-12-27). Audio-only playback still stalls, and SSH recovery after the repeated trial remains open.
  - [x] Expose a retained sleepable Linux/native cursor comparison and qualify default virtual-channel mixing. [Eight DSP cases in the full KVM regression pass, including three mixer cases and five real PCI parents, cursor-node lifetime and final provider unload](t2-linux-compatibility.md#native-cursor-diagnostics-and-virtual-mixing-2026-12-27). The six-channel upmix case checks front L/R only; the subsequent physical diagnostic is recorded below.
  - [x] Confirm audible built-in speaker output from a native application through the real Linux T2 stack. [The operator hears the calibration tones; cursor traces and complete cleanup/default-kernel recovery are retained](t2-linux-compatibility.md#physical-speaker-output-and-cursor-comparison-2026-12-27). The helper still times out; audio-only initialization leaves the keyboard unavailable until the original native driver is restored.
  - [ ] Qualify active native sampling of the Linux cursor between coarse notifications. [The candidate builds, 34 native tests and ASan/UBSan/TSan pass, and three notification-suppressed DSP cases are staged](t2-linux-compatibility.md#native-cursor-sampling-candidate-2026-12-27). Hypervisor resource admission currently prevents VM execution; physical deployment and timing/drain acceptance remain open.
  - [ ] Qualify real T2 PCM buffering/routing, physical jack detection, camera/input through the native USB bridge, and firmware-specific buffer/callback behavior; extend selected profiles as needed.
  - [ ] Qualify full T2 transport replacement in a matching boot environment with rollback and measured performance.
- **Evidence:**
  - [x] Native targeted module build and sanitizer tests; actual driver dry load fails closed.
  - [x] Matching physical provider load/unload, 32 native ELF placement/init/unload cycles, and real T2 native dry load reaching missing-import rejection without initialization.
  - [x] Operator-confirmed built-in speaker listening through the Linux T2 driver.
  - [ ] Sustained playback/drain, headphone listening, input, camera frames, suspend/resume and performance acceptance.
- **Lifecycle:** `litai work record` was attempted but rejected the existing BOOT-001 completion-prerequisite syntax; this queue entry preserves the work without inventing a receipt.

### [x] HW-KERNEL-001 — Boot the source-built kernel into the MacBook desktop

- **Priority:** P1
- **Owner:** compatibility
- **Direction:** Build the kernel and matching boot, storage, graphics, network and input modules, then boot the physical machine into its desktop with recovery.
- **Conclusion:** The exact candidate booted the physical MacBook's installed ZFS root and rendered a native Wayland client with AMD acceleration. All 45 loaded module hashes match the 47-module staged set; wired control and input attachment remain available. The original boot environment remains the persistent default. See the [scoped hardware evidence](kernel-desktop-boot.md); Linux T2 takeover and full 1.7 release acceptance remain separate.
- **Depends on:** MONO-001
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Add the missing ZFS kernel module build and an explicit 34-module MacBook boot profile.
  - [x] Add native loaded-module inventory and an isolated ZFS-root smoke-image harness.
  - [x] Complete and inspect the native kernel and module-set builds.
  - [x] Boot the exact candidate in the ZFS-root smoke guest.
  - [x] Stage a recoverable boot environment and verify the physical desktop after reboot.
- **Evidence:**
  - [x] Native ZFS compile/link and read-only inventory execution; shell syntax check of the image harness.
  - [x] Matching artifact identities, symbol closure and guest boot with writable root and all staged modules loaded.
  - [x] Physical kernel/root identity, native graphics and rendered desktop client; the desktop session used authenticated SSH/ConsoleKit after observing the SDDM greeter.
- **Lifecycle:** The work-record command failed on existing BOOT-001 prerequisite syntax; no lifecycle receipt was synthesized.

### [ ] GPIO-INTR-001 — Adopt and harden x86 GPIO pin interrupts for Daemonarchy 1.7

- **Priority:** P2
- **Owner:** kernel
- **Direction:** Adopt ShengYi Hung's (`@aokblast`) x86 secondary-PIC GPIO interrupt architecture (FreeBSD D63444–D63447) into the 1.7 monorepo with concurrency, level-triggered EOI, PIC resume-ordering, `amdgpio` attach/spin-lock, and ACPI `GpioInt` fixes; feed the fixes back upstream; and deploy across AMD (`AMDI0030`/`AMD0030`) and Intel (`intelgpio`, including Arrow Lake-S PCH for the MSI Raider 18 HX polling touchpad) x86 laptops. See [x86-gpio-interrupts.md](x86-gpio-interrupts.md).
- **Depends on:** MONO-001
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Import and harden x86 `gpio_intr` secondary PIC, ACPI `acpi_map_gpioint()` / `acpi_iicbus` wiring, `gpiobus` `pin_intr_*` methods (preserving `gpiobus_quarantine()`), and `amdgpio` interrupt demux + early attach pass.
  - [ ] Build and verify native FreeBSD `amd64` and `arm64` kernel and kmod targets (`kernel_amd64`, `kplan_check_amd64`, `kplan_check_arm64`, `amdgpio`, `gpiobus`, `gpioaei`, `iicbus`) on a FreeBSD farm worker, plus KVM `WITNESS`/`INVARIANTS` boot check.
  - [ ] Enable early preloading of `gpiobus` / `amdgpio` in 1.7 `amd64` installer and installed `loader.conf` after AMD hardware trial (`AMDI0030`, `iichid` interrupt mode, suspend/resume, and `kldunload` `EBUSY` check).
  - [ ] Phase 2: implement `gpio_pin_intr_*` and `EARLY_DRIVER_MODULE` on `intelgpio` (`adlngpio`, `tglhgpio`) and add Arrow Lake-S PCH support to move the MSI Raider 18 HX `ELAN 04F3:31FD` touchpad off polling mode.
- **Evidence:**
  - [ ] Native FreeBSD `amd64` + `arm64` Bazel kernel/kmod builds and KVM `WITNESS` boot pass.
  - [ ] Physical AMD (`AMDI0030`) and Intel (MSI Raider 18 HX) interrupt-driven `iichid` hardware trial receipts.
