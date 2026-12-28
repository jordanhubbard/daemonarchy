# Linux T2 compatibility and native audio

- **Status:** active
- **Owning queue item:** [HW-T2-001](active-work.md#hw-t2-001-qualify-linux-t2-transport-usb-and-native-audio-support)
- **Completion / archival evidence:** Native fixture evidence and operator-confirmed built-in speaker output are recorded below; sustained audio, headphone and camera acceptance remains open.

Status: implementation in progress, 2026-12-26. Work ID HW-T2-001, under
MONO-001. Built-in speaker output is operator-confirmed; sustained audio,
headphone, camera and transport acceptance is open.

The operator authorizes evaluating the Linux T2 stack across transport, USB,
camera and audio because the native FreeBSD stack is incomplete and slow. A
working native driver is a fallback, not a requirement to preserve its internal
implementation. Success means a usable MacBook desktop, with measured behavior
and recoverable driver selection.

## Implemented boundary

`pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_pci_kbi.c` represents Linux PCI
objects separately from FreeBSD LinuxKPI objects. Its FreeBSD backend uses
newbus, native BAR resources, PCI configuration operations, bus mastering,
MSI/MSI-X allocation and interrupt teardown. It skips devices already attached
to a native driver. Module unload first asks the provider to detach owned
devices; a busy device keeps the Linux module's code and context alive.

`linuxdrv_alsa_kbi.c` implements card and PCM lifetimes and invokes the foreign
PCM operations. `linuxdrv_alsa_freebsd.c` publishes PCM streams through sound(4),
uses the driver's external DMA buffer, and routes period notifications to native
channels. It exposes one supported interleaved S16, S32 or float format per
channel and fixed hardware geometry. It is an initial adapter, not a complete
ALSA implementation: jack reporting and additional formats/constraints remain
open. Stream locks, callback lifetime and native playback have the synthetic-sink
qualification below. Real T2 sound I/O remains unqualified. The adapter still lacks complete ALSA ioctl/default-mmap frontends. The separate
VM facet below implements owned PCI/DMA mapping helpers.

The amd64 profile uses numeric layouts measured from published
`6.12.6-1-t2-bookworm` headers. The loader rejects a provider's wrong machine
architecture, absent/mismatched genksyms CRC, or an attempt to bypass its CRC
check with IGNORE_MODVERSIONS. All providers must be rebuilt against loader
provider ABI version 3. FreeBSD MODULE_DEPEND also requires loader version 3,
so old provider binaries cannot register with the new loader. No Linux structure is cast to a FreeBSD LinuxKPI
structure. `linuxdrv_t2_abi_check.c` independently checks the measured constants
when compiled against those upstream headers; it is not linked into the kernel.

## Retained upstream input

`pkgs/drivers/t2-linux/SOURCE.json` pins the upstream Linux image archive and its
source-tree digest. `modules.tsv` pins the extracted, unmodified `apple-bce.ko`:

- Linux image archive SHA-256:
  `eca5e100466b813c65b86c4744e2283f691ca60c3d1089507a912b6226babd0e`.
- Driver SHA-256:
  `295a2aaf415db3359387a2919b0efee79dac90677163d854a6f7793048bb1834`.
- Header package SHA-256:
  `18e982bbe7983a4d432d9128e8e9094a113f5a1e9452c297a0597cb88bff9e2e`.

The image and header packages are from the
[t2linux v6.12.6-1 release](https://github.com/t2linux/T2-Debian-and-Ubuntu-Kernel/releases/tag/v6.12.6-1).
The header package is `linux-headers-6.12.6-1-t2-bookworm_6.12.6-1_amd64.deb`.
The baseline matches the compatibility layer's Linux 6.12 scope; it is not a
claim that this is the latest upstream driver. The combined driver includes BCE
transport, VHCI and audio. Its audio initialization requires its Linux BCE
transport; loading only audio alongside native `apple_bce` is insufficient.
Newer upstream split drivers need a separate pinned ABI qualification.

GPL modules remain separate binary inputs. No GPL driver source or binary is
compiled into the BSD kernel, and this test input has no package installation
or autoload rule.

## Reproducible checks

On a native FreeBSD amd64 worker with the project's pinned Bazel:

```sh
bazel build --config=freebsd --jobs=2 \
  //pkgs/linux-compat/linux_common:linux_common \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_loader \
  //pkgs/linux-compat/linuxdrv_pci:linuxdrv_pci \
  //pkgs/linux-compat/linuxdrv_alsa:linuxdrv_alsa \
  //pkgs/linux-compat/linuxdrv_core:linuxdrv_core \
  //pkgs/linux-compat/linuxdrv_platform_of:linuxdrv_platform_of \
  //pkgs/linux-compat/linuxdrv_drm:linuxdrv_drm \
  //pkgs/linux-compat/linuxdrv_rpi_fw:linuxdrv_rpi_fw
bazel test --config=freebsd --jobs=2 \
  //pkgs/kernel/linuxdrv/loader:linuxdrv_elf_loader_test \
  //pkgs/kernel/linuxdrv/loader:linuxdrv_x86_profile_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_pci_alsa_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_sync_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_wait_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_ida_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_srcu_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_timer_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_hrtimer_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_workqueue_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_irq_mmio_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_dma_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_dma_pool_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_stream_test \
  //pkgs/kernel/linuxdrv/loader:t2_binary_compat_test \
  //build/tools:debkmods_test
```

The retained execution used direct native `cc`/`c++` for the test programs,
`-Wall -Wextra -Werror`, and AddressSanitizer/UndefinedBehaviorSanitizer for the
three C tests (`UBSAN_OPTIONS=halt_on_error=1`). Kernel modules used Bazel 9.3.3,
`--config=freebsd --jobs=2 --lockfile_mode=off`. The commands above describe
Bazel test entrypoints; they are not a claim that the complete Bazel test
invocation was executed.

For ABI layout verification, compile `linuxdrv_t2_abi_check.c` with
`clang --target=x86_64-linux-gnu -D__KERNEL__ -DMODULE -nostdinc`, the compiler's
builtin include directory, the pinned headers' `include`, `include/uapi`,
`include/generated/uapi`, `arch/x86/include`, `arch/x86/include/generated`,
`arch/x86/include/uapi` and `arch/x86/include/generated/uapi` directories, and
`-include include/linux/kconfig.h -fsyntax-only`. Compare new export CRCs with
that header package's `Module.symvers`; a different kernel configuration needs
its own measured profile.

## Observed results and limits

On the physical MacBookPro16,1 running FreeBSD 16.0-CURRENT amd64,
`kern.osreldate=1600032`:

- The eight kernel modules above compile and link successfully. All four test
  entrypoints also pass native Bazel analysis (`--nobuild`), including the pinned
  T2 archive reference.
- PCI/ALSA lifecycle, failed-probe cleanup, PCM callbacks and busy-state tests
  pass with sanitizers. Loader execution, version rejection and refused-unload
  tests pass with sanitizers on both the macOS arm64 controller and native
  FreeBSD amd64.
- The unmodified T2 binary has 126 undefined imports. 22 PCI/ALSA imports match
  published ABI CRCs, with zero CRC errors; 58 imports are absent, 25 resolve to
  core placeholders, and 21 other core imports still need T2 qualification.
  Counts are not a claim of functional coverage: the 22 include the explicit
  ENOSYS ioctl/mmap entries.
- At the initial checkpoint the real binary dry load returned
  `LINUXDRV_ERR_RANGE` (-34) on both hosts.
  The binary was not initialized. Import coverage and relocation placement are
  separate blockers; the test currently verifies that this unsupported binary
  is rejected, not that the loader can execute it.
- Initial runtime loading of the candidate loader failed because the installed
  `linux_common` lacks `linux_kmod_register_backend`. A normal unload of the
  installed common module returns `Device busy`. It was left loaded; no force
  unload or persistent boot-file change was made. A matching boot environment
  was required. The matching kernel now boots; the follow-up below clears this
  initial loader-registration blocker.
- The five extractor tests pass, including uncompressed modules and refusal of
  a wrong digest. Extraction from the real upstream image matches the pinned
  driver SHA-256 on the controller.

No Linux T2 initializer, speaker/headphone playback, native-device takeover,
input regression, suspend/resume or performance trial has run. Builds, byte
layout checks and import resolution do not demonstrate working hardware.

`litai project validate`, `litai work record`, and lifecycle verification are
not passing release evidence. At this checkout the existing BOOT-001 completion
prerequisite is not a valid work ID, and the previously identified release-lock
and native-receipt gates remain open. No receipt was manufactured.

## Native runtime follow-up, 2026-12-26

The [source-built kernel trial](kernel-desktop-boot.md) provides a matching
`linux_common`. Rebuilding the loader, core, PCI and ALSA providers against its
corrected option headers passed. Those four KLDs then loaded and unloaded on
the physical machine: three providers registered, no foreign module was live,
and unsigned-loading permission stayed disabled. Native Apple BCE retained
the device; this was provider registration, not T2 takeover.

The amd64 foreign-module arena now follows FreeBSD's native ELF placement
policy above `KERNBASE`, with a wired VM object, initially non-executable RW
mapping and final RX/R permissions. The previous general allocator could place
Linux kernel-model code outside its signed 32-bit address range. Normal VM-map
removal frees the new arena. Other architecture allocation paths are unchanged.

`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_native_test` is a manual,
test-only KLD. It embeds only a self-authored BSD fixture compiled as Linux
ELF, with a checked `R_X86_64_32S` relocation. Thirty-two relocation,
initialization and unload cycles passed first in a private x86 UEFI guest and
then on the physical kernel. The existing host loader test also passed with
address/undefined-behavior sanitizers. This proves the tested placement and
call path, not T2 object layouts, scheduling or device behavior.

`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_t2_audit` is a separate manual
test-only KLD. It reads the separately retained binary from the temporary
`debug.linuxdrv.t2_audit_path` kernel environment value and requires the exact
pinned driver digest. Missing-path and wrong-digest negative cases passed.
With the pinned binary, native dry loading now reaches
`LINUXDRV_ERR_NOENT` (-2) for unresolved imports, rather than the previous
placement range error. It uses `LINUXDRV_LOAD_DRY_RUN`, never invokes the T2
initializer and leaves no foreign module live. The test KLD and providers
unloaded normally, and the temporary path was removed. No GPL driver bytes
are embedded into either test KLD.

These targets have no package or autoload rule. Build them explicitly with
the same native kernel headers:

```sh
bazel build --config=freebsd --jobs=2 \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_native_test \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_sync_test \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_timer_test \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_t2_audit
```

Run the fixture in a disposable matching guest before a physical trial. The
real-binary audit requires the matching loader/core/PCI/ALSA providers already
loaded and a temporary absolute input path set with `kenv`. Remove that path
and unload only modules owned by the test afterward. It deliberately rejects
the still-unsupported binary; eventual T2 initialization and hardware
acceptance remain required.

Latest physical follow-up unsigned artifact identities (the initial guest and
first physical fixture used an earlier build of the same loader source):

| Artifact | SHA-256 |
| --- | --- |
| Loader, also passing a further physical 32-cycle fixture test | `b12f21e2f519d7d33a5dcd63a7eb782b9e87053119f36c0d6e95d76bd1aae37b` |
| Native fixture KLD | `b44ec5f73ca0fd6e6ab8328c76922e7999c12c164c96eb43c71a58126a215f2c` |
| Native T2 rejection-audit KLD | `25b1f5c547f1206246fc2c6a47cf5dfa03a31a6929a22a02c9aee73acf99c621` |

At that checkpoint, 58 missing imports, 25 core placeholders and 21 unqualified
core imports still needed implementation/qualification. The synchronization
follow-up below supersedes those counts. The native rejection audit must
evolve into hardware acceptance once that runtime is complete. Speaker,
headphone and camera acceptance remain open. The
[Literate AI 1.6.0 update](literate-ai-1.6-upgrade.md) is complete independently
of those hardware requirements.

## Foreign-object synchronization follow-up, 2026-12-26

`linuxdrv_sync.c` now implements mutex lock/trylock/unlock, raw spin locks with
IRQ save/restore, and counted/broadcast completions with real timed waits.
Foreign objects retain the measured Linux 6.12.6 numeric layout; native hashed
mutex/spin gates provide sleeping and wakeups without casting these objects to
LinuxKPI lock structures. Completion gates are usable with interrupts disabled.
Timeout conversion uses the pinned Linux HZ of 250 and a monotonic clock.

Fourteen synchronization exports carry upstream genksyms CRCs and an individual
amd64 machine requirement. Provider ABI 3 adds that per-symbol architecture
field, so an architecture-neutral core provider cannot accidentally offer an
amd64 object layout to an AArch64 module. Exported inter-module symbols also
retain their exporting module's architecture. All provider KLDs now depend on
loader version 3. Registering a shared provider in an inspection context no
longer resets its live-module reference count.

Host tests passed with address/undefined-behavior sanitizers for contended
mutex/plain-spin/IRQ-spin counters, completion token counting, broadcast and
reinitialization, timeout, hash collisions and refusal to destroy a busy
runtime. Loader and PCI/ALSA regression tests also passed with sanitizers on
the controller. Native FreeBSD sanitizer runs also passed the synchronization,
loader and real-binary audit tests, and all ABI-3 provider KLDs built natively.
The independently compiled upstream-header ABI assertions
include the new synchronization layouts and HZ.

The manual `//pkgs/linux-compat/linuxdrv_loader:linuxdrv_sync_test` KLD embeds
a self-authored BSD Linux-ELF fixture with all fourteen CRC-bound imports. It
also runs two private native kernel taskqueues through contended mutex and
spin-lock counters, timed completion waits and an IRQ-disabled completion.
Those tests passed first in a disposable x86 UEFI guest and then in three
load/unload cycles on the physical MacBook's matching kernel. The physical
loader rejected the old ABI-2 core provider and retained zero registered
providers after that refusal. All test modules subsequently unloaded normally;
the existing native Apple BCE driver retained the hardware.

| Unsigned artifact tested on physical hardware | SHA-256 |
| --- | --- |
| ABI-3 loader | `fdc4cef1745f03f1b4038a49f33369f45766dd550b147c06f371dfb16cd07424` |
| Core provider with synchronization | `dc1e8f24d9c0571a50bd38ead0ea3d9b6583c6b3e2edaa9ede9a24616800f23e` |
| Native synchronization test KLD | `d4156e371f8d3f9606f4726b5cde3c1cc56155797988566fc0a538fd61c64d70` |
| ABI-3 real T2 rejection-audit KLD | `e7122d8d12c18a93f745cc2d7f191f55086ce00fa067139cfa23282b719ebc2f` |

At the synchronization checkpoint, the real T2 binary audit counted **35 CRC matches, zero CRC errors, 56 missing
imports, 14 placeholders and 21 unqualified core imports**, out of 126 imports.
These are import qualifications, not a driver acceptance score. Host userspace
dry loading still returns the expected signed-address range rejection (-34);
the matching native kernel audit reaches missing-import rejection (-2).
Neither invokes the T2 initializer. Workqueue/timer callback ownership,
streaming DMA and USB HCD integration remain required before takeover.

## Callback lifetime follow-up, 2026-12-26

The loader now provides `linuxdrv_callback_acquire` and
`linuxdrv_callback_release`. A separate IRQ-safe registry maps executable
callback addresses to their owning module and holds its arena across queued or
running callbacks. Native clients must acquire before publishing a callback
and release only after cancellation/drain or its final return. These leases
are separate from the sleeping KLD lock, so a draining thread does not block
the worker that must release its reference.

Module exit can cancel and drain its callbacks normally. If a callback survives
exit, unload returns BUSY, keeps the module/providers/arena registered, and
closes admission to new callbacks. A later unload can finish after references
drain, without invoking exit twice. Failed initialization also retains callback
code and invokes provider cleanup/refusal hooks before freeing resources; its
foreign exit function is not invoked. The kernel loader's module count includes
such retained failures.

Host tests cover failed initialization and provider cleanup refusal, exactly-once
exit, exit-time cancellation, context destruction refusal, and four worker
threads racing callback admission/release against arena removal. They pass with
address/undefined-behavior sanitizers on the controller and native FreeBSD; the
controller also passes ThreadSanitizer. The native fixture additionally acquires
and releases leases with interrupts disabled and checks BUSY followed by a
successful drain/unload through 32 cycles in a disposable guest and on the
physical MacBook.

The final source comparison matched all 43 changed compatibility source, build
and manifest files to the controller checkout, including the export manifest
used by KBI metadata. The resulting unsigned artifacts passed repeated native
guest and physical trials:

| Artifact | SHA-256 |
| --- | --- |
| Callback-aware loader | `3f26fdacf97aa91eb52629f791d04f54b6491f835a9fba3e7651e8985e4ae08f` |
| Matching core provider | `a5ee8a60af16df2198cc45320ec8435fef0b6e07831f9292fc6c7af6cc0b689f` |
| Native callback/placement fixture KLD | `d5caf6af7d748c3414d32b99ffec786cc76bdee3600c31fc6424f601ac2537a6` |
| Native synchronization test KLD | `4bef2c0365dd3bd2888fd7990c0dc34da05bfb894b46c0aedfc074121e14cee2` |
| Real T2 rejection-audit KLD | `2c187cbb6ee8b01945e0ec80bdc72ba4150d4ac0ed0e640af1d4bd608a3c1914` |

The real-binary negative audit again passed missing-path, wrong-digest and
missing-import rejection. All test KLDs unloaded normally, the temporary path
was cleared, and native Apple BCE remained attached. Native sound devices were
still HDMI-only; no Apple speaker/headphone endpoint is claimed.

These are lifetime primitives for the forthcoming workqueue/timer adapters.
Existing IRQ, PCM and USB callback paths do not gain leases automatically;
each must integrate the API and prove cancellation/drain before hardware
acceptance. The pinned T2 initializer has still not run.

## Timer and clock follow-up, 2026-12-26

`linuxdrv_timer.c` implements the measured amd64 `init_timer_key`, `mod_timer`,
`timer_delete`, `timer_delete_sync` and `timer_shutdown_sync` exports, plus a real
HZ-250 `jiffies` symbol. All six carry their published genksyms CRCs and machine
requirements; shutdown retains its upstream GPL-only export classification.

The pending list uses the foreign timer's core-private link words, holds a
callback lease for every pending or running timer, and allocates nothing while
arming from interrupt context. The requested `expires` value is preserved;
past-deadline arms run on a subsequent tick. Synchronous cancellation drains a
running callback and fences rearming while it waits. Shutdown disables future
arming until initialization. Runtime teardown refuses pending/running timers
and drains its native callouts before releasing locks and code.

A native direct-execution callout advances jiffies independently of the soft
callout that invokes foreign callbacks. Host tests use separate clock and
callback threads. This matters when a callback waits for a tick: advancing the
clock only on the callback worker would deadlock it. Native fixture callbacks
explicitly wait for jiffies to advance while executing, and then rearm twice.

Qualification is for the pinned T2 caller's flags=0 timer profile. CPU-pinned,
deferrable and other flag variants are not implemented; nonzero initialization
flags violate the adapter's asserted precondition. The independently compiled
upstream-header check now includes all timer offsets, size and the jiffies type.
This is not general timer qualification for every Linux kernel configuration.

Validation:

- Host expiry, reschedule, past-deadline rearm, cancellation while a callback
  runs, shutdown/reinitialize, self-freeing objects and retained module code
  pass address/undefined-behavior sanitizers on the controller and native
  FreeBSD. Controller ThreadSanitizer also passes.
- The shared self-authored ELF test helper preserves the existing loader
  execution and lifetime tests; those pass with sanitizers on both hosts.
- All affected provider KLDs build natively. The two changed host test targets
  pass native Bazel dependency analysis with `build --nobuild`. Functional test
  execution used direct native compilers. The initial `test --nobuild` command
  reported successful analysis but exit 1 because it could not run tests; it is
  not counted as a test pass.
- A new manual `//pkgs/linux-compat/linuxdrv_loader:linuxdrv_timer_test` KLD
  embeds only a self-authored BSD Linux-ELF fixture with CRC-bound imports. It
  passes in the disposable x86 UEFI guest, then three physical load/unload
  cycles. Both normal exit-time cancellation and unload refusal for a surviving
  timer are exercised; a later drain releases the arena without repeating exit.
- Native synchronization, 32-cycle placement/callback tests and the old-provider
  ABI refusal continue to pass. The real T2 audit passes missing-path,
  wrong-digest and missing-import rejection (-2), with no initializer call.

The source comparison matches **49 changed compatibility source, build and
manifest files** between controller and worker. Latest unsigned artifacts:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `64905cdc03d9b4bcb14eed55f98d9b6030496b1ecee04b7ff974a53766a382a8` |
| Core provider with native clocks and timers | `de713af9810d8d18d8da72f48f66deb4ddf2dcff61a84158f5d5a023aa3df6a6` |
| Timer fixture KLD | `b7f6c05cf2623d53015f8f76a715eaa7256250e5f520ed70dcfa222223085d18` |
| Synchronization fixture KLD | `d08dcf45d6de30bf1c63153c04dd1b97a463e6067061ca1ceee51951f668b6bc` |
| Placement/callback fixture KLD | `c1df90ec60fd653f3aa8cc67c2a70c9f123071b8d4cff65d83263a5cfa8853d7` |
| Real T2 rejection-audit KLD | `f146412ba98a239a207b985cc0f9a8838ade6ee70c0b1e83d569fc190f4213c4` |

The pinned T2 binary now has **39 matching CRCs, zero CRC errors, 55 missing
imports, 12 placeholders and 20 unqualified core imports**. The driver has not
been initialized. Native Apple BCE still owns the hardware, and all temporary
test modules unload normally. Speaker, headphone and camera acceptance remain
open. The existing BOOT-001 authority/prerequisite, release-lock and receipt
verification failures remain unchanged and explicit.

## Ordered workqueues and resource cleanup, 2026-12-26

`linuxdrv_workqueue.c` implements the measured Linux 6.12 work-object profile,
using private native taskqueues or host pthread workers. Pending admission needs
no allocation. Separate running records retain callback leases without reading
the work object after its callback returns, so callbacks can free their objects.
Cancellation fences requeue; flush captures the submitted generation; drain and
destroy wait for running and chained work. A work address cannot run concurrently
with itself, including across queues.

The pinned T2 binary requests an ordered unbound queue (`flags=0x20002`,
`max_active=1`) and uses `WORK_CPU_UNBOUND=8192`. This is the qualified profile.
The implementation reserves up to eight workers per queue and two separate
system queues. CPU affinity, delayed work, freezing, bottom-half workqueues and
general NUMA scheduling are not qualified. Unsupported flags and CPU arguments
are rejected and counted; `WQ_MEM_RECLAIM` is rejected because a reclaim rescuer
is not implemented. Host tests exercise those rejection paths explicitly.

The loader now supports exactly-once native resource cleanup handles. Named
queues register with their owning foreign module. Cleanup runs after exit and
callback drain, including failed initialization, while provider references and
the module arena still exist. Concurrent explicit destruction and module cleanup
join the same cleanup operation; a completed retained handle can be released
after its original module is gone. This does not repair arbitrary foreign driver
data-lifetime bugs or replace the device providers' detach obligations.

The Core provider no longer refuses foreign module exit merely because a global
synchronization object is busy: exit must be allowed to wake and drain its own
sleeping work callback. Callback leases still prevent releasing active code;
native Core unload still checks synchronization, timer and queue quiescence.
IRQ, PCM and USB callback paths still need equivalent lifetime integration
before the real T2 driver can initialize.

Validation of this checkpoint:

- Ordered FIFO, duplicate admission, self-requeue without reentrancy, pending
  and running cancellation, generation flush, callback self-free and cleanup/
  unload races pass controller address/undefined-behavior and thread sanitizers.
  Native FreeBSD address/undefined-behavior tests pass, alongside the loader and
  timer regressions. The upstream-header ABI check compiles independently.
- All affected provider modules compile natively. Loader, timer and workqueue
  test targets pass Bazel dependency analysis with `build --nobuild`; functional
  userspace tests use direct native compilers. An initial userspace build exposed
  `_POSIX_C_SOURCE` hiding FreeBSD's `MAP_ANON`; the corrected build passes.
- The manual `linuxdrv_workqueue_test` KLD embeds self-authored BSD Linux ELF
  with CRC-bound imports. A disposable x86 UEFI guest boots ZFS and passes the
  placement, synchronization, timer and workqueue fixtures. The final artifact
  then passes three physical workqueue fixture load/unload cycles, each requiring
  its explicit `compat.linuxdrv.workqueue_test_passed=1` flag. Exit wakes a sleeping
  callback; failed initialization leaves no queue and does not call foreign exit.
- Native old-provider ABI refusal and the real T2 missing-path, wrong-digest and
  missing-import rejection checks pass. Temporary modules unload normally. No
  Linux T2 initializer or native hardware takeover runs.

All **54 changed compatibility source, build and manifest files** match between
the controller and worker. Latest unsigned artifact identities (superseding the
timer checkpoint's artifacts above):

| Artifact | SHA-256 |
| --- | --- |
| Loader | `7d918904284839aece497d53626b4b4f9251d43609a6c1363ed97f5f7434feaf` |
| Core provider with workqueues | `eaf696947313845a5f29e93959708081788b23b7af49fb3a552d3b06c3f12e80` |
| Workqueue fixture KLD | `fb94ea43089420cf1bae999395cc0e0ca5065a3be902d62f9d3e145d0af735d4` |
| Synchronization fixture KLD | `a1b138595e39fc50268a3e731aed60a45ce8a9eb41f8ff0db638b2d1d22058ec` |
| Timer fixture KLD | `ac5c7d2d95a13db3d6d1035fa888e7e7945f0e7cdc76d00669376736f2b64ab4` |
| Placement/callback fixture KLD | `021dd83ddec953e865468f8d7893f7bca8cfc805320b174e518dac7fa45ef730` |
| Real T2 rejection-audit KLD | `29a62fbd40636e24ddd895ddd138ea8537241b53afa1c3c182fa4b41b1cae3de` |

The real pinned binary now has **42 matching CRCs, zero CRC errors, 54 missing
imports, 11 placeholders and 19 unqualified core imports**. These are import
categories, not hardware functionality. The initializer remains blocked; speaker,
headphone and camera acceptance is open. Authority validation still fails on the
existing BOOT-001 completion prerequisite; lifecycle verification exits nonzero.
No passing lifecycle or native receipt is manufactured.

## Interrupt registration lifetime and mailbox MMIO, 2026-12-26

The native PCI backend now retains separate leases for primary and threaded
foreign interrupt callbacks. Primary dispatch uses a native interrupt filter
with interrupts masked and restored afterward; threaded dispatch uses the native
interrupt thread. Callback invocation allocates nothing. Synchronous teardown
stops native admission before releasing either callback's executable arena.
The Core KLD refuses unload while registrations exist, and the PCI KLD/package
now explicitly depend on Core and its KBI.

PCI interrupt teardown errors retain their registration, device identity and
register mappings for retry. Interrupt teardown precedes the adapter's automatic
MMIO unmapping. The generic number-only `request_threaded_irq` and managed
variant now return ENOSYS instead of reporting a registration without installing
one; those controller interfaces remain unimplemented. Arbitrary Linux IRQ
flags, controller routing and the real T2 hardware interrupt path are not
qualified by this checkpoint.

The amd64 T2 profile adds CRC-bound `ioread32`, `iowrite32`, `memcpy_fromio` and
`memcpy_toio`. Word operations use native memory bus-space accesses; copies use
volatile byte accesses and compiler ordering barriers, preserving bounds and
device side effects that ordinary vectorized `memcpy` need not preserve. This
profile takes mapped MMIO addresses, not Linux encoded I/O-port cookies. Export
CRCs and upstream function types are checked against the retained header package.

Evidence:

- Controller address/undefined-behavior and thread sanitizers pass real relocated
  ELF primary/thread callback tests, including registrations spanning two foreign
  modules, partial-registration rollback, unload refusal, synchronization and
  teardown while a callback runs. Guarded-memory MMIO tests cover little-endian
  words, unaligned x86 words, byte-copy bounds and zero-length operations. Native
  FreeBSD address/undefined-behavior tests pass as well.
- Fault-injected PCI/ALSA host tests confirm a failed IRQ teardown retains MMIO
  and the device for retry and does not repeat foreign removal. This is mock
  backend error coverage, not an induced physical interrupt-controller failure.
- All affected provider KLDs build natively. Host targets and the PCI package's
  new Core dependency pass Bazel analysis; userspace functional tests use direct
  native compilers. The initial native IRQ source build missed `sys/kernel.h`;
  the corrected build passes.
- The existing manual workqueue fixture also exercises all four CRC-bound MMIO
  exports on guarded RAM. A direct kernel callout invokes its foreign primary
  callback with interrupts masked; a private fast taskqueue invokes the thread
  callback with interrupts enabled. It checks IRQ/cookie arguments and interrupt
  state. A retained registration refuses module unload until explicitly drained
  and released; foreign exit is not repeated. Fixture compilation now explicitly
  disables the red zone and SIMD.
- The final disposable UEFI guest loads Core, PCI and ALSA and passes the
  placement/synchronization/timer/extended-workqueue fixtures and writable ZFS
  root checks. Three subsequent physical fixture cycles require the explicit
  workqueue pass sysctl. Missing-path, wrong-digest and actual T2 missing-import
  rejection checks pass without initialization. Temporary KLDs unload normally,
  the audit setting is cleared, and native Apple BCE retains hardware ownership.

All **57 changed compatibility source, build and manifest files** match the
native worker. Staged guest modules match the subsequent native artifacts byte
for byte. Latest unsigned identities supersede the workqueue checkpoint above:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `14e9cb47179207c884dbc42e83c84bc97bec16db7fcc6fff61594e4afbb4759d` |
| Core | `8428747b86fe1ae7b4f630a2d2428b0688420c796769293145dec201b6168e28` |
| PCI | `4141d19eb0dc6fb2fbb4ba5d8a70de4a7d845e8a242df1132f5db042383f16fb` |
| ALSA | `baa947009bc22989730cea97cc47c1b47cce6523b56cd174a417a8480cc73475` |
| Placement/callback fixture | `c409627d2c8cce3f7cf3e7636b65505437848fdf9a43f32b7c2b86322fc334a0` |
| Synchronization fixture | `dfef1825d1854351b25bbf685b8b88c3ed1dd9c648d7a8d70cc7678ae66212df` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Extended workqueue/IRQ/MMIO fixture | `12fa980d43d9194b7c8cf852c67afb7bae30bebf172ec931f0d123813af74e2d` |
| Actual T2 rejection audit | `2955d1dc64f3d6d51d4fd8fc5401b44b8dc73b4a5c15817eb203f282477a51b5` |

The pinned T2 binary has **46 matching CRCs, zero CRC errors, 50 missing imports,
11 placeholders and 19 unqualified core imports**. No T2 initializer, physical
register test, real T2 IRQ delivery, speaker/headphone listening or camera frame
capture is claimed. The prior authority and lifecycle failures remain open.

## PCI ownership, regions and registration cleanup checkpoint

The PCI facet and native backend now use ABI **2**. Rebuild PCI consumers,
including ALSA and the native T2 audit; Loader ABI remains 3 and Core ABI remains
1. Older backend layouts are rejected before trailing fields are accessed.

- A short IRQ-safe registry gate protects canonical PCI buses/devices and
  references. Native-owned sibling lookups hold a native device reference and
  deny BAR/IRQ capture. Proxy promotion preserves foreign pointer identity.
  Nested enable/disable calls maintain the measured Linux enable counter and
  restore the original IO/MEM decode bits on final disable.
- Region reservation is independent of mapping. Partial reservation failures
  unwind in reverse order; failed rollback, short/null mappings with failed
  unmap, IRQ teardown and resource-release errors retain state for retry.
- Permanent probe/remove callback leases cover asynchronous newbus probing.
  Unload closes admission and retires registrations in reverse order, including
  registration without devices and failed initialization. Foreign remove runs
  once and can drop its own references; external references delay final cleanup.
  A failed probe with live resources retains its native softc with an explicit
  cleanup-pending description. It is not reported as a working device.
- Controller address/undefined-behavior and thread sanitizer tests pass, as do
  native FreeBSD address/undefined-behavior tests. Coverage includes concurrent
  sibling lookup, duplicate native holds, proxy promotion, registration/probe
  versus unload races, admission closure, reverse cleanup and injected errors.
  An independent compile against the pinned Linux headers checks the new
  offsets and signatures. All providers build natively; test and package
  dependencies pass Bazel analysis.
- New manual target `//pkgs/linux-compat/linuxdrv_loader:linuxdrv_pci_test`
  loads a self-authored Linux-target ELF fixture. It is neither autoloaded nor
  packaged. A disposable UEFI/ZFS guest uses QEMU PCI test device `1b36:0005`
  for native BAR reservation, activation/reactivation, MMIO and detach. The
  device's own counter confirms the write. Normal exit, failed initialization
  and a failed probe retaining a self-reference all clean up, with unload
  refusing until that reference is released. QEMU's interface is described in
  its [PCI test-device specification](https://www.qemu.org/docs/master/specs/pci-testdev.html).
- The first guest attempt failed before fixture initialization because the
  compiler removed a descriptor referenced only by inline assembly. Marking
  that descriptor used fixed the fixture; the failed guest was stopped and
  does not count as a pass. The final guest passes all fixtures and writable
  ZFS boot checks and exits zero.
- Three subsequent physical cycles require explicit workqueue and PCI pass
  sysctls. PCI resource writes use a synthetic backend on physical hardware;
  the Apple NVMe path only acquires/releases references, checks identity and
  denied capture, and confirms its command register is unchanged. Native BCE
  retains keyboard/trackpad ownership. These checks do not qualify real T2
  probe, IRQ delivery, audio, camera or PCI takeover.

All **60 changed compatibility source/build/manifest files** match the native
worker. Guest-staged modules match the final native outputs byte for byte.
These unsigned identities supersede the preceding checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `000f7f631ad5bea6d898dac027e0453cb101ec23c852c026daa25cf24c40a11f` |
| Core | `7d0275ec62f93c9333a9a9e221404016123be83505308ff812f627142b8fe04d` |
| PCI ABI 2 | `7ece2baf00a3becf37a9633d16b83a6ad3408ea66f183d4d1428340e02a63c9b` |
| ALSA (PCI ABI 2) | `582ce167c209c3293fc7993184d324d39a7b09ba8c38a16b1ff3bf8677344001` |
| Placement/callback fixture | `f8a8abead480ee3f3d04a1b0726f7ed05381d4eaec9abfdec960cfa4af94cd35` |
| Synchronization fixture | `c84624453c71784ec86ac8afe090ac8f699dd3c2df6818543450f7091890a78a` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `43c2cba5a4709cc2238cf2bef0181955e3cf3b794b5cb40ecc558ece50bbb732` |
| PCI ownership fixture | `2922ea7f4f162af4c88f44fc086091fe8216d64a0b3faac9ef58beed1daa9030` |
| Actual T2 rejection audit | `cbcfbd38a601bc41b3b33edf685c65546c705c41d475287bf728519bcbf3e731` |

The pinned T2 audit now reports **50 matching CRCs, zero CRC errors, 46 missing
imports, 11 placeholders and 19 unqualified core imports**. Native missing-path,
wrong-digest and real-module missing-import rejection checks pass. Temporary
KLDs are unloaded and the audit setting is cleared; only native Apple BCE
remains from these transport modules. No T2 initializer is authorized by these
fixture results. Existing authority, stale
release-lock and receipt failures remain open.

## Coherent DMA checkpoint

Coherent allocation now uses the owning PCI device's native `bus_dma` parent,
a one-segment tag, zeroed DMA memory and the bus address returned by the loaded
map. It no longer uses an unrestricted contiguous allocation plus a CPU physical
address, and the controller path no longer invents a DMA address. Native
allocation uses nonblocking metadata/memory requests; allocation can fail.

`dma_alloc_attrs`, `dma_free_attrs`, `dma_set_mask` and
`dma_set_coherent_mask` are now machine/CRC-qualified for the pinned amd64
profile. The independent header check verifies all four signatures and the
actual `GFP_KERNEL=0xcc0` and `GFP_ATOMIC=0x820` values. Observed T2 coherent
allocation call sites use `GFP_KERNEL` and zero attributes. The adapter accepts
only GFP bits within `0xce0` and zero attributes; other flags/attributes
fail. Atomic interrupt-context allocation is not hardware-qualified here.

PCI streaming/coherent masks start at 32 bits, matching the
[Linux 6.12 PCI initialization](https://github.com/torvalds/linux/blob/v6.12/drivers/pci/probe.c).
The selected profile accepts contiguous masks from 32 through 64 bits, including
T2's 37-bit mask, and validates the complete returned bus-address range. Mask
changes are refused while a coherent buffer holds that device. The old mask
trampoline's stale numeric offset is removed; measured fields are updated
through the canonical PCI object.

Each successful buffer holds its managed PCI device until free completes.
Native-owned reference-only siblings cannot allocate DMA or change masks.
The Core registry tracks device, exact size, CPU address and bus address;
mismatched and concurrent duplicate frees are refused. Backend
free errors retain the record for retry, and allocation/free operations fence
backend replacement. Live buffers block native device/provider unload. This
adds a versioned DMA backend interface without changing the existing PCI backend
layout; use matching rebuilt Core and PCI artifacts.

Validation is scoped as follows:

- Controller ASan/UBSan and TSan tests pass coherent allocation/free ownership,
  distinct CPU/bus addresses, unsupported input rejection, injected allocation
  and free failures, retained free/retry and concurrent backend teardown.
  PCI tests additionally check managed DMA holds/masks and native-owner denial.
- Native FreeBSD ASan/UBSan regressions and all provider builds pass. Both
  targeted Bazel tests execute and pass with host headers/libraries; package
  dependencies pass analysis. The initial default hermetic invocation began
  building the full source libc dependency closure and was deliberately
  cancelled; it is not a pass. The bounded host-library run is reproducible:

  ```sh
  bazel test --config=freebsd --jobs=2 --local_resources=memory=1024 \
    --//build/sysroot:hermetic=false --//build/sysroot:hermetic_link=false \
    //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_dma_test \
    //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_pci_alsa_test
  ```
- The manual PCI Linux-target ELF fixture also captures only QEMU EDU
  `1234:11e8` for DMA. Following the device's
  [published register interface](https://www.qemu.org/docs/master/specs/edu.html),
  it transfers a pattern from one page of an 8 KiB coherent allocation into
  device memory and back into another page, then compares every byte. It checks
  zeroing, default/updated masks, alignment and invalid-free refusal. Normal
  exit and failed initialization clean up. A failed probe drops its ordinary
  self-reference, leaving **only the DMA hold**: unload refuses, then freeing
  that buffer permits retry, detach and exit. This is emulated PCI bus-master
  transfer evidence, not physical T2 DMA evidence.
- The final UEFI/ZFS guest requires explicit PCI/workqueue pass flags, zero
  loaded foreign modules and disabled unsigned admission before its boot-pass
  markers; it exits zero. The first DMA guest also passed, then the failed-probe
  case was tightened to isolate the DMA hold and the final artifacts retested.
- Three subsequent physical fixture cycles pass the explicit flags and the
  native Apple NVMe reference/identity check. Allocation and mask changes on
  that native-owned device are refused with its command register unchanged.
  Physical synthetic resource tests and actual T2 missing-path/wrong-digest/
  missing-import rejection also pass. Temporary KLDs unload, the audit setting
  is cleared, and native Apple BCE retains input. No T2 initializer runs.

All **62 changed compatibility source/build/manifest files** match the worker;
guest-staged KLDs match the final native artifacts. Latest unsigned identities:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `0ba85fc9d2c4ca2b1a62ebd6cc2096cfe18163f20ac2de64bd5b849d6df6d7c2` |
| Core with coherent DMA | `def5247288dde6063dc54bebc3b74f3f07ce17a69e20125b6c23521008acebb4` |
| PCI with native DMA backend | `901ced95d98c336f682008e7d50c351faaa86203c940cb63bda404d0bb7ce13a` |
| ALSA | `14a092d999db7a506dcb9616dd5a65f4afab8b556e1cb234ddb42d75f60a4f38` |
| Placement/callback fixture | `6f05f2aa15bdfdd5e1b87da23fd9c421c7409827d5b4b88bc76f80acff706514` |
| Synchronization fixture | `1b8675f3f35e8097cc00c1c3ab9cb14c2df7ae7ebb8e128a447dd719b8d156d3` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `ac1d8202620013a680cbaf7d0bd0805c804057c15b4e5adc5956bb53bc5f5aa9` |
| PCI/EDU DMA fixture | `d698c3edf13a799813997f57656e265402e1a21c21b2b486d33cee19cf4df71f` |
| Actual T2 rejection audit | `701f02ee73b230cbe5883f84f7e6cb2c5d1d50c9b1a4e7ba17a5a97543900e1f` |

The actual pinned T2 binary now has **54 matching CRCs, zero CRC errors,
46 missing imports, 11 placeholders and 15 unqualified core imports**. This
qualifies the measured coherent DMA path only. Streaming page/scatter-gather
DMA, foreign page representation, other architectures and IOMMU hardware
qualification remain open, along with PCM/USB lifetime and actual audio/camera
acceptance. Existing authority, release-lock and receipt gates remain failed.

## Streaming DMA and scatter-gather checkpoint

The Core DMA backend is now ABI **2**; matching rebuilt Core and PCI modules
are required. A version/size guard rejects the old callback layout. Coherent
allocation remains separate from streaming mappings, and PCI DMA acquisition
selects the device's streaming or coherent mask explicitly.

- Native page mappings validate that the CPU range is wired kernel memory,
  inherit the owning PCI bus DMA tag and obtain bus addresses through
  `bus_dmamap_load`. Direction 0/1/2 selects bidirectional/to-device/from-device
  synchronization. Admission performs PRE synchronization; unmap performs POST
  synchronization before unloading/destroying the map. Explicit CPU/device
  synchronization is implemented too. Native buffers remain the caller's
  responsibility through unmap; this is not user-memory pinning.
- Each live mapping holds its managed PCI device and prevents backend teardown.
  Unmap errors retain mappings for retry. SG construction, mapping and rollback
  track ownership independently; a failed later segment unwinds earlier ones.
  If rollback itself fails, remaining mappings stay visible for explicit retry
  and unload stays busy. Registry publication of completed page-map results is
  serialized; the first TSan run found a publication race and the corrected
  implementation passes.
- The measured SG layout includes original length at 12, DMA address at 16,
  DMA length at 24 and DMA flags at 28, with 32-byte entries. Both length fields
  are populated correctly. Flat and chained lists work; mapped entries preserve
  the original count as required by this T2 binary. Page-array construction
  keeps entries within each page and requested segment limit instead of
  assuming virtual adjacency means physical adjacency. Nonzero DMA flags,
  attributes, unsupported directions and invalid geometry fail. The profile
  bounds lists to 16,384 entries and native individual mappings to 64 MiB.
- Owned SG tables refuse destruction during pending or live mapping. Mismatched
  unmaps cannot release another device/direction/length. Live SG metadata also
  blocks Core KLD unload. Callers must retain external SG arrays through unmap.

The pinned binary computes 64-byte page handles inline and passes them to
DMA/SG APIs without dereferencing Linux page fields. This adapter models those
handles as reversible virtual page numbers. The imported address-bias globals
and `vmalloc_to_page` agree with that arithmetic; **page handles are neither
FreeBSD vm_page pointers nor hardware DMA addresses**. The native backend always
translates the corresponding CPU buffer through `bus_dma`. This does not supply
dereferenceable Linux page structures, a physical-PFN interface, general highmem
or arbitrary modules' inline page operations. A different driver binary needs
its page use qualified separately. Numeric layouts, function signatures and
configuration fields are independently checked against the pinned headers.

Validation:

- Controller ASan/UBSan and TSan pass page arithmetic, page/SG lifetime and sync,
  chained lists, page-array geometry, partial rollback and retained rollback
  failures. Tests also block an in-flight SG map while another thread attempts
  table destruction, duplicate admission and backend teardown. Native FreeBSD
  ASan/UBSan regressions pass. All providers build, and package dependencies
  pass analysis. The first native attempt exhausted the retained 512 MiB JVM
  cache; bounded batch builds avoid that retained cache. A fixture header-order
  error was corrected before the successful native build.
- Three native Bazel tests execute and pass with host headers/libraries:
  `linuxdrv_dma_test`, `linuxdrv_stream_test` and `linuxdrv_pci_alsa_test`, using
  the host-library flags in the preceding checkpoint. This is not a full
  hermetic project-test claim.
- A fresh **6 GiB** UEFI/ZFS guest runs the Linux-target ELF PCI fixture against
  QEMU EDU. Its native test buffer is explicitly allocated **above 4 GiB**;
  the device/streaming mask is **32 bits**. Page and SG transfers copy patterns
  into emulated device memory and back, requiring bounce-buffer synchronization
  to recover every byte in the high CPU buffer. To-device, from-device and
  bidirectional paths, explicit CPU/device sync, the seven-argument page-array
  constructor and mapped-table free refusal pass. Coherent tests still pass.
- The failed-probe cases independently retain a coherent buffer and a streaming
  SG mapping. The streaming case frees its coherent buffer and drops ordinary
  self references, leaving **only streaming device holds**: unload refuses,
  unmap/table free releases them, and retry/detach/exit succeeds. Explicit
  PCI/workqueue flags, zero loaded foreign modules, disabled unsigned admission
  and writable ZFS boot markers pass; the guest exits zero.
- Three subsequent physical fixture cycles and actual pinned-module rejection
  checks pass. Physical writes remain on the synthetic backend; the real Apple
  NVMe path checks native ownership/identity and denied DMA allocation with its
  command register unchanged. No physical T2 DMA transfer is claimed. Temporary
  KLDs unload, the audit setting is cleared and native Apple BCE retains input.

All **63 changed compatibility source/build/manifest files** match the worker.
Guest-staged modules match the native outputs byte for byte. Unsigned identities
superseding the coherent checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `ac92f101a6340ccf8426eacc7d156591df72285282d104a2bbaa57925d9f7ea3` |
| Core with streaming DMA/SG | `b00f4a263043b14956fde05ce907306dc07f636432288b359411b154a9c45f39` |
| PCI with streaming backend | `878798e43655d0313f550c320daec0fab7c5aac6600877285dab3cde17093785` |
| ALSA | `31db579950d53a2a987b16d454bb0353c02e98036078627f3cba6eed91ab5f2d` |
| Placement/callback fixture | `1ac8119f5d48eea4114586061e361d8024927f673cc2b2b8525c22e850964653` |
| Synchronization fixture | `76447db09f0c40dd6dc60f184dab6b002e1709429ea0de5792501464c34c9d11` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `dd1f71434eedb8ea7dbedfd575df172106b202c8884a9fe3143c72c7085d3f2c` |
| PCI/coherent/streaming fixture | `3d3841229181ed48ff2a0572fce284b1b27a04bd3cf68af6e31b55d49c920455` |
| Actual T2 rejection audit | `0c9901c9ce3379be49d957b337e649c6fd1a96fb47fe1686923a4b347d1dfd1d` |

The actual T2 audit now reports **67 matching CRCs, zero CRC errors, 37 missing
imports, 7 placeholders and 15 unqualified core imports**. The real initializer
still does not run. Core allocator/GFP/cache semantics and page-allocation
exports, PCM/USB lifetimes, ALSA locks/jacks and the USB HCD bridge remain open.
Physical T2/IOMMU behavior, input, listening, frames, suspend/resume and measured
performance still require acceptance. Authority, release-lock and receipt gates
remain failed.

## ALSA locks, callbacks and teardown checkpoint — 2026-12-26

The ALSA facet/backend and NativeALSA KLD now require **ABI 2**. Core remains
KLD 1, NativePCI 2 and Loader 3. Backend version/size checks precede callback
access; explicit Core and PCI dependencies supply synchronization and teardown
ordering. All seven required PCM operations hold executable-arena leases. Card
and stream references protect native calls while locks are dropped, and module
admission closes before cleanup. The generic post-exit cleanup also covers a
failed initializer which omits card destruction.

The measured `pcm->nonatomic` byte at offset 465 selects a sleepable mutex;
zero selects IRQ-saving spin locking. The actual pinned T2 binary writes one
to this byte. Native fixture triggers assert interrupts enabled and sleep for
one tick in that mode; the atomic variant asserts interrupts disabled. Numeric
layouts, function signatures, runtime boundary/state and status/control fields
are independently compiled against the pinned headers. Both stream-lock exports
have matching CRCs and per-symbol amd64 checks.

Native operations serialize control changes, track hardware setup through
partial failures, and preserve state for close/hw-free retries. Ring position
updates maintain a wrapped hardware total, while application pointers may span
the ALSA boundary rather than only one ring. Period notification releases the
operation and PCM data locks before calling the native backend, while retaining
the stream/card; the callback can reenter position and stop operations. The
native sound backend drops its channel mutex around foreign trigger/position
calls and keeps the last good pointer on a position error.

A native PCI client pre-remove hook quiesces published audio children before
foreign driver removal. A busy child stops removal before the driver's remove
callback. Cards retain canonical PCI parent references until native users are
quiesced. Native unpublish/close happens before releasing callback leases, while
card/private bytes remain available to foreign remove/exit. Explicit card free
and post-exit fallback destroy them exactly once. Failed publish rollback and
unpublish errors retain objects and leases for retry; partially completed
unpublish leaves admission closed. Nonnull card/runtime `private_free` hooks
are outside this selected profile and return ENOSYS with state retained.

Validation:

- Controller ASan/UBSan and TSan pass both lock modes, contended locking,
  concurrent pointer/stop, pointer wraparound, notification reentry, close and
  hw-free retries, unpublish refusal/retry, executable leases and late card
  admission refusal. Native FreeBSD ASan/UBSan regressions pass; all providers
  build and package dependencies pass analysis. Three native Bazel tests run
  with host headers/libraries and pass using the preceding checkpoint's flags.
- A fresh 6 GiB UEFI/ZFS guest passes both ALSA lock modes, the sleeping trigger,
  callback reentry, lease-based unload refusal and exit-time card/private-data
  checks. Failed initialization leaves an otherwise unfreed card for generic
  post-exit cleanup. Existing BAR, coherent and high-memory streaming/SG DMA
  checks still pass, including 32-bit bounce mapping and retained-resource retry.
  Explicit PCI/workqueue flags are one, loaded foreign modules zero and unsigned
  admission disabled. Writable ZFS boot markers pass and QEMU exits zero.
- Three subsequent physical fixture cycles pass on the MacBook. ALSA uses a
  **mock native backend**, including notification reentry; these are kernel
  compatibility checks, not sound(4) playback or speaker tests. Actual PCI access
  remains read-only Apple NVMe identity/reference and native-owner denial, with
  its command register unchanged. The real T2 initializer is not called.
- The actual pinned driver still reaches native missing-import rejection (-2).
  Missing-path and wrong-digest checks also refuse it. Temporary KLDs unload
  normally, the audit setting is cleared, and native Apple BCE retains input.

All 63 changed compatibility source/build/manifest files match the native
worker. The nine guest-staged modules match native outputs byte for byte. These
unsigned identities supersede the streaming checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `265674c333e74bad530c0046ffbeec6bc6d75dd50a6f0dac2cb0bbe235cebdf3` |
| Core | `3e53da6d020174a892c22d557e1949c7514776d5fa464017c6ab7d62aaeae2f5` |
| PCI with client pre-remove hook | `65b4f563318574f672d2d2946c32ab0745de33bb11426a3450e346ca4dd20a56` |
| ALSA ABI 2 | `8711fde1e72181edcba0a199a4a2293639462ea2afb20329cf1141729c80a24c` |
| Placement/callback fixture | `f9a48ea031143a1a9d0d1fe3ed199d1f92defdff5649963fa263bd75a0249ca4` |
| Synchronization fixture | `236c10be1fce60d2dd4ca44fa2e47920eaef602ec88f75b327ecf3521231ccb1` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `644bb6dfea4b280108b4b5c87831fd4c7308dad28719d0966d1e072440068d39` |
| PCI/DMA/ALSA fixture | `0cebc9ef5d587918ff6c0e012d3c7925f76b821b8309d798ecbddb3f7b1f7d10` |
| Actual T2 rejection audit | `372c2f7788b6c4b80d32d2743b07202b4f1118e740dcb5bed5fb3af0c708674e` |

The actual driver audit now reports **69 matching CRCs, zero CRC errors,
35 missing imports, 7 placeholders and 15 unqualified core imports**. Remaining
work includes jack/routing, allocator/GFP/cache/page-allocation semantics, native
USB HCD/URB and buffer lifetime, architecture-specific core imports, and real
sound I/O. Select and qualify the current upstream T2 stack before recoverable
hardware takeover. Listening, frames, input, suspend/resume and performance
acceptance remain open. Authority, release-lock and receipt gates remain failed.

## Allocation, cache and page checkpoint — 2026-12-26

`linuxdrv_memory.c` replaces raw Linux GFP forwarding to native LinuxKPI and
unchecked cache tokens. The measured cache table is 448 bytes: four rows of
14 pointers. Only the normal, unaccounted, non-DMA row is supported; opaque
handles and requested size must select the same measured bucket, including
96/192-byte buckets. No Linux `kmem_cache` fields are supplied. The pinned
headers also prove this build's `__kvmalloc_node_noprof` takes **four arguments**
(size, bucket-table pointer, flags, node). Its old three-argument wrapper is
replaced; custom bucket tables and explicit NUMA nodes are rejected.

The selected amd64 profile provides checked heap/cache allocation, duplication,
reallocation, vmalloc/vzalloc, kvmalloc, page allocation and exact frees:

- Linux GFP bits are checked and translated, never passed to a native allocator.
  Reclaim/IO/FS/priority hints permit best-effort allocation; native requests use
  NOWAIT and may fail early. Allocations are zeroed, including requests without
  ZERO. NOFAIL, zone/accounted/movable/compound-page requests and unsupported
  flags fail rather than silently gaining different semantics.
- Heap allocations are bounded to 4 MiB, virtual allocations to 64 MiB and page
  orders to 0–10. Heap/page memory is wired and physically contiguous; virtual
  memory is wired but need not be contiguous. The amd64 direct-map alias of
  larger contiguous allocations preserves CPU and physical order alignment;
  the original native mapping is retained for free. Small heap windows have
  sufficient alignment to stay within one physical page.
- Non-reclaim and atomic-context requests use a preallocated reserve of
  **256 page-sized buffers with metadata**. Exhaustion returns NULL and released
  slots can be reused. Larger requests without reclaim permission fail when
  this reserve cannot serve them. Critical nesting, interrupt nesting and the
  amd64 interrupt-enable flag are checked, including inline IRQ masking which
  has no FreeBSD critical counter. Native malloc/free are never called there.
- Native frees requiring allocator/VM work are deferred from atomic context to
  a private fast taskqueue. Drain and in-flight/retired guards precede Core
  teardown. Module-owner records use a 128-entry pool, and kernel loader cleanup
  registration uses a separate 1,024-handle pool so the first atomic allocation
  can register cleanup without native allocation. Admission fails on exhaustion.
- Zero-size heap requests return Linux's ZERO_SIZE_PTR. Reallocation copies the
  valid old prefix and releases the old buffer only after success; failure
  preserves it. Unknown, interior, wrong-kind and wrong-order frees are rejected. A repeat
  free after removal cannot find that allocation. Reallocation across different module owners
  is rejected. Per-owner post-exit cleanup handles ordinary exit and failed
  initialization; driver-private data stays valid through foreign exit.

Native C clients retain responsibility for their own allocations, and runtime
reset does not invalidate their live buffers. DMA callers must still retain
wired CPU buffers through unmap/completion. This does not provide dereferenceable
Linux page structures, arbitrary cache creation, Linux reclaim policy/reserves,
NUMA policy or general physical-PFN operations. Core/Loader/PCI/ALSA KLD versions
remain 1/3/2/2; all affected modules are rebuilt together.

Validation:

- Independent compilation against the pinned headers checks cache geometry,
  GFP values, limits and all newly qualified allocation signatures. Controller
  ASan/UBSan and TSan pass allocation/free, realloc growth/shrink/failure, cache
  rejection, concurrent native callers and concurrent first module-owner
  admission. Native FreeBSD sanitizer regressions and all provider builds pass.
  Four native Bazel tests pass with host headers/libraries: memory, coherent DMA,
  streaming DMA and PCI/ALSA. This does not claim a full hermetic project pass.
- An earlier guest caught a malloc-in-critical-section panic even with NOWAIT;
  another attempt failed allocation validation. The implementation now uses
  reserves/deferred frees and aligned direct aliases. A premature image copy
  also failed checksum validation and was discarded. None is counted as a pass.
- The final checksum-matched 6 GiB UEFI/ZFS guest runs actual CRC-bound Linux ELF
  imports. It verifies first owner/cleanup admission under an IRQ-saving lock,
  two complete atomic reserve exhaustion/reuse cycles, inline CLI allocation,
  deferred heap/vmalloc frees, physical heap/page contiguity, zeroing, data
  preservation, unsupported requests, wrong-order refusal, and private data
  remaining live through exit followed by automatic cleanup. Normal and failed
  initialization leave zero memory owners/allocations after draining.
- Existing ALSA lock/reentry/lifetime, BAR, coherent and high-memory streaming
  DMA tests still pass. Explicit PCI/workqueue flags are one, foreign module
  count is zero, unsigned admission is disabled, writable ZFS markers pass and
  QEMU exits zero.
- Three subsequent physical fixture cycles pass the same memory/ALSA assertions.
  Actual PCI access remains read-only native NVMe identity/reference and denied
  ownership capture with its command register unchanged; resource writes use
  the synthetic backend. This is not physical T2 DMA or sound playback.
- The actual pinned module again refuses missing path, wrong digest and missing
  imports (-2) without initialization. Temporary KLDs unload normally, the audit
  setting is removed and native Apple BCE retains input.

All **65 changed compatibility source/build/manifest files** match the native
worker; the nine guest-staged KLDs match native outputs byte for byte. Unsigned
identities superseding the ALSA checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader with IRQ-safe cleanup reserve | `4be0c047ac17684cc6cd05ca726fe547749efdab40e840030d0fe67542176db2` |
| Core with checked memory runtime | `c706fb583c8dd10be776ccec9e618e41d7fa51a7bc0905c92060ce314a56c6bd` |
| PCI | `017a4f386e54b8c831019a0d5b6bc23de94b6f4c57a76aa61c16b22e48f2fd7b` |
| ALSA | `f5baea87bf8192099ea0d459b6db99424b86284869b6db3046c217f17da3e62a` |
| Placement/callback fixture | `a4369ebc6efa55e7cb8c4eef34dc00b6114c06a8c32aca0d8de539ce04d97de6` |
| Synchronization fixture | `1fdeeaadfac67728696eb198495012020a269f333c9c99ba49344b46ad2b5f32` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `c16b27cd0eeabd0ce15ada3b008ce2bacef0515000a494458e34f503be8f169c` |
| PCI/DMA/ALSA/memory fixture | `54218aba99790f46458755af7b32b5b7d08f071204880c29c4cbfb68e5386e60` |
| Actual T2 rejection audit | `d5701f58e3f8a0b750798f7e8cd1927cc46eaf36974dd2cf1afb6d6f8e8d67b8` |

The actual binary audit now reports **77 matching CRCs, zero CRC errors,
32 missing imports, 7 placeholders and 10 unqualified core imports**. Remaining
core qualification includes strings/formatting, clocks, module parameter objects
and x86 execution state. Native sound I/O, ALSA jacks/routing, USB HCD/URB lifetime,
current upstream T2 driver selection and recoverable hardware takeover remain
open. No speaker/headphone listening or camera frames are claimed. Existing
authority, release-lock and receipt gates remain failed.

## Native sound(4) playback bridge checkpoint — 2026-12-26

The native frontend now has end-to-end user-space playback evidence with a
self-authored Linux ELF PCM driver and a **synthetic data sink**, including on
the physical MacBook. This qualifies the sound(4) bridge, not T2 hardware,
speakers, headphones or microphone capture.

The exercise fixes an actual Linux trigger ABI error: START is **1** and STOP
is **0**; the previous adapter and its mock test used the reverse values. The
pinned upstream headers now independently assert the constants. Native PCM
channels are marked MPSAFE, while foreign trigger callbacks can still sleep
outside the native channel lock with their stream/card references retained.

Native `channel_getptr` now preserves sound(4)'s channel mutex and reads a
cached period position. It no longer drops that mutex to invoke a possibly
sleeping Linux pointer callback. Core samples Linux before native period
notification; a non-sleeping accessor exposes that sample, and the backend
updates its cache under the native channel lock. A host regression asserts the
accessor does not invoke foreign code. Dropping the channel lock from getptr
could allow concurrent sound updates to commit stale positions. Start resets
the native pointer cache; period notification continues to run after releasing
both Core PCM locks.

Native unpublish preflights every child for open DSP clients and retained
buffer references before changing a publication. A dedicated private status
outside the native errno range means no progress was made. Core maps it to
EBUSY and restores the card's previous admission state, allowing existing PCM
I/O to continue after refusal. Other teardown failures still retain closing
state and leases for retry. Direct native child detach is refused outside the
card/PCI quiesce protocol. Backend/facet layouts and KLD versions are unchanged.

Developer-only targets, with no package or autoload rule:

- `//pkgs/linux-compat/linuxdrv_loader:linuxdrv_pcm_test` builds a Linux-target
  ELF with real ALSA/PCI CRC imports, a minimal synthetic PCI parent and a native
  monitor. It publishes an actual sound(4) DSP device using the production
  backend. Its software period clock runs callbacks on a private taskqueue;
  the nonatomic trigger sleeps. No physical PCI function is captured.
- `//pkgs/linux-compat/linuxdrv_loader:native_pcm_user` builds a static FreeBSD
  application. It obtains only the fixture's explicit DSP unit, selects S16_LE,
  stereo/48 kHz, prefills the software queue and starts output. It compares
  **65,536 deterministic bytes** captured from the Linux driver's 8 KiB ring,
  spanning multiple wraps. It also attempts foreign unload with an open stopped
  DSP, requires BUSY, then verifies that playback still works. Finish requires
  exactly one foreign PCM close and module exit, zero errors and DSP removal.

Both targets build with `--config=freebsd --jobs=2
--local_resources=memory=1024`. After loading the matching Loader/Core/PCI/ALSA
providers in a disposable environment, load `linuxdrv_pcm_test.ko`, run
`linuxdrv_pcm_user`, then unload the test KLD. The application never opens the
default DSP or a caller-selected physical unit. This is a manual integration
fixture; its generated bytes are captured in memory rather than sent to speakers.

Validation:

- Controller ASan/UBSan and TSan pass the revised trigger, no-progress refusal,
  resumed I/O and period-cache tests. Native FreeBSD sanitizer regressions and
  all provider builds pass. Four native Bazel tests pass with host headers and
  libraries. Independent pinned-header checks pass. An initial package-analysis
  stage hit a transient Bazel registry DNS failure; its analysis-only retry and
  the final complete qualification pass, without changing resolver settings.
- The first guest passed, but its first subsequent physical run exposed one
  inserted silent period at a producer refill boundary. The capture contained
  every payload block in order; this was not missing or reordered payload data.
  That run is a failure. The final test prefills the queue before output starts
  and uses a period interval derived from 256 frames at 48 kHz, eliminating its
  dependence on user-space refill deadlines. The getptr locking fix is separate;
  the failed capture alone does not prove that race caused its silent block.
- The final checksum-matched **6 GiB UEFI/ZFS guest** passes the full byte
  comparison over 80 period callbacks, sleeping trigger, open-DSP refusal/resume
  and complete close/exit cleanup. Existing placement, synchronization, timer,
  workqueue, IRQ/MMIO, BAR and high-memory 32-bit-mask DMA fixtures still pass.
  Explicit flags and writable ZFS markers pass; QEMU exits zero.
- Three subsequent physical MacBook cycles each pass the same 65,536-byte
  comparison over 80 periods and cleanup assertions. Three additional physical
  regression cycles pass. The real NVMe check remains read-only identity and
  native-owner denial with its command register unchanged.
- The actual pinned T2 module again refuses missing path, wrong digest and
  missing imports (-2), without initialization. Temporary KLDs unload, the audit
  setting is absent and native Apple BCE retains input. No reboot or persistent
  driver selection is changed.

All **69 changed compatibility source/build/manifest files** match the native
worker. Ten guest-staged KLDs and the static application match native outputs
byte for byte. Unsigned identities superseding the allocation checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `d200313bb0696c1c2f16df2d5f1dab4a09e0302556b02d76281e983fb92003d1` |
| Core | `fa241e1716a138a39f09a7423555f903a99d29c3def8f43af53346a85dc34b6f` |
| PCI | `81aed8ecc4418514b0f6828ce41bba96bef1aecacc2083cce00a47fc184372de` |
| ALSA with native sound fixes | `f4762515195a0ce50d24039a2f45e826274b6c7d22114ce5403586bd7e8ca631` |
| Placement/callback fixture | `3e519620f70e529d2b21c467e085a428236fe9577b74fdb255c5eac41f03a3a5` |
| Synchronization fixture | `bf6cd86ece146d58417b1b340d8143903560de4c7ad65420ab6668919365e415` |
| Timer fixture | `8e6b02d0084dc24da746bf8a88a9b1f0a645306c2ec078ad7957de2197b37994` |
| Workqueue/IRQ/MMIO fixture | `c52794a3e52933dbf84670628b7940905d0cb574a45c42e50737aefd2e629eb0` |
| PCI/DMA/ALSA/memory fixture | `5a6f2384aed25b3381f1f1d05fb7bc5b5abd975b2eea6bb150b4da7ba60b4fc5` |
| Actual T2 rejection audit | `53c391b276bf87d68266fb24330be315283e2026d3b0ae4beb8fb610194c030d` |
| Native sound PCM fixture | `b434ef35449f2bc124f3bc34b84940f7f65f029a25fa3e48c68712c9c1b4e2e0` |
| Static native DSP test application | `4cd0f606ee08528994831f75649560ac0dcaa406954488ccd0b37ac732de2aee` |

The actual T2 audit remains **77 matching CRCs, zero CRC errors, 32 missing
imports, 7 placeholders and 10 unqualified core imports**. Real T2 buffering and
routing, ALSA jacks, native USB HCD/URB retention, x86 execution state and current
upstream driver selection remain open. This synthetic nonatomic playback test
does not establish capture, hard-IRQ native sound notification, full format/rate
coverage, underrun behavior under load, latency, suspend/resume or physical
speaker/headphone/camera acceptance. Authority, release-lock and receipt gates
remain failed.

## Current split stack candidate, 2026-12-26

The operator agreed to evaluate the current split stack before extending the old
combined binary further. The selected diagnostic source is
[t2linux/linux-t2-patches at dac1c80e6d318a90eac39fffb1c564f1b04370ea](https://github.com/t2linux/linux-t2-patches/tree/dac1c80e6d318a90eac39fffb1c564f1b04370ea),
whose `version` file selects Linux 7.4. Its complete archive and the earlier
complete 6.12 header package are retained by
[`pkgs/drivers/t2bce-linux/SOURCE.json`](../../pkgs/drivers/t2bce-linux/SOURCE.json).
The full patch archive SHA-256 is
`94f85c3c07cc9ba8e3c31a59e251ee737ed6ff3d37061e9820ebfb015e3f091d`;
the upstream driver patch SHA-256 is
`4d578bc58d40d2c521f90e8aa9eb3d941e0ad3339e8df584f3795cd36ae2fa6c`.
No upstream source is discarded, including the optional AVE encoder source.

Unchanged source fails to compile against 6.12 because `WQ_PERCPU` is newer.
The retained one-line backport uses flags `0`, which selects the bound default
in the pinned 6.12 headers. This preserves the requested queue type; it does
not establish that the compatibility layer implements it. These are patched,
locally built diagnostic modules, not unmodified upstream binaries or a
replacement for the primary binary-loading policy. No GPL source is linked
into the BSD kernel. The old combined binary remains the regression input.

The standalone recipe verifies both full input hashes and the upstream patch,
extracts all source, applies the explicit backport and builds DMA, core, VHCI
and audio with external Kbuild, two jobs and no installation/loading. Linux
amd64 farmd tasks `1798320433-a02c1ae4` and `1798320446-2665a861` each succeeded
in a fresh directory, with 2 GiB memory and 600-second wall limits. All four
hashes agree between directories and are retained in `modules.sha256`.
Compiler: GCC 16.2.1, with Kbuild's warning that upstream headers were built
using GCC 12.2.0. Path normalization changes debug paths, not hardening flags.
BTF generation was skipped because no matching `vmlinux` was supplied.
An earlier recipe attempt built the modules but failed its evidence step on
the header package's unavailable `.config` link; the corrected recipe hashes
the actual generated configuration files instead.

| Candidate | SHA-256 |
| --- | --- |
| DMA | `69804076ad5e80e044365bc1788b283248f4c1cd6f39ecea18f1fee8625d21ea` |
| Core | `f367d7144c8e5c9ca97db1056d4f9c1b2c61feea2902127e0ed6b7cee264075f` |
| VHCI | `33e403e226c186ca2bd0762513dd4459e1fe9308959894767fcb02cbdee5203a` |
| Audio | `dc8ff9f2983c081b91ad53a53ddd990e9b28efbff08516c69212efb076c5ca12` |

The new manual `linuxdrv_module_audit` target extends the existing pinned
combined-driver audit with an explicit candidate SHA argument and a larger
bounded input size. It never calls an initializer. Native FreeBSD task
`1798320665-f36745d1` compiled the final audit source with warnings as errors
and AddressSanitizer/UndefinedBehaviorSanitizer, verified all candidate file
hashes and audited them plus the old combined binary. The macOS controller
audit agrees with the native result:

| Candidate | Imports | Provider CRC matches | CRC errors | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 14 | 0 | 10 | 7 | 2 |
| Core | 108 | 39 | 0 | 59 | 7 | 3 |
| VHCI | 76 | 19 | 0 | 50 | 5 | 2 |
| Audio | 119 | 45 | 0 | 56 | 9 | 9 |

Native Bazel analysis of the manual audit, existing regression test and new
retained-input target also passes (`1798320514-a242b42a`); the fetch verifies
the new source-reference tree digest. This is analysis, not a claim that a
FreeBSD build compiled the GPL Linux sources.

These standalone audits report sibling-module imports as missing: 31 in Core,
25 in VHCI and 20 in Audio. A separate comparison of the actual `__versions`
sections against generated `Module.symvers` finds matching CRCs for all 76
dependency imports. It does not initialize or register any sibling module.
After separating those dependencies there are 66 distinct missing kernel
imports, in addition to placeholders and imports awaiting qualification.
CRC matches are ABI metadata checks, not proof of complete semantics or valid
inlined page/per-CPU accesses for the new stack.

The candidate adds DMA pools, wait queues, SRCU, high-resolution timers,
device links, IRQ controls, debugfs/user mappings and additional ALSA operations
to the earlier gaps. In particular, `snd_pcm_period_elapsed_under_stream_lock`
must preserve the new driver's stream-lock ownership, and its bound message
queue and reclaim-capable ordered queue require explicit runtime support.
USB HCD/URB ownership and ALSA jacks remain required. Compiler thunks, stack
canaries, scheduling instrumentation and x86 execution state are still gates.

All five native userspace dry loads returned -34; this remains the userspace
address-placement limit, not a native kernel execution result. The earlier
old-binary kernel audit remains separate. No new candidate was initialized,
no native BCE owner was detached and no physical sound or frames were produced.
The source/build candidate is now pinned; physical driver selection and
application acceptance remain open.

## DMA pools for the split transport, 2026-12-26

Core now exports the measured amd64 `dma_pool_create`, `dma_pool_alloc`,
`dma_pool_free` and `dma_pool_destroy` interfaces. The independent pinned-header
check verifies all four prototypes and `Module.symvers` supplies their CRCs.
The split driver's segment-list allocator requests 4,096-byte blocks aligned
to 4,096 bytes. This closes that interface gap without importing its GPL
implementation into the BSD kernel.

`linuxdrv_dma_pool.c` uses opaque pool handles and bitmaps outside the DMA
buffers. Each pool primes one coherent 4 KiB page through the existing owning
bus backend; its native device hold remains even while every block is free.
CPU and DMA addresses remain distinct. Ordinary coherent free cannot bypass
pool ownership. Exact pool, CPU block and DMA identity are required to free a
slot; double frees and interior/cross-pool/mismatched frees are rejected.
Blocks respect their bus-address boundary and requested power-of-two alignment;
`__GFP_ZERO` clears the returned rounded block before publication.

Cached allocation/free takes a spin lock and calls no native allocator,
bus_dma operation or sleeping primitive. Empty-cache atomic/non-reclaim
requests fail without changing the caller's DMA output. Reclaim-capable
requests can grow in thread context; creation/destruction require thread
context, including when x86 IF is masked without native critical nesting.
Supported payloads and alignment are at most 4 KiB; there are at most 128
pools and 256 coherent pages per pool. Larger geometries, unsupported GFP
semantics and a guarantee of atomic growth are outside this profile.
Priming one page is an eager allocation choice and may make creation fail
earlier than Linux under memory pressure. Hardware load/latency qualification
will determine whether the real USB workload needs additional reserves.

Destroy closes allocation admission. Active blocks, concurrent growth or a
failed backend free retain the pool, mapping and device hold. Exact frees and
another destroy/drain retry teardown. Module cleanup retires empty pools after
exit or failed initialization; orphaned active mappings remain retained rather
than being unmapped under hardware. Core refuses unload with retained pools.
Generation checks keep cleanup/drain snapshots from destroying a newer pool
that reused a freed handle's address. There is no forced release of an active
orphan and no general Linux sysfs pool interface.

Qualification:

- Controller ASan/UBSan and TSan pass boundary gaps, alignment/zeroing, cache
  exhaustion/reuse, coherent-free ownership denial, invalid frees, injected
  allocation/free failures, retained misaligned backend output, growth versus
  destroy, concurrent create/destroy/drain and owner/failed-init cleanup.
- Native build `1798321626-193cc329` compiles all 12 module/application targets
  and stages the final image.
  Native sanitizer/provider qualification `1798321237-597bda74` passes, followed
  by five native Bazel tests (`1798321298-cc649bad`). The expanded final pool
  test passes native ASan/UBSan and Bazel again in `1798321411-21acb9cd`.
  Bazel tests use the previously disclosed native host-header/link overrides;
  no full hermetic test pass is claimed.
- The final image task stages the exact matching modules. All 71
  changed compatibility files match their native copies, and the ten staged
  KLDs and DSP application match their build outputs. The guest image's
  SHA-256 before boot is
  `da1528f11b4f2634b1845d10aea81251a8114f8f17cf04b4e31d2f9a32051e19`.
  The 6 GiB/two-CPU UEFI/ZFS QEMU guest exits zero, passes its explicit PCI and
  workqueue flags, EDU pool-backed DMA roundtrip, inline-CLI pool cache and
  teardown checks, prior DMA/streaming fixtures and writable-root markers.
  Its native DSP test again compares 65,536 exact bytes over 80 periods. The
  final synthetic foreign module deliberately leaves an empty pool; normal
  exit and failed initialization both release it through recorded callsite
  ownership. All pool/DMA counters return to quiescence. The same final fixture
  is used in the physical check below.
- Physical task `1798321759-317c8d55` passes placement qualification and three
  sync/timer/workqueue/PCI fixture cycles, including new pool calls, inline-CLI
  cache exhaustion, foreign-owned empty-pool cleanup,
  busy destroy/free/retry and native-owned device denial. Physical pool pages
  use a synthetic bus backend with deliberately distinct CPU/DMA addresses;
  actual pool DMA transfer is qualified only on QEMU EDU. Native NVMe command
  state remains unchanged. The same sequential task passes three native DSP
  cycles, each with the same exact-byte/80-period comparison.
- Native split-candidate audit `1798321324-b906ec4e` now finds **18 provider CRC
  matches, zero CRC errors, six missing imports, seven placeholders and two
  unqualified imports** in the 33-import DMA module. Other split-module counts
  are unchanged. Across the stack there are **62 distinct missing kernel
  imports** after separating the same 76 sibling dependencies. These are
  non-initializing userspace audits; the old combined binary's separate native
  kernel missing-path/wrong-digest and missing-import refusal still passes
  (the same final sequential physical task), without calling its initializer.

| Current native artifact | SHA-256 |
| --- | --- |
| Loader | `dac4bef9051554cda061b4f628234df4b5eb3e8d707928342971d0e4283b7320` |
| Core | `b99609a2a54908ca337a845b709be0b0c640313ee3d758df14dae85d8042e925` |
| PCI | `74d5207f643c47cd0e3db53066651471e8d71e142860506ad2dd99cb12ceb395` |
| ALSA | `6e2dfa53fd2c7925672db00f1d18020785f9c6206faf10458e22fe8a15b585d6` |
| PCI/DMA/pool fixture | `2d128cd4df94a881b196e6049e896a42877fa29d1121f6d321f2236934d4b15f` |
| Old T2 kernel refusal audit | `ca5f6d8290ea4b289683eb908c87f9894cad4b6b49a9e9b383088c46ee2583c6` |

No real T2 module was initialized and no native T2 owner was detached. Pool
behavior under actual T2 DMA/IOMMU, parallel USB load, suspend/resume and
performance remains unqualified. Wait queues, SRCU, high-resolution timers,
bound/reclaim workqueues, ALSA extensions, architecture execution state and the
native USB HCD bridge still block the split stack. Speaker/headphone listening
and camera frames remain open, as do the existing authority/lock/receipt gates.

## Prepared wait queues and scheduling, 2026-12-26

`linuxdrv_wait.c` supplies CRC-bound amd64 `__init_waitqueue_head`,
`init_wait_entry`, `prepare_to_wait_event`, `finish_wait`, `__wake_up`,
`autoremove_wake_function`, `schedule` and `schedule_timeout`. This replaces
five Core placeholders and adds three exports. The independent header check
verifies all eight signatures, including the integer return from `__wake_up`,
and measured 24-byte heads/40-byte entries. The native Core KBI manifest now
includes the wait API and the previous pool API.

Foreign list links remain visible to inline `waitqueue_active()` checks.
Native records carry prepared state and an opaque native thread token; no
Linux `task_struct` is cast to a FreeBSD thread. A native spin gate and sleep
channel handshake preserve wakeups between preparation and sleep. Nonexclusive
waiters precede FIFO exclusive waiters, and wake mode/count select the matching
prepared records. Wakeups autoremove entries but retain their records and code
leases until `finish_wait`. Timeout leaves the entry linked for finish or
reprepare, while its task state becomes running. Running, unprepared scheduling
yields rather than inventing a blocking task state.

The measured profile uses HZ 250. Finite timeout arithmetic preserves the
remaining ticks without overflowing large inputs; `LONG_MAX` denotes an
infinite prepared wait. Pending code leases make module unload refuse even
after wake until finish. An already prepared waiter can reprepare using its
existing lease after new module admission closes. No unload cancellation or
fabricated wake releases live code.

The selected driver uses `TASK_UNINTERRUPTIBLE` for command-idle, audio drain
and endpoint pause waits. That is the supported state here. Other task states,
foreign signal delivery, custom wake functions, inline queue mutation and
nested/multiple prepared entries on one thread require separate work. Unsupported
states/flags and sleep with native critical nesting or x86 IF masked are rejected.
There are 1,024 static records, at most one per native thread; prepare/wake/finish
perform no dynamic allocation. This is not a general Linux scheduler or current/
per-CPU task implementation. The x86 execution-state gate remains open.

Qualification:

- Controller ASan/UBSan and TSan pass early wake, actual infinite and timed
  sleep, timeout/rearm, exclusive FIFO selection, 2,000 prepare/wake races,
  large/negative/zero timeouts, unsupported-state rejection and lifetime checks.
  Relocated and failed-initializer modules refuse unload while a record holds
  code; wake alone does not release it, finish does, and closed admission rejects
  a new record. The pinned-header layout/type check passes independently.
- Native sanitizer/provider qualification `1798322638-01d4f437` passes the wait,
  pool, IRQ, PCI/ALSA, allocation, DMA/SG, timer, workqueue and loader regressions
  and provider/package analysis. Final native wait sanitizers and six targeted
  Bazel tests pass in `1798323127-2164e48a`; unchanged tests may use the cache.
  The previously disclosed native host-header/link overrides remain in use.
- Final build/image task `1798323127-483ab59c` builds all 12 module/application
  targets and stages the matching kernel/module image. All 74 changed
  compatibility files match their native copies; the ten staged KLDs and DSP
  application match the outputs. The two-CPU/6 GiB UEFI/ZFS guest exits zero,
  verifies `sync_test_passed=1`, exercises finite and infinite foreign sleeps
  woken from a direct callout with IF explicitly masked, and rejects attempted
  sleep under masked IF. It also passes existing DMA/pool/PCI/workqueue tests,
  exact 65,536-byte/80-period native DSP playback and writable-root markers.
- Physical sequential task `1798323300-62996e7a` passes placement qualification,
  three sync/timer/workqueue/PCI fixture cycles and three native DSP cycles.
  Each sync cycle requires `sync_test_passed=1`, including actual finite and
  infinite foreign waits and the masked-callout wake. Native NVMe command state
  remains unchanged. Each DSP cycle again compares 65,536 bytes over 80 periods.
  The old T2 kernel missing-path/wrong-digest and missing-import refusal passes
  afterward, without initialization. Test KLDs are unloaded and the temporary
  audit path is absent; native BCE remains loaded.
- Native split-candidate audit `1798322958-13c08a59` finds zero provider CRC
  errors. After separating sibling dependencies, **60 distinct kernel imports
  remain missing**. No candidate initializer is called by these userspace
  audits, whose dry loads still return the disclosed -34 placement refusal.

| Split candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 24 | 4 | 3 | 2 |
| Core | 108 | 39 | 59 | 7 | 3 |
| VHCI | 76 | 25 | 48 | 1 | 2 |
| Audio | 119 | 51 | 54 | 5 | 9 |

The final guest image SHA-256 before boot is
`3283cb59b4a6129ec295fe335df97a9dfc8bb31771f648b32c8a9cdbeda9d0b7`.
Current native artifact identities:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `5fa9072f9fc36afce4c7a43de69d9f2a2ef642c02c275b612554069ee02653d6` |
| Core | `91af9bf8c04cfcc94ec43be4e76edbab240ff0e746b3a9f20309665e0b75e20b` |
| PCI | `55ccffd9f644b1b29c28b925cfeb16bf81df106cc65e005273f90858f2b0cc6e` |
| ALSA | `a1a9bc73793cb8a47a5c6d2e38958b13fa1a82bd44b83c2e5ac1dc33851f2935` |
| Sync/wait fixture | `99aadaf4818ff5fb6f5614ffe0c79114768916a862d265cd10254e2223363693` |
| PCI/DMA/pool fixture | `7ef299c5477256cc3db85591ee007429d353fca2dc44f507b312a194a384d253` |
| Old T2 kernel refusal audit | `22d92573d3135c1ba7019edaecd4fd58dfb02043c9b357bb759b3526fd20a175` |

The old combined binary's import counts are unchanged. Real T2 waits,
interrupts, DMA/IOMMU, ALSA routing and USB buffers remain unqualified. No
speaker/headphone listening, camera frames, native T2 detach or Linux T2
initialization is claimed. SRCU, high-resolution timers, bound/reclaim workqueues,
device/architecture interfaces, ALSA extensions and the native USB HCD bridge
still block the selected stack. Authority, release-lock and receipt gates remain
failed independently of these native tests.

## Sparse ID namespaces (2026-12-26)

The Core provider now implements the measured Linux 6.12 IDA entrypoints
`ida_alloc_range`, `ida_free` and `ida_destroy`. The 16-byte foreign IDA/xarray
layout and initial flags `0x02000005` are header-checked; the three entrypoints
are bound to measured symbol CRCs. The native LinuxKPI IDA has a different
layout, allocation flags and locking contract and is not used as a binary cast.

The adapter uses native FreeBSD bitstring operations under a spin lock, with
128 namespaces, 128 creator owners and 4,096 reserved 256-ID chunks. It returns
the lowest available ID in the inclusive range, clamps the upper bound to
`INT_MAX`, reuses released IDs and rejects unsupported GFP bits. Sparse high
IDs do not require allocating the intervening range. Exhausted ranges return
`-ENOSPC`; exhausted metadata returns `-ENOMEM`. First use, release and destroy
are allocation-free under masked interrupts. The foreign root is an opaque
nonempty marker supporting the selected driver's inline emptiness check;
this does not implement general xarray traversal or mutation.

Creator-module cleanup recovers pure ID metadata without writing to foreign
storage: the IDA can live in another module's heap, which may already be gone.
Explicit free/destroy publishes an empty foreign root. A live root reset is
rejected rather than allowing duplicate IDs. This does not qualify other
cross-module namespace-lifetime protocols.

The timer regression now observes independently published ticks within a
bounded deadline rather than assuming a host worker runs within 12 or 20 ms.
The original native run failed that scheduling assumption during a blocked
callback; the callback did not finish early. The replacement still proves that
the clock advances independently and synchronous cancellation stays blocked
until the callback is released. No timer runtime behavior changed.

Qualification:

- Controller IDA and timer Address/UndefinedBehaviorSanitizer and
  ThreadSanitizer tests pass. Native IDA, wait, pool, IRQ, PCI/ALSA, workqueue,
  timer, loader, allocation and DMA/SG sanitizer regressions pass in
  `1798324788-5ba9a7a1`, as do provider builds and package/test analysis.
  Its following Bazel invocation stopped on registry DNS resolution; after
  resolution recovered, task `1798324891-2f7e8460` passes all eight targeted
  Bazel tests and the split/old candidate audits. Five unchanged tests use
  cached results. Host header/link overrides remain as disclosed above.
- Build/image task `1798324787-22088ed8` builds all 12 native targets. The 76
  changed compatibility files match their native copies, and all ten staged
  KLDs plus the DSP application match their outputs. The two-CPU/6 GiB guest
  exits zero, requires `sync_test_passed=1` and passes first-use IRQ-masked IDA
  allocation/reuse/exhaustion/destroy, inclusive `INT_MAX`, and exit cleanup.
  Existing wait, timer, workqueue, PCI/DMA/pool, native DSP and ZFS boot markers
  also pass. DSP comparison remains 65,536 exact bytes over 80 periods.
- Physical sequential task `1798324927-4cb0a537` passes placement, three
  sync/IDA/wait/timer/workqueue/PCI fixture cycles, three exact native DSP
  cycles and the old T2 guarded kernel audit. Each sync cycle requires the
  explicit pass flag. Native NVMe command state is unchanged. The old binary
  reaches missing-import refusal (-2) without initialization. Test KLDs are
  unloaded, the audit path is absent and native BCE retains ownership.
- Authority validation and verification retain the three existing failed
  gates (BOOT-001 prerequisite, component lock and receipt) and two skips;
  no passing lifecycle receipt is claimed.

The split DMA candidate now has 26 qualified provider CRC matches, four missing
imports, one placeholder (`_printk`) and two unqualified imports. Other split
counts are unchanged from the wait checkpoint above; **60 distinct kernel
imports remain missing** after separating sibling dependencies. The old
combined binary has 79 qualified CRC matches, 32 missing, five placeholders
and ten unqualified imports. Every audit has zero CRC errors and calls no
initializer; the userspace dry-load placement refusal remains -34. Replacing
IDA placeholders does not remove the remaining x86 execution-state gates.

The guest image SHA-256 before boot is
`a132102fd3d7cf09c2cd11e1fb44b3bbfa3cf52c7f83287fcdceb4df586307fc`.
Final native artifact identities for this checkpoint:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `2dfa1b2761d67811b33baf678ac51b97695778d6dd6cdd8a29dbcd0b298a348a` |
| Core | `61214e353147a4a690b30ec85603aaf42485dcc5acfc8c2d3c161c18fc3f914a` |
| PCI | `cc19f8dbc503df413f8295e621dbdace1223c51cd465c8eb6d58593337473f99` |
| ALSA | `7721b4a7b7c3436602eeba8936c0c9d7ee62ec4b710a89c6ea32bc609bf2861a` |
| Sync/wait/IDA fixture | `6f3972c54329f2b53aa9300aef1dd877c032c93a7973d10d52866b9478d34f22` |
| PCI/DMA/pool fixture | `64230a785818fd127611afe8f1e12a6c5aa02ac852eb458726da760051fb5787` |
| Old T2 kernel refusal audit | `60a8eac6c18daa36d05750c3ce205001f2ec811daabb6dc7f5d723fccf19165a` |

Real T2 audio, transport and camera acceptance remain open.

## Sleepable reader grace periods (2026-12-26)

Core now implements the five measured SRCU imports used by the split transport:
`init_srcu_struct`, `cleanup_srcu_struct`, `__srcu_read_lock`,
`__srcu_read_unlock` and `synchronize_srcu`. Header checks establish the
24-byte object and call signatures; bindings use the retained header CRCs.
The foreign object remains opaque. Native spin-protected epoch counters and
sleep channels replace Linux per-CPU counters without changing the native GS
base or casting foreign memory to a native lock.

A grace period flips the current epoch and waits for its previous readers.
Later readers continue in the new epoch. Concurrent grace periods serialize;
readers can sleep, nest across epochs and migrate with their native thread.
Code leases from every participating module stay held until that thread's
whole nested group finishes. Equal epoch indices can be unlocked out of order
without releasing another module's code early. Owner-exit cleanup closes
admission and drains native metadata without accessing the foreign object.
Explicit cleanup rejects outstanding readers or synchronizers. Synchronizing
inside one's own read section, sleeping under masked interrupts and unknown
or cross-thread unlocks are rejected by checked native entrypoints. Binary
void/index-only entrypoints stop on such errors rather than reporting an
unprotected successful section.

The bounded profile reserves 128 domains, 1,024 thread/domain groups and 4,096
module-lease records. Read entry/exit allocates no memory, including first use
under masked interrupts. Exhausted read metadata cannot be represented as a
Linux index and stops the binary caller. Static SRCU domains, NMI readers,
cross-thread semaphore-style release, callback/polled/expedited SRCU and other
Linux per-CPU inline interfaces remain unsupported. This profile covers the
selected transport's dynamic same-thread read/unlock usage.

Qualification:

- Controller Address/UndefinedBehaviorSanitizer and ThreadSanitizer tests pass
  for sleeping/nested readers, concurrent epoch grace periods, later-reader
  progress, invalid operations and namespace capacity. Two independent foreign
  modules prove conservative lease retention across equal-index unlocks;
  owner GC waits for another module's reader and never touches freed foreign
  storage. Failed-initializer cleanup and repeated runtime initialization pass.
- Native task `1798325417-e9cf2861` passes SRCU and existing native sanitizer
  regressions, provider builds, test/package analysis, nine targeted Bazel
  tests and all five binary audits. Seven unchanged Bazel tests use cached
  results. The disclosed native host-header/link overrides remain in use.
- Build/image task `1798325417-f18632bc` builds all 12 native targets. All 78
  changed compatibility files match their worker copies; the ten staged KLDs
  and DSP application match their outputs. The two-CPU/6 GiB guest exits zero
  with the explicit sync pass flag, foreign CRC-bound IRQ-masked read entry,
  nested release, idle-domain exit cleanup and actual kernel grace-period
  blocking/progress checks. Existing wait/DMA/pool/PCI/workqueue, exact DSP
  payload and ZFS boot markers pass.
- Physical task `1798325568-309015e7` passes three matching SRCU/sync/IDA/wait/
  timer/workqueue/PCI fixture cycles, three native DSP cycles and guarded
  missing-path/wrong-digest/old-driver refusal checks. Each DSP cycle compares
  65,536 exact bytes over 80 periods. The native NVMe command is unchanged.
  The test KLDs are unloaded, the audit path is absent and native BCE remains.

The split Core candidate now has 44 provider CRC matches, 54 missing imports,
seven placeholders and three unqualified imports. After separating the 76
sibling dependencies, **55 distinct kernel imports remain missing**. Other
split and old combined counts are unchanged from the IDA checkpoint above;
all audits have zero CRC errors and call no initializer. The native old-driver
kernel audit reaches -2 missing-import refusal; userspace audits retain their
-34 placement refusal. Real SRCU clients, T2 initialization, sound routing and
camera acceptance remain unqualified. Authority/lock/receipt gates remain
failed independently.

The guest image SHA-256 before boot is
`4cd35a2b173c2af6284910a6b1729765ad451b3d54e289c2c2017b1e9dd023d8`.
Final native artifact identities:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `39cd1afdfc21ae880219a259ef7094efbbe8fea0ab6c927b671fed70a1a76d03` |
| Core | `1b85a1f9daa9ddbc3e5942cee5e43b50df4613c7e02e597811ceb409ad3c3bf4` |
| PCI | `1a93ae82824530643c806b5447021ce330fa8ebdeef6422c007108213043a394` |
| ALSA | `037aca559cb294dfff1565066e5b8808f28a1f336b830e6c71aecc2651d64266` |
| Sync/SRCU/IDA/wait fixture | `7c51ff3e56e029ffcedcaebddfc196365f9e75839ef031d887a278cf67839f7e` |
| PCI/DMA/pool fixture | `d06b5947da9cdd2d6bdfb0ff6e0de3d8bdda8b6cf3fc432f3fc70e7c1ce43d2d` |
| Old T2 kernel refusal audit | `e160ac5794735a1b47366f946eb829d67ca2317db1a948a24e203501450edc3a` |

## Monotonic high-resolution timers (2026-12-26)

Core implements the selected `hrtimer_init`, `hrtimer_start_range_ns` and
`hrtimer_cancel` call ABI with measured CRCs. The 64-byte object, callback,
expiry/soft-expiry, base and state offsets and signatures are independently
header-checked. The selected T2 timestamp timer uses monotonic relative
125 ms deadlines, a 200 ms allowed range and explicit rearming from a callback
that returns NORESTART. Its separate `ktime_get_raw` timestamp source remains
unqualified; an adjusted monotonic clock is not substituted for that import.

The adapter reserves 128 native active records. Initialization consumes no
record, and first arm/rearm/cancel allocates no memory. Each native record has
its own high-resolution callout. Absolute native deadlines with explicit zero
precision avoid hardclock alignment and the native relative-callout default
coalescing policy. Firing at the soft deadline is permitted within the Linux
range; the hard expiry remains visible in foreign storage. Very distant
expiries are rechecked in bounded chunks without sbintime conversion overflow.

Callbacks run with native preemption and x86 interrupts masked and retain code
leases through return. A callback may rearm explicitly or return RESTART after
advancing its expiry. A NORESTART callback can free its object: the adapter
never dereferences that storage after return. Cancellation drains a running
callback and removes its rearm; multiple cancellers coordinate without
recycling an active record. Final provider teardown drains native callout
execution before code can be released.

This profile accepts monotonic absolute/relative default hard timers. Pinned,
soft and other clock domains remain unsupported. Sleeping cancellation in
atomic context and self-cancellation are rejected. The foreign base is an
opaque profile marker; general inline Linux clock-base dereferences are not
implemented. Binary void/indexless errors stop the caller instead of silently
losing a timer; native checked helpers report failures, including quota
exhaustion. Pending/active callbacks keep module unload busy until drained.

Qualification:

- Controller Address/UndefinedBehaviorSanitizer and ThreadSanitizer tests pass
  for bounds/saturation, expiry metadata, manual/RESTART callbacks, parallel
  timer progress, two confirmed blocked cancellers, rearm during cancellation,
  self-free, 128-record capacity/reuse and module-lease unload refusal.
- Native task `1798326187-919d272d` passes the high-resolution and existing
  sanitizer regressions, provider builds, test/package analysis, ten targeted
  Bazel tests and all five non-initializing audits. Eight unchanged tests use
  cached Bazel results. Host-header/link overrides remain as disclosed above.
- Build/image task `1798326187-39e1526f` builds all 12 native targets. All 80
  changed compatibility files match their worker copies; the staged KLDs and
  DSP application match their outputs. The two-CPU/6 GiB guest exits zero,
  requires the new `timer_test_passed=1` flag and passes masked-IF callbacks,
  manual/RESTART rearming and independent pending-timer unload refusal for
  each timer class. Requested 1 ms callbacks measure 1.230–3.264 ms in this
  guest. Existing wait/SRCU/DMA/pool/PCI/workqueue, exact DSP and ZFS markers
  also pass. A failed timer fixture retains any busy context/KLD and leaves
  its explicit pass flag false, preserving helper-code lifetime.
- Physical sequential task `1798326362-91419f8c` passes three strict fixture
  cycles, three DSP cycles and the guarded old T2 kernel audit. Each timer
  cycle requires `timer_test_passed=1`; measured 1 ms callback ranges are
  1.000671–1.052258, 1.000682–1.040374 and 1.000678–1.037378 ms. These are
  synthetic timer observations, not T2 firmware or audio latency. Each DSP
  cycle again compares 65,536 exact bytes over 80 periods. Native NVMe state
  is unchanged, test KLDs are unloaded, the temporary audit path is absent
  and native BCE remains loaded.

The split Core candidate now has 47 provider CRC matches, 51 missing imports,
seven placeholders and three unqualified imports. After separating the 76
sibling dependencies, **52 distinct kernel imports remain missing**. Other
split and old combined counts are unchanged from the SRCU checkpoint above.
Every audit has zero CRC errors and calls no initializer. Raw clock semantics,
x86 execution state, actual T2 timestamping, sound and camera acceptance
remain open. The three pre-existing authority/lock/receipt gates and two skips
remain unchanged; no passing lifecycle receipt is claimed.

The guest image SHA-256 before boot is
`e3d6f12de10476ee3d56562275895407965bbbcb261dcab7729e7552c22589ce`.
Final native artifact identities:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `aef4e2120f6218581ce2dd9ecf5deb0a9a46075eeca1755ca0eed1ca6933756f` |
| Core | `25b5e4577f2e0777dc73c41b42c6606850d3c429d47c2c3e525e42a9c5ececf9` |
| PCI | `42e70d5a2eca3abd4c095895aeef2c47e7672d43f1fd9f98466aff5ec631d065` |
| ALSA | `434d61eb950c163c0888e42d954afde297d0e4ab8bc5f50a404e957eeb55dedb` |
| Timer/high-resolution fixture | `fe3e766100a08233df7420f2d7ab86e2c3aa858268d0349a6d3993642adb7693` |
| Sync/SRCU fixture | `3032086c9760056a79968cf5cde31730f940e64054a39334669c2bcec25f24cf` |
| Old T2 kernel refusal audit | `3f13dfaa01ecceee562d70a094ab8c837ea70e77cc74fcc94fc81da7b1e1e662` |

## SHA-bound x86 stack-canary translation (2026-12-26)

The selected split binaries contain 118 GS canary accesses: DMA 12, Core 10,
VHCI 51 and Audio 45. Linux's GS offset `0x28` cannot be read as a FreeBSD
canary: that native offset belongs to scheduler state. The loader now supports
separately admitted instruction-boundary metadata tied to the original ELF's
SHA-256. It binds the supported canary reads to the native kernel's randomized
`__stack_chk_guard`, preserving register, operation, instruction length,
comparison and failure path. The native GS base is never switched, and no
predictable foreign guard replaces the native randomized guard.

`pkgs/kernel/linuxdrv/loader/x86_profile.py` uses LLVM disassembly to cover every
executable byte. It joins separately printed instruction prefixes and refuses
undecoded bytes, incomplete sections, FS accesses and unsupported GS forms.
For the measured absolute GS `0x28` MOV/SUB/XOR forms, the loader replaces the
segment override with long-mode CS and changes the sign-extended absolute
32-bit displacement to the native guard address. A guard outside that address
range or an uninitialized native guard causes refusal. Guard values are never
exported in metadata or logs.

The native registration API copies metadata into a bounded context-owned
registry and requires the input hash to have been explicitly admitted already.
The privileged caller remains responsible for trustworthy disassembly metadata;
this is not a signed metadata attestation or a general in-kernel x86 decoder.
Registration does not authorize a module or bypass import/CRC/W^X checks.
All nonempty executable sections must be covered exactly once. The loader
checks original encodings and boundaries before translation and rechecks the
binding after relocations, before publishing executable pages. A protected x86
binary importing `__stack_chk_fail` requires a matching profile even when
unsigned loading or modversion overrides were requested. Literal `0x65` bytes
inside instruction operands are preserved. Other CPU/TLS accesses remain
unsupported by this profile. Context metadata is limited to 1 MiB.

The self-authored native fixture is compiled with `-fstack-protector-all` and
the Linux GS guard convention. Its live protected frame crosses CPUs and
sleeps before returning through the compiler's check. A separate negative
fixture corrupts its saved guard and must reach the CRC-bound Core failure
handler in a disposable guest. The original driver files are never modified:
translation occurs only in the loader's unpublished writable arena.

Reproduce metadata generation without executing or changing the input:

```sh
python3 pkgs/kernel/linuxdrv/loader/x86_profile.py candidate.ko \
  --objdump /usr/bin/llvm-objdump --output candidate.x86-profile.json
```

Qualification:

- Controller Address/UndefinedBehaviorSanitizer and ThreadSanitizer tests pass
  for missing-profile refusal, deep metadata copies, duplicate/invalid records,
  incomplete/wrong sections, literal operand bytes, unsupported segment forms
  and relocations overwriting a binding. Metadata generated for the four exact
  retained split binaries is identical on the controller and native worker,
  including all 118 supported accesses. This inspects their instruction stream;
  it neither executes nor automatically registers them for real loading.
- Final native task `1798327316-1015e80c` passes the profile and existing
  sanitizer regressions, provider builds, package/test analysis, eleven targeted
  Bazel tests and all five non-initializing binary audits. Ten unchanged tests
  use cached Bazel results. The disclosed host-header/link overrides remain.
- Build task `1798327316-1554f2c3` builds all 12 native targets and separate
  positive/negative guest images. All 84 changed compatibility files match
  their worker copies; all ten staged KLDs and the DSP tool match their outputs.
  The two-CPU positive guest requires `x86_guard_test_passed=1`, proves refusal
  without metadata and execution through the compiler's check after a protected
  frame crosses CPUs and sleeps. It exits zero with the existing timer/wait/
  SRCU/PCI/DMA/pool/workqueue, exact DSP and ZFS markers.
- The separate two-CPU negative guest emits its controlled corruption marker,
  then panics in `tramp_stack_chk_fail_wrap` with the expected stack-protector
  failure. It never reaches the positive pass/boot markers and exits on the
  configured panic reboot. This is expected failure evidence, not a successful
  application boot. No corruption knob is applied to the physical machine.
- Physical sequential task `1798327693-dc242a2a` passes 32 placement cycles,
  the protected-frame migration/profile refusal check, three existing strict
  runtime fixture cycles, three native DSP cycles and the guarded old-driver
  kernel audit. Each DSP cycle again compares 65,536 exact bytes over 80 periods.
  Native NVMe state is unchanged. Test KLDs are unloaded, both temporary audit/
  corruption knobs are absent, native BCE remains and no jobs/guests remain.

The CRC-bound x86 `__stack_chk_fail` binding now has positive and negative
native execution evidence. Split audit counts at this checkpoint:

| Candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 27 | 4 | 1 | 1 |
| Core | 108 | 48 | 51 | 7 | 2 |
| VHCI | 76 | 26 | 48 | 1 | 1 |
| Audio | 119 | 52 | 54 | 5 | 8 |

The old combined binary has 80 provider matches, 32 missing, five placeholders
and nine unqualified imports. Every audit has zero CRC errors and calls no
initializer. **52 distinct kernel imports remain missing** after separating
sibling dependencies. Exact profile registration in the real driver load path,
compiler thunks, tracing/static-call semantics, other CPU state, raw clock and
full T2 audio/camera initialization remain open. The three pre-existing
validation gates still fail with two skips; no lifecycle receipt is synthesized.

Guest image SHA-256 before boot:

| Image | SHA-256 |
| --- | --- |
| Positive | `146b076519feec0745d1335082a0e4c64c98c9efdac02bda8fc8ba4ae9a2890d` |
| Controlled failure | `6c1faa24f0ca065d3dd45d6a6d448728a5f40cf7fb1fefedabb02df1d37d980e` |

Final native artifact identities:

| Artifact | SHA-256 |
| --- | --- |
| Loader | `92615bc8a8d9566c1d9c7db7a2bf3614fb7899b4d300b6f6edfcdb0e962f0451` |
| Core | `d23b3a9d288da37e8157b7a27491b8569ca3f1cde36f81fe2533a3bc131d978b` |
| Placement/guard fixture | `d507841580127d4e3a68010675f1e2a2c4dae61408060beab5857b4452ead132` |
| PCI | `4d424a790abf30962843d50ba3e3a679962bb06e77577fa1916a8281688954f6` |
| ALSA | `c2d6a6284042619c0d6d3bbb5ccd626be1f11fb84ee57bfddcfd4219ed5e682d` |
| Timer fixture | `d1f08da377c32562b723a1f7438b997410abc1d7b83f17ecf01442bcbde62c0d` |
| Old T2 kernel refusal audit | `dbc6e83daf9291552d2fd4fbafafe7fdfb97c118436237ecdbba8de7b9498a23` |

## Intel compiler helpers with native mitigation leases (2026-12-26)

The measured x86 profile now binds `__fentry__`, `__x86_return_thunk`,
`__x86_indirect_thunk_rax` and `__SCT__might_resched` with the exact selected
6.12 module CRCs. Inactive function tracing preserves the caller's registers
and flags without a C prologue. The RAX indirect thunk preserves arguments and
uses the native retpoline sequence with RAX as its target register. The return
binding preserves flags. Rescheduling uses the native yield predicate in
sleepable context and returns zero with interrupts masked or in a critical/
interrupt context. Linux tracing activation is not implemented.

These branch/entry bindings require an actual native Intel IBRS policy lease;
they are not unconditional substitutes for Linux's CPU mitigations. Intel's
[RSB underflow advisory](https://www.intel.com/content/www/us/en/security-center/advisory/intel-sa-00702.html)
recommends IBRS on affected processors. The native kernel exports an immutable,
versioned lease interface, establishes entry state on every CPU for its first
lease, counts holders and rejects disabling IBRS through either sysctl alias
while any lease remains. Acquisition requires the operator's existing enabled
policy; loading a module never silently enables it. AMD and kernel CET require
separate profiles. Missing kernel support or disabled/unsupported policy
refuses loading before foreign initialization.

The loader independently requires SHA-bound instruction metadata for these
imports and retains the kernel policy through foreign exit, outstanding
callback leases and resource cleanup. A BUSY unload keeps that policy pinned.
The private registry owns the lease; the public loaded-module layout and loader
ABI 3 are unchanged. Dry-run and load-failure paths release acquired leases.
The native policy interface is additive; kernel defaults are unchanged.

The self-authored Linux-target fixture is compiled with fentry, external return
thunks and GS stack protection enabled. It exercises RAX indirect calls with
six arguments, return values, carry preservation, normal and IRQ-masked
rescheduling, both policy-disable guards during initialization/exit and a BUSY
unload before final lease release. Positive execution is an explicit test flag,
separate from a successful refusal test on unsupported hardware.

Qualification binds 87 compatibility source files plus the two kernel files to
the native worker and all ten guest-staged KLDs plus the DSP tool to build
outputs:

- Kernel task `1798328728-1158d53c` passes the native kernel build and plan
  check. Build/image task `1798329761-2f7f13c1` passes all 12 compatibility
  targets and stages that exact new kernel. Builds retain jobs=2, 1024 MiB
  Bazel memory and a 512 MiB controller JVM limit.
- Qualification task `1798329762-bc78bfcd` passes native compiler-helper
  Address/UndefinedBehaviorSanitizer and ThreadSanitizer execution, the
  existing profile/runtime sanitizer regressions, provider/package analysis,
  twelve targeted Bazel tests and all five non-initializing binary audits.
  Ten tests execute and two use cached results; the previously disclosed
  native host-header/link overrides remain. User-space helper tests establish
  calling behavior, not CPU mitigation effectiveness.
- A two-CPU disposable guest boots the exact new kernel, requires
  `compiler_policy_test_passed=1` and emits its explicit compiler refusal
  marker before foreign initialization. It also passes the strict existing
  guard/timer/wait/SRCU/PCI/DMA/pool/workqueue flags, exact 65,536-byte/80-period
  synthetic DSP check and ZFS write/read marker, then exits zero. Unsupported
  guest CPU mitigation is not reported as positive compiler execution.
- The 47 retained native modules pass symbol closure against the new kernel
  with zero unresolved symbols. A separate one-boot physical environment
  carries that kernel, the unchanged 47 module artifacts and 13 firmware files,
  preserving the original persistent default and a ten-minute userspace
  recovery watchdog. This is reuse of the qualified module set, not a new
  module-set build.
- Physical task `1798330283-7c65c306` passes the default-disabled policy
  refusal, original 32 placement cycles, existing runtime fixtures over three
  cycles, then three **positive** compiler execution cycles after temporarily
  enabling native IBRS. Each requires `compiler_executed=1`, validates both
  disable guards and BUSY-unload retention, and finishes with zero leases.
  The task restores the original disabled setting and passes three exact DSP
  cycles plus the old-driver kernel refusal audit without calling its init.
- The physical new kernel reaches the installed ZFS desktop; all 47 staged
  and 45 loaded module identities match. Native AMD `radeonsi/navi14` renders
  a visible native Wayland client showing the new kernel/root identity; a
  fresh screenshot is inspected. The existing SSH/ConsoleKit/seatd session
  procedure is used, without changing login policy. The old private capture
  helper's workspace dispatcher uses obsolete Hyprland syntax; capture uses
  the already visible client instead. The existing Bluetooth authorization
  prompt appears during startup; no credentials are entered. Pools
  are healthy and native BCE still owns T2 input.
  The recovery timer is acknowledged and disabled after acceptance; the
  original environment remains the persistent default. No test KLD, temporary
  audit/require-execution knob or policy lease is left behind.

Non-initializing import audit at this checkpoint:

| Candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 31 | 0 | 1 | 1 |
| Core | 108 | 51 | 48 | 7 | 2 |
| VHCI | 76 | 30 | 44 | 1 | 1 |
| Audio | 119 | 55 | 51 | 5 | 8 |

The old combined binary has 83 provider matches, 29 missing, five placeholders
and nine unqualified imports. Every audit has zero CRC errors and initializes
nothing. **48 distinct kernel imports remain missing** after separating sibling
dependencies. Zero missing imports in DMA does not qualify its remaining
placeholder/unqualified imports or authorize its initializer. Actual T2
profile registration, logging/string/raw-clock and device/USB/ALSA behavior
remain open. The framework retains its three existing failed gates and two
skips; no lifecycle receipt or physical speaker/camera result is inferred.
The documentation test now accepts the three lifecycle headers owned by this
work. Five unrelated failures remain: three missing peer-cache script links
and two other roadmap headers.

Exact native identities and guest image SHA-256 before boot:

| Artifact | SHA-256 |
| --- | --- |
| Kernel | `b6a361cbd966a8a9b5e1ce4fa46f5262c73bc8e1667a7bfd4776246186d5487b` |
| Guest image | `8361c86db72f86dfb56735b48c7d0942e70397c1b97e136c7a9b50c4482d8162` |
| Loader | `950b12339ed4d078a70ebfaf4ffa97e14a5b42bbb97287af4e6a1f255abfc846` |
| Core | `66653c93719a1fa7ffec22893ad23a4dc9773aed2372e4174b8df310d506b437` |
| Placement/guard/compiler fixture | `3510b1d9184de48e8021db70e3e1475113fd34a47da82c7263e43c8f2d352ab8` |
| PCI | `b027139c25da13bd374abb4b44b2335504b5108a270e41a87861319cf788a80d` |
| ALSA | `158330c7b6808a03189b49c2a7fe4769a45ec68c5aad198e7d8ab5c4a26b8653` |
| Old T2 kernel refusal audit | `c95bc163b4f64951ee4a6409168f7bba159b9a8aea6d51c2d2ad928f5fefe363` |

## Real Linux DMA-helper lifecycle and bounded logging (2026-12-26)

The numeric/string `_printk` binding and `strlen` now carry their measured
6.12 CRCs. Logging uses a per-call 1024-byte stack buffer, accepts Linux severity/
continuation prefix bytes and emits text through the native kernel console
without allocation or a shared formatting buffer. It returns the number of
stored text bytes, including bounded truncation. The current formatting profile
supports literal text, integer widths/modifiers, characters and strings, with
constant field widths and string precisions up to 512. Admitted flags are left
alignment, integer zero padding and lowercase octal/hex alternate form. Other
sign flags, BSD-incompatible combinations,
integer precision, embedded-NUL output, pointer extensions, dynamic widths,
floating point, positional arguments and `%n` return `-EINVAL` with a fixed
diagnostic; they are never interpreted by BSD printf. Linux console filtering,
record-ring and general pointer-format semantics are not implemented by this
profile. Valid string arguments are required.

The self-authored compiler fixture imports both bindings and checks embedded-NUL
and offset string lengths plus a real foreign variadic log call and return
count. A separate native check validates integer/string output, truncation and
unsupported-format refusal, then logs with interrupts masked inside a critical
section and verifies IF remains masked. Its explicit `log_test_passed` flag is
required by the final guest and physical scripts.

The retained, unchanged **`t2bce_dma.ko`** now has all **33 imports qualified**,
with zero missing imports, placeholders, unqualified imports or CRC errors.
Its exact initializer and exit routine only log; they do not attach hardware or
create DMA queues. The new manual `linuxdrv_t2_dma_test` KLD reads that external
file from an explicit operator path, requires its exact hash, proves refusal
without instruction metadata, then registers the separately retained metadata
and loads the module through the normal loader. The input is never embedded,
statically linked, rewritten on disk, packaged or autoloaded by this test.
`t2_dma_execution_profile.h` contains instruction lengths and the original hash,
not Linux instruction bytes. Regenerating it on the native worker matches the
controller disassembler's output exactly.

On successful initialization, the probe requires the real module's LIVE state,
init/exit entries, expected name, all 12 guard translations, a one-module private
context and an additional native mitigation lease. It retains that context and
code until native KLD unload invokes the real Linux exit and final cleanup.
An initialization failure with busy cleanup retains the diagnostic KLD for
retry with an explicit non-passing flag. This is a manual lifecycle test of a real module, not the production
profile-registration/control interface for the complete T2 stack.

Qualification:

- Controller and native Address/UndefinedBehaviorSanitizer and ThreadSanitizer
  logging tests pass, including exact emitted text, prefix removal, truncation,
  unsupported formats, no `%n` writes and parallel formatting. Native task
  `1798330900-b8a673d4` also passes the existing runtime sanitizer regressions,
  provider builds/package analysis, thirteen targeted Bazel tests and all five
  non-initializing binary audits. Two Bazel tests execute and eleven use cached
  results; the disclosed native host-header/link overrides remain.
- Final build/image task `1798331839-7afe318b` passes all 13 native targets, including
  the external-helper diagnostic. All 91 compatibility files and the preceding
  two kernel files match their worker copies. The ten guest-staged KLDs and DSP
  tool match the final outputs; the separate audit/helper probe hashes are
  retained as well. The image stages those exact final artifacts after a rebuild
  changed the earlier KLD identities. Task `1798331839-872dac8a` repeats the
  logging sanitizers, thirteen Bazel tests (two executed, eleven cached) and
  five audits after tightening incompatible flag/integer-precision/NUL refusal.
- The final two-CPU guest requires `log_test_passed=1` and its explicit logging
  marker, prints the expected IRQ log, passes all existing strict runtime/guard/
  compiler-policy refusal flags, compares 65,536 exact PCM bytes over 80 periods,
  completes the ZFS write/read test and shuts down with exit zero. It uses the
  preceding qualified kernel; unsupported guest IBRS still refuses foreign
  compiler execution.
- Physical sequential task `1798332140-c1e8b902` passes the native logging flag,
  32 placement cycles, three existing runtime cycles, three positive compiler
  cycles including the actual `strlen`/variadic logging imports, three exact DSP
  cycles and the old combined-driver refusal audit. The compiled fixture's
  undefined-symbol table confirms both logging and string calls remain imports.
- The same task proves that the external-helper probe refuses a missing path,
  wrong hash and disabled mitigation policy. It then temporarily enables native
  IBRS and **executes the unchanged Linux DMA initializer and exit three times**.
  The real module emits its initialization/exit messages. Every live cycle holds
  a lease, rejects disabling protection through both aliases, and releases the
  lease on unload. Native BCE's loaded identity and PCI ownership remain exact.
  The task restores the original policy; all test KLDs, temporary knobs and
  policy leases are absent afterward, and pools remain healthy.
- Regenerating `pkgs/INDEX` adds only the previously missing retained
  `drivers/t2bce-linux` diagnostic-recipe entry. The native index check passes
  with those exact controller bytes. The three existing framework failures and
  two skips remain; five unrelated documentation failures remain recorded.

Current non-initializing import audit:

| Candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 33 | 0 | 0 | 0 |
| Core | 108 | 52 | 48 | 6 | 2 |
| VHCI | 76 | 31 | 44 | 0 | 1 |
| Audio | 119 | 56 | 51 | 4 | 8 |

The old combined binary has 85 provider matches, 29 missing imports, four
placeholders and eight unqualified imports. All five audits have zero CRC
errors. **48 distinct kernel imports still remain missing** after separating
sibling dependencies. The DMA helper's queue and buffer operations have not
been exercised by its lifecycle test. The Core/VHCI/Audio initializers, hardware
takeover, transport/DMA/IOMMU behavior, speaker/headphone output, camera frames,
suspend/resume and performance remain unqualified. The real helper's successful
lifecycle does not establish any of those results.

Final native identities and guest image SHA-256 before boot:

| Artifact | SHA-256 |
| --- | --- |
| Unchanged external DMA input | `69804076ad5e80e044365bc1788b283248f4c1cd6f39ecea18f1fee8625d21ea` |
| Final guest image | `5f94ebe07545e41f56ba094bef16b229d1ffe5c4312ca6cf6c43d277cb1f6d3b` |
| Loader | `1ce1100224429879408ef22f0d23cb99ee4ee2aa69c8a411ba2609303577c187` |
| Core | `096b8510f8016d01a46d4d550258ad49dbc3d53399dda25b1c66ff6cab34bad8` |
| Placement/guard/compiler/log fixture | `f7dcab1047ef6bf3764c389467c752c84efdf340ba6ce4213ea167c4ff88857d` |
| External DMA lifecycle probe | `296729a3b244c67360633df2b8d86fdb84c0a2de8a37300900ceb8b56051bc88` |
| PCI | `757c8b10f9a68594b003085129d1e2500fd4a0dde89e1299c1cfb90136167acf` |
| ALSA | `5882ac5a565d244b6bab9d206f40fb1eced2e3debca9a49a183725601698f9ab` |
| Old T2 refusal audit | `44a6fc3948c2c3ce8cecf158a9ad039f9009e0f5319359919d00730084856c59` |

## Unslewed T2 timestamp clock (2026-12-26)

The retained T2 mailbox source requires a host timestamp matching
`mach_absolute_time`: no NTP frequency correction and no advancement during
suspend. The former adjusted `nanouptime` projection cannot qualify
`ktime_get_raw`. A separate raw accumulator now follows native timecounter
windups, counter wrap and counter selection. Its fixed-point scale depends only
on counter frequency; it preserves its own epoch across counter changes.
Suspend freezes it and resume discards suspended ticks before rebasing. Ordinary
native uptime and timer behavior retain their existing implementation.

The raw state follows the existing timehands prefix, preserving the native
fast-path generation offset. Readers validate both the timehands generation and
an independent power-transition epoch, so an older readable timehands cannot
cross a freeze/resume transition. The immutable `tc_rawclock_ops` version 1
interface admits thread and IRQ readers; NMI reads remain outside its contract.
A read-only paired-sample sysctl reads raw and adjusted time from the same
counter observation. Core caches the optional native interface at load time.
The loader refuses a foreign `ktime_get_raw` import before initialization when
that interface is missing or incompatible, even with unsigned policy and an
instruction profile. There is no adjusted-clock fallback. The binding now uses
the retained Linux 6.12 CRC `9714e0bb`.

Qualification:

- Exact accumulator tests compare 100,000 cases with an independent 128-bit
  reference, including wrap, frequency changes, paused rebasing, zero-frequency
  refusal and signed-nanosecond saturation. Controller/native sanitizers pass.
- Native kernel task `1798333957-17caaf12` builds the kernel and passes the plan
  check. Its installed-module preflight resolves all 47 retained modules against
  the exact new kernel. This reuses that measured module set; it does not claim
  a fresh rebuild of every module.
- Native task `1798334989-74f0daf1` builds twelve KLDs and two user tools and
  stages the guest. All 101 selected source files match controller/worker
  hashes; the ten staged KLDs and both tools match their final build outputs.
- Native task `1798334990-0cbb2f4a` passes sanitizer regressions, provider builds,
  fourteen Bazel tests (ten executed, four cached), and five non-initializing
  binary audits. The disclosed native host-header/link overrides remain.
- On the preceding physical kernel, task `1798335099-1c928b89` proves missing
  native raw-clock support refuses the fixture before initialization, with
  `rawclock_test_passed=1` and `rawclock_executed=0`, then cleans up.
- The two-CPU guest boots the new kernel and requires both raw flags equal one.
  A real foreign fixture reads across CPU migration and sleep and with IRQs
  masked. A concurrent IRQ reader checks monotonicity while eight controlled
  MI freeze/resume cycles prove raw time stops as ordinary uptime progresses.
  These hook tests do not establish physical S3 suspend/resume acceptance.
- The guest-only user witness applies +400 and -400 ppm NTP frequency changes,
  measures paired clock deltas and restores the original frequency. Observed
  adjusted-versus-raw rates are +399 and -399 ppm. It emits
  `RAW_CLOCK_UNSLEWED_POSITIVE_NEGATIVE_NTP_PASS`; all strict runtime flags,
  65,536 exact PCM bytes over 80 periods and the ZFS write/read check also pass.
  The guest shuts down with exit zero. No hardware NTP adjustment is requested.

- Physical task `1798335435-53dbc050` passes on the exact new kernel:
  raw IRQ/migration and controlled hook tests, 32 placement cycles, three
  synchronization/timer/workqueue/PCI cycles, three positive compiler cycles,
  three exact native DSP cycles, the old binary refusal audit and three real
  unchanged DMA-helper init/exit cycles. Native BCE ownership remains exact.
  All test KLDs and temporary knobs are removed; IBRS returns to its original
  disabled policy with zero leases. Pools report healthy. The read-only user
  witness passes on hardware; hardware NTP frequency is not changed.
- Physical boot environment `dk-t2-raw-20261226` runs the new kernel while
  `default` remains the persistent recovery default. SDDM greeter startup is
  observed, followed by an authenticated SSH user session through ConsoleKit/
  seatd. Fresh EGL output identifies the AMD radeonsi/navi14 renderer and a
  visible native Wayland client displays the current kernel/root and successful
  raw-clock witness. All 47 staged and 45 loaded module identities match;
  native BCE, GPU and network modules remain present. The screenshot is private
  evidence. A Bluetooth refresh authorization prompt overlays part of the
  desktop; no credentials are entered and Bluetooth is not qualified.
- A read-only mount of the original recovery environment verifies all 48
  baseline kernel/module hashes. Only after the desktop, regression and recovery
  checks pass is the ten-minute trial watchdog acknowledged and disabled.
- Framework checks retain three existing failures and two skips. Documentation
  lifecycle checks retain five unrelated failures; the release-document suite
  retains its existing unreleased-version wording failure and one skip. No
  lifecycle receipt or passing gate is synthesized.

Current non-initializing split audit:

| Candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 33 | 0 | 0 | 0 |
| Core | 108 | 53 | 48 | 6 | 1 |
| VHCI | 76 | 31 | 44 | 0 | 1 |
| Audio | 119 | 57 | 51 | 4 | 7 |

The old combined binary remains at 85 matches, 29 missing, four placeholders and
eight unqualified imports. All audits have zero CRC errors; 48 distinct kernel
imports remain missing after sibling dependencies are separated. Clock binding
qualification does not establish T2 firmware timestamp exchange, full driver
initialization, speakers, headphones or camera frames.

Final native identities and guest image SHA-256 before boot:

| Artifact | SHA-256 |
| --- | --- |
| Kernel | `b7d96be52d2029c83c3d866e6251725f3a08cbdb5276be701b7bc84b72bee3ff` |
| Guest image | `ca62681ba4f3c82d1c26071a8761e9d6359452f7128185bdd7c6cdb932c67731` |
| Loader | `f0df7abf4fcc35c38b07317fa81b3293adec7f13ad76e99d7b198259bd7e9e64` |
| Core | `39890fc764a98221bf97c24518ec3ff15bbe151f226b78c541f5d394b5d55254` |
| Native raw/guard/compiler fixture | `fe77a62c32bae4367e44bead2fe7d3c01de206c9268267730500a7e6524ece9c` |
| External DMA lifecycle probe | `695e3d9b5fa35d9d5e1b095f6df4624d0ed789d259d07781539bf473ede67501` |
| Paired clock user witness | `89130eb27337bf7d056abaa99da5ea1b1d5bb25923d5dab66c64c673f9b35f68` |

## Selected integer, list, string and MMIO utilities (2026-12-26)

Six more Linux 6.12 amd64 imports now have independent native implementations:
`__msecs_to_jiffies`, `kstrtoint`, `strnlen`, `memset_io`,
`__list_add_valid_or_report` and `__list_del_entry_valid_or_report`. Their numeric
CRCs come from the retained header package. Header compilation checks the
16-byte list layout and offsets 0/8, all call signatures, HZ=250, the GCC call
convention and selected DEBUG_LIST/LIST_HARDENED/BUG_ON_DATA_CORRUPTION settings.
The list validators inspect links without mutating them and halt on corruption,
including poison sentinels. Caller synchronization and readable live nodes are
required. This does not implement the separate x86 `BUG_func`/alternatives ABI.

Millisecond conversion rounds up to the selected tick frequency and maps signed
negative inputs to the measured infinite-timeout bound. Integer parsing supports
bases 2–16 and base-zero detection, signs, one trailing newline and Linux error
precedence: 64-bit parse overflow precedes trailing syntax errors; signed int
range checks follow valid syntax. Failed conversions preserve the output.
Bounded string reads stop at the limit. MMIO fill uses volatile byte stores and
compiler barriers for mapped byte-addressable memory, matching the admitted
MMIO profile rather than encoded port cookies.

Behavioral references are Linux v6.12
[`list_debug.c`](https://github.com/torvalds/linux/blob/v6.12/lib/list_debug.c),
[`kstrtox.c`](https://github.com/torvalds/linux/blob/v6.12/lib/kstrtox.c) and
[`kernel/time/time.c`](https://github.com/torvalds/linux/blob/v6.12/kernel/time/time.c).
Their exact inputs are retained privately and checked against Git blob identities
`db602417febf01480e9cbe985fcdc05a1f7e3cf3`,
`d586e6af5e5a69fc5c6bc8d3005dfc85a403304f` and
`642647f5046be01834633bc3f5568bed9217e14f`, respectively. Original sources are
preserved; no Linux implementation is embedded in these BSD utility bindings.

The dedicated utility test covers 10,000 conversions/tick values, signed
boundaries and parse-error precedence, protected-page string/fill boundaries,
zero-length access, unchanged valid lists and eleven separate corruption
processes that must terminate with SIGABRT. Controller ASan/UBSan and TSan pass.
A standalone C++ public-header compile check also passes. Native task
`1798335756-b4721a4c` passes the same utility sanitizer checks, existing runtime
regressions/provider builds, fifteen Bazel tests (two executed, thirteen cached)
and all five binary audits. Final task `1798336024-4b7af766` repeats the fifteen
tests (all cached) and five audits after the public declaration and diagnostic
probe checks are tightened.

Preceding native build/image task `1798336021-e89abf39` passes fourteen targets and
constructs a positive guest and two separate negative guests. All 104 selected
source files match controller/worker hashes; ten staged KLDs and both tools match
the final outputs. The self-authored foreign utility initializer invokes all six
real CRC-bound functions with IRQs masked. The PCI fixture additionally uses
MMIO fill against the QEMU pci-testdev byte-write counter. The corruption modes
are refused on a physical host and are intended only for disposable guests.

The first positive utility guest fails with an instruction-protection page fault
on its first foreign entry with IRQs disabled. It is stopped in the debugger;
no physical utility test is attempted with those artifacts. This exposes a
loader issue: wiring an arena and changing its map permissions to RX can leave
NX page-table entries for a later instruction fault. The loader now explicitly
resolves every executable page through `vm_fault` in normal load context after
sealing W^X. It never grants writable/executable access. The fixture additionally
calls three separately page-aligned cold functions before the utility checks,
all on the first IRQ-masked entry, so it also checks pages outside the first
entry page. The preceding guest remains failed evidence, not a passing test.

Final qualification after the RX fix:

- Native task `1798336327-d9ab71e2` rebuilds fourteen targets and all three new
  images. All 104 source hashes and the ten staged KLD/two user-tool hashes
  match again after the build and qualification tasks finish.
- Native task `1798336327-2d844034` repeats utility and full runtime sanitizers,
  provider/package analysis, fifteen Bazel tests (all cached) and five audits.
  All pass, retaining the disclosed host-header/link overrides.
- The revised positive two-CPU guest exits zero. It executes all four code
  pages and the six utility functions with IRQs masked, requires
  `utility_test_passed=1`, proves a second QEMU pci-testdev write through
  `memset_io`, and passes all prior strict runtime/clock/compiler-policy flags,
  exact PCM bytes, positive/negative NTP witness and ZFS write/read markers.
- Two separate negative guests pass their expected failure checks: broken add
  links and poisoned delete links each reach the exact native list-corruption
  panic, with no utility or final boot acceptance marker. Neither negative is
  run on physical hardware. The preceding failed NX guest remains retained.
- Physical task `1798336626-387ff77c` passes on the already accepted raw-clock
  kernel: first-entry/cold-page IRQ utility checks, 32 placement cycles, three
  runtime cycles, three positive compiler cycles, three exact native DSP
  cycles, old-driver refusal and three unchanged Linux DMA-helper init/exit
  cycles. Native BCE ownership remains exact; all test modules/knobs are
  removed, the original mitigation policy is restored with zero leases, and
  pools are healthy. The native package-index check passes.
- Existing authority/lock/receipt and documentation failures remain as recorded
  above. No physical T2 takeover, audible output or camera frame is claimed.

Final identities (SHA-256; images measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Positive guest | `5cd4e803462d606955dd810c289da55a002aca82af38ee334008c79c531b11a5` |
| Broken-add negative guest | `d2f7798e7a1815e93dc1835c07f7055c10b0c0e4336a6962ae4c9610d445bc82` |
| Poisoned-delete negative guest | `351057a4bfee30ead50b28379d1cf6f0d5722e2178445aa9c232e1182db88a78` |
| Loader | `17c6e1ef48de9e19b869bd367254f6d5a4e99c4599bbc30be1cb41b22e0bb4a6` |
| Core | `60453b1e4b71e171ebd544757a96510dadc36d7aa274c756baf624fadfff081a` |
| Native utility/clock/compiler fixture | `115b1298cf6ff7a4dd2df014934126b2ac02806517862710e4434212fcc620cd` |
| PCI fixture | `b472e584c8f800002c8bd750bb1d506e4a156f22cf7c38f422279be9ca136831` |
| External DMA lifecycle probe | `2b026ab7cfa69be06ea7e48e4a84eae22f7f5ea1483268c018b2a0366614a8e9` |

Current split audit:

| Candidate | Imports | Provider CRC matches | Missing | Placeholders | Unqualified |
| --- | ---: | ---: | ---: | ---: | ---: |
| DMA | 33 | 33 | 0 | 0 | 0 |
| Core | 108 | 56 | 45 | 6 | 1 |
| VHCI | 76 | 33 | 42 | 0 | 1 |
| Audio | 119 | 62 | 46 | 4 | 7 |

After sibling dependencies are separated, **42 distinct kernel imports remain
missing**, down from 48. The old combined binary has 89 provider matches,
25 missing, four placeholders and eight unqualified imports. Every audit has
zero CRC errors and calls no initializer. Full Core/VHCI/Audio initialization,
hardware timestamp exchange, USB transport and actual audio/camera acceptance
remain open.

## ALSA locked periods, XRUN and suspend checkpoint (2026-12-26)

The ALSA facet and native backend now require ABI 3. The two added Linux
imports are CRC-bound to the retained 6.12.6 headers:
`snd_pcm_period_elapsed_under_stream_lock` (`805f200b`) and
`snd_pcm_suspend_all` (`8e413b2b`). The measured runtime/status suspended-state
fields and optional `sync_stop` callback slot are explicit ABI inputs.

Locked period updates advance the foreign hardware pointer while deferring
native notification until the caller releases the stream lock. Stream/card
references span that notification; wrong-owner and recursive lock entry are
rejected. The Linux XRUN pointer sentinel stops playback and records XRUN state.
Suspend preserves the preceding state, stops active streams and publishes the
suspended state. Recovery calls the foreign prepare and optional sync-stop
callbacks outside the data spin lock, retaining their executable code leases.

The native sound backend reports these faults through its own IRQ-safe fast
taskqueue, with one retained stream/card reference across queued and running
work. A sleepable SX control lock serializes recovery against delayed faults.
Only opened leaf clients are marked dead and awakened; a virtual-channel parent
remains available for subsequent clients. Existing clients observe an error and
recover by closing and reopening the DSP device. Unsupported cases continue to
fail explicitly.

Qualification uses a second native amd64 worker while the physical MacBook is
unavailable. The isolated build has 40,673 source/build/header inputs, checked
against controller hashes. It uses the accepted MacBook kernel
`b7d96be52d2029c83c3d866e6251725f3a08cbdb5276be701b7bc84b72bee3ff`,
matching retained ZFS/Linux-common modules and pinned Bazel 9.3.3. These KLDs
were exercised in the disposable guest, not loaded into the build worker's
running kernel.

- Native task `1798337948-b8d3e3d3` passes the complete host sanitizer suite.
  Controller address/undefined and thread sanitizers also pass the expanded
  atomic/nonatomic ALSA cases, including coalescing, callback reentry, fault
  delivery, optional sync-stop and destruction while callbacks remain live.
- Native task `1798338403-ebc1f826` executes all fifteen Bazel tests successfully.
  As in preceding checkpoints, this uses explicit host-header/link overrides;
  it does not qualify a hermetic native toolchain.
- Native task `1798338447-33eb3ac2` passes all five noninitializing driver audits.
  DMA remains 33/33 qualified imports. Audio improves to 64 provider CRC matches,
  44 missing imports, four placeholders and seven unqualified imports out of
  119. Core/VHCI counts remain as above. There are zero CRC errors and **40
  distinct missing kernel imports** after accounting for sibling dependencies.
- The initial native build fails before compilation because the isolated input
  selection omits 28 module-catalogue sources; the selection is corrected.
  Task `1798338585-66230dca` then builds fourteen targets and the first image.
  That guest exposes a sleep-under-mutex warning and failed reopen after XRUN;
  it remains failed evidence. The SX control lock and leaf-client handling
  above correct both problems.
- Task `1798339040-6627854a` rebuilds all fourteen targets successfully, then
  fails artifact collection because the preceding outputs are read-only.
  Task `1798339154-499ab751` collects into a fresh directory and builds the
  corrected image. Source hashes and all staged outputs match afterward.
- The corrected two-CPU guest exits zero with no sleep-under-lock or lock-order
  warning. The Linux ELF fixture calls the actual locked-period and suspend
  imports. Both injected XRUN and suspend must reach DSP ioctl/write errors,
  expose the expected common fault and stopped state, and permit close/reopen.
  The guest then passes the exact 65,536-byte/80-period baseline, open-client
  unload refusal, strict runtime/compiler/raw-clock checks, guest-only positive
  and negative 400 ppm NTP witnesses, and ZFS write/read checks.
- Physical rerun is **pending**: admission was first rejected for load, then
  the MacBook stopped resolving and its last observed address timed out.
  No new ALSA ABI 3 KLD has been loaded there. Its preceding physical results
  remain scoped to their earlier artifact hashes. Speaker/headphone listening,
  full T2 initialization, camera frames and physical suspend remain open.

The follow-up Literate AI validation still rejects the pre-existing BOOT-001
completion-prerequisite syntax. Verification reports three failed gates
(authority, stale release lock and receipt) and two skips. The documentation
lifecycle suite retains five unrelated failures. No current receipt is
synthesized and this checkpoint does not qualify a release or merge.

Final SHA-256 identities (guest image measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Corrected guest image | `0d8da47af5a636720a8af6393d99cb780b5f773e9e85da1684961cf1aef12354` |
| ALSA provider | `220f6c3dd6e4d90f142b42347651fbfcaf4ece543ebde76f79c1cc6177549071` |
| Core provider | `b1265bf40019edf3df747b0440ee32ce3c238983810cd47488a525e60a40822c` |
| Loader | `8531d17052493b5a93560499be2d3d59024e1e6cc8d197dca31c8a23f38d9f3b` |
| Native PCM fixture | `c46e0298b7fa4faeaeb5331e063f529f0553f51efeb0d746e9d5db418168effe` |
| DSP application | `b3a49c78751e8b432e1d440152bc7a2a603ba1c1cabcfcb9bb1d44ffd6984e7f` |

## Native headphone-jack state checkpoint (2026-12-26)

The ALSA facet/backend now require ABI 4 and add CRC-bound `snd_jack_new`
(`75ff35c5`) and `snd_jack_report` (`73a20499`). The selected profile supports a
headphone jack with an initial native control and `phantom_jack=false`.
Other types/options fail explicitly. The 224-byte Linux object, type at byte
76, registered flag at 72 and cached status at 204 are measured against the
retained 6.12.6 headers. The exact upstream Linux v6.12 `sound/core/jack.c`
reference is retained as Git blob `e4bcecdf89b7ec0bccb0d113784c32ecf2620a68`,
SHA-256 `391e520301122efb4e25f299b1e8b2d14ef0c37b4e623b5e6f776b49d190a07b`.
A nonzero private-free hook refuses registration/teardown; it is not silently
ignored or invoked without qualification.

Each jack belongs to its card. Reports cache state before publication, suppress
duplicates and increment a monotonic change sequence. A final publication
snapshot closes the attach-time snapshot/cookie race. Live report callbacks and
deferred notifications retain the card through completion, preventing unload or
native-device removal while a report can still refer to them.

The native backend publishes a `linuxdrv_jack` child with read-only
`dev.linuxdrv_jack.N.{id,type,state,generation}` controls. Its own fast taskqueue
coalesces reports and emits `SOUND`/`JACK` devd notifications with the latest
state and sequence. This exposes detection to native clients; automatic route
selection between separate speaker/headphone PCM endpoints remains open.
Neither these controls nor synthetic reports establish an actual plugged jack.

- Controller address/undefined and thread sanitizer tests pass creation option
  refusal, prepublication caching, direct Linux type/status fields, duplicate
  suppression, private-free refusal, callback reentry, retained-jack teardown
  refusal and blocked-report/module-unload lifetime checks.
- Native task `1798340325-20f910a9` builds fourteen targets and the guest image
  successfully. All 40,673 source/build inputs, pinned kernel inputs and staged
  artifacts match the controller manifest.
- Native task `1798340435-4db5a52c` passes the full sanitizer suite and all five
  noninitializing driver audits. Audio now has 66 provider CRC matches, 42
  missing, four placeholders and seven unqualified imports out of 119. The old
  combined input has 91 matches, 23 missing, four placeholders and eight
  unqualified imports out of 126. DMA/Core/VHCI counts remain unchanged. All
  CRC error counts are zero; **38 distinct kernel imports remain missing**
  after sibling dependencies are separated.
- Native task `1798340477-377cfaf1` passes all fifteen Bazel tests: the changed
  PCI/ALSA test executes and fourteen other tests are cached. The earlier ALSA
  checkpoint executes all fifteen. Host-header/link overrides remain disclosed.
- The exact two-CPU guest exits zero without lock warnings. The foreign Linux
  ELF reports insertion/removal with interrupts masked. The native application
  verifies the identifier/type, read-only state, increasing sequence and both
  actual devd events. A further 2,000 IRQ-masked transitions settle at the exact
  expected sequence and final state, then card teardown succeeds without a
  leaked notification reference.
- The same guest repeats both native DSP fault/error and reopen checks, exact
  65,536-byte/80-period playback, open-client unload refusal and cleanup,
  strict runtime/compiler/raw-clock flags, positive/negative guest NTP witness
  and ZFS write/read checks. Jack controls and the synthetic DSP disappear on
  removal. On a physical desktop with devd already reading `/dev/devctl`, the
  application explicitly skips its exclusive event-reader check; the guest
  requires the event check to pass.
- The initial native index check (`1798340609-dc7a58e0`) fails because the
  isolated source selection omits eight component directory entries. Restoring
  the exact controller directory list (2,151 entries, with unchanged compiled
  input bytes and retained taxonomy/build metadata) makes native task
  `1798340721-74358411` pass `genindex.lua --check`. The committed index is
  unchanged.
- No ABI 4 module has been loaded on the physical MacBook, which remains
  unreachable. Its prior accepted kernel/native BCE ownership is not replaced.
  Physical routing, speaker/headphone listening and camera frames remain open.
  Existing Literate AI and unrelated documentation failures remain as above.

Final SHA-256 identities (image measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Jack-enabled guest image | `d87267e21d15ad6827aec28785789e27eded4ffb2979def3d62b98f7e8534de1` |
| ALSA provider | `ca5842b21100d0b54f503fe3e4f7249b4798730981c1485d050f3deef65a2f4c` |
| Core provider | `63b24f5c5ffc7c95f383885b721bf124fd8934c0607af451c4a953496c0285ad` |
| Loader | `4480e840d57d375d26e1c2ac8df5db399362816c19dc853dc79d18c61ec9ed61` |
| Native PCM/jack fixture | `a0d712ad6a6295e85879998534fd02654ea22c9b23e66950d2e795873ae5fdbd` |
| DSP/jack application | `39f9e8dcf0b5cf197142a27aabe87abddbf8fdc7101d3b9ea3b18ec192fd2d25` |

## PCI IRQ vector identity checkpoint (2026-12-26)

The PCI facet/backend now require ABI 4 and add CRC-bound `pci_irq_vector`
(`46652d7f`). The retained Linux 6.12.6 headers independently confirm its
signature, `pci_dev.irq` at byte 948 and INTx/MSI/MSI-X flags 1/2/4. The
MSI/MSI-X enabled bits are measured at byte 2106, masks 16/32. The exact Linux
v6.12 references are retained separately from the BSD implementation:

| Reference | Git blob | SHA-256 |
| --- | --- | --- |
| `drivers/pci/msi/api.c` | `b956ce591f964b41a7cac5e563dc7a2747026907` | `2fdbd75c8dc744431f732e35858cff0b06221caff72dce7023c333ac5babc98c` |
| `drivers/pci/msi/msi.c` | `3a45879d85db9613d112b6d888d3e9211cbcb705` | `7b220283aa71d2b27740d37c249deb8d4e261298cee85ed600d86cb84405d7d6` |

The common layer caches every allocated native IRQ identity and its actual
allocation type before admitting lookup. It validates that the backend chose a
requested type consistently. Lookup takes only the IRQ-safe registry gate and
calls no sleeping native method. Read-only lookup remains available while
another thread removes the device or retries busy teardown, until native
callback draining and registry removal finish. Failed allocation state is not
exposed as a valid IRQ.

Before allocation, vector zero returns the legacy identity; invalid indices fail
explicitly. INTx routing updates the legacy identity. MSI overrides the Linux
object's IRQ field, whereas MSI-X preserves its legacy value. Both update the
measured enabled flags without changing adjacent bitfields. Successful release
clears those flags and restores the legacy IRQ. Native INTx reserves/routes its
resource before lookup; MSI/MSI-X identities come from the assigned resource
list. ABI 4 refuses the earlier ABI 3 test modules because the backend callback
now also reports the actual allocation type.

Cache allocation, count validation and native lookup failures roll back as one
transaction. Failed rollback retains a failed device's IRQ metadata for removal
retry. Undersized allocations return `ENOSPC`; the native backend keeps their
state until common rollback finishes. Native MSI release errors are checked
before clearing ownership. A busy release preserves the cache and device/driver
lifetime rather than discarding live native state.

- Controller address/undefined and thread sanitizers pass legacy/invalid-index
  lookup, repeated cached lookup, lookup from another thread during remove and
  after busy teardown, MSI-X legacy-IRQ preservation, measured MSI/MSI-X flags,
  adjacent-bit preservation, inconsistent/invalid backend types, native lookup
  failure, undersized allocation and failed-rollback retention/retry. Existing
  PCI/ALSA lifetime/race tests continue to pass; public C++ headers parse.
- Initial native build/sanitizer/Bazel/audit checks pass. The first minimal-Q35
  guest (`20bac5ab9a701933bfe382014f767030a2518160e406637ff144f0cd856ab984`)
  fails its EDU probe. A diagnostic rebuild identifies MSI allocation returning
  `ENXIO` in the second guest
  (`cc70d88c575b5d48c78ce939d13eb528a9cbb546aa1399bde7b09bc7aa52d018`).
  Native AHCI also reports MSI allocation failure during boot. Both failed
  results remain retained; neither candidate is tested physically.
- That minimal topology has no PCIe device, so FreeBSD's chipset detection
  leaves MSI blacklisted. Adding an emulated PCIe root port makes the guest
  advertise PCIe through ordinary enumeration. The same second image then
  passes the unchanged INTx/MSI test with no kernel-policy or blacklist-tunable
  change. Subsequent mode-state/lifetime fixes above use the final ABI 4 image.
- Final build `1798342434-fecdf14a` builds fourteen targets and the final image.
  Qualification `1798342493-43374d20` passes the complete native sanitizer
  suite, five noninitializing audits, fifteen Bazel tests (one changed PCI/ALSA
  test executes, fourteen are cached), and the native package-index check.
  All 40,673 selected source/build inputs, pinned kernel inputs and staged
  artifacts match controller hashes. Host-header/link overrides remain explicit.
- The final two-CPU PCIe-equipped guest exits zero without lock warnings. The
  foreign ELF allocates actual native INTx and MSI resources on QEMU EDU, checks
  the assigned IRQ and enabled flags without installing a handler, repeats
  lookup 100 times with interrupts masked, frees both types and verifies that
  flags clear and the legacy IRQ returns. The synthetic model also checks a
  non-index IRQ identity. QEMU pci-testdev has no interrupt pin and retains its
  separate BAR-only checks.
- The same guest passes retained failed-probe cleanup, high-memory/32-bit DMA
  and SG checks, jack insert/remove devd events and the 2,000-transition burst,
  DSP XRUN/suspend errors and reopen recovery, exact 65,536-byte/80-period PCM,
  strict runtime/compiler/raw-clock flags, guest NTP witness and ZFS checks.
  This proves vector identity/allocation; interrupt delivery and Linux IRQ
  disable/enable/synchronization still require implementation/testing.
- The Core candidate improves to 57 provider CRC matches, 44 missing, six
  placeholders and one unqualified import out of 108. DMA/VHCI/Audio and old
  combined counts remain as in the preceding checkpoint. There are zero CRC
  errors and **37 distinct missing kernel imports** after sibling dependencies.
- No PCI ABI 4 module has been loaded on the physical MacBook. Native BCE
  ownership, physical audio/camera acceptance and full-stack initialization
  remain open. Existing Literate AI/documentation failures remain unchanged.

Final SHA-256 identities (image measured before boot; QEMU topology is part of
this test's identity):

| Artifact | SHA-256 |
| --- | --- |
| Final guest image | `181e9f36727bbf18c2ae0d2c795e25bfda9639162d8709eaae47fba609d1e705` |
| PCI provider | `ab5acb55e83f283dd9bd3b640c6153ba79fe5c91a0cd4a4364b200648c46bb8c` |
| ALSA provider | `c76faa61f309c4d140043e9996c9b1615a4490c29c778b36eac775f4914f1cef` |
| Core provider | `a137f3881cd9e2be4f073344705e95a9fcc0fe6968016e58794d12734a4c8e64` |
| Loader | `e7353135a7361cacab0e3d761ee35e838ac1821782920dba358c3557f4f81bb2` |
| Native PCI fixture | `fc1f33ba2e7f5ae4b8e024e72c43b54aeae10383622b01935de4ed9b478f82c3` |

## Pending-filter and queued-thread IRQ barrier (2026-12-26)

The Core binding for `synchronize_irq(unsigned int)` now uses measured CRC
`e523ad75`. It requires the kernel's version-1 `intr_barrier_ops` interface with
both filter and ithread coverage. An older kernel refuses an ELF importing this
symbol before initialization. Other Core users can still load on that kernel.
The previous callback-active drain remains a native helper and does not qualify
as Linux interrupt synchronization.

The loader also requires a nonzero-CRC function binding, so a legacy Core
prototype cannot resolve the name to its zero-return placeholder even when the
kernel supplies the barrier. Native Core is now module version 2. Every native
consumer requires exactly version 2, excluding older PCI providers that never
bound their IRQ registrations to a barrier. All eighteen affected native build
targets pass; the other facets receive the same dependency change.

The native phase count now stays active through `ie_pre_ithread` and actual
ithread scheduling. The new cookie barrier waits for that phase, then drains
queued/running native ithreads through the existing `IT_WAIT` handshake. Its
owner retains the handler registration and serializes teardown. Calls from
non-sleepable/IRQ-masked context or the same interrupt thread are rejected.
The Linux void binding treats unexpected failure as fatal instead of returning
while handlers remain live.

Core records actual IRQ identities separately from foreign callback arguments.
A synchronization operation borrows each matching native barrier/cookie, calls
it outside the IRQ-safe registry lock, and releases its borrow before unbind or
destroy can finish. Unbind remains closed to rebinding through its final wake;
destroy also waits for concurrent unbind calls. Binding sequence numbers bound
the traversal. Native PCI serializes each barrier with bus teardown and unbinds after native admission and
queued invocations stop. Failed `pci_free_irq` teardown is fatal because its
Linux void interface cannot safely authorize freeing a live callback cookie.

FreeBSD requires exclusive sources for sleepable ithreads. The PCI backend now
requests exclusive MSI/MSI-X registrations and `INTR_SLEEPABLE` for threaded
handlers. Threaded INTx explicitly returns `EOPNOTSUPP`; primary-only INTx remains
supported. This checkpoint adds no IRQ masking or disable/enable implementation.

Original reference bytes remain separately retained on controller and native
worker; the BSD adapter and test fixtures contain no linked Linux/QEMU source.

| Reference | Git blob | SHA-256 |
| --- | --- | --- |
| Linux v6.12 `kernel/irq/manage.c` | `f0803d6bd2969820443f25b5b508ec553f4cb9a2` | `764415dc7e1732033e3b6dce8227190287546055a75c4fd5122293e0c710e96a` |
| QEMU v9.2.0 `hw/misc/edu.c` | `504178b4a220eb76bd307ebcd8e52e432568f5dd` | `f26b634af472c944e058716b1c20745ce0066883ce1012353764192c86bed710` |

Controller ASan/UBSan and TSan checks pass, including twenty repeated borrow/
unbind/destroy race runs and recursive-control/error propagation checks. Native
build and qualification `1798345488-c3c8da51` passes eighteen build targets and
the full sanitizer suite including both IRQ sanitizer modes, five noninitializing binary audits, sixteen Bazel tests (ten executed, six
cached), and package-index validation. The existing explicit host-header/link
overrides apply to host tests. The Core candidate has 58 CRC matches, 44 missing,
five placeholders and one unqualified import out of 108; DMA/VHCI/Audio and old
combined counts are unchanged. There remain **37 distinct missing kernel
imports** after sibling dependencies. These audits do not execute driver init.

The final Core-2 older-B7-kernel guest exits zero after proving that an unchanged
Core-1 PCI provider is refused with a version mismatch, the legacy CRC-zero IRQ
binding is refused, and the measured import is refused before initialization
without the kernel barrier. It leaves zero loaded foreign modules and unloads
the test/Core/loader cleanly. Its preboot image SHA-256 is
`aa2ed7cf343aed6c8776eada818ff7c780d503c0d3370e1ca5da716371365dc0`.
The preceding Core-1 experimental refusal guest is retained separately
(`0dc7f2c6928d2cd11e53973b272f155e85df202dedb941c5ba754bc1c01cbc70`).
Native kernel/plan build `1798345605-6eed9aa9` passes. Its frozen 55,077-input
snapshot uses the preceding committed baseline plus the three kernel IRQ
changes and retained build-tool sources needed by the worker. The earlier
build stopped on an omitted version-map generator after 14,251 actions; the
retry retains those outputs and first verifies that the configured source
closure has no missing local inputs. This does not substitute host headers for
the kernel build's default hermetic inputs.

The final QEMU 11.2.0 guest uses two CPUs, Q35, an emulated PCIe root port,
pci-testdev and EDU. It exits zero without the checked lock warnings. The
self-authored native event test blocks after foreign primary return but before
native scheduling, then again before the ithread enters foreign code. Both
windows have no active foreign callback. Synchronization remains blocked
through both releases; the foreign thread verifies sleeping context and
same-IRQ/self-thread refusal. IRQ-masked and null-cookie refusal checks pass.
The fixture unloads/reloads and passes again, with no retained callback/cookie.
Both executions reject the legacy CRC-zero binding on the capable kernel.

The separate PCI ELF fixture proves threaded-INTx refusal, then requests,
raises, acknowledges, synchronizes and frees 16 primary-only INTx and 16 MSI
interrupts per EDU probe. Its MSI foreign thread sleeps through the native
exclusive/sleepable ithread. Four successful/failed-probe cleanup cycles execute
these checks. The same guest passes the prior vector-state, BAR, high-memory
DMA/SG, jack event/burst, exact 65,536-byte/80-period PCM, XRUN/suspend/reopen,
strict runtime/compiler/raw-clock, positive/negative NTP-slew and ZFS checks.
MSI-X delivery, IRQ disable/enable and physical interrupt behavior remain open.

The separate disposable counterexample guest uses a kernel that deliberately
restores early phase-count release. The identical IRQ test detects synchronization
returning during the queue gap (`observed=0`, `sync=1`, `failed=1`, `EIO`), refuses
the KLD, and then cleanly unloads Core/loader with no foreign module retained.
Its image is `aa43917c15efec8b368235329a285b14c29f77c4c8ef07b1ec97801f6730f975`
and its intentionally regressed kernel is
`a3b1ef800681395e585e8be9bead0d11e6412565daae688d7dfd08cbf2eace91`.
These diagnostic bytes are excluded from the normal bundle.

Counterexample/restoration task `1798346198-3a0116de` compiles both kernels but
fails its strict restoration-byte comparison. Section comparison identifies
20 differing build-ID bytes and four debug-link checksum bytes; code, data,
symbol and CTF sections match. The first good kernel and image remain retained
separately (`a8a5ed4048a596edd7aa64bcf91c8803506296df540bb7bc436cc4d0e2eef1e4`
and `47ab87b2911bf45e112d096ab82bea1fa095694196dca6c529a47d9ee1a75c52`).
Final kernel/plan/image task `1798346453-0c8cae1b` succeeds with the rebuilt
artifact, preserving its matching full/debug files. A fresh final guest using
that exact artifact again exits zero with every positive IRQ/audio/clock/ZFS
marker. This is the selected bundle; the earlier comparison is not reported as
byte-identical or as a successful task.

Identity verification `1798346547-6a8857d1` checks all frozen kernel and
compatibility inputs, the three kernel IRQ files shared with the controller,
retained source references and final staged binary hashes. The compatibility
snapshot has 40,678 selected inputs; the kernel snapshot has 55,077. Current
compatibility code/build inputs match the controller. The separately frozen
kernel tree retains its preceding-baseline metadata rather than pretending
that unrelated Core-2 module declarations were compiled into the kernel.

Final SHA-256 identities (the image is measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Selected kernel | `4929863ec8c4fe66f82c4895dc2530eb600e799139fbdb43b52462d72a629361` |
| Selected positive guest image | `3e4cf98ed80d288d32c7100f4b9fb5190f904d9030c114e365473f6425c6971b` |
| Core-2 provider | `db77cadf5812995a64f8a8c9765c85f60f6806841ceb718144373f231c246331` |
| PCI provider | `e6cb4e09cfe77277bebfed6b0107dea9a6d05caae6b9df5cc88f32582df85358` |
| ALSA provider | `101a0ac272d0313b628943b6872ad6abcca2fd028fe48b2fd4b8a4082c8cc314` |
| Loader | `0e49a7a7bb32466776c4c95cea3ebf108646e1e942acdfda3bc7af49efd1ec66` |
| Native IRQ fixture | `a1f01c6354cbb28b9644c14a837e0cb9e1a074f3626c6fd33c839ca82a55edc6` |
| Native PCI fixture | `e83cb6347feab9a01442c70ab58e330b4fbb38702992a7e48e6ad639a167fb06` |

No new kernel or KLD from this checkpoint has been installed on the physical
MacBook. Native BCE retains ownership. Real speakers/headphones, camera frames,
full-stack initialization, physical suspend and performance acceptance remain
open; existing Literate AI and documentation failures remain disclosed.

## Class and character-number namespace (2026-12-26)

The selected T2 Core, VHCI and Audio modules allocate a character-number range
and create a class before registering their drivers. The adapter now provides
those resources with measured x86-64 signatures and CRCs. It does not publish a
character device or implement file operations: the selected modules do not call
`cdev_add`, and device creation/parent lifetime remain separate missing imports.
A class is an opaque compatibility image with the measured name field, backed
by an actual native read-only control publication. This does not implement Linux
class attribute groups, arbitrary class callbacks or a sysfs filesystem.

| Binding | Linux 6.12.6 CRC |
| --- | --- |
| `alloc_chrdev_region` | `e3ec2f2b` |
| `unregister_chrdev_region` | `6091b333` |
| `class_create` | `d15f27be` |
| `class_destroy` | `b023d8ca` |

The pinned header assertions and retained GCC-built driver debug information
independently agree on a 96-byte class image, its name pointer at offset zero,
32-bit `dev_t`, 20 minor bits and the four signatures. The header-only Clang
check exits zero with eleven warnings from the pinned GCC configuration/header
attributes. Class creation/destruction retain the Linux GPL-only export guard;
character-number allocation/unregistration are ordinary exports.

Original reference bytes are retained separately on controller and native
worker; no Linux implementation is linked into the adapter or fixtures:

| Linux v6.12 reference | Git blob | SHA-256 |
| --- | --- | --- |
| `fs/char_dev.c` | `57cc096c498a29fc3bc2278a142a494ffbe5f3fd` | `5e079cf1b203f40e09d6975751cbdfd19e2ff704790ddc7bd623b9a439c70a15` |
| `drivers/base/class.c` | `cb5359235c7020cd6b79c4d64c2f894f92352fca` | `7754603a79fd14ace2650bad3eedb55afc96ffe6970be65a2ff55da8dfeda738` |

Character numbers live in a separate Linux namespace, independent of native
FreeBSD device numbers. The positive-count profile reserves one major's bounded
minor range without modifying the result token on failure. Dynamic allocation
uses majors 254–234 followed by 511–384 and matches the Linux hash-bucket rule.
In particular, occupied extended major 499 can prevent reuse of freed major 244.
An initial host assertion assuming immediate low-major reuse failed; checking
the reference corrected that assertion, and the retained exhaustion/reuse test
now exercises the alias. Exact-range unregistration and module cleanup release
the reservations without touching the caller's token storage.

Class names are copied into native-owned storage with a 255-byte limit. Empty
and overlong names fail; slash-to-exclamation namespace normalization preserves
the duplicate-name rule. The name exposed through the measured field remains
the copied original string. A native publication backend is required; absent or
failed publication cannot return a successful class. Native views appear under
`compat.linuxdrv.classes.classN.name` and are read-only. Counts are atomic native
controls. Publication/withdrawal run outside the registry gate, while a
sleepable operation lock serializes mutation. Failed checked withdrawal keeps
the class for retry; the Linux void interface fails fatally on an unexpected
failure instead of freeing a still-published object.

Class/region mutation rejects non-sleepable and inline-IRQ-masked contexts.
Transient callback leases protect construction and publication. Per-module
cleanup records own private resource metadata; explicit exit cleanup, leaked
resources after poisoned exit globals, and failed initialization all release
native publications and number ranges without writes into retired foreign data.
Core unload also requires the namespace and its cleanup-owner list to be empty.
Runtime initialization/finalization follow the provider's closed-admission
lifecycle; backend implementations must remain loaded until replacement or
finalization and must not reenter namespace mutation from publication callbacks.

- Controller address/undefined and thread sanitizer tests pass invalid input,
  all 149 dynamic major reservations, exhaustion, alias/reuse, 32 concurrent
  allocations, concurrent duplicate class creation, name ownership, publication
  rollback, checked withdrawal retry, absent-backend refusal, and normal/failed
  module cleanup. Public C++ headers parse.
- Native build `1798348892-c6d3e485` passes nineteen targets. Qualification
  `1798349101-4a7425db` passes the full sanitizer suite including both new
  namespace modes, five noninitializing audits, seventeen Bazel tests (three
  executed, fourteen cached), and the index check. Existing host-header/link
  overrides remain explicit for host tests.
- Image task `1798349101-1c5d347e` uses the retained, unchanged selected IRQ
  kernel. The two-CPU PCIe-equipped guest exits zero. The actual Linux-target
  namespace fixture validates a native class name through the OS interface,
  read-only enforcement, duplicate rejection, adjacent-word preservation and
  inline-CLI refusal. A modified copy of this self-authored fixture with a
  non-GPL license is refused before initialization. Three ownership cycles
  exercise explicit exit cleanup, private cleanup after poisoned globals, and
  failed-init cleanup without calling exit. The test KLD unloads/reloads and
  repeats all cycles; classes, number ranges and cleanup-owner counts return
  to zero and the native name nodes disappear.
- The same guest passes both IRQ queue-gap windows, actual EDU INTx/MSI delivery,
  vector/BAR/DMA/SG lifetime, jack events/burst, exact PCM and fault/reopen
  recovery, strict runtime/compiler/clock flags, NTP-slew witness and ZFS checks.
  All 40,683 selected source inputs and staged binary hashes match the native
  build snapshot. Documentation metadata is synchronized separately at the end.
- Final source synchronization task `1798349476-09d4e2c6` passed its input
  verification and nineteen-target build, but failed strict comparison with the
  earlier selected artifacts. Fourteen KLDs changed only in `.note.gnu.build-id`
  and `.gnu_debuglink`; code, data, relocations, symbols and CTF remained equal.
  The original bytes are retained. Task `1798349575-3f6e51d9` selected the new
  exact artifact set and built a fresh guest image; both namespace repetitions
  and all listed IRQ/audio/clock/ZFS checks passed again with clean shutdown.
  The table below identifies this newly selected set.
- Core now has 62 CRC matches, 40 missing, five placeholders and one unqualified
  import out of 108. VHCI has 37 matches, 38 missing and one unqualified import
  out of 76. Audio has 70 matches, 38 missing, four placeholders and seven
  unqualified imports out of 119. DMA remains fully qualified at 33/33; the
  legacy combined binary has 95 matches, 19 missing, four placeholders and eight
  unqualified imports out of 126. There are zero CRC errors and **33 distinct
  missing kernel imports** after independently removing sibling exports.

Selected SHA-256 identities (the image is measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Guest image | `498a9cf4ac78e60e827ee46f2cdf89b82760a2e56351a90ea377bf9c7371edaf` |
| Unchanged selected kernel | `4929863ec8c4fe66f82c4895dc2530eb600e799139fbdb43b52462d72a629361` |
| Core provider | `356d82df8c66be916f8b701f636db6f2e86e2cb66366c1746df89d7350fc330e` |
| Native namespace fixture | `07773a2bf5a8f22a63372a62f2dec12449776db9319bd1c305c0d53f6e5317ba` |
| PCI provider | `bacfe1bdb42eeef4ae5942532ddc109bd90322ec46afa386a77a53de289044ac` |
| ALSA provider | `61e7f2a0f129cdd1df24b517506a8c53a181e67757f6ea854c9d213ec8a03ea5` |
| Loader | `08dbe11957b235e47e7a31791ccecd7e74b18b8767103064a3eef11fbb72c8a3` |

No new modules have been loaded on the physical MacBook. Class publication is
not device creation, speaker/headphone routing or camera acceptance. Device
references/creation, managed device-link power/removal ordering, IRQ masking,
USB HCD/URB integration, full-stack initialization and physical performance/
suspend/listening/frame tests remain open. Native BCE retains physical ownership.
Existing Literate AI and documentation failures remain disclosed; no passing
lifecycle receipt is fabricated.

## Device creation, references and native anchors (2026-12-26)

The selected T2 initializers need devices as well as classes. Core now binds
`device_create`, `device_destroy`, `get_device` and `put_device` to measured
implementations. All four are GPL-only exports, matching the retained Linux
source. `put_device` replaces a placeholder; three previously missing imports
are supplied. Managed device links and their power/removal ordering remain open.

The retained split Core binary's `__versions` gives these CRCs:

| Import | CRC |
| --- | --- |
| `device_create` | `7ab4c3de` |
| `device_destroy` | `57aa4137` |
| `get_device` | `35eb69ac` |
| `put_device` | `9e3f825f` |

Its DWARF and the independently compiled pinned Linux headers agree on a
744-byte device image: kobject name at byte 0, parent at 64, initial name at 80,
driver data at 120, device number at 660 and class at 688. Static assertions
also check the four complete function types. Header compilation exits zero
with the same eleven pinned GCC-configuration/Clang warnings; this is not a
warning-free header compilation. The original Linux v6.12
`drivers/base/core.c` reference, git blob
`048ff98dbdfd846ae67729e46d7acc9cde546a70`, remains retained separately.
No Linux implementation is linked into the adapter or its test modules.

Device images have private copied names, checked numeric/string formatting,
Linux slash-to-exclamation normalization, duplicate rejection, a class hold,
and a local-device or canonical PCI-parent reference. Publication failures
roll back parent/class references and the device image. Native metadata under
`compat.linuxdrv.devices.deviceN` exposes the name, Linux major/minor and
class/parent identities through read-only nodes. A nonzero major also creates
`/dev/linuxdrv/<name>` with mode 0600. The selected T2 source does not call
`cdev_add` or supply character file operations: these anchor nodes return
`ENXIO`, as Linux character devices without installed operations do. They are
not audio playback or camera streaming nodes; those need the sound/USB bridges.

Creation, unregistration and native publication are sleepable and refuse
inline-CLI contexts before mutation. Reference operations use an IRQ-safe
registry gate. The last interrupt-context reference defers native retirement
to a taskqueue; explicit draining precedes Core unload. Unregistration removes
native publication and drops the parent's reference while retained callers may
still hold the device image. Class storage survives class unregistration until
its device images drain. A newly created class can reuse an unregistered name
without changing the retained old image.

An independent versioned external-device hook connects Core to PCI without a
reverse Core-to-PCI dependency. It accepts the embedded canonical Linux device,
not the enclosing PCI object. Active callbacks and outstanding external holds
refuse hook withdrawal, so the supplying KLD remains mapped. The PCI adapter
also defers lookup-only native disposal after an IRQ last put: releasing the
native newbus reference requires the sleepable topology lock. PCI unload first
withdraws the hook, drains these disposals, and retains/restores registration
if teardown is busy. Loader ABI 3, Core native version 2 and PCI/ALSA ABI 4 are
unchanged; the new native entry points are additive. Deploy the selected cohort,
not an inferred mix of older provider hashes.

Device ownership records copy resource identity independently of foreign
mutable globals. Normal exit and failed initialization unpublish leaked
anchors, clear private driver-data pointers, release parent holds, and detach
owner records. Retained device/class images can outlive the foreign ELF without
retaining its pointers to names or executing its code. A device reference alone
is not a guarantee that private driver state or driver code remains usable
after removal; transport module dependencies and removal ordering still matter.

Validation:

- Controller ASan/UBSan and TSan pass device layout/name/duplicate checks,
  publication and withdrawal failures, class retention/name reuse, real canonical
  PCI-parent holds, hook withdrawal during an active callback and an outstanding
  reference, normal/failed-init ownership cleanup, and 80,000 reference pairs
  racing device/class unregistration. Public C++ headers parse.
- Native task `1798350444-415a19c1` passes twenty build targets, and
  `1798350498-fc36d6bd` passes the full sanitizer suite, five noninitializing
  binary audits, eighteen Bazel tests and the index check. Its first guest image
  from `1798350498-1a22bc43` exits zero with the new device markers and all
  existing namespace/IRQ/PCM/jack/clock/ZFS regressions.
- Final code task `1798350653-0c72d019` verifies all 40,688 selected source
  inputs, rebuilds twenty targets, repeats the complete native sanitizer/audit
  suites, passes eighteen Bazel tests (four executed, fourteen cached), and
  builds the selected final image. The final two-CPU PCIe-equipped guest also
  passes both device repetitions and all listed regressions with clean shutdown.
- The self-authored Linux-target ELF imports and actually executes all four
  device bindings. Native checks read the published device name, reject writes,
  open its real devfs node and get `ENXIO`, verify parent/data fields, and
  exercise reference acquisition plus mutation refusal under inline CLI. Three
  ownership cycles cover explicit exit cleanup, leaked resources after poisoned
  foreign globals, and failed initialization without exit. An extra device
  reference survives ELF unload with copied name/class storage and cleared
  private data; its last put occurs under CLI and drains cleanly. A lookup-only
  PCI parent's last put under CLI also drains without taking the topology lock
  there. Both native metadata and devfs paths disappear. The fixture KLD unloads
  and reloads to repeat all three cycles; device/class/range/owner counts return
  to zero.
- Core has 66 matches, 37 missing, four placeholders and one unqualified import
  out of 108. VHCI has 39 matches, 36 missing and one unqualified import out of
  76. Audio has 72 matches, 36 missing, four placeholders and seven unqualified
  imports out of 119. DMA remains 33/33 qualified; the legacy combined binary
  has 97 matches, 17 missing, four placeholders and eight unqualified imports.
  All have zero CRC errors. Independently removing sibling exports leaves
  **30 distinct missing kernel imports**. No full T2 initializer is qualified.

Selected SHA-256 identities (image measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Guest image | `4bde3427f1e5e01f275aaaa473617c844dab8303a1a292464336cd2d46fb84d9` |
| Unchanged selected kernel | `4929863ec8c4fe66f82c4895dc2530eb600e799139fbdb43b52462d72a629361` |
| Core provider | `c2d7001f79d6374722e6582e32c63c8e14f40104a3c49b1b6c0f845f751917b5` |
| Native device fixture | `6839e5d4c76c70ae6e60806e9a49cef5dae320bf1068f18f997f23db080979ab` |
| PCI provider | `72a5b11cc7d1e539deef19795e27ec6e422547fd776af27d2b2a63f7202d26be` |
| ALSA provider | `085839765d7130a7ae831fcb21a4efecc7551ebaa6fc0a5c0251b3eeeb6dd125` |
| Loader | `f12eba12977824e1e1d88209805d7f0e08e597c7be1177d3a0c82c3ff358230c` |

The physical MacBook remains unreachable and native BCE retains ownership. No
new device modules have been loaded there. Managed device-link power/removal
ordering, real IRQ masking, USB HCD/URB integration, full-stack initialization,
physical speaker/headphone routing/listening, camera frames, suspend and
performance acceptance remain open. The three existing Literate AI gate
failures/two skips and five unrelated documentation failures remain disclosed;
no lifecycle receipt or hardware acceptance is invented.

## PCI power phases needed by device links (2026-12-26)

The selected T2 transport and audio use prepare, suspend, resume and complete
callbacks. Audio prepare must disable remote access before any USB/controller
suspend, and transport complete must run after device resume while users remain
stopped. PCI native/facet version 5 now copies and leases these four callbacks
rather than ignoring the PM descriptor. The backend vtable remains ABI 4.
Device links themselves, IRQ masking and USB integration remain open.

The retained Core module's DWARF and independently compiled pinned 6.12.6 headers
agree on a 184-byte `dev_pm_ops`, its first four pointer offsets 0/8/16/24,
and the nested PCI driver PM pointer at byte 224. Legacy PCI suspend/resume
pointers are at 32/40. Unsupported nonempty runtime, late/noirq and hibernation
slots and legacy PCI PM callbacks are refused. Positive prepare does not bypass
suspend because this selected profile does not implement runtime suspension.

The original Linux v6.12.6 power dispatcher remains retained separately:
`gregkh/linux` `drivers/base/power/main.c`, git blob
`4a67e83300e164cfcaf216004df3786de3597369`, SHA-256
`2283612fd5342b39439b39870f64e014e073c030a3ea1cdbd9d2c003f2d1069f`.
The v6.12 reference has identical bytes. No Linux implementation is linked into
the native bridge or its test KLDs.

A single sleepable power session freezes PCI binding/removal and retains every
live managed device. It prepares all devices before accepting native suspend
calls, lets newbus execute the real per-device suspend/resume order, and calls
complete in reverse prepare order only after all successful suspends have received their
resume phase. Reentry and other transition threads are refused. Failed prepare
unwinds the prepared prefix; failed suspend retains the native rollback path.
Resume errors remain observable and fault the device so a new power cycle
cannot silently reuse it before removal. Callback identity is copied and all
four function owners retain code leases. Unloading an ELF that owns only a PM
callback still finds and detaches its registration before foreign exit.

FreeBSD's general power-resume event occurs after processes resume. A new
version-1 kernel phase, `power_device_resume`, is emitted by ACPI after device
resume or failed-suspend rollback, while topology remains locked and before
filesystems/users resume. The read-only version symbol is a strong import of
PCI 5, so older kernels refuse it during linking. All native PCI consumers now
require module version 5, preventing PCI 4 from bypassing these semantics.

Validation:

- Pinned header/type assertions and public C++ headers pass. The Linux header
  compilation retains its eleven known GCC-configuration/Clang warnings.
- Controller and native ASan/UBSan and TSan cover normal/positive prepare,
  callback copy/lease ownership, unsupported profiles, preparation unwind,
  suspended-session retention, suspend/resume errors, reentry and concurrent
  removal/unload. Twenty-one native build targets and nineteen Bazel tests
  (three executed, sixteen cached) pass, with five zero-CRC-error binary audits.
  These power changes do not reduce the thirty distinct missing kernel imports.
  Build task `1798352355-9d73c2ee` and qualification
  `1798352489-9aa8f093` pass against the selected compatibility snapshot.
- The older-kernel guest refuses PCI 5 at its missing phase symbol and then
  unloads Core/loader/common cleanly. A separate guest refuses the new ALSA
  consumer with PCI 4 at its version dependency and also unloads cleanly.
- The first native module build failed for a missing event-handler include;
  explicit includes fix it. The first negative guest observed the correct
  refusal but its harness failed because rescue lacks grep; the corrected guest
  exits zero. The initial mixed image stopped before creation when replacing a
  read-only staged file; the corrected stage selects the old PCI copy directly.
- The first kernel build exhausted its 512 MiB Java heap after 12,590 actions.
  Its inputs and cached outputs are retained. The same 55,077-input snapshot is
  resumed with installed-Bazel options to discard analysis/incremental state,
  retaining jobs=2, memory=1024 and JVM=512 limits. Task
  `1798353150-c08830ba` passes kernel and plan in 1,152.89 seconds with 12,753
  action-cache hits and 4,822 executed/internal actions. The original Java-heap
  failure (`1798351448-c47f0ae4`) remains a failed result, not a timeout.

The first positive guest exits zero with all power and prior regression markers.
The native fixture calls real Linux-target functions through newbus
`BUS_SUSPEND_CHILD`/`BUS_RESUME_CHILD`, with sleeping callbacks, mutated descriptor
storage, positive prepare, preparation/suspension/resume failures, failed init,
and a refused attempt to unload the active callback's ELF. It repeats the manual
suite after test-KLD reload. During a real ACPI `suspend_to_idle` cycle with
`debug.acpi.suspend_bounce=1`, it checks that complete runs with topology locked
and a selected user process still marked `P_TOTAL_STOP`. The general resume
notification sees the exact prepare/suspend/resume/complete sequence and a closed
session. This proves the native kernel completion boundary in device-test mode;
it is not a physical sleep/wake result.

A further guest revealed that PCI was automatically unloaded after its final
consumer was removed; its harness then failed by requesting a second unload.
Those logs and bytes are retained. The corrected final guest verifies that PCI
is absent, reloads PCI 5 and ALSA, and passes another full PM manual suite. It
also repeats the namespace/device/IRQ checks, actual EDU INTx/MSI delivery,
DMA/SG lifetime, exact 65,536-byte native PCM playback and fault/reopen recovery,
jack events/burst, strict runtime/compiler/clock flags, positive/negative NTP
slew and writable ZFS. No panic or sleep/lock-order warning is accepted.

Selected SHA-256 identities (image measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Guest image | `18fa90243492fcc2069c0556f0200dc544ef7f69ba8d529ccf2f5880f01bfcd1` |
| Selected kernel | `30b8f1eda3a5a3e85354effd130020dc958e755af2809504812d4a0a78e0dccf` |
| Matching full kernel | `731a082ae73cbf75469a287310e90b8888ebb860cda362a406106ca093701d58` |
| Matching kernel debug | `dc644cfd745a57c585f2885760f1e7bac50965205cb84d8f6ab052d28643208d` |
| Core provider | `0ad427f8ce331bfe14b187d1c703e4a6312d5faf0821c6d81fa9cbd598d65b21` |
| PCI 5 provider | `f7301f5d1a92b66a69ed8338d82350e66f1f371276b3d7718ec856230085fd54` |
| ALSA provider | `cc1e3cde1e079acfa78a3929a69dfbe10f3e86b6b31990e859f4d000e472ad42` |
| Loader | `bd266ad7ef621a9c7df2099adfb18fb168ce4b77851c7e787391ba503b536122` |
| Native PM fixture | `187daf60b04276f311db6b06989fd5e02f8a47522baf7d775e1cd457651df909` |

The separately frozen kernel snapshot retains 55,077 inputs; compatibility build
and test inputs retain 40,691. Final documentation synchronization rechecks both
snapshots and compares all twenty-one selected module/helper outputs exactly.
The physical Mac remains unreachable and native BCE keeps ownership. Managed
device-link power/removal ordering, IRQ masking, USB HCD/URB integration,
full-stack initialization, physical speaker/headphone routing/listening, camera
frames, sleep/wake and performance acceptance remain open. Existing Literate AI
and documentation gate failures remain disclosed; no passing lifecycle receipt
or complete-platform acceptance is fabricated.

## Native dependency ordering prerequisite, 2026-12-26

The retained split T2 source creates a stateless dependency from Core to NVMe
function 0, which must remain bus master until transport state has been saved
and be restored before transport wake. Its audio/VHCI clients create managed
`PM_RUNTIME | AUTOREMOVE_CONSUMER` links. Client release deliberately does not
call `device_link_del` on those managed links. These require both real native
power ordering and consumer-first driver removal; retaining two pointers alone
would not implement them.

The original patch archive and driver patch still match the hashes in the
selected source manifest. The archive is retained whole; independently
inspected additions do not replace it. No Linux implementation is linked into
the following BSD native dependency machinery.

The version-1 `device_dependency` kernel interface supplies explicit sibling
supplier/consumer dependencies under the newbus topology lock. It rejects
self-links, unsupported flags, cross-bus dependencies and cycles. Its stable
ordering retains the native preference wherever dependencies allow it. PCI
applies its critical-class preference before this dependency ordering, so that
preference cannot put a consumer ahead of a required supplier. Generic suspend
uses consumer-first order and rolls back only its successful suffix; generic
resume uses supplier-first order. Buses without dependencies retain their
allocation-free generic suspend/resume path.

Managed native dependencies detach bound consumers before a supplier, propagate
consumer refusal, and refuse supplier removal while a consumer is still
attaching. Reentrant detach and new edges to detaching endpoints are refused
throughout the native detach callback. Child deletion invalidates endpoint
pointers while retaining the owner's opaque handle until it is deleted, so a
late handle release does not inspect a freed native device. Graph allocations
use `M_NOWAIT` with full error unwind: waiting could release Giant and invalidate
the endpoint/topology snapshot. This is a native prerequisite. The Linux
`device_link_add`/`device_link_del` imports are still not exported; canonical
Linux endpoint lifetimes, managed link cleanup and the PCI/Core adapter remain
required. The distinct missing kernel-import count therefore remains thirty.

Validation of the selected snapshot:

- Controller and native ASan/UBSan exercise the exact extracted native graph
  implementation with a host shim, one hundred randomized DAG rounds and five
  thousand edge attempts, cycle rejection, order, managed detach/refusal and
  endpoint invalidation. Allocation-failure injection checks all four add
  allocation sites and both sort sites, preserving the prior graph/input order.
  This algorithm check does not replace native kernel execution.
- Twenty-two native module/helper targets build. The existing nineteen Bazel
  tests pass from cache; no execution of those unchanged tests is claimed.
- The new manual `linuxdrv_dependency_test` creates and attaches real synthetic
  newbus devices. It tests baseline order, a dependency chain, duplicate
  independent handles, invalid/cyclic/cross-bus requests, reverse suspension,
  supplier-first resume, a failed suspension's precise rollback, consumer-first
  managed detach, refusal/retry, recursive detach, link insertion during
  teardown, supplier removal during an actual consumer attach callback, and
  handle release after endpoint deletion. KLD reload repeats the suite.
- A real ACPI device-only cycle creates an explicit dependency opposite to the
  QEMU PCI devices' default order. Its Linux-target callbacks must observe
  `P0P1S0S1R1R0C1C0`, while completion still witnesses topology locking and a
  stopped user process. This exercises the native PCI path. It is not a
  physical sleep/wake or T2 driver acceptance result.

The initial module analysis rejected a missing `l:` source prefix; the corrected
native build passes. The first guest then rejected the new fixture at its
loader-owned sysctl symbol because the fixture lacked a direct loader dependency.
The final fixture declares Loader 3 explicitly. That failed guest, its initial
image (`33ea553e2121eb3e43a34de56759a13b0f2a26c2dcb69dcec8b5c3307c024a3b`),
serial log and nonpassing runner receipt are retained; the owned guest was stopped. Its failed result and original source snapshot are
retained. The first native kernel snapshot is also retained separately from
the final detach/probe/allocation guards. Selected artifact identities and
final native/guest results are recorded below.

Physical T2 takeover, speaker/headphone routing and listening, camera frames,
USB HCD/URB ownership, IRQ masking, managed Linux links, full initialization and
performance remain open. Native BCE retains physical ownership; the Mac still
does not resolve. Existing Literate AI and documentation gate failures remain
disclosed. This checkpoint does not change the installed Literate AI 1.6.0
runtime or fabricate passing lifecycle receipts.

The final native build `1798356494-333dbfdb` passes twenty-two targets in
32.48 seconds. Native algorithm/snapshot task `1798355887-9ce353a1` passes;
the production graph is unchanged by the subsequent fixture dependency/sentinel
corrections. Regression task `1798355648-81cda5b3` passes nineteen cached tests
and the index. Kernel task `1798355375-535824f8` passes the first snapshot;
`1798356175-633630ce` passes the final 55,078-input snapshot in 99.24 seconds,
with 17,570 cached actions and five executed/internal actions, under the existing
jobs=2/memory=1024/JVM=512 limits. Image task `1798356535-e8791c06` passes.
The final two-CPU PCIe QEMU guest exits zero with both new dependency suites,
the ACPI ordering witness, PCI/ALSA unload/reload and all prior namespace,
IRQ/EDU INTx/MSI, DMA/SG, exact 65,536-byte PCM, fault/reopen, jack, clock/NTP
and writable-ZFS regressions. No panic or sleep/lock-order warning is accepted.

Selected SHA-256 identities (image measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Guest image | `eebec54f3b2cb44303860ea5f1db8a56f1a3a2e355a8496958ea4ce0317ab306` |
| Selected kernel | `dfc95de9f1f8144b393a422b7c5bb07f6df50b4b5690f28fff8d7b72d42a0c52` |
| Matching full kernel | `8861a6d89fa6e737e3091250961b2d012e63f8fe2fec2f07f0e233668bfae0c0` |
| Matching kernel debug | `96e5ccc77aa2ce4232946bef0ac82d1a90df36514b15ed444098ef55b619b6e0` |
| Core provider | `90a7e3eb7016fca2e8434e30bf0dc16577acbf2c336635357e09320428fd379b` |
| PCI 5 provider | `fd3babc26138db80c7d1f6774e2ee42abfe09e180c7c946e0ce601540db0dde5` |
| ALSA provider | `0572d94a25e4f474b0644ba0ba699be2ca778e8cdba9a47b5bb2321e3135f17c` |
| Loader | `c6ec8ec643537baee3cb8f63b695fbc810628a7edac044f6bc501e040c108162` |
| Native dependency fixture | `91bfabb2644750d19dd0290f4c40ce2a298a46a73d8f5e3cb56aaf8e2c7e92ec` |
| Native PM fixture | `0d45d81923181fd159e94e6041d08b9da88bc1e84fcc97cf1b092ed745400f89` |

The final compatibility snapshot retains 40,693 inputs. Documentation
synchronization verifies that snapshot and the separately frozen 55,078 kernel
inputs, then compares all twenty-two selected module/helper outputs and the
staged kernel exactly. Raw worker logs and private addresses remain uncommitted.

## Linux device links and native adapter, 2026-12-27

Core now implements the two CRC/GPL-qualified Linux imports `device_link_add`
and `device_link_del` for the selected T2 binaries' opaque-pointer profile.
Stateless additions coalesce each endpoint pair and retain separate references;
managed additions return a borrowed pointer. Mixed stateless/managed ownership
shares one opaque object while retaining both native edge lifetimes. Endpoint
holds use canonical PCI device images and retained class-device storage.
Owner cleanup reclaims leaked stateless references after skipped exit or failed
initialization. PCI endpoint withdrawal purges its remaining links after foreign
remove and before the final reference check; foreign remove can therefore
release its own link and parent resources first.

The actual native adapter calls the previously qualified sibling dependency
API. Managed PCI edges perform consumer-first detach and both kinds order native
power transitions. Unsupported cross-bus profiles and class suppliers are
refused. A driverless class consumer's managed link remains dormant, as in the
selected VHCI source: supplier foreign remove destroys that anchor after stopping
its clients. It is not replaced with an invented native driver detach. Runtime
PM flags use the selected always-active profile; RPM_ACTIVE and unsupported
flags are refused, and runtime/hibernate/late/noirq PM callbacks remain outside
the qualified four-callback profile. The selected Linux source only stores the
link pointer and passes stateless pointers to deletion; this does not establish
an ABI for dereferencing an arbitrary Linux `struct device_link`.

Native Core advances to **3**, PCI to **6**, the PCI backend structure to **5**
and external-device reference operations to **2**. All native consumers require
Core 3, and PCI consumers require PCI 6. ALSA remains 4 and Loader remains 3.
PCI strongly requires kernel `device_dependency_version` 1. The selected kernel
is unchanged from the native dependency checkpoint; no new kernel build is
claimed here.

Sleepable device/link operations acquire Giant before the Core operation lock.
The native sx implementation drops Giant while waiting, preserving the normal
newbus teardown lock order. IRQ get/put retain their non-sleeping/deferred path.
PCI power preparation freezes link mutation before taking the device snapshot;
completion thaws it after foreign complete callbacks. Provider unload checks
owned resources before foreign exit and refuses active power transitions.
Once owner teardown starts, new power sessions and resource creation are refused
until cleanup completes, so module exit cannot race a new power session.

Validation:

- Independent pinned 6.12.6 headers verify both function signatures, GPL CRCs
  `230ccdc7`/`648f68f6` and flag values 1/2/4. Compilation exits zero with the
  eleven known GCC-configuration/Clang warnings; warning-free compilation is not
  claimed. Public native declarations remain separate from Linux implementation.
- Controller ASan/UBSan and TSan pass opaque pair coalescing, stateless/managed
  ownership, native adapter calls, canonical references, dormant class consumers,
  cycle/flag refusal, power freeze, 12,000 concurrent reference pairs,
  blocked adapter/withdrawal serialization, owner admission, skipped exit and
  failed-init cleanup. Existing device and PCI power regressions also pass.
- Native build `1798358628-a98ec435` passes twenty-three module/helper targets.
  Qualification `1798358254-0705f45c` passes the complete native sanitizer suite,
  five noninitializing binary audits, twenty Bazel tests (six executed, fourteen
  cached) and the index. Later fixture-only revisions do not change that
  production runtime or the host regression sources.
- The final positive guest exits zero. A real Linux-target ELF imports both
  link functions and PCI interfaces. It exercises duplicate stateless links to
  a referenced native supplier, managed/mixed consumer-first teardown, failed
  supplier probe, failed initialization, skipped exit and a driverless class
  anchor destroyed by supplier remove. KLD reload repeats all cases. During an
  actual ACPI device-only cycle, a managed Linux link reverses default PCI order
  to `P0P1S0S1R1R0C1C0`; complete witnesses topology locking and a stopped user
  process. Link mutation and module unload are refused during that cycle and
  managed coalescing works again afterward. This is not physical S3 evidence.
- The guest also repeats native dependency, namespace/device, IRQ queue-gap,
  actual EDU INTx/MSI, DMA/SG, exact 65,536-byte PCM, fault/reopen, jack,
  clock/compiler/flags, positive/negative NTP slew and writable-ZFS checks.

The current split audits have zero CRC errors. DMA remains 33/33 qualified;
Core is 108 imports, 68 qualified, 35 missing, four placeholders and one awaiting
qualification; VHCI remains 76/39/36/0/1 and Audio 119/72/36/4/7 in the same
order. After removing sibling exports from the selected split missing-symbol
union, **28 distinct kernel imports remain**, down from 30. The old combined
regression is 126 imports, 98 qualified, 16 missing, four placeholders and eight
awaiting qualification. These counts do not call any T2 initializer or imply
complete semantics for remaining placeholders/unqualified interfaces.

IRQ masking, user mappings/debugfs, CPU/PV state and the USB HCD/URB bridge,
additional ALSA semantics and full-stack initialization remain open. The Mac
still does not resolve. Native BCE retains physical ownership; no new cohort is
deployed there. Speaker/headphone listening/routing, camera application frames,
recording where exposed, physical sleep/wake and performance acceptance remain
required before merging the T2 work. Existing Literate AI and documentation gate
failures remain disclosed; no lifecycle receipt is fabricated.

Image task `1798358936-98f052e7` passes after farmd CPU backpressure is
respected. A separate new-kernel/Core-2 guest refuses PCI 6 at its Core-3 version
dependency, then unloads cleanly. The older kernel that supplies power phase 1
but lacks native dependency version 1 also refuses PCI 6 at the missing strong
symbol, then unloads the new Core/loader/common successfully. Refusal image
tasks `1798359125-c0913fe7` and `1798359131-0c55db61` pass. No mixed provider or
missing native ordering facility is allowed to reach foreign initialization.

Selected SHA-256 identities (images measured before boot):

| Artifact | SHA-256 |
| --- | --- |
| Positive image | `2a4e3457344243e6a4288faf5d735ac8f9d364bafc73a586c7ffc12dcb6fa626` |
| Older Core refusal image | `53663e5235d59dc988a402a12867bdf95db37f3e9ec83dd77198d4fb9ee27f22` |
| Older kernel refusal image | `027d6b772302c1ca0d775bdf062ad63525015b39970896a3ea95174f9dc63b7a` |
| Unchanged selected kernel | `dfc95de9f1f8144b393a422b7c5bb07f6df50b4b5690f28fff8d7b72d42a0c52` |
| Core 3 | `02c18a14bd9d09ba2c5cb1dcbac4c0b8ad7b2dfc644a0f5949bd7dd8d6b7e1b7` |
| PCI 6 | `1e7c8d15b08bc0341db908e5c2f5122921992795c9f4c6e4a99d4c03f4d4405f` |
| ALSA 4 | `3c105442280839b1cc1cb1d51bbfcf423d279044e9d7a771d83067a2ea3ffdab` |
| Loader 3 | `f0b91baef663d0bbbd83b9f47b1960d18f368b1150e75c9806960eeda7c10544` |
| Linux link fixture | `972358e4baf07dfe603e3765ef56dcafc2acc9bc9bb609844ed89f965b25dcd7` |

The compatibility snapshot retains 40,696 inputs; the separately frozen kernel
snapshot retains 55,078. Final documentation synchronization verifies both and
compares all twenty-three selected outputs and the staged kernel exactly. Raw
worker evidence and private addresses remain uncommitted. This is 1.7 monorepo
work; the previously recorded sibling/release-repository scope remains in force.

## Remaining implementation and acceptance

1. Qualify real T2 PCM buffering/routing and USB asynchronous buffer/callback
   lifetime handling. The synthetic native sound playback path now passes above.
   The measured ordered/unbound workqueues, flags=0 timers and foreign-object
   synchronization now have native fixture evidence. Qualify x86 call
   behavior beyond the measured Intel compiler profile and per-CPU/current state. The amd64 arena placement now has native
   fixture and real-binary rejection evidence above. No symbol-name
   fallback to a zero-return stub can qualify the T2 initializer.
2. Implement ALSA jack state and routing and retain native USB/PCM buffers
   through DMA completion. Extend allocation semantics beyond the measured
   profile when the selected driver requires it. The selected streaming/SG profile has guest evidence above;
   physical T2 and IOMMU qualification remain open.
3. Add a Linux USB HCD to native USB bridge for T2 VHCI, including URB lifetime,
   cancellation, endpoint state, interrupt ordering and disconnect. This is
   required for a full BCE replacement and native input/camera clients.
4. Matching `linux_common` and rebuilt provider load/unload are tested in a
   recoverable environment. Keep the existing boot entry and native driver files. Select
   one owner for each PCI function and verify detach/rollback before takeover.
5. Verify keyboard, trackpad, camera frames, speaker and headphone output and
   jack routing, recording/microphone where exposed, suspend/resume and repeated
   attach/detach. Use a low-volume diagnostic signal, then real listening.
   Measure camera frame latency/rate, transport throughput, CPU usage and audio
   underruns against the existing native stack under equivalent conditions.

## IRQ masking and native-thread replay candidate, 2026-12-27

Status: matching-kernel and disposable-guest qualification pass for exclusive,
thread-only MSI using software masking and replay. The EDU device has no
per-vector mask capability; hardware mask-bit programming remains unqualified.
The selected cohort is Core 4 / PCI 7 with the exact kernel below. The prior
Core 3 / PCI 6 artifacts are retained. No physical device was changed.

The retained split T2 source disables MSI vector 4 during transport suspend and
reenables it on resume. That vector has a thread handler and no primary filter.
The candidate binds `disable_irq` (`0x3ce4ca6f`) and `enable_irq` (`0xfcec0987`)
to checked implementations, both non-GPL exports as in the pinned headers.
It targets an exclusive, thread-only MSI registration in sleepable context.
Shared INTx, filter handlers, MSI-X control and control from the source's own
callback are refused. These restrictions apply to masking, separately from the
previously qualified IRQ registration and delivery profiles.

The PCI backend serializes nested disable depth, native callback drain and
teardown. Core suppresses foreign callbacks while masked and records a
coalesced pending event. The final enable consumes that event and schedules the
original native interrupt thread through a new versioned kernel replay API;
it does not execute a foreign IRQ handler on the control thread. Optional MSI
per-vector mask bits are programmed with a serialized configuration RMW. A
source without those bits uses suppression plus replay. Teardown retains the
native control cookie until borrowed operations return. A diagnostic snapshot
returns masked/pending state without exposing a retained callback pointer.

This changes the native provider cohort to Core 4 / PCI 7; PCI backend 5,
ALSA 4 and Loader 3 retain their structure ABI. All native consumers require
the new Core/PCI versions. PCI requires the new kernel replay interface, and
ELF import admission checks both native drain and replay support before
accepting either Linux IRQ-control binding. A CRC-zero prototype binding is
not sufficient.

Evidence available for this candidate (source and artifact identities retained separately):

- Controller ASan/UBSan and TSan suites pass, including IRQ nesting, pending
  coalescing, unsupported/shared registration refusal, recursive control,
  control/unbind lifetime, namespace/device links and PCI PM regressions.
- The pinned Linux headers compile the added IRQ function-type assertions;
  both export CRCs and their non-GPL flags match `Module.symvers`. The existing
  eleven GCC-configuration/Clang warnings remain; this is not warning-free.
  Public IRQ headers also parse as C++17.
- Twenty-three native module/user targets build on a FreeBSD 16-CURRENT amd64
  worker with Clang 21.1.8. Full native host sanitizer suites, five binary audits
  and all twenty executed Bazel tests pass for the IRQ gate/lifetime code.
  A final native-only change normalizes FreeBSD replay errors to Linux errno
  values; its module rebuild and all twenty native Bazel tests pass. Its new
  kernel fixture assertion passes in the matching-kernel guest.
- Five controller binary audits complete without calling an initializer.
  Split Core metadata now reports 108 imports: 70 CRC matches, 34 missing,
  three placeholders and one other import requiring qualification, with no
  CRC errors. The missing-kernel union at this IRQ snapshot is 27; the scalar
  follow-up below reduces it to 26. Import metadata does not qualify full T2
  initialization.
- The native Linux-ELF EDU fixture passes a witnessed pending MSI while
  masked, nested-enable suppression, replay on the original sleepable hardware
  ithread, subsequent drain/teardown and self-control refusal. The new native
  replay API also passes null-cookie and filter-profile refusal checks.
  Hardware mask-bit behavior needs separate device evidence.

The original native worker rejected four submissions at its CPU admission
limit; these rejections created no tasks. Work moved to an established idle
FreeBSD worker through farmd, using the same jobs=2, memory=1024 and 512 MiB JVM
limits. Exact input checks cover 40,843 compatibility inputs and the independent
55,078-file frozen kernel snapshot. The first native build failed because the
new fixture functions preceded their declarations; that log is retained and
the corrected build passes. One qualification wrapper failed only at the index:
the initial transfer omitted eight source component directories. Restoring all
145 retained vendor files from those components makes the unchanged index pass;
the failed wrapper is not relabeled successful. The matching native kernel and
plan check pass. All canceled cold/cache build attempts and their logs remain
recorded; the completed kernel is selected. A slow final integrity wrapper
is canceled after a same-file comparison identifies large-buffer overhead;
the corrected small-file hash path returns identical digests and retains all
source/artifact/image comparisons.

Prior source/artifact bytes are retained and no host-load shortcut is used.
The selected candidate sources, native scripts, and disposable
positive/old-Core/old-kernel test scripts and results are retained separately.
The Mac remains unreachable by name and its last known address. Full Linux T2
initialization, speakers/headphones, camera frames/application, physical sleep
and performance remain open; neither T2 PR is ready to merge.

The matching kernel build completes in 3,939.80 seconds on the alternate
FreeBSD worker under the recorded resource caps. Its symbol table contains
both `intr_barrier_ops` and `intr_replay_ops`.

| Selected native artifact | SHA-256 |
| --- | --- |
| Kernel | `601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552` |
| Full kernel | `086add9cd0a3b8a3bc09978217a9e06e12bda396d5c49f6226bfbe648792c7c3` |
| Kernel debug data | `887d70935fdfd01bdae589fa85dc775e42e6d25df77bf5a9199a01d2eb008bf7` |
| Frozen IRQ Core 4 | `507b50f029c044cf95fb8b58cc0ea5f133909a0829563b8775daab3bd25426b1` |
| PCI 7 | `3f8b09182ee5f3cbc8c98ec245fa2dffe68b4bae8df390ba91cf5d6e990d7f4f` |

Two positive full regression guests pass with that kernel and the frozen
IRQ module set. They require the pending-event/original-ithread and native
replay refusal markers, plus actual INTx/MSI delivery, DMA, device/class
lifetimes, managed links and ACPI device-only ordering with stopped-user
witnesses, PCM byte comparison/fault/reopen, jack events, raw-clock positive
and negative NTP slew, provider reload/cleanup and ZFS shutdown. The final
repeat uses pre-boot image SHA-256
`a1dee67db9777edd281f4c5f979d6d694f4235bdeb057d0ea91d0d1360c66b0e`;
its previous passing run uses
`6b2b5e29a7a1c832c173dc6a1565edf0b164e181aded72722314856ddcd23cca`.
Both exit zero without panic or lock/sleep warnings.

The first full guest executes the IRQ test successfully and reaches shutdown,
but its runner fails a literal ACPI marker check: concurrent `sysctl` value
output splits a kernel pass line. This failed log is retained. The subsequent
`-q` harness attempt still prints values on FreeBSD; it passes the full runner,
and the final repeat explicitly redirects both asynchronous trigger writes'
stdout. No serial output is normalized into a passing receipt.

The matching new kernel with the exact retained Core 3 rejects PCI 7 with the
Core version-mismatch message, verifies cleanup and exits zero (pre-boot image
`263a7ebadbcbcadefd4520929928df0a21bb98c7c8077946c768cf59ec647c5f`).
The older dependency-aware kernel separately rejects the new PCI module's
missing `intr_replay_ops` import before any Linux initializer, then unloads
cleanly (pre-boot image
`a2e6d80ed944b818d61b21cf4dd785c76d56911abe7193185fa1f8643c576bab`).
These are version/admission and synthetic device proofs; full T2 initialization
and physical speaker, headphone, camera, suspend and performance gates remain
open.

The separate [installation hardware inventory](linux-driver-installation-inventory.md)
records additional reader, Thunderbolt, wireless and arm64 platform priorities;
it does not expand the T2 acceptance claim.

This is 1.7 monorepo development. The archived sibling repositories and their
1.6.x release branches are not changed; the upstream Omarchy mirror has no
applicable change. The earlier Omabooth/T2 camera branch remains separate and
unmerged because its physical camera test did not produce frames.

## Scalar module-parameter operations candidate, 2026-12-27

Status: scalar Linux-ELF execution passes on the previous qualified kernel and
in the combined new-kernel IRQ regression guest.
This follows the frozen IRQ candidate at `2ba734ea48`; its selected kernel
inputs and twenty-three `artifacts-mask2` outputs remain unchanged. The new
parameter module is retained separately, rather than rebound to the earlier
IRQ artifact identities.

The split VHCI module imports `param_ops_ushort` for its read-only
`vhci_port_mask`. Core now provides an actual 32-byte operation table with
set/get callbacks and the pinned non-GPL CRC `0x93c90ab6`. The zero-filled
Boolean and signed-integer tables are replaced by measured operation tables,
with non-GPL CRCs `0x49acb44f` and `0xca0659f7`. These exports are admitted only
for the measured x86-64 profile. Scalar setters write one, two or four bytes
and preserve the destination on parse/range failure. Boolean no-argument
handling, accepted prefixes and rendered values follow the selected
[Linux 6.12 conversion behavior](https://raw.githubusercontent.com/torvalds/linux/v6.12/lib/kstrtox.c)
and [parameter operations](https://raw.githubusercontent.com/torvalds/linux/v6.12/kernel/params.c).

Independent pinned-header assertions check all descriptor/table offsets,
sizes, flags and function signatures; the same eleven configuration/Clang
warnings remain. Controller ASan/UBSan exercises all 65,536 unsigned-short
values in decimal/hex/octal, signed limits, Boolean/error conventions and
unaligned destinations surrounded by guards. The native FreeBSD build and
unchanged source index pass; all twenty-one Bazel tests pass, with three
executed and eighteen cached. The first controller test compilation rejected
two string-plus-integer expressions under `-Werror`; the corrected test passes.
Five fresh non-initializing binary audits report no CRC errors. Parsing the
four split modules' 64 sibling exports and excluding them from their missing
imports gives **26 distinct missing kernel imports**. This is coverage
metadata, not full-stack execution.

The first native Core build is retained at SHA-256
`b28ced906ec0f886dad41730b64217029ac855214412a2495b5e74347e7da5c7`.
A separate Linux-target ELF fixture calls all three tables with interrupts
masked, checks return values and guarded widths, and requires an explicit guest
pass marker. Two guest executions now pass on the previous qualified kernel.

The first fixture packaging wrapper failed when copying over read-only
artifacts. The corrected copy selected a new directory; its wrapper then
failed an exact Core comparison. Inspection finds 24 changed bytes confined
to `.note.gnu.build-id` and `.gnu_debuglink`; every other byte is identical.
Both failed wrappers and original outputs are retained. This diagnostic
comparison does not rebind any qualification receipt: the selected new
artifacts are the exact bytes used by the scalar and combined new-kernel
guests below.

| Selected follow-up artifact | SHA-256 |
| --- | --- |
| Core with scalar operations | `48ae18110b04c107de473ff4c303c77d0fdf888a3996d415307e72e31ac35cb8` |
| Native Linux-ELF probe with scalar fixture | `0ef324be5f1c71ed7a5070ab0765978abbe44a89fd53af7d5d1c229e6a18f377` |

The scalar-only guest selects source `f49b014355`, the two exact artifacts
above, and the previous dependency-aware kernel
`dfc95de9f1f8144b393a422b7c5bb07f6df50b4b5690f28fff8d7b72d42a0c52`.
Its pre-boot disk SHA-256 is
`cb7a60db20f2362927d535044dcac64f7aa25c4aae4174cb87a2a338eac52209`.
The retained original firmware/variables and staged kernel, common module and
probe hashes match. Both IRQ-masked scalar calls and both sets of 32 ordinary
ELF load/init/unload cycles pass. Explicit utility, guard, logging, raw-clock
and compiler-policy flags pass; all staged compatibility modules unload,
ZFS read/write and shutdown complete, and the guest exits zero without panic
or lock/sleep warnings.

The first scalar guest reached a correct scalar pass but stopped in its
harness: the script wrongly required `compiler_executed=1` when the existing
compiler-policy fixture explicitly refused execution under this old-kernel/TCG
policy. The corrected fresh image requires the refusal and its explicit flag
in both cycles. The first image/log remain retained as a failed harness run;
no compiler-helper execution or new IRQ replay qualification is inferred.

The combined regression guest also passes with the new kernel
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`
and those same exact scalar Core/probe artifacts. Its pre-boot image SHA-256 is
`bbea05c1bc8d99771544cecbec0299c90756684cff64fb7b314dc100fd996d50`.
It requires both the scalar IRQ-masked marker and all IRQ replay, ACPI ordering,
PCM/jack/fault/reopen, clock-slew, PCI/ALSA reload and ZFS regression markers
from the preceding section. It exits zero without panic or lock/sleep warnings.
The earlier combined images using the superseded console harness were built
and retained but never booted; no execution result is attributed to them.

At this scalar checkpoint, `param_ops_charp`, loader argument application and
cleanup remained unfinished; the following section supplies their scoped
implementation and evidence. Parameter sysfs publication and the full T2,
USB HCD/URB and physical acceptance gates remain open. Archived siblings,
1.6.x branches and the upstream Omarchy mirror have no applicable changes for
this 1.7 monorepo implementation.

## Owned string parameters and argument application, 2026-12-27

Status: the selected bool/int/ushort/charp load-time profile passes controller,
native and actual Linux-target ELF guest checks. It does not publish sysfs
parameters or qualify full T2 initialization.

The former zero `param_ops_charp` table is replaced by a measured 32-byte table
with pinned non-GPL CRC `0x3ae69458`. String values have the Linux 1,024-byte
limit and tracked allocation/replacement/destruction. Literal defaults are
preserved. Native ownership retains the canonical argument address so exit
poisoning does not lose the allocation. The global string budget is 128; quota
failure returns an allocation error, and live strings keep Core unload busy.
String setting refuses non-sleepable context; scalar setting is also exercised
with IRQs masked. Callers serialize operations on the same parameter; native
registry locking supports independent owners concurrently.

The loader now copies supplied argument strings and discovers relocated
`__param` descriptors. It admits only already-resolved, CRC-checked native
operation-table imports, validates readable names, writable argument extents,
permissions, duplicate names and unchanged data mirrors, and snapshots
metadata before execution. The selected resource limits are 128 descriptors
per module and 65,536 argument bytes. Values are applied before the foreign
initializer; invalid known arguments prevent entry. Argument storage survives
caller changes, and initialization retries do not reapply a partially parsed
argument list. Load failure and dry-run discard metadata without invoking
parameter destructors. Admitted modules retain values through exit and busy
callback leases, then destroy them before arena/provider release.

Double-quote, hyphen/underscore, repeated-value, unknown-option warning and
`--` handling follow the selected Linux module-option behavior. Unknown normal
options are warned about and ignored. Requests for `async_probe`, `dyndbg`, or
unsafe/hardware-policy parameter writes return an explicit unsupported error;
those host policy mechanisms, additional operation-table types and sysfs
publication remain open. The independent implementation is checked against the
pinned headers and the upstream
[parameter operations](https://raw.githubusercontent.com/torvalds/linux/v6.12/kernel/params.c),
[option syntax](https://raw.githubusercontent.com/torvalds/linux/v6.12/lib/cmdline.c)
and [module argument lifecycle](https://raw.githubusercontent.com/torvalds/linux/v6.12/kernel/module/main.c).

Core 4 and Loader 3 retain their public structure ABI. A new strong native
`linuxdrv_loader_parameter_abi()` feature import requires profile ABI 1 before
Core initialization, so new string ownership cannot run with the older
Loader 3 implementation that omitted parameter destruction.

| Selected artifact | SHA-256 |
| --- | --- |
| Loader with argument profile 1 | `d8b2fe4debc98cff1706471953245110e9fdfce412e4fe37975c629b2605b0e7` |
| Core with owned strings | `2cbb61ca8b558502bed88d6ca6c85f3e157c6e3303a7910be4b2a825b384a790` |
| Parameter ELF probe | `526ac58a2f3f3f1a7251071050a7c7adc718d7999150045e6552d2aaf64470d8` |

Controller and native ASan/UBSan checks pass for string limits, replacement,
quota failure, default/poisoned cleanup, the actual private parameter runtime
and loader regressions. Controller and native TSan pass concurrent independent
string-owner tests. Pinned charp function/flag assertions compile with the same
eleven configuration/Clang warnings; public headers parse as C++17. The native
build produces 24 selected outputs; all 22 Bazel tests pass (sixteen executed,
six cached), and the unchanged component index passes. An initial controller
compile placed an import-binding call in the wrong symbol branch; it was
corrected before the selected native source snapshot.

Two complete regression guests pass on kernel
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
The first runs two parameter-probe cycles; the second runs three, including
complete Core/Loader/common-module unload, fresh reload, another parameter
probe and final complete unload. Each probe runs four repetitions of eleven
actual ELF cases: defaults, copied/repeated values, pre-init parse failures,
intentional initializer failure, dry-run/CRC-zero refusal, IRQ-masked scalar
application, atomic string refusal and exit poisoning with a held callback
lease. Explicit flags and prior IRQ/ACPI/PCM/jack/clock/ZFS regressions pass,
and both guests exit zero without panic or lock/sleep warnings. Pre-boot images:

- First complete guest:
  `e487fb2f858df91029b487e5f36f9e671776de112e6d3e446093135135643f44`.
- Complete provider unload/reload guest:
  `f5039273b1067787ae9bb86ab82b1e11cbab6ab43e3bf60b9889e7053b36905f`.
- New Core with the retained older Loader 3:
  `6b69b62f7376024f6c84fd90106646f7796d36cb171c847815a900a9f64cd35d`.
  It rejects the exact missing `linuxdrv_loader_parameter_abi` import, verifies
  zero initialized Linux modules, unloads remaining providers and exits zero.

Five fresh non-initializing audits pass without CRC errors. Charp qualification
adds an ABI match to audio and the retained combined driver; it does not remove
a missing name because that name previously resolved to a zero table. The
fresh four-module union, excluding 64 sibling exports, remains **26 missing
kernel imports**, plus placeholders and other unqualified profiles. Sysfs and
policy completion, USB HCD/URB ownership, remaining kernel interfaces, full T2
initialization and physical audio/camera/sleep/performance are still open. The
Mac remains unreachable by name and last known address; no physical device is
changed. This is 1.7 monorepo work with no applicable archived sibling, 1.6.x
release-branch or upstream Omarchy mirror change.

## PCI write-combining mappings and BAR attributes, 2026-12-27

Status: the selected native WC profile passes controller, native and actual Linux-target ELF guest checks. This extends the selected binary
PCI profile; full T2 initialization and physical audio/camera remain open.

The real split T2 audio binary checks `IORESOURCE_PREFETCH` on memory BAR 0
before selecting `pci_iomap_wc`; it maps BAR 4 with ordinary `pci_iomap`.
The native adapter now preserves prefetchable and 64-bit memory BAR flags from
PCI configuration space. This lets that selection reach the intended cache
mode instead of silently losing the prefetchable property.

`pci_iomap_wc` has pinned CRC `0x91d21db1` and GPL-only export metadata.
Native PCI KLD 8 uses backend ABI 6; clients require that version so an older
backend structure cannot be mistaken for the new mapping contract. Loader 3,
Core 4 and ALSA 4 retain their structure ABIs; ALSA's native dependency is PCI 8.
The already qualified matching kernel remains unchanged.

Both ordinary and WC mappings now use explicit native resource-map requests
with uncacheable or write-combining attributes. Reservation, activation, mapping
and release remain separately tracked. A failed unmap retains cleanup state
and closes mapping admission. An allocation/map rollback that itself refuses
is retained through the existing invalid-map cleanup path for removal/retry.
WC has its own backend callback and never falls back to an ordinary map.

The canonical per-BAR mapping preserves its cache mode: a same-mode request
reuses it, and a conflicting mode is refused until unmap. I/O BARs, native-owned
devices and missing callbacks refuse WC. The selected native WC profile
requires complete, page-aligned memory BARs so another resource's partial
physical page cannot acquire a conflicting cache attribute. `maxlen` remains
the existing canonical full-BAR mapping profile; independent range mappings
and aliases are not implemented.

Controller and native ASan/UBSan/TSan checks cover mode conflicts, invalid and
I/O BARs, short/null mapping rollback, busy cleanup and existing PCI/ALSA races.
The pinned-header checks include the exact function type and Linux resource
flag values. One initial controller test incorrectly treated its memory BAR 2
as I/O; the fixture now explicitly describes an I/O BAR and passes the actual
refusal check. An initial coverage-summary parser assumed unmerged export
sections; it was corrected to read the retained modules' actual `__ksymtab_*`
symbols. The prefetch follow-up native build also caught a misspelled resource-size constant in its new fixture. It was corrected and cross-compiled before the selected rebuild. Failed attempts are retained; no T2 initializer ran. The first WC guest was stopped by a harness error that put the new success marker in its early-failure list. Its partial success is retained as a failed attempt; the corrected runner uses a fresh pristine image.

The final native build selects 24 outputs and passes all 22 Bazel tests (one
executed, twenty-one cached), plus the unchanged component index. The selected
module identities are:

| Artifact | SHA-256 |
| --- | --- |
| `linuxdrv_pci.ko` | `053427348740df0ef99862ba55643af676dd4205b000e1b4e1a284e5df22027d` |
| `linuxdrv_alsa.ko` | `f71a0e54db31d197bafc5763aa4beeb6d03462dd2930c698e6a32a8b738034a9` |
| `linuxdrv_core.ko` | `b1fd0089ea5b1b20581280963672ccaa709d7bbf6b9047fe7be60c0f04c3ef31` |
| `linuxdrv_loader.ko` | `6f8f78ac6fd0eede75cdac5211d07a195650c8fe76a384495be73e397b8af9d6` |
| `linuxdrv_pci_test.ko` | `f27bd6f25d478de6cd7d8a4a5cbfc997f37bc83ed1980b40acacb5011c17b8b6` |

The corrected full guest passes on the unchanged matching source-built kernel
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
The self-authored Linux-target fixture inspects actual native page-table cache
bits, verifies uncacheable/WC/uncacheable transitions and mode-conflict refusal,
and exercises a device write counter. A 16 MiB backed prefetchable 64-bit
[QEMU PCI test BAR](https://github.com/qemu/qemu/blob/v10.2.0/hw/misc/pci-testdev.c)
also verifies exported Linux resource flags, WC cache bits and write/readback.
Each native test-device probe requires the corresponding explicit event count;
synthetic RAM checks do not count as native mapping evidence.

The full IRQ delivery, nested MSI mask/replay, DMA, device/link/namespace,
ordered ACPI, PCM/jack, clock and ZFS regressions pass. Three parameter ELF
cycles include complete Core/Loader unload, fresh reload and final complete
unload. The guest exits zero without panic or lock/sleep warnings. Its pristine
image SHA-256 is
`cc0df02c054033ceb6cff5087ee3c65b873bd414b9f50f1d1308cce234424425`.

A separate guest pairs the new ALSA client requiring PCI 8 with retained PCI 7.
It rejects the exact native dependency/version mismatch, verifies zero Linux
initializers, unloads the remaining providers and exits zero. Its pristine
image SHA-256 is
`012d2a3b4ced1ebe5d4dd87dd7ff0fb761754d727b023344a929a9a6aa848b18`.


Five fresh noninitializing binary audits pass without CRC errors. The split
audio module gains the WC match; the actual four-module union, excluding its
64 measured sibling exports, now has **25 missing kernel imports**, plus
placeholders and unqualified profiles. USB HCD/URB integration, CPU/PV and user
mappings, the remaining interfaces, full initialization and physical audio,
camera, suspend/resume and performance remain open. This is 1.7 monorepo work;
archived siblings, 1.6.x release branches and the upstream Omarchy mirror have
no applicable change.


## USB HCD runtime foundation and six-argument calls (2026-12-27)

Status: runtime model and native compilation pass; the native FreeBSD USB bus
adapter is still unimplemented. These results do not qualify Linux T2
initialization, native USB enumeration, camera frames or physical audio.

The separate BSD-licensed `linuxdrv_usb.c` uses Linux byte images measured
against the retained 6.12.6 T2 headers. Its independent check covers 117 numeric
facts and seven callback prototypes. It snapshots and leases HCD callbacks,
pins the canonical controller device, tracks module-owned cleanup and stops
controllers before releasing foreign callback code. Missing backend publication
returns ENOSYS before the HCD is started. No Linux structure aliases a native
USB or LinuxKPI structure.

The selected model supports virtual USB 2 controllers and control, bulk and
interrupt endpoints. Hardware HCD interrupts, USB 3, isochronous transfers and
unsupported callback profiles are refused. It maintains device/endpoint
images, real foreign URB lists, enqueue/dequeue/giveback state, short/overflow
and cancellation status, duplicate-completion rejection and notification pins.
Each HCD caches at most 32 request buffers, each limited to 1 MiB. DMA buffers
use the existing checked native coherent allocator and its bus addresses;
a failed checked free retains metadata and requires retry before reuse.
Native setup/cancel operations require worker serialization. IRQ completion
notifications only schedule native work.

The loader adds a six-argument foreign callback gate for Linux hub control.
The existing smaller gates delegate through it. A private native provider
priority registry orders unload preparation, with stable ties and an active
module guard; the public provider structure ABI is unchanged. The future USB
module must configure and clear its priority while provider registration is
serialized. The new checked coherent-free entry point preserves the existing
void free interface while exposing retained cleanup failures to this runtime.

Controller and native ASan/UBSan and TSan runtime tests pass, including actual
loader-owned native-ISA ELF callback thunks, controller class/device references,
poisoned public metadata, failed-init cleanup, completion/release races,
request quota/reuse, six-argument root control and DMA free failure/retry.
These are runtime model tests. Initial fixture failures from missing CRC,
wrong host/provider ISA and missing mock namespace/device publication were
corrected without weakening the real loader's CRC or machine checks; their
failed logs are retained. Loader sanitizer tests also use two real imported
symbols to verify dependency preparation priority and refusal behavior.

The native FreeBSD build produces 25 outputs and passes all 24 Bazel tests
(twenty executed, four cached), plus the unchanged component index. One output,
`linuxdrv_usb_compile_test.ko`, only compiles the kernel branches: it has no
native backend or module registration and must never be loaded, staged or
packaged. The other 24 selected module/user outputs are retained separately.
The new runtime is not registered in the native provider cohort; the actual
T2 audit still has **25 missing kernel imports**, plus placeholders and
unqualified profiles. Adding source implementations alone does not reduce it.

The selected callback-regression artifacts are:

| Artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `bfc2d167078f158b578ae705bf82001ab496fd093999265d670c0a25caf27eee` |
| `linuxdrv_core.ko` | `bc806ae738fa7994bf59b4f388a9af9dad49b1b5615ba84758d9c5d4e093f9a8` |
| `linuxdrv_parameter_test.ko` | `e19e791c5d953178bd0ac2963110c26efa824f9e4423cc50f1c13f500c76882b` |
| `linuxdrv_usb_compile_test.ko` | `033ab6a560555b6126467ff32e176434b650c9ac1b3f59d920a1934e7433f778` |

The matching-kernel guest executes the new six-argument function from the
relocated Linux-target parameter fixture using six distinct wide arguments.
It passes three parameter/cleanup cycles, complete Core/Loader unload/reload,
and the full PCI WC/PTE/backed-BAR, DMA, INTx/MSI/mask replay, device/link/class,
ordered ACPI, PCM/jack, clock and ZFS regression suite. It exits zero without
panic or lock/sleep warnings. Kernel SHA-256 remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`;
the pristine guest image is
`32da440463e2f5b1a892334435b34d86d3340b525321ccf1f0d5b1b2aa0fd643`.

A separate guest uses the retained older Loader 3 with the new parameter
probe. It rejects the exact missing `linuxdrv_call6` import, checks zero Linux
initializers and provider cleanup, and exits zero without panic. Its pristine
image SHA-256 is
`1274600eb02da7201d9026f81825bba282a8a7fba8f2b1c6018126bf09e811b0`.
The USB compile-only object is excluded from both guest stages.

This is 1.7 monorepo work. Archived sibling repositories, 1.6.x release
branches and the upstream Omarchy mirror have no applicable change. Native USB
bus publication, root-hub enumeration, transfer/cancel/disconnect draining and
power ordering remain the next integration work, followed by the remaining
imports, full T2 initialization and physical speaker/headphone, camera,
suspend/resume and performance acceptance. The feature and camera PRs remain
unmerged.

## Native USB bus and Linux ELF transfers (2026-12-27)

Status: the selected virtual USB2 HCD profile passes actual native bus and
Linux-target ELF transfer tests in the matching kernel. Full Linux T2
initialization and physical audio/camera acceptance remain open.

`linuxdrv_usb_freebsd.c` now publishes a real native `usbus` beneath an owned
binary PCI controller. It reuses the native USB bus driver through public
newbus registration APIs, with a dependency keeping USB code resident. The
adapter supplies standard root descriptors, delegates class/port operations
to the Linux HCD, polls its change bitmap and translates native devices,
addresses and endpoints into the separately measured Linux images. The ABI
check now covers 118 numeric facts and seven callback prototypes.

FreeBSD first requests a short hub-descriptor prefix; the adapter gives the
HCD its complete measured 15-byte buffer and returns the requested prefix.
Initial endpoint-zero sizing follows
[Linux 6.12 hub initialization](https://github.com/torvalds/linux/blob/v6.12/drivers/usb/core/hub.c):
64 bytes for full/high speed and eight for low speed. The native descriptor is
seeded before the foreign `enable_device` callback, then subsequent learned
packet sizes update the Linux endpoint image. The selected guest verifies a
full-speed 64-to-eight-byte transition and a high-speed 64-byte endpoint.
Interrupt intervals translate native milliseconds to Linux full-speed frames
or high-speed microframes.

Foreign enqueue, dequeue, endpoint reset and hub operations run sleepably
outside the native USB bus mutex. Giveback only schedules native work. Native
completion copies the actual input bytes, releases the request after callback
and notification drain, and then completes the native transfer under its bus
mutex. Each transfer's private metadata lives in its native allocation; it
does not rely on the unused native `xfer_unsetup` hook. Cached coherent buffers
remain owned by the HCD and preserve failed-free state for retry.

Ordinary HCD removal now retains the canonical callback leases until put or
permanent provider unload preparation, so the same HCD can be re-added during
recovery. Unload preparation closes owner admission and releases the stopped
HCD's leases before the Core/PCI cleanup phases. Controller model tests cover
three re-add cycles and cleanup from both live and already stopped states.
The native USB provider sets preparation priority 100 and clears it on unload.

The manual targets are
`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_usb` and
`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_usb_test`. They have no installation
package or hardware autoload rule. The earlier `linuxdrv_usb_compile_test.ko`
remains compile-only and is excluded from every guest stage.

The native fixture is a self-authored, relocated Linux ELF PCI/HCD driver for
QEMU's dedicated PCI test device. It exposes a vendor loopback USB device to
an actual native USB client. Two complete USB provider load/unload rounds each
exercise high- and full-speed devices, coherent bulk/interrupt data, descriptor
and interval arguments, short transfers, overflow/stall errors, stall reset,
timeout cancellation, an in-flight URB during HCD removal/re-add, callback
priority and complete module/device/buffer cleanup. Foreign callbacks sleep
as a lock-context witness. This synthetic device validates the native USB
integration; physical firmware/DMA behavior still needs hardware acceptance.

Controller/native ASan/UBSan and TSan checks pass. The selected native builds
produce the USB provider/test modules and the updated native/kernel audit
outputs. All 24 native Bazel tests pass from valid action-cache results; the
new runtime test executed in the preceding build. The component index is
unchanged. Selected identities are:

| Artifact | SHA-256 |
| --- | --- |
| `linuxdrv_usb.ko` | `33f81212eddac5231d519a42b6951faab697b0ad8f8d5c6c8e584bcd60662c86` |
| `linuxdrv_usb_test.ko` | `333da0277e64abab6f8558e59d2f54c60246135e89aa38ce65e526f7eb0ed6f4` |
| `linuxdrv_t2_audit.ko` | `4f2d0262b86fb20d91eaa271075ada4ea183a0755ff4866dff1302f63dbe839a` |
| `linuxdrv_module_audit` | `6219f1f9b519c4eb59ff5d01204fce279e24dfffd467d967053564d9496e6a3d` |

The full regression guest passes the four native USB client suites and two
provider reloads, plus all prior PCI WC/PTE/backed-BAR, DMA, INTx/MSI/mask replay,
device/link/class, ordered ACPI, PCM/jack, raw-clock, parameter/complete-provider
reload and ZFS checks. It exits zero without panic, lock/sleep warnings or the
initial fixture's empty-port errors. Matching kernel SHA-256 remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`;
the pristine image is
`5f51924dcb473daaf5cf21454f899743fb7e057f2be48d76e923a0a39cc6d095`.

A separate guest pairs the new USB provider with retained older Core 4. The
exact missing `linuxdrv_dma_free_attrs_checked` import refuses the module
before registration, with zero Linux initializers and complete cleanup. It
exits zero; pristine image SHA-256 is
`fffc409e76926b999d86dd81f23ebbd94136992e5f33c8732412c19f00442022`.
The initial integration guest passed with empty-port fixture warnings; those
logs and intermediate builds are retained separately. The selected fixture
fixes idempotent port-feature clearing and adds the endpoint-size witnesses.
Controller compile errors and farm admission rejections are retained too.

Five fresh controller and native userspace audits bind the new USB provider,
match all relevant CRCs and refuse initialization. After subtracting the
split stack's 64 actual sibling exports, the missing-kernel union is now
**18**, plus existing placeholders and unqualified profiles. The original
combined binary has 108 qualified CRC matches and eight missing imports; the
split VHCI has 47 matches and 28 missing names before sibling subtraction.
The split DMA binary still has all 33 imports matched. These counts do not
qualify its instruction/placement profile or execute it.

The matching-kernel rejection guest also loads the new USB provider and
native audit module, reads the original combined binary and the retained
split audio/core/VHCI files separately, verifies each exact digest and reaches
missing-import rejection rather than a placement failure. All four checks
pass with zero initializers and complete provider unload. Its pristine image
SHA-256 is
`cdc7dd8e09ad5875cf60291bfea49c6a1d60f38454d96120ff9541d50f3e73d2`.
The first audit guest stopped after its original-binary check: the old 1 MiB
reader limit rejected the larger split audio file with EFTYPE. The bounded
limit is now 32 MiB, matching the userspace auditor; the failed guest and the
successful fresh rerun are retained. The fully bound DMA input remains a
separate userspace audit rather than a missing-import kernel test.

The selected native profile covers virtual USB2 control, bulk and interrupt
transfers. USB3, isochronous transfers, segmented/manual-status control and
hardware-HCD interrupts remain unsupported. Native controller suspend returns
EOPNOTSUPP pending power integration; arbitrary newbus detach cannot bypass
owned HCD withdrawal. Physical port behavior, real T2 routing and playback,
camera frames/application, input, sleep/recovery and performance remain open.
The remaining CPU/PV, user mappings, diagnostics and other imports, parameter
sysfs/types/policy and full stack initialization are still required.

This is 1.7 monorepo work. Archived siblings, 1.6.x release branches and the
upstream Omarchy mirror have no applicable change. The feature and camera PRs
remain unmerged pending a working application.

## Linux failure and device diagnostics (2026-12-27)

Core now binds the measured `BUG_func`, `__fortify_panic`, `dump_stack`,
`__warn_printk` and `_dev_err` / `_dev_warn` / `_dev_notice` / `_dev_info`
entry points. All eight signatures are checked against the retained Linux
6.12.6 T2 headers and their published CRCs. These are independent native
implementations; no Linux implementation is embedded in the provider.

BUG and fortify failures terminate through native `panic`. Fortify takes the
measured numeric reason and two `size_t` arguments, rather than an older
function-name-pointer prototype. Stack dumps use native KDB. Device records
use the caller-held device's measured initial or kobject name, a bounded
severity prefix and the existing numeric/string formatter. Names are string
arguments and cannot become format strings. Null and unnamed devices are
explicit; unsupported message formats remain diagnosed and refused. Dynamic
debug control, arbitrary Linux printf extensions and inline BUG instruction
metadata are not qualified by these helpers.

Controller ASAN/UBSAN checks pass, including parallel formatting, literal `%`
in device names, name precedence, unsupported `%n` refusal, and forked BUG /
fortify calls that must die by SIGABRT. The fortify test checks values above
32 bits. The native FreeBSD ASAN/UBSAN run passes the same tests. The native
Bazel build produces 27 module/user outputs, plus the userspace auditor;
24 compatibility tests pass, with ten executed and fourteen valid cached
results. The generated source index is unchanged. The compile-only USB object
is retained for build evidence and excluded from every guest stage.

A self-authored Linux-target ELF imports all eight entry points with the
pinned CRCs. In the full matching-kernel guest it calls the harmless
functions with IRQs masked, emits native device diagnostics and a KDB
backtrace, then completes the existing utility checks. The full guest passes
all four native USB suites, two USB provider reload cycles, native audio and
all previous regression checks, including final Core/Loader unload/reload;
it exits zero without unexpected panic or lock/sleep warnings. Separate
fresh guests select BUG and fortify paths in the same ELF. Both reach their
exact expected native panic and exit zero through reboot with QEMU's
`-no-reboot`. Fortify reports reason 255, available 4294967297 and requested
8589934595. The existing negative-mode guard refuses these test modes on a
physical machine.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_core.ko` | `69e587d0f6ca01b65bce6fab89d34f250298778a4b7a86f6d3955914fd66cfd2` |
| `linuxdrv_native_test.ko` | `dab57147ecd2b74cde2df28fdd2675c430afa250cce44e504d24f528da297698` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest images are:

| Guest | SHA-256 |
| --- | --- |
| Full regression | `79074512fe09c4e06733dc1a8d2ed6184945f52d2967414b2b5a8d14ea3e5e48` |
| Expected BUG panic | `4f21ce80b0eaed0f069c4b187c7945c429d956d36e0e76e86cc1fc180ee81bd1` |
| Expected fortify panic | `28806773abea7d8739728bb0bdccb74a936c7e6e39dc0c4ce3fb1727cb943aa5` |
| Four real T2 kernel audits | `1d5199d9413afc0de3e99116cae895e40fafde7288e5ea4b7ade8ecaf1b016a9` |

Five fresh controller and native userspace audits have zero CRC errors.
The split stack now has **14 missing kernel imports**, after subtracting
its 64 measured actual sibling exports. The union including the older
combined driver is **16**: that binary additionally imports
`__dynamic_dev_dbg` and `ktime_get_with_offset`. Earlier counts of eighteen
referred to the split stack. The older combined binary now has 115 matched
CRCs, four missing imports, one placeholder and six unqualified core imports;
split audio has 80/33/1/5, core 73/33/1/1, DMA 33/0/0/0 and VHCI 48/27/0/1
(matches/missing/placeholders/unqualified, before sibling subtraction).
A fresh native kernel guest audits the four retained original/audio/core/VHCI
files, verifies their digests, reaches missing-import rejection with zero
initializers and unloads the complete provider cohort. The fully bound DMA
module still needs its instruction/placement profile qualified separately.

The initial build command omitted the worker's established native sysroot
settings for the newly selected host auditor target. Analysis failed on the
unavailable `file/src/magic.h.in` input before compilation. The failed run is
retained; the corrected command, subsequent native build and all four fresh
guests pass. Fresh lifecycle validation still reports the existing BOOT-001
prerequisite syntax issue, stale release lock and missing receipt gates;
documentation lifecycle checks retain the same five existing failures.
No passing lifecycle receipt is synthesized.

Remaining interfaces, CPU/PV and execution profiles, user mappings, the
`dev_driver_string` / `dma_mmap_attrs` placeholders, full T2 initialization,
physical playback/routing/jack, camera frames/application, input, power and
performance acceptance remain open. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. Feature and camera PRs remain unmerged pending a working application.

## Rate limiting, dynamic diagnostics and PCI names (2026-12-27)

Core now binds `___ratelimit`, `__dynamic_pr_debug`, `__dynamic_dev_dbg` and
`dev_driver_string` with the pinned Linux 6.12.6 CRCs. The retained headers
verify their signatures and the state/device offsets. Compiler-emitted
initializers independently measure the 56-byte dynamic-debug descriptor,
flags at byte 35 and the low eighteen line-number bits starting at byte 32.
Native code accesses measured byte images and does not cast them to LinuxKPI
structures.

The 32-byte rate-limit state retains its own raw lock and counters. A new
IRQ-save try-lock drops on contention and restores the original IRQ/critical
state. The helper enforces burst/window limits, preserves missed counts with
MSG_ON_RELEASE and reports and resets counts on window renewal otherwise, following
the [Linux 6.12 interface behavior](https://github.com/torvalds/linux/blob/v6.12/lib/ratelimit.c).
Native reporting occurs after releasing the state lock. Missed counts saturate
at the signed maximum rather than overflowing. Disabled intervals bypass the
lock; zero burst suppresses calls. The implementation is independent native
code over the measured ABI, not an imported Linux implementation.

Dynamic diagnostics format bounded module, function, source, line and thread
metadata according to descriptor flags. The message still uses the existing
numeric/string profile and refuses unsupported formats. Metadata and names
containing `%` remain literal. PRINT controls the foreign call site; an
already-entered helper does not suppress the call merely because PRINT is
clear. Native prefixes are explicit diagnostic records; Linux dynamic-debug
control files, static-key activation and arbitrary format extensions remain
outside the selected profile.

`dev_driver_string` reads the held device's driver, bus or class name in that
order. PCI byte images now carry stable BDF device names, a name-only PCI bus
type image and the real embedded driver-name binding before probe. The bus
image does not provide Linux bus callbacks. Names remain borrowed from the
caller-held device/driver lifetime. The relocated PCI fixture checks that an
actual native PCI probe sees its own foreign driver-name pointer.

Controller ASAN/UBSAN logging and PCI/ALSA models pass. Tests cover concurrent
rate limiting, disabled/contended paths, window renewal and release accounting,
zero burst, counter saturation, device-name precedence, metadata bitfields,
literal names and unsupported `%n` refusal. Native FreeBSD ASAN/UBSAN and TSAN
pass, including four concurrent producers. Kernel cross compilation of the
logging, sync and PCI sources passes. An initial host PCI compile exposed a
missing stdio declaration, which was fixed; strict cross checks also retained
existing `libkern.h` sign warnings, then passed with that header warning
suppressed after the warning-enabling flags. Native compilation passes.

The native build emits 27 module/user outputs plus the userspace auditor;
24 compatibility tests pass (ten executed, fourteen valid cached results).
The source index is unchanged. The Linux ELF utility fixture executes the
rate-limit, descriptor and name interfaces with IRQs masked and verifies
preservation. The full matching-kernel guest passes its exact metadata/warning
witnesses, native PCI binding check, all four USB suites, native audio and the
previous full regression, including final Core/Loader unload/reload. It exits
zero without unexpected panic or lock/sleep warnings. Separate current-cohort
BUG and fortify guests reach their exact expected panic and exit zero. The
current four-real-T2-binary kernel audit guest also passes with zero Linux
initializers and complete provider unload.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_core.ko` | `01e3ad8027ba09dbd4f666a1c3ae7491055576f2a08ce64d0ee36049ba47db3b` |
| `linuxdrv_pci.ko` | `fd147895a08d3273d0ca575a59c88ec8d63d4842014ce3138ecb4553a7f149f6` |
| `linuxdrv_native_test.ko` | `1283007e783b005a43b0b85a8ccaad4831b64bb723679d7c5708270ec43fd09a` |
| `linuxdrv_pci_test.ko` | `7123c76bbe47547c73cfd7cbea690e60d23f9a5b74b9ef749f6a19230cf5494a` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest images are:

| Guest | SHA-256 |
| --- | --- |
| Full regression | `3c7e3923a61dd71bcd7549532b1d677734ff82db0e4b847d0df274b6ff3c6bc7` |
| Expected BUG panic | `5dd0d2ab998148ea6fc4dabe059cc64759d62fe6514bf5b481e7e7efce6395d7` |
| Expected fortify panic | `d5933545bb5ae0548bb6a4e397c0ea727b77a185ef12b4a5d07ac308abe87eef` |
| Four real T2 kernel audits | `9291b7241791696cc450bde14b2373ebdfb42d3b9b6ac0cfcbb25d1713a60d23` |

Five fresh controller and native userspace audits have zero CRC errors. The
split stack has **12 missing kernel imports**, excluding its 64 unchanged,
measured sibling exports. Including the older combined driver gives **13**;
its additional import is `ktime_get_with_offset`. Counts before sibling
subtraction are original 118/2/0/6, split audio 82/31/1/5, core 75/32/0/1,
DMA 33/0/0/0 and VHCI 50/25/0/1 (matched/missing/placeholders/unqualified).
`dma_mmap_attrs` remains the audio placeholder. Linux boot time includes
suspend duration; the remaining clock import has not been approximated with
native uptime. CPU/PV, user-copy/mapping and file interfaces, execution and
placement profiles, full initialization and physical acceptance remain open.

The existing lifecycle prerequisite/lock/receipt and five documentation
failures remain recorded separately. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. Manual targets stay manual, and the feature/camera PRs remain unmerged
pending a working hardware application.

## Hardened user copies to native processes (2026-12-27)

Core now binds `__check_object_size` and `_copy_to_user` using the pinned
Linux 6.12.6 signatures and CRCs. Admission covers retained heap/virtual/page
allocations, coherent DMA, live DMA-pool slots, module RO/RW regions and the
current kernel stack. It rejects executable text, freed objects, wrapped or
crossing spans and writes to read-only module data. The caller must retain
object ownership throughout the operation. A failed object-size check panics;
it never silently authorizes an arbitrary kernel address.

On native amd64, process copying pins every writable destination page before
writing any bytes, including native fault and copy-on-write handling. A fault,
read-only page or invalid target returns the entire residual and changes no
user bytes. This avoids inventing partial progress from an errno-only native
copy interface. The bounded profile allows at most 64 MiB and refuses IRQ,
critical, no-fault and kernel-process contexts. Host models and other native
architectures do not authorize process copying. A strong Core import of the
new Loader data-span query rejects older Loader 3 binaries before Core init.

Controller ASAN/UBSAN checks pass for object admission and DMA/pool boundaries;
the pinned-header assertions and kernel cross builds pass. Native FreeBSD
ASAN/UBSAN and TSAN pass. The native build produces 29 module/user outputs
plus the userspace auditor, with the compile-only USB object retained but
excluded from all stages. Twenty-five native compatibility tests pass
(22 executed and three valid cached results in the initial build). The small
architecture-guard follow-up rebuilds Core and the auditor; all 25 tests remain
valid cached passes. The source index is unchanged.

A manual test KLD loads a self-authored Linux ELF and exposes a root-only test
cdev; it requires an explicit test flag and is not packaged or autoloaded.
Its native process client checks four concurrent producers, unaligned
cross-page copies from ELF heap/RO/RW/stack, untouched guard bytes, invalid
and wrapped pointers, zero length, read-only/missing-page all-or-none refusal,
a child copy-on-write fault without a preceding user write, IRQ-masked refusal
and open-file unload refusal. Callback leases, cdev drain and foreign-owner
cleanup are verified before unloading Core and Loader.

All six current-cohort matching-kernel guests pass: the full regression and
process client; three isolated exact-panic cases for heap overread, RO write
and executable-text read; old-Loader import refusal with zero initializers;
and four actual T2 kernel ELF audits without initialization. The full guest
also passes the prior PCI/IRQ/ACPI/USB/PCM/jack/clock/ZFS regressions and final
Core/Loader unload/reload, without unexpected panic or lock/sleep warnings.
An earlier recovery-shell run independently passed the Source 1 process test;
it is retained as limited evidence, not a full-regression result.

Two initial image factories failed while replacing a read-only staged Core
binary. Fresh stages select the current Core directly and pass. The first
old-Loader harness stopped at its expected load error; a fresh pristine guest
with the corrected expected-error handling completes cleanup and passes.
An interim harness also mistook the `debugger_on_panic` setting for a panic;
line-anchored checks retain the actual successful process result. Failed
stages, logs and runs remain in private evidence.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `461249372ab7b3f9ade531dae843dc26544c51809169931cf3bef34c9f287d9f` |
| `linuxdrv_core.ko` | `42d4ccd96d73426dbf31ca98f655142184f965c9347503b078207ba04648db58` |
| `linuxdrv_usercopy_test.ko` | `2330b561805be86639ecd46c0b841349fb0b88f96c92399b8411de94cf1c3ae4` |
| `linuxdrv_usercopy_user` | `21c5aa9ee84aeff9f976798dbe97d4c9b68767ea54808178a88d26a2af5ec6b6` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest image identities are:

| Guest | SHA-256 |
| --- | --- |
| Full regression/process copies | `5dc879780573ff3641e0097373b099ba8cd956c2fa6e999c99e0152bd20ae00b` |
| Expected heap-overread panic | `537c5620f7033cc6b8d3c6591eb1d8c7be48e5f20bc43d9022ddc4a0724db3cb` |
| Expected RO-write panic | `984e8d119932ab05e85d29f7c1ab886bcfe535229979d9e7a8675b94039a5059` |
| Expected text-read panic | `6d3fa56629525545fe84d7542aafbd4d967b8d50f1fa909ded55ed9ee17ef987` |
| Old Loader refusal | `f6c90f8d6d3a5d03ed3d3ff41f1b4b5bf52a82999106acf935f01e567e9a7626` |
| Four real T2 kernel audits | `f6a956d938c04ac1a8b250802ff0b4aea69a707eb8bb7b8f7640481a9ec1ddbc` |

Five new controller/native userspace audits have zero CRC errors. After
subtracting the same 64 measured sibling exports, **ten kernel imports remain
in the split stack**, or **eleven including the older combined driver**.
Before sibling subtraction, matched/missing/placeholder/unqualified counts
are original 118/2/0/6, audio 84/29/1/5, core 75/32/0/1, DMA 33/0/0/0 and
VHCI 50/25/0/1. The audio `dma_mmap_attrs` placeholder, Linux file/mapping and
CPU/PV interfaces, remaining execution profiles and full initialization stay
open. No physical takeover, speaker/headphone listening, camera application,
input, suspend/resume or performance acceptance is claimed.

Fresh lifecycle checks retain the existing BOOT-001 prerequisite syntax,
stale release lock and receipt failures; no passing receipt is synthesized.
This is 1.7 monorepo work; archived siblings, 1.6.x branches and the upstream
Omarchy mirror have no applicable change. Manual targets remain manual;
feature and camera PRs remain unmerged pending a working hardware application.

## Common memory, formatting and monotonic-time helpers (2026-12-27)

Core now CRC-binds `memcpy`, `memset`, `strcmp`, `strncpy`, `snprintf` and
`ktime_get` to the pinned Linux 6.12.6 ABI. Header assertions verify signatures;
the symbol versions come from the retained header package's `Module.symvers`.
The memory/string helpers use native implementations with the matching scalar
calling convention. `ktime_get` uses native adjusted monotonic `nanouptime`
and now enforces its GPL-only export. The self-authored utility ELF advertises
Dual BSD/GPL compatibility for this import. The host clock remains a test model,
not evidence of native timekeeping.

`snprintf` now shares the explicitly bounded numeric/string format profile
rather than forwarding arbitrary Linux extensions to the native formatter.
It preserves the would-write return length when truncated, permits NULL with
zero capacity, terminates a nonempty destination and permits embedded NUL
characters. Unsupported pointer/dynamic-width/other formats return `-EINVAL`
before consuming arguments and emit a diagnostic. The selected real T2
formats (`VHC1-%i-%02x` and `AppleT2x%d`) are exercised. This does not broaden
Linux pointer-format or dynamic-debug activation support.

Controller and native FreeBSD ASAN/UBSAN pass guarded zero-length/boundary
accesses, return pointers, `strncpy` padding/truncation, unsigned-byte comparison
and the formatting cases. Four concurrent formatting producers pass native
TSAN. Kernel cross compilation and all pinned-header assertions pass. The
native build emits 30 module/user/auditor outputs, including the retained-only
compile USB object. All 25 compatibility tests pass (eleven executed, fourteen
valid cached results); the source index is unchanged.

The fresh full regression guest executes all six helpers through the relocated
Linux ELF while IRQs are masked, checks unchanged IRQ state and passes the
exact helper witness. It also passes all prior PCI/IRQ/ACPI/USB/PCM/jack/clock,
real-process user-copy and ZFS regressions, including final Core/Loader cleanup,
and exits zero without unexpected panic or lock/sleep warnings. The second
fresh guest passes four actual T2 kernel ELF audits with zero Linux initializers
and complete provider unload.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `09387bef0aac31bd8ee7e774416e6ab38098412d09a6d58b59e1006103655ab0` |
| `linuxdrv_core.ko` | `539e678c0791f361ca162b5248a4887a302617cd61b762299c4d5637ab0b26fe` |
| `linuxdrv_native_test.ko` | `e2c1626ac958a5d462382608ac283a2402e246aa21c358df25c7dfc94671e177` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
The full pristine image is
`151950c2a6bb23f2bbf1b67818ef3c2a4d17543dda33f2e94a543a46ca660f11`;
the four-real-binary audit image is
`f9ed1e6b929274b6fed276786649eb0b07380d112d6ab105286bb947e5cd6175`.

Five new controller and native userspace audits have zero CRC errors. Before
subtracting the same 64 sibling exports, matched/missing/placeholder/unqualified
counts are original 124/2/0/0, audio 89/29/1/0, core 75/32/0/1, DMA 33/0/0/0
and VHCI 51/25/0/0. The split stack still has ten missing kernel imports;
including the older combined driver gives eleven. `usleep_range_state` is the
remaining unqualified common helper in the split core, and `dma_mmap_attrs`
remains the audio placeholder. Native read-only debugfs publication, file and
user mappings, CPU/PV/execution profiles, full initialization and all physical
acceptance stay open. In particular, the current audio source treats debugfs
creation failure as fatal; an unavailable-debugfs return alone cannot qualify
a working audio initializer.

Fresh lifecycle validation retains the BOOT-001 prerequisite syntax,
stale lock and receipt failures; documentation checks retain the same five
existing failures. This is 1.7 monorepo work; archived siblings, 1.6.x branches
and the upstream Omarchy mirror have no applicable change. Manual targets stay
manual, and feature/camera PRs remain unmerged pending a working hardware app.

## Uninterruptible T2 sleep windows (2026-12-27)

Core now CRC-binds `usleep_range_state` to the pinned Linux 6.12.6 signature
and `TASK_UNINTERRUPTIBLE=2` request used by T2 core's `usleep_range(5000,10000)`.
The selected profile requires state 2, an ordered minimum/maximum and at most
60 seconds. Other task states need their own signal and load-accounting
contract. Unsupported requests fail-stop; native cold, critical, interrupt and
IRQ-disabled contexts panic rather than silently skipping a required sleep.

Native code rounds the minimum up to an absolute adjusted-monotonic SBT
deadline, rounds the maximum-minus-minimum timer slack down and retries if
woken before that deadline. The maximum controls timer coalescing; it does not
guarantee an upper bound on scheduler latency. A zero minimum is admitted.
The host clock remains simulated and is not evidence of an actual sleep.

Pinned-header assertions, kernel/ELF cross checks and controller/native
ASAN/UBSAN pass. Four new forked tests require SIGABRT for an unsupported task
state, inverted range, excessive maximum and `ULONG_MAX` request. Native TSAN
formatting and five fresh real-binary audits pass. The native build produces
30 module/user/auditor outputs, with the compile-only USB object retained but
not staged. All 25 compatibility tests pass (five executed, twenty valid
cached results); the source index is unchanged.

The self-authored utility ELF exports a separately leased callback after its
IRQ-masked initializer. The fresh full guest invokes it in sleepable context,
checks at least 5 ms of actual adjusted monotonic elapsed time and checks the
zero-range request. All prior PCI/IRQ/ACPI/USB/PCM/jack/clock/process-user-copy
and ZFS regressions and final Core/Loader cleanup also pass, with no unexpected
panic or lock/sleep warning. A separate VM-only IRQ-masked request reaches the
exact expected sleep-profile panic and never returns to its success marker.
The third fresh guest passes four actual T2 kernel ELF audits without running
Linux initializers, followed by complete provider unload.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `80298af7ca7507ee8c380e76ea1792809bba68e5eeeb098fb2a4db15f2b903c3` |
| `linuxdrv_core.ko` | `2be7e7a2e2630a98e8f18c05eb951019f5f0ffb87d1db32b9927ab21398bf78a` |
| `linuxdrv_native_test.ko` | `9c0a42c49cfba9e12f08dafbc1e08ce4b5cf8894006347b5abc4c92549037e5e` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest images are full regression
`2e9b5d956311e35be72fb669e17c018c6c7d4d33e4ac7a11dbd2c5a9caaadb93`,
expected atomic panic
`69006cf1cea6d2ada89ccf0def2fe8c668dc2bd0a1da128d66be4f90874c8845`
and four real T2 kernel audits
`50acce9de0417bb082379b0a29b789092ac3b5ba16cb18b2ab83b5ed3bdcddef`.

All five new controller/native userspace audits now have zero CRC errors and
zero unqualified common Core imports. Before subtracting the same 64 sibling
exports, matched/missing/placeholder counts are original 124/2/0, audio
89/29/1, core 76/32/0, DMA 33/0/0 and VHCI 51/25/0. Ten missing kernel imports
remain for the split stack, eleven including the older combined driver;
`dma_mmap_attrs` remains the audio placeholder. Real debugfs/file publication,
user mappings, CPU/PV/execution profiles, full initialization and all physical
acceptance remain open.

Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock
and receipt failures and the same five documentation failures. This is 1.7
monorepo work; archived siblings, 1.6.x branches and the upstream Omarchy mirror
have no applicable change. Manual targets stay manual; feature and camera PRs
remain unmerged pending a working hardware application.

## Native read-only debugfs and file helpers (2026-12-27)

A new manual `linuxdrv_debugfs.ko` facet registers the native `ldrvdebugfs`
pseudofs filesystem and CRC-binds `debugfs_create_dir`, `debugfs_create_file`,
`debugfs_remove`, `simple_open` and `default_llseek`. The retained Linux 6.12.6
headers independently verify the 184-byte file, 624-byte inode, 264-byte
operations table, accessed offsets, flags and five signatures; `Module.symvers`
verifies the five CRCs and GPL-only debugfs exports. Native filesystem objects
remain separate from measured Linux byte images. No LinuxKPI structure cast
or invented successful publication is used.

The selected profile admits read-only files using immutable stateless
`simple_open`/`default_llseek` operations and an owned foreign read callback.
Other callbacks, write permissions, cross-owner parents, invalid names and
excessive depth are refused. File helpers admit only provider-owned images
and use the corresponding native inode lock, rather than guessing a Linux
rwsem layout. Models cover relative/end/data/hole seeks, signed overflow,
unsigned-offset flags, unchanged position on error and private-data handling.
General Linux VFS, stateful opens and writable debug files remain outside
this profile.

Native publication creates real pseudofs nodes; the filesystem can be mounted
for access but need not already be mounted when a driver creates entries.
Native user reads retain the foreign callback through transient file-view
cleanup and call the real hardened process-copy implementation. Removal stops
admission, drains readers, withdraws children before parents and revokes idle
open native descriptors. Closed handles survive as owner-held tombstones
through foreign exit. Failed initialization is cleaned without calling exit.
The provider quiesces at priority 120, before USB's 100 and transport teardown;
the loader's supported priority range is respected.

Filesystem teardown refuses mounted or active users before destroying the
pseudofs root. New nonblocking native Loader provider-register/unregister APIs
return EBUSY without mutation when its registry lock is held, avoiding a wait
while holding the VFS registry lock. Strong native imports reject older Loader
3 binaries before filesystem registration. Existing blocking APIs are unchanged.
The first focused native filesystem guest passed before this lock-order
improvement; the final matching cohort is separately qualified below.

Controller ASAN/UBSAN and TSAN pass publication rollback, helper boundaries,
concurrent blocked reads/removal, overlapping parent/child withdrawal and
relocated normal/failed-init owner cleanup. The initial model used an
out-of-range priority and was corrected to 120 before native execution.
Native FreeBSD sanitizer runs pass; kernel cross compilation and pinned-header
assertions pass. The initial native filesystem model executed successfully;
the final full run reports all 26 compatibility tests as valid cached passes.
The native build retains 33 module/user/auditor outputs; the compile-only USB
object remains excluded from staging and packaging. The source index is unchanged.

The fresh full regression guest passes two native filesystem read cycles with
four concurrent producers, unaligned reads, readv, seek, destination fault
refusal without partial writes, open-file revocation, failed initializer cleanup,
filesystem reload and mounted-provider unload refusal. All prior PCI/IRQ/ACPI,
USB/PCM/jack/clock, real process user-copy and ZFS regressions and final
Core/Loader cleanup also pass without unexpected panic or lock/sleep warnings.
Separate guests pass the exact old-Loader missing-feature refusal with zero
initializers and four actual T2 kernel ELF audits with complete provider unload.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `a6f1f906571be7f89fd6dc1f65f7371423daff3566695ffcf48f44cb263b3846` |
| `linuxdrv_debugfs.ko` | `31643751d75fe715b7cea043b29e8d6971e1d0c4247495f9719ec61bd0a106c1` |
| `linuxdrv_debugfs_test.ko` | `691116ab6a7adc3c51fb72571e567e73f9caf0dc61a74b65c6a0de26bc444926` |
| `linuxdrv_debugfs_user` | `12a17d860d6e969c47832cbd9ef0402f408089c7a31725f8d9dae425621a12a6` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
The current pristine full, old-Loader-refusal and four-real-binary-audit images
are respectively:

| Guest | SHA-256 |
| --- | --- |
| Full regression | `c12f4336f5ff4e034e6a226a4bb01594c8058e4ba46239326669733a9380b083` |
| Old Loader refusal | `e41b7ef7a0a03e0982b612f1e7c87a5a2518ab2e7585fa66f14ab2545c741b25` |
| Four real T2 audits | `124575ac2d5a167c9c2b2cb89161ecd31b9e79b9457a2a69e864c8ee71029233` |

Five new controller/native userspace audits have zero CRC errors and zero
unqualified common Core imports. Before subtracting the same 64 sibling
exports, matched/missing/placeholder counts are original 124/2/0, audio
94/24/1, core 76/32/0, DMA 33/0/0 and VHCI 51/25/0. **Five kernel imports
remain in the split stack, six including the older combined driver**:
`boot_cpu_data`, `cachemode2protval`, `pgprot_writecombine`, `pv_ops` and
`vm_iomap_memory`, plus combined-only `ktime_get_with_offset`.
`dma_mmap_attrs` remains the audio placeholder. CPU/PV/execution profiles,
user mappings, full T2 initialization and physical speaker/headphone/jack,
camera/input, power and performance acceptance remain open. This qualifies
interfaces used by the audio initializer, not an actual T2 initializer run.

Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock,
receipt and five documentation failures. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. New targets remain manual without a package/autoload rule; feature
and camera PRs remain unmerged pending a working hardware application.

## Canonical x86 page-cache protection helpers (2026-12-27)

The Core now supplies `cachemode2protval` and GPL-only
`pgprot_writecombine` with the retained 6.12.6 CRCs. The pinned-header check
measures the single-register `pgprot_t` structure ABI, both function signatures,
cache-mode enumeration and protection bits. The second helper preserves all
input bits and ORs in the WC encoding, as specified by the
[Linux v6.12 implementation](https://raw.githubusercontent.com/torvalds/linux/v6.12/arch/x86/mm/pat/memtype.c).

This compatibility profile uses a canonical **virtual Linux 4K PAT encoding**,
independent of the native CPU's PAT slots: WB/WC/UC-/UC/WT/WP map to
0/8/16/24/152/136. The native decoder also handles the two alias slots.
Unnamed cache modes 6 and 7, and out-of-range requests, fail-stop. This does
not program a PAT MSR or authorize a user mapping. A mapping consumer must
translate the decoded mode through native VM interfaces and validate the
resource owner, bounds, permissions and cache aliases. Huge-page protection
interpretation and other PAT profiles are outside this helper profile.

Controller ASAN/UBSAN and the FreeBSD kernel cross-compile pass. The native
build produces 33 artifacts, including the retained compile-only USB object;
27 compatibility tests pass (six execute, 21 reuse valid cached results).
Native ASAN/UBSAN/TSAN models and all five actual T2 userspace audits pass.
The full regression guest calls both helpers from an actual Linux-target ELF
with IRQs masked, tests all six encodings and all eight cache-bit combinations,
preserves high/low permission bits, and verifies the foreign structure
argument/return convention. The rest of the PCI/IRQ/ACPI, USB/PCM/jack/clock,
real-process user-copy and debugfs regressions pass with final provider and
Loader cleanup and no unexpected panic or lock/sleep warnings. A separate
VM-only negative stops at the exact invalid-mode panic. Four real T2 kernel
ELF audits also pass without running their initializers.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_core.ko` | `e68754ceed33c221abff89a302dadc1d7bd34fc2b97669902afaa952d9bbdcd2` |
| `linuxdrv_native_test.ko` | `4e72bc1d19ea5708479abba2a599da0fb95175b8857bb854ed90a8b13b354437` |
| `linuxdrv_module_audit` | `6f78df2115bf5c83d727ddcc71f95763dccdd4ddf52f3eeaded927b5df981e49` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest image identities are:

| Guest | SHA-256 |
| --- | --- |
| full | `cec6e5ab8885669eb7231e9a3bb77e8e6b24903d3649698d15d94e6de1811413` |
| invalid | `5fb8fc9c3b75047291a63a666ef71d4c87eb060170be9f53f3fddd07a5bb4a6f` |
| audit | `540c0b2b114091c079570e038df8e82051d9288baa2a68112c814ae647196794` |

All five current audits have zero CRC errors and zero unqualified common
Core imports. Matched/missing/placeholder counts before subtracting the
unchanged 64 sibling exports are original 124/2/0, audio 96/22/1, core
76/32/0, DMA 33/0/0 and VHCI 51/25/0. **Three split-stack kernel imports
remain**: `boot_cpu_data`, `pv_ops` and `vm_iomap_memory`; the older combined
driver additionally needs `ktime_get_with_offset`. The audio
`dma_mmap_attrs` placeholder, CPU/PV/execution profiles, native user mappings,
full T2 initialization, physical speaker/headphone/jack and camera/input,
power and performance acceptance remain open. These arithmetic helpers do
not qualify the mmap path or a real T2 initializer.

The private evidence retains the full 40,877-input native build manifest,
33 new outputs and all 339 preceding cohort files, 32 selected outputs,
three new pristine images and 31 inherited image identities. The frozen
55,078-input kernel manifest and historical image identities inherit their
pinned prior evidence; the current source, artifact cohorts, new images and
three kernel outputs are checked anew. No current hardware deployment or
main merge is claimed.

Literate AI remains at the reviewed 1.6.0 developer-wheel installation.
Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock,
receipt and five documentation failures. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. New testing remains manual without an autoload or packaging change;
the feature and camera PRs remain unmerged pending a working application.

## Native paravirtual IRQ callbacks (2026-12-27)

The Core supplies the pinned `pv_ops` data symbol, with its exact CRC,
664-byte image and measured IRQ function-pointer offsets 240/248/256.
This is an IRQ save/disable/conditional-restore profile: the other 80 CPU,
MMU, halt and lock operations fail-stop. It does not virtualize a Linux CPU
or MMU. All references in the five retained T2 binaries were inspected;
only the current transport core and older combined driver use these three
IRQ slots. The pinned-header assertions independently check the template,
callee-save pointer wrapper and offsets.

Assembly thunks preserve the nonstandard Linux integer-register convention;
`save_fl` returns the IRQ flag in RAX. Native disable enters a FreeBSD
critical section to pin the CPU, masks real interrupts and records the
owning thread in CPU-local storage. Repeated disable and nested save/restore
leave the outer owner intact. Enabling a mask owned by this thread clears
ownership and balances the critical section; an already-enabled request is
idempotent. Enabling an unowned native mask, or an unsupported context,
fails-stop. In particular, a foreign callback entered with native IRQs already
masked cannot enable those interrupts. Active masks prevent Core unload.
The portable TLS model does not claim hardware IRQ behavior.

`pv_ops` is registered as data with its full size, never as a callable
symbol. The Loader now rejects explicitly oversized distant data imports
before reading their source rather than truncating them to its 512-byte
mirror slot. Near data retains the full object. A strong native feature
import prevents the new Core from loading with an older Loader that lacks
this guard; all module version numbers remain unchanged.

Controller ASAN/UBSAN models, strict FreeBSD kernel cross-compilation and
pinned-header checks pass. The final native build produces 33 artifacts
and passes 28 compatibility tests (24 execute, four reuse valid cached
results). Native ASAN/UBSAN/TSAN models pass, including eight concurrent
nested/idempotent state sequences and register sentinels on the ELF worker.
The loader test uses an invalid distant address to prove oversized-data
rejection happens before source access; its controller sanitizer run passes.

The full matching-kernel guest calls a separately compiled Linux ELF on
both CPUs. It verifies all integer-register sentinels, real IRQ flags,
CPU-local ownership, critical-section depth, nested and repeated calls,
balanced restoration and the already-masked native outer context. All prior
PCI/IRQ/ACPI, USB/PCM/jack/clock, process-copy, debugfs and ZFS regressions
pass, including final Core/Loader cleanup without unexpected panic or
lock/sleep warnings. Separate guests pass the exact ownership and unknown
operation panics, old-Loader refusal with zero initializers, and four real
T2 kernel ELF audits without running their initializers.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `cac8198387b50a69e7a29d9afb603f7a6afd37830b51159cbce27e443fd8736d` |
| `linuxdrv_core.ko` | `00caf6b9d1066377c6c406cbe9a230eccbd27d4af181ce414177c079b2bf4fbc` |
| `linuxdrv_native_test.ko` | `110ba853612cbc8bcb1c744d31fb51fabd6827b3bbb131b85698b2a66c232034` |
| `linuxdrv_module_audit` | `a3841c9777f42a4c5a255d2d52a8e6c8a733a6395351f9b19cf56dcaff31026b` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest image identities are:

| Guest | SHA-256 |
| --- | --- |
| full | `49ddc8e172680bee5e9b23d4bc8e38647c49c64dc30652be2082d2b7c28c32b6` |
| ownership | `1145dd9cfc652aa7f33c9da38aa84d4eb11f3bb68deff639f9dde978941dd18e` |
| unsupported | `4f5921f1dffbe75ce0a73913bf8055d2e9aa91cf52f49538f51753f315897ac7` |
| oldloader | `2d6cf98c94563d8baf00c2115615955df1ec1a5877302485394e887d79ec1244` |
| audit | `ac199f430c493d4d80adcbad9534d5318e78b068fe0a93913798ad89000583f7` |

The five current native and controller userspace audits agree with zero CRC
errors and zero unqualified common Core imports. Matched/missing/placeholder
counts before subtracting the unchanged 64 sibling exports are original
125/1/0, audio 96/22/1, core 77/31/0, DMA 33/0/0 and VHCI 51/25/0.
**Two split-stack kernel imports remain:** `boot_cpu_data` and
`vm_iomap_memory`; the older combined driver additionally needs
`ktime_get_with_offset`. The audio `dma_mmap_attrs` placeholder, additional
CPU/PV/execution profiles, native user mappings and full T2 initialization
remain open. Physical speakers/headphones/jack, camera frames/application,
input, power/recovery and performance are unqualified.

Private evidence retains the 40,880-input final native source manifest,
33 new artifacts and all 372 preceding cohort files, 32 selected outputs,
five new pristine images and 34 inherited image identities. The first native
build failed its prototype checks before producing a selected artifact
cohort; its input and failure evidence remain retained. The corrected source
is qualified by the later build and guests. The frozen 55,078-input kernel
manifest and historical image identities inherit their pinned prior evidence;
current source, artifact cohorts, new images and three kernel outputs are
checked anew. The old-Loader negative deliberately uses the preceding Loader
and retained unused helper programs alongside the new Core.

Literate AI remains at the reviewed 1.6.0 developer-wheel installation.
Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock,
receipt and five documentation failures. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. Testing remains manual without new packaging or autoload behavior.
The feature and camera PRs remain unmerged pending a working hardware
application; this checkpoint has not been deployed on the physical Mac.

## Restricted native BSP CPU-family view (2026-12-27)

The current audio binary's only `boot_cpu_data` reference compares the CPU
family with 3. The retained headers place family at byte 1 in a 328-byte,
8-byte-aligned Linux `cpuinfo_x86`. The Core supplies a **restricted two-byte
native BSP model/family prefix**, with the pinned CRC and data-symbol type;
it does not construct or advertise a complete Linux CPU-info structure.
Native values come from FreeBSD's boot-processor CPUID signature, rather
than the CPU running the first caller. Initialization is published once with
atomic ordering. Non-x86 host models do not qualify native CPU facts.

The Loader admits only the measured read comparison for this short view:
`cmpb $3,boot_cpu_data.x86(%rip)` in read-only executable text. Its trailing
immediate makes RIP equal to relocation place plus 5, so the pinned PC32
addend -4 addresses byte 1. Each use is checked, including already-resolved
imports. Address-forming instructions, raw loads, writes, other offsets,
immediates, relocation types and incompatible metadata are refused. Final
code and effective addresses are checked again after relocation to catch
overlapping writes. Other compiler patterns require a newly qualified
profile. This is ABI admission for trusted drivers, not a code sandbox.
A strong feature import rejects older Loaders before Core initialization.

Controller ASAN/UBSAN, strict FreeBSD kernel cross-compilation and pinned
header assertions pass. The native build produces 33 artifacts and passes
29 compatibility tests (25 execute, four reuse valid cached results).
Native ASAN/UBSAN/TSAN models pass. Tests cover CPUID-family decoding,
eight concurrent initialization loops, the accepted comparison, repeated
references, bounds, opcode/type/metadata errors and overlapping relocations.

The matching-kernel full guest independently compares the native prefix
and a separately compiled Linux ELF's classification against the native BSP
CPUID values while IRQs are masked. A second Linux ELF containing an
unsupported raw family load is rejected before initialization. All prior
PCI/IRQ/ACPI, USB/PCM/jack/clock, process-copy, debugfs and ZFS regressions,
PV tests on both CPUs, and final Core/Loader cleanup pass without unexpected
panic or lock/sleep warnings. Separate guests pass exact old-Loader feature
refusal with zero initializers and four actual T2 kernel ELF audits without
initializing those drivers.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `4493b196a99eb31823955278dac58bf1e705b5df37cb0881d57a8306284ef79b` |
| `linuxdrv_core.ko` | `14ea83372267c415fed71b9af08b1913be3b7e4222e20b3da15c23526b2af829` |
| `linuxdrv_native_test.ko` | `3f8aa5643ca7301b50645460d51295e93ec29a630fb3e756d5d166d6e7bb7158` |
| `linuxdrv_module_audit` | `3dab5dc4d30cd1f3a4ffc7e77904565930ac0455681d502506c1411595b6d198` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest image identities are:

| Guest | SHA-256 |
| --- | --- |
| full | `7f75c17043c1a1145e05ba45e0f88eb2165c90e3f6d8ba12189d02c9db20063c` |
| oldloader | `3356aff91a9b262575a468503516c722dc61756bc315a52d5a3547b0b60a360d` |
| audit | `5ca0d675ccd5379af21140854a7745483724a34730b782aeda085af35cb8edf5` |

The five native and controller userspace audits agree with zero CRC errors
and zero unqualified common Core imports. Matched/missing/placeholder counts
before subtracting the unchanged 64 sibling exports are original 125/1/0,
audio 97/21/1, core 77/31/0, DMA 33/0/0 and VHCI 51/25/0.
**`vm_iomap_memory` is the split stack's one remaining missing kernel import.**
The older combined driver additionally needs `ktime_get_with_offset`.
The audio `dma_mmap_attrs` placeholder, native user mappings, other CPU/PV/
execution profiles, full T2 initialization and physical speaker/headphone/
jack, camera/application/input, power/recovery and performance acceptance
remain open. These results qualify the observed family comparison, not
arbitrary Linux CPU-info consumers or a real T2 initializer.

Private evidence retains the final 40,883-input native source manifest,
33 new outputs and all 405 preceding cohort files, 32 selected outputs,
three new pristine images and 39 inherited image identities. The frozen
55,078-input kernel manifest and older image identities inherit pinned prior
evidence; current source, artifact cohorts, new images and three kernel
outputs are checked anew. The old-Loader negative deliberately uses the
preceding Loader and retained unused helper programs with the new Core.
Image/sanitizer submissions used stable keys and farm admission control.

Literate AI remains at the reviewed 1.6.0 developer-wheel installation.
Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock,
receipt and five documentation failures. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. Testing remains manual without a packaging/autoload change. The
feature and camera PRs remain unmerged pending a working hardware
application; no physical deployment is claimed.

## Mapping resource retention prerequisites (2026-12-27)

The Loader now assigns immutable, nonzero, monotonically increasing callback
owner IDs. A held lease can query its identity and compare its owner with a
module; IDs are not reused during the Loader instance's lifetime. This avoids
confusing a retired resource's owner with a later module at a reused address.

Coherent allocations record their foreign caller's owner ID. New native APIs
pin complete page-aligned allocations after checking owner, device, CPU/DMA
address pair, exact size and requested subrange. Pool pages and retired
allocations cannot be newly mapped. A free while pins remain logically retires
the allocation; ordinary span checks stop accepting it, while the backing
allocation and native DMA/device references remain alive until the last pin.
Failed final frees remain recorded for retry, including before backend unload.
These primitives do not create user mappings. Native callers must retain the
foreign code lease and native device mapping hold through the pin's lifetime.

PCI mapping holds prevent detach and power preparation before the foreign
remove callback. Owned memory BAR pins check the registered probe owner,
actual mapped length and existing UC/WC cache mode. I/O ports, cache conflicts
and mismatched ownership/ranges are refused. Kernel unmap is deferred while
BAR pins remain; a same-mode kernel reacquisition cancels that pending unmap.
The final release rechecks the pending state under the BAR transaction gate.
No PCI backend layout or module version changes are required; strong imports
reject older Loader/Core/PCI binaries missing the new APIs.

Controller ASAN/UBSAN models, strict FreeBSD DMA/PCI kernel cross-compiles and
the native build pass. Thirty native compatibility tests pass (28 execute,
two reuse valid cached results). Tests cover owner-ID reuse prevention,
retired allocation spans, pool refusal, eight parallel pins, deferred-free
failure/retry, pre-remove/power refusal, BAR cache conflicts, delayed unmap
and reacquisition. Native ASAN/UBSAN/TSAN models also pass.

The corrected full matching-kernel guest calls the retention observer from a
separately compiled Linux ELF. Both real QEMU PCI test devices and the mock
bus pass owned BAR pin/deferred-unmap/reacquisition and pre-remove/power
refusal. EDU coherent DMA pages remain readable/writable after logical free
until the last pin, then the native allocation is released. All prior
PCI/IRQ/ACPI, USB/PCM/jack/clock, process-copy, debugfs, CPU/PV and ZFS
regressions and final Core/Loader cleanup pass without unexpected panic or
lock/sleep warnings. Separate guests pass the old-Loader missing-owner-API
refusal with zero initializers and four actual noninitializing T2 kernel audits.

The first full guest failed in the new fixture observer: a compiler tail jump
removed the foreign return address used to identify the caller. Disassembly of
the Linux ELFs extracted from both actual native KLDs confirms the original
jump and corrected call with a volatile post-call store. The fixture was
corrected and rebuilt; production runtime and model inputs did not change.
The failed guest, original KLD and pristine image remain retained, and are
not counted as passing evidence. Foreign allocation ownership requires an
identifiable foreign callsite; no synthetic owner fallback is introduced.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `7f9e0c434fbcdb62a9a5f244c7b3ef6299a3c58b37a8c5ea095399a81ed63b7a` |
| `linuxdrv_core.ko` | `929327238d9f703292a279c93264dcf6d57f92af39ef40030d0a4507b596240b` |
| `linuxdrv_pci.ko` | `0adf1dbc0e4e871659504fe1b7538744c95a8ef844a4f4a9a25db8f2885c54c7` |
| `linuxdrv_pci_test.ko` | `1c74a3805cb4574cdb225b859c3e2e9b756d3ab211d1db882864d7e38ffc42c8` |

The matching kernel remains
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
Pristine guest image identities are:

| Guest | SHA-256 |
| --- | --- |
| Corrected full regression | `c3602ce9d754be9b64c5afab9e232aae9fe438c6f9e0cf361b60d4f2ff35212a` |
| Retained failed fixture run | `425d25ef8b3d2aae35f682a274a860af401826afb42e6dae8717f7a80d4dc57f` |
| Old Loader refusal | `ccb820bd9ba8020347c2ed0d4f20632947059eef640057981ff30abad226c0e7` |
| Four actual T2 audits | `3145e3121ca460dfc8ba3b9417a52696e724be41ac9e925a251b0ee07d1e01ab` |

The five native and controller userspace audits still agree with zero CRC
errors and zero unqualified common Core imports. Their matched/missing/
placeholder counts remain original 125/1/0, audio 97/21/1, core 77/31/0,
DMA 33/0/0 and VHCI 51/25/0 before subtracting the unchanged 64 sibling
exports. **`vm_iomap_memory` and the audio `dma_mmap_attrs` placeholder remain
unimplemented.** The older combined driver additionally needs
`ktime_get_with_offset`. The owned VMA facade, real user pager/mappings,
additional CPU/PV/execution profiles, full T2 initialization and physical
speaker/headphone/jack, camera/application/input, power/recovery and
performance acceptance remain open.

A callback lease pins an arena but the Loader may run exit before waiting for
leases. The future VM facet must therefore refuse owner unload in its prepare
hook before exit and before lower-priority device teardown; a lease alone is
not sufficient. No user-mapping or completed mmap qualification is claimed.

Private evidence retains the 40,884-input final source manifest, 34 new outputs
and all 438 preceding cohort files, 32 selected outputs and all 472 cohort
files, four new pristine images and 42 inherited image identities. Selection
uses current provider outputs plus the corrected PCI test. Frozen 55,078-input
kernel and historical image manifests inherit pinned prior evidence; current
source, cohorts, new images and three kernel outputs are checked anew.

Literate AI remains at the reviewed 1.6.0 developer-wheel installation.
Fresh lifecycle checks retain the BOOT-001 prerequisite syntax, stale lock,
receipt and five documentation failures. This is 1.7 monorepo work; archived
siblings, 1.6.x branches and the upstream Omarchy mirror have no applicable
change. No packaging/autoload or physical deployment is added. The feature
and camera PRs remain unmerged pending a working hardware application.

## Owned VMA facade and native process mappings, 2026-12-27

The manual amd64 VM facet now implements CRC-qualified `vm_iomap_memory`
(`acef1927`) and `dma_mmap_attrs` (`14a06e2d`). The Core mmap placeholder is
removed. A private 176-byte VMA image admits one mapping on its invoking thread,
with page-aligned ranges up to 64 MiB and checked initial permissions. The
[component contract](linux-driver-loader-spec.md#owned-pci-and-coherent-dma-user-mappings-2026-12-27)
records the supported boundary.

Coherent mappings retain the exact foreign-owned live allocation and managed
PCI device. Logical free retires the allocation and prevents new mappings;
existing mappings keep its pages until the final release. BAR mappings require
the probe owner's identity, a reserved mapped memory BAR, valid bounds and
matching UC/WC attributes. Native pmap translation uses CPU addresses, never
DMA handles as physical addresses. Arbitrary physical spans, I/O ports,
unsupported attributes, invalid/cross-thread VMA images and duplicate helpers
are refused. Cross-module BAR owners still require a separately qualified
profile; this is not an ALSA mmap frontend or a full Linux MM implementation.

A priority-127 prepare hook refuses owner unload **before foreign exit** while
requests or mappings remain. The owner must directly import the VM provider.
Tombstones cover admission racing the first request and remain through exit
cleanup. A code lease by itself cannot prevent the Loader from calling exit.
Core's resident device-pager dispatcher counts through the facet's final
release callback. Its destructor tail-transfers the final locked count release
into resident kernel unlock code, leaving no Core continuation after zero
becomes visible. Clang enforces the tail call; disassembly of the actual
retained native Core KLD confirms the entry adapter and final unlock jump.

Pinned-header layout/signature/flag assertions, strict kernel cross-compiles,
controller ASAN/UBSAN and native ASAN/UBSAN/TSAN models pass. The native build
produces 36 initial outputs; 31 compatibility tests pass (29 execute, two reuse
valid cached results). Three follow-up outputs add the dispatcher-order test
and revised audits, one rebuild qualifies the final Core tail transfer, and
one rebuild corrects the native fixture. No kernel rebuild is needed; these
modules use the retained matching `601b290d...` kernel.

The corrected full guest passes two actual process mapping cycles against a
self-authored Linux ELF using QEMU pci-testdev's real native coherent DMA and
memory-backed WC BAR. User/kernel aliases agree; initial executable, out-of-
range, malformed and unsupported-attribute requests fail. Mappings survive
close and fork. Coherent pages remain writable after logical free while new
maps are refused. Driver unload remains busy before foreign exit until the
last child unmaps. Owner/session/mapping/pager counts return to zero, the VM
provider reloads, and final Core/Loader unload succeeds. A separate native
pager test drops the facet's last resource inside its release callback and
verifies quiesce/unregister remain refused until that callback returns.
All preceding PCI/IRQ/ACPI, USB/PCM/jack/clock, CPU/PV, process-copy, debugfs and
ZFS regressions pass without unexpected panic or lock/sleep warnings. Separate
guests pass the old-Loader guard and four actual noninitializing T2 audits.

Two failures are retained separately. The first Core tail-transfer build fails
Native `-Wcast-qual`; the corrected pointer conversion passes the native build.
The first full guest fails because the test ELF's global functions lack Linux
`__ksymtab` exports. Its failed-load cleanup also destroys a mutex before
FreeBSD invokes the unload handler, causing a test panic. The corrected fixture
publishes both exports and tracks mutex initialization through failed load.
Extraction of the Linux ELFs from both actual native KLDs confirms zero versus
two export entries. Production VM/PCI/DMA implementation inputs did not change
for that fixture correction. The first guest and image are not passing evidence.

| Selected artifact | SHA-256 |
| --- | --- |
| `linuxdrv_loader.ko` | `3cf0361e1015cabcd91e570de3891b0006e36d2a855aa5381511f812b6de211b` |
| `linuxdrv_core.ko` | `2783e968d621ceadc807225213855043eb344f3d55535e2465f107643d5c25eb` |
| `linuxdrv_pci.ko` | `28c4fd4e46168805631c6390235c11bea0ce46eb77df9c4cafb8de427c023f3e` |
| `linuxdrv_vm.ko` | `c83b29e3e45271fa1dc6b76b4e831d61fa957e6a8d5a6817d934d35f830258ac` |
| `linuxdrv_vm_pager_test.ko` | `89bffcf5484e3c23e5cdc3daf2d0f3e7765e00f91e08062d0ebad9790add0db9` |
| `linuxdrv_vm_test.ko` | `85c6f8a6117f5bf036bd419f809bc66754bf493081e5c427a0a3e8619f714518` |
| `linuxdrv_vm_user` | `657f81b3f94132cddb87488714d504a44932dab3cd9fdacb7f67b43384c79bad` |

Pristine image identities are:

| Guest | SHA-256 |
| --- | --- |
| Corrected full regression | `523c0d6493422550905e0f533a9157f94c857252ae7025f8f01c57e12cc3b5e9` |
| Retained failed fixture run | `f18677af0d0ef7244a830598cf9e4814c0bc213b045683aa668a0f2b0b497991` |
| Old Loader refusal | `1aba87565c325987688cd0325406074394321fb5cd2fa00f1eed90b1b75d46b1` |
| Four actual T2 audits | `37439973c059bcee1ad75e55a47ad581e490ee1cfe639a5ff0a96e4216500852` |

The five native/controller userspace audits agree with zero CRC errors,
placeholders or unqualified common Core imports. Matched/missing counts are
original 125/1, audio 99/20, core 77/31, DMA 33/0 and VHCI 51/25. Subtracting
the unchanged 64 sibling exports leaves **zero missing kernel imports in the
split stack**. The older combined driver still requires
`ktime_get_with_offset`. Import closure does not qualify actual instruction,
CPU/PV, callback or firmware profiles, full T2 initialization, ALSA mmap
integration or cross-module BAR ownership. Initial executable requests are
refused; subsequent native `mprotect` and private/shared mapping policy remain
native. No permanent NX guarantee is claimed.

Private evidence retains the final 40,898-input source manifest, 41 new cohort
files and all 472 preceding files: 36 selected artifacts and 513 total files.
Four new pristine images include the failed fixture run; 46 prior image
identities and the frozen 55,078-input kernel manifest are inherited from
pinned evidence. Current source, all cohort files, staged artifacts, new images
and three frozen kernel outputs are checked anew.

The Literate AI 1.6.0 developer-wheel installation remains scoped as previously
recorded; stable publication is not verified. Existing lifecycle/lock/receipt
and documentation failures remain open. This is 1.7 monorepo work; archived
siblings, 1.6.x and the upstream Omarchy mirror have no applicable change.
No packaging/autoload or physical deployment is added. Full Linux T2
initialization, real speaker/headphone/jack and camera/application/input,
power/recovery and performance acceptance remain open. Both feature PRs stay
unmerged pending a working hardware application.

## Real split-cohort execution harness, no-device qualification

The manual `linuxdrv_t2_stack_test` target reads the four retained split
Linux modules and separately hash-pinned instruction profiles from external
files. No Linux driver bytes are embedded. DMA/core/audio/VHCI have
12/10/45/51 canary accesses. `native_t2_stack_profile.py` regenerates all four
retained capsules independently using the existing instruction decoder;
all four hashes match.

A dedicated transient guest on an established physical Intel KVM host passes
both modes with the matching kernel. All four modules relocate with 64 exports,
118 canary translations, dependency busy refusals and four native IBRS leases.
The first mode calls no initializer. The second executes the actual DMA, core
and audio initializers successfully. Before executing VHCI, the harness calls
the real core device getter and verifies `ERR_PTR(-EPROBE_DEFER)`: there is no
Apple T2 device in this guest. VHCI then returns the matching `-517` deferral.
Both modes reverse unload and restore memory, DMA, device, namespace and lease
counts; the guest then unloads every compatibility provider and powers off.
This qualifies no-device execution and cleanup, not hardware probing or four
successful physical initializers.

The first physical-KVM run required four successful initializers and therefore
failed on that expected VHCI deferral. It is retained separately. The corrected
harness accepts only this exact deferral, after checking the actual core getter,
module state and absence of an Apple or managed PCI device. Other errors fail.
The corrected pristine image is
`b4e37cea82941934dacf04d7d6d932b39bd92c79cb159f893cf4e22cdddcb14f`;
its untouched backing image has the same hash after the guest exits.

A separate actual TCG guest passes the mitigation rejection case: DMA is
refused before any initializer, with zero retained modules, leases or owners
and complete provider unload. The Intel mitigation requirement stays enabled.

The earlier nested-bhyve attempt on the shared virtualized build worker has no
qualifying guest result. Hypervisor inspection found that worker paused with a
QEMU internal error requiring reset; only that VM was reset, restoring access.
Its old job is failed with exit status unknown, and its preboot hash log is
empty with no guest serial or VMM initialization logs. The cause is unproven.
The old runner is disabled; no nested VMM startup is repeated on that worker.
Native builds continue there, with guest execution on the physical KVM host.

Actual T2 probing, speakers/headphones/jack, camera/application/input,
power/recovery and performance acceptance remain open. The older combined
driver's missing time helper requests boot time including suspend; ordinary
uptime is not an accepted substitute. This is 1.7 monorepo work; no equivalent
change applies to archived siblings, 1.6.x or the upstream Omarchy mirror.
Both feature PRs remain unmerged pending working hardware applications.

## Manual physical bootstrap candidate, 2026-12-27

The separate `linuxdrv_t2_hardware` target builds natively and passes strict
kernel cross-compilation. It is manual, has no package/autoload path and
requires `linuxdrv.t2_hardware_test=1`. Before linking or executing Linux code,
it requires a physical machine with unowned Apple `106b:1801`, `1802` and
`1803` functions on the same PCI slot, empty compatibility resource counts and
the pinned staged kernel file. It never detaches a native driver. Establishing
the running kernel identity and a working recovery boot remains an operator
trial prerequisite; hashing the staged file alone does not prove execution.

The candidate reads the same separately pinned four Linux modules and
instruction capsules. It checks all link/export/canary/IBRS counts, calls the
real initializers and requires a valid core device after core initialization.
All four initializers must succeed and PCI, PCM and HCD instances must exist
before its ready flag is set. That flag leaves the cohort loaded for actual
application testing and does not claim camera frames or audible output.
Unload runs in reverse dependency order; busy cleanup retains the context and
KLD for retry, and resource-count discrepancies retain the harness until a
recovery reboot. No-device VHCI deferral is not accepted in this physical path.

A dedicated physical-KVM guest proves that both default-disabled and explicitly
enabled hardware harness loads are refused, with zero foreign modules or IBRS
leases. The real no-device cohort regression and final provider unload also
pass in that guest. The pristine image remains
`0cfd16ca6fba3d1869014a3acaf7b2480c8415c85a25b8d5e59983057d8f7aff`;
the native candidate KLD is
`d8fab792a3e671e11db68e1b15def86045c3a3887a72d6d844a5aad2ad42a362`.
This validates the build and guest admission refusal, not physical probe,
physical admission or the active hardware cleanup paths.

## Physical kernel and admission checkpoint, 2026-12-27

The first Mac trial reached the candidate root filesystem and enumerated native
T2 USB devices, then returned to the original default through its unacknowledged
600-second watchdog. The operator confirms that return was automatic. Its
initial lack of hostname-based SSH is not proof of a kernel boot failure.

A second trial with private startup observations, farm work disabled and direct
external-Ethernet SSH reaches the matching kernel
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`.
All 47 staged modules and all 45 loaded modules match retained hashes. A fresh,
mapped native Wayland client and screenshot render through AMD `radeonsi navi14`,
without llvmpipe. The authenticated SSH user starts that session with ConsoleKit
and seatd after stopping the separately observed SDDM greeter. This is kernel,
module, networking and renderer evidence, not a completed desktop/login or
camera/audio application acceptance. The trial is acknowledged at 201.9 seconds
of uptime; the original `default` remains the persistent recovery environment.
The startup observer finds the normal SSH service already running, so its early
SSH fallback is not credited as the established cause of restored access.

The 47 base modules plus eight manual compatibility modules pass combined
symbol closure (55 entries, zero unresolved symbols). All seven provider KLDs
load and unload on the physical kernel. The hardware harness refuses both its
default-disabled load and explicit activation while native BCE owns the T2:
`EBUSY`, zero linked modules and zero initializers. Native ownership is unchanged;
final provider unload and zero IBRS leases pass.

A separate cold trial blacklists native BCE, preserves external Ethernet and
stages only the eight pinned Linux/profile inputs. Its first actual admission
attempt correctly refuses DMA with IBRS administratively disabled, before any
initializer, then restores zero retained resources. After enabling and checking
native IBRS, another load attempt loses SSH and restarts into the original
kernel. No post-load marker or crash dump is recovered. Neither the failing
operation nor any successful physical Linux initializer is established.
No speaker or camera success is inferred from that attempt.

## Stepped physical diagnostic candidate, 2026-12-27

The manual harness now has an explicit diagnostic mode that prepares its pinned
context without linking or initializing the Linux cohort. Root must write each
exact next step: four module links, then four actual initializers. Operations
are serialized; reads and unload refuse busy operations instead of waiting.
Failures retain the existing cleanup protections. The controller can commit a
private journal before each synchronous write, and private kernel logs report
module mapping addresses for later symbolization. No addresses enter committed
evidence. The ordinary full-load mode and all physical ownership/admission
checks remain enabled; stepping is not a guest or mitigation bypass.

The candidate passes strict kernel cross-compilation and native compilation.
Its KLD is
`ca3dd16974336552e81b85c66c6c93d6e6ec1df63f2951a6d682db15be8e2ee3`.
A physical KVM host runs the real no-device cohort successfully with two virtual
CPUs, including all links, three successful initializers, the expected VHCI
deferral and final provider unload. A second two-CPU guest proves that the new
harness refuses disabled, full and stepped guest activation, then completes the
same real cohort regression and final provider unload. Its pristine image is
`dea9569d52ff5d5ba6e9253db2db90d15c818efc8eda7a67a3cd82ecb3a33499`.
These guest results establish admission refusal and the no-device regression.
The following physical checkpoint extends that evidence; it does not establish
speaker, camera or application acceptance.

## Physical initialization and reclaim workqueues, 2026-12-27

A later stepped trial with context retained for inspection executes all four
real Linux module initializers successfully. Core PCI binding and the native
USB host controller/root hub appear. Audio PCI probing fails, no Apple PCM
appears, and USB device descriptor requests time out. The earlier post-step
`ENXIO` was the harness's immediate readiness check, not a failing VHCI
initializer. An explicit reverse unload of the real cohort and all seven
providers succeeds, with zero resource owners and IBRS leases; a requested
reboot restores the original default environment.

Readiness now reports current PCI/card/HCD instances after successful
initialization. Missing asynchronous instances remain pending rather than
triggering automatic teardown of active callback owners. Root-only sequential
stepping retains failed contexts for inspection and explicit reverse cleanup.
The full-load path preserves its existing admission and mitigation checks.

Disassembly of the pinned audio probe identifies its ordered, unbound
`WQ_MEM_RECLAIM` queue request, which the compatibility layer rejected. The
backend now admits that flag because each queue reserves resident workers and
task objects before publication; queueing, callback lease acquisition and
execution allocate nothing. This does not rely on a shared worker pool or
create a rescue worker after memory is exhausted. A native FreeBSD test
saturates eight workers on another queue, denies all bridge allocations after
construction, and executes 128 real Linux ELF callbacks on the ordered reclaim
queue with zero allocation attempts. Native ASan/UBSan and TSan runs pass.
The native suite passes all 33 tests (10 executed, 23 cached).

A fresh two-CPU KVM guest executes the native kernel's real Linux ELF ordered
reclaim workqueue/IRQ fixture, the four-module link and no-device initializer
regressions, all three physical-harness guest refusals and final provider
unload. Its immutable pristine image is
`36c1170ae29d80cbeadd7e076a87ef1635ceef0cbab7fffdd7bafa56fbda3368`.
The new core provider is
`3a9b262a9e9575490f1ad187b836e151132df03fb7c333102bd6d7013cde50b2`;
the readiness/stepping harness is
`4bd703b14c36c9e5e9c3fb1c06954c30c056cf01358308f62ca71efb67300514`.
A 57-module physical bundle passes symbol closure with zero unresolved symbols.
The Mac boots this bundle's matching kernel and passes both the native compiler/
raw-clock guard fixture and ordered reclaim workqueue/IRQ fixture. All four
links and initializers return zero; readiness remains pending with error zero.
Audio now reads real microphone, codec and speaker latency data, then reports
failed ALSA registration; its PCI probe returns `-EINVAL`. This does not
establish the registration function's own return value. No Apple PCM is published. USB device
descriptors still time out. Explicit reverse unload completes in 5.3 seconds,
all seven providers unload, and IBRS leases return to zero. These observations
qualify the reclaim queue progress and active cleanup on this target, not
audible speakers or camera frames. Speaker/headphone/jack,
camera/application/input, power/recovery and performance gates remain open.

## ALSA class-device parent resolution, 2026-12-27

Registration entry tracing and the pinned audio disassembly identify another
bridge mismatch. The real driver supplies its `device_create` class anchor to
`snd_card_new`; the native PCM publisher previously required a PCI endpoint.
The publisher's initial PCI lookup returns no device before any PCM child is
created. The driver's reported probe error does not identify the registration
function's own return value.

Core now exposes a sleepable parent lookup that acquires a separate canonical
parent reference while serializing anchor withdrawal. It consults the native
registry rather than dereferencing parent words writable by foreign code.
ALSA retains the original parent and follows bounded, retained parent edges to
its PCI ancestor. Publication and PCI pre-remove quiescing use that canonical
PCI endpoint. Card destruction/quiescing release the independent anchor and
PCI holds.

A regression publishes a real Linux ELF callback-backed PCM through two class
anchors, verifies the canonical PCI parent delivered to the backend, withdraws
both anchors, and proves PCI storage remains retained until card cleanup.
Other checks cover unknown and withdrawn anchors and a forged foreign parent
word. Controller ASan/UBSan and native ASan/UBSan/TSan pass; all 33 native tests
pass after the fixture initializes the synchronization runtime. The initial
missing fixture initializer and a subsequent runner working-directory error
are retained separately. Neither required a production implementation change.

The native core provider is
`a716582da58ff26283ca54010f7b441136d2851fd9fd237f7b7bc4ce3c476786`
and ALSA is
`a30e28928fa8241635151f75e3a9089969f011c66f38a6aac97dde19ace2a9d6`.
Their 57-module physical bundle passes symbol closure. A fresh two-CPU KVM
guest passes the full prior PCI/IRQ/ACPI/device-link, native PCM/jack/fault,
USB, process-copy, debugfs and coherent-DMA/WC process-mapping regression,
including final provider unload. It uses the original fixture's emulated PCI
BAR backing and EDU DMA-mask settings and six GiB of admitted, locked guest
memory. Its pristine image is
`7e1862c0c4a6825b71ac1563595315d4992a6de858f37c2f06e2a3c8a77e3b0c`,
unchanged after execution. Earlier incomplete emulated-hardware configurations
and their failed runs remain retained separately. Physical qualification of
the new class-parent path now passes on the Mac: the native publisher reaches
five real T2 PCM streams. The first stream's channel initialization refuses
implausible hardware geometry (a rate mask parsed as a rate, and 48,000 parsed
as a channel count). The pinned headers contain a `subformats` field that the
adapter's numeric field accesses omitted; checking only the structure size did
not detect that layout error. The target also advertises Linux S24_LE samples,
which require explicit native format handling. Correcting the measured fields
and qualifying sample packing remain open; no PCM is retained or audible output
claimed. USB descriptor timeouts also remain open. Explicit reverse cleanup
completes in 9.1 seconds, every provider unloads, and IBRS leases return to zero.
A requested reboot restores the persistent default environment.

The 485-file private checkpoint archive retains the physical kernel trials,
failed and passing guest configurations, native builds/tests/sanitizers, source
manifests, artifact identities and cleanup observations. Native artifacts
remain retained alongside the archive. Its SHA-256 is
`c78ccfcb9ac7d6ba2fa431f994d7056112520770520181bae9290697f2c858be`,
verified again on the native worker. Final documentation/source verification is
retained separately to avoid a self-referential archive digest. Fresh Literate
AI checks still report the existing BOOT-001 prerequisite, stale lock and
receipt gates (three failures, two skips). These checks are not passing release
or application acceptance.

## Measured PCM geometry, S24 containers and six-channel layout, 2026-12-27

The physical channel failure exposed an ABI mismatch hidden by an unchanged
80-byte `snd_pcm_hardware` size. The pinned Linux headers include `subformats`
at byte 16; the following rate and channel fields start four bytes later than
the adapter assumed. All fourteen hardware fields now have named offsets and
header assertions. Synthetic hardware advertises a nonzero subformat and rate
mask so those fields cannot accidentally substitute for rates or channels.

Linux `S24_LE` stores signed 24-bit samples in four-byte containers, while the
native sound format of that name uses packed three-byte samples. The bridge
advertises native S32 and uses a wired shadow ring with explicit signed scaling
for this Linux format. Playback conversion runs under the channel lock after
native feeding and again after foreign prepare; capture conversion runs before
native period notification. Conversion performs no allocation or sleeping
foreign call. Foreign DMA ownership remains separate from the native shadow.
The native ring uses the logical foreign buffer size and aggregates whole Linux
periods into legal native fragments; the Linux one-frame period remains intact.

Cold physical trials with that geometry correction successfully created the
Bridge Loopback and Codec Input channels, then failed the six-channel Speaker
channel in native format negotiation. Native sound's default matrix normalizes
six channels to 5.1, whereas the bridge advertised six channels without an LFE.
An explicit channel matrix now preserves that advertised 6.0 layout. This fixes
native layout negotiation; it does not establish Apple's physical speaker
routing, calibration or equalization.

The first geometry build passed all 34 native tests and native ASan/UBSan and
TSan checks for packing/fragment arithmetic and PCI/ALSA integration. Packing
vectors cover signs, extrema, padding, unaligned access and in-place conversion.
The updated matrix/fixture build passed on the native FreeBSD worker. Its ALSA
provider is
`6f527df8171782831cd56cf595846e6d94d48a0b9407e07bafa7bf458679fca7`.
A fresh KVM guest passes native DSP exact-byte tests for stereo S16 (65,536
bytes), stereo S24-in-32 (65,536 bytes), and six-channel S24-in-32 (65,520
frame-aligned bytes), including XRUN/suspend propagation, reopen, open-DSP
unload refusal and close/exit cleanup. The fixture observes the foreign
playback sink; it is not an end-to-end capture-direction test.

The complete guest regression also passes PCI/IRQ/ACPI/device links, USB,
process memory copies, native DMA/WC mappings and debugfs, through final provider
unload. The pristine guest image remains
`0da1d1aa4c6b85b0a1a25c2f9cddf397f6894004f94c5323fba8b89b98d8b7e7`
after execution; raw serial evidence is
`9d6cfbfca03167245f2cf77bc74685de74cd8104e39c665ce36a516f7eaa8a2a`,
validated without stream normalization.

On the physical Mac, all four real initializers return zero, all five T2 PCM
streams register, and the hardware harness reports ready. The new Speaker DSP
opens successfully and negotiates native S32 stereo at 48 kHz through the
six-channel hardware matrix. A bounded, quiet calibration playback does not
complete; native sound reports stalled draining. Unload subsequently refuses
with busy status, including after the virtual USB controller detaches. Both
failed cleanup attempts are retained, and a reboot into the persistent default
environment completed; the original kernel hash and default environment were
verified. Successful publication/open is qualified; audible
speakers, sustained playback, cleanup after playback, headphone output and
camera capture remain open. No successful physical calibration is claimed.

The 106-file private geometry checkpoint retains both native builds, the
passing guest and its raw serial stream, physical phases, failed playback and
cleanup, source snapshots and artifact identities. Its SHA-256 is
`9b0f0f891012b28f9600979b564761da4966695d67a773152bd88b941bd09f8d`.
The archive and native artifacts are retained on the native worker; final
source/documentation verification is separate. This is 1.7 monorepo work;
no sibling repository, 1.6.x release branch or upstream mirror change applies.

## Playback application-pointer handoff, 2026-12-27

The native bridge previously committed one full ring only at START. The real
T2 timestamp handler reads the Linux application pointer, so that fixed value
cannot describe sustained native feeding. The synthetic foreign driver now
reads the runtime control pointer and boundary and refuses to consume frames
that have not been committed. With the previous provider it consumes exactly
one 8,192-byte ring over eight periods, then the DSP test reports a data
mismatch. The negative wrapper expected an alarm but received the earlier
mismatch instead; its wrapper failure and the exact one-ring observation are
retained separately.

The bridge now accounts for the initial ready silence and subsequent native
feeder acquisitions. The first implementation omitted initial silence because
`sndbuf_fillsilence_rl` updates ready length without incrementing the byte
counter; its failed fault test is retained. START records the counter origin
and initial ready frames. Period notification updates native hardware progress
and feeds the ring, then queues publication of the latest cumulative producer.
The commit worker runs outside the channel lock and serializes against native
START/STOP. Firmware callbacks do not wait on the audio operation mutex.
Card closing prevents new periods, and unpublication drains queued commits
before deleting channels and their buffer storage.

The corrected native provider is
`515968c1bff86f1a75f07851c7cdcc8bb7f290ad16b9eaf3e15e01d612c6eeae`.
A fresh full KVM regression passes all three exact-byte DSP modes against the
commit-aware fixture, including faults, reopen, native/foreign cleanup and
final provider unload. Its pristine image remains
`b20eef72549da1f7975d36978a24d3c16379bc8c70da3af8d35c8979933c455c`;
raw serial evidence is
`3f21172b49f3e24251188281104e4c9da6f9383c9a0eb27a5de482ee6c4fc901`,
validated without normalization. The matching 57-module physical bundle passes
symbol closure. The physical trial again publishes all five PCMs and opens
Speaker at S32 stereo/48 kHz. A snapshot during playback records nine native
hardware notifications, but playback stalls and the helper exits on its
15-second alarm (signal 14), without a drained marker. No audible acceptance
is claimed. Two cleanup attempts return busy; all observed native work queues
are idle afterward. Inspection identifies a separate native PCI detach ordering
problem: the parent reaches generic/busy child checks before ALSA client
quiesce can remove its PCM children. The physical trace is retained and a
reboot to the persistent original environment completed, with its original
kernel hash verified. Quiesce diagnostics
now distinguish card-reference and stream-state refusals when reached; their
refusal behavior is unchanged. Physical playback, coordinated native detach,
USB enumeration and camera frames remain open.

The 82-file private playback checkpoint retains the negative one-ring result,
the failed first implementation, corrected native builds, passing full guest,
physical snapshots and kernel stacks, failed cleanup and source/artifact
identities. Its SHA-256 is
`93a04b8ea3380a9f9c3d903695e8188d70bc7285e27cc0f0a55c89abce113631`.
Final documentation/source verification is retained separately.

## Coordinated native PCI and PCM detach, 2026-12-27

The physical busy refusal exposed a difference between the synthetic PCM parent
and a real newbus PCI parent. Native detach reached newbus parent-busy and
generic child-detach checks before the common ALSA client could unpublish its
PCM children. The common PCI remove admission and client-quiesce phase is now
also called before native `device_detach`. It preserves user-mapping, active
operation and open-DSP refusals and retains removal ownership for the calling
thread. The final remove path repeats the idempotent preparation before foreign
remove and resource release.

The manual PCM fixture can now bind the emulated PCI test device through the
real native backend. The default synthetic-parent mode remains available.
Its new helper resolves the canonical native parent; cleanup leaves the real
PCI device node available for another attach. The native test covers open-DSP
unload refusal, subsequent usable audio, final client quiesce and repeated
native PCI detach/rebind, with both S16 stereo and six-channel S24-in-32.

All 34 native tests pass, with five executing and 29 cached. Native PCI/ALSA
ASan/UBSan and TSan also pass. The PCI provider is
`e9aa4bedb4ec620cd3ff94f6e39df3d88d23cc7aebc150ec94254bd7d174f6fa`.
A fresh guest with the previous PCI provider reproduces the final busy refusal
only after the real-parent DSP run; its expected-failure marker and three
preceding synthetic-parent PCM passes are checked explicitly. The corrected
full guest passes five exact-byte DSP cycles, including two real-parent
cycles, then the complete existing regression and final provider unload.
Both pristine images remain unchanged. Their SHA-256 values are respectively
`564a299041162f9c0f75f03f9982af860c499df733e9766b074ed74373ab8ba6`
and
`5a2cc8035bfb9e96852dd43786baaaa678f9cef53d35b1c84cd33daef38b36c2`.
Raw serial digests are
`b80f9ee863d192108b14b68c610b8a3e941078c786e546aeb5abf367bbf27439`
and
`e977a9f307c5b31279a74082ffbd86ade25963c1af2e79212e8fef1e27f8ff75`;
validation requires no stream normalization.

The 57-module physical bundle passes symbol closure. In the first cold MacBook
trial all four real initializers succeed; explicit reverse cleanup removes all
five PCMs, all four foreign modules and every provider, returning resource
owners and IBRS leases to zero. A subsequent bounded reload holds back the
VHCI initializer while testing Speaker. The audio-only calibration still
stalls, records nine native hardware notifications, and terminates on signal
14. Thus starting the USB/camera module is not required to trigger this stall.
Read-only paired clock samples show the raw clock advancing at the expected
rate. No successful audible or camera acceptance is claimed.

After that audio-only test the fourth initializer succeeds. Immediate cleanup
refuses while the native USB hub is still attaching; an explicit retry after
that state settles completes foreign cohort removal with zero owners. The
control host then loses SSH access before it can finish the separate provider
unload. Recovery watchdogs remain armed; screen status and post-trial recovery
are pending. Preserve this loss of access as an unresolved hardware result,
not as a successful second complete cleanup.

The 71-file private detach checkpoint retains available controller logs,
native tests and sanitizers, both full guest results, source snapshots,
artifact identities and physical observations received before SSH was lost.
Its SHA-256 is
`81ec0482f508c425294849ec0cabfc3f43d5ca779e3752fcc3d42a9695269da5`.
The Mac's durable per-step journals remain on its shared data set pending
reconnection. Final source/documentation verification is retained separately.

## Native cursor diagnostics and virtual mixing, 2026-12-27

Each published PCM now exposes a read-only `linuxdrv_cursor` sysctl. It calls
the registered Linux driver's normal sleepable cursor outside the channel
lock, retains the live card, and reports that position beside the native cached
position, last successful application-pointer commit, cumulative producer,
ready frames and ring/period/rate parameters. It does not advance the native
cache or commit frames during the read and exposes no kernel addresses.
This prepares a direct comparison on the physical target without guessing a
cursor or reconstructing firmware timestamps.

The native DSP test reads that node while its DSP is open and running, then
requires `ENOENT` after foreign-card unpublication. The existing five direct
PCM cases pass with this diagnostic. Additional cases explicitly enable one
native virtual channel with bitperfect mode disabled, matching the software
mixing path used by the physical probe. They cover native S16 stereo,
S32 stereo through the default S16 mixer to Linux S24-in-32 stereo, and stereo
to six-channel S24-in-32 hardware. The S32 mixed vectors use samples exactly
representable in S16; this does not claim preservation of arbitrary 32-bit
precision through a 16-bit mixer. The stereo-to-six case verifies all 65,536
front-left/right bytes across six-channel frames and forward progress; the
other four output lanes and physical speaker calibration are outside its
claim. The other seven cases compare their complete expected output spans.

A fresh native build and full KVM regression pass all eight cases, including
five real-PCI-parent cases, fault propagation/reopen, open-DSP unload refusal,
cursor reads/removal and final provider unload. The three virtual-mixer cases
therefore do not reproduce the physical stall in this synthetic sink. The
qualified ALSA provider is
`7654df03fbf7bd1460b4a6fd4ff71e03ae94382b1bbb7fc972947f7c8d239a4f`;
the native user probe is
`cba4f8359285f585f4a519c5e2cb0278259ada473ecf76c1714a4b48223b710b`.
The unchanged pristine image is
`02029490ec9cac7c94a7baf5e02f1e93ab7fbece19daca7e6a4d04d6c0a0e4a9`.
Its raw serial SHA-256 is
`7ad2e7389c6c7bf69668dca2b6bc5cffa4805b310f2ebb7f83054608baef0b42`.

The strict serial validator initially fails because one complete kernel
user-copy cleanup PASS line interrupts a user marker. Raw bytes remain
unchanged. The retained derived validation view removes only that exact
observed complete kernel line once and appends it as its own marker; all
original regression assertions and the eight-case counts then pass. The
preceding five-case diagnostic run separately retains a similar interleaved
PCM cleanup line and its disclosed derived validation. Console-output pacing
in the later harness separates PCM program output from subsequent KLD notices;
audio assertions and application deadlines are unchanged.

The cursor diagnostic has not been deployed to the MacBook because SSH, mDNS
and link-layer neighbor resolution remain unavailable after the repeated
physical cleanup trial. Its armed recovery deadline has passed without a
confirmed return. The original default remains the persistent recovery choice,
but the current console/kernel state is unverified. Physical playback, camera
frames and recovery acceptance remain open, and the feature PRs remain unmerged.

The 41-file private cursor/mixer checkpoint retains both native builds, the
five- and eight-case guest results, unchanged raw serial streams, disclosed
derived validation and exact source/artifact identities. Its SHA-256 is
`76257657c38fb6945fb2df78977dfdc2b725c392a6882c1b53c46b31b601c0a2`.
Native artifacts remain retained alongside the archive; final source and
Literate AI checks are retained separately.

## Physical speaker output and cursor comparison, 2026-12-27

The MacBook returns on its original default kernel. The preceding trial's
durable journals are recovered; no crash dump is present. Five startup
snapshots end with external Ethernet still active, so the earlier loss of
access remains unexplained. A changed network address is observed after
recovery; it does not establish the cause of that loss.

A fresh one-boot trial uses kernel
`601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`,
the cursor-enabled ALSA provider identified above, and a 57-module bundle with
verified symbol closure. Three real initializers succeed with no reported
Linux error. VHCI remains linked but uninitialized to isolate audio. Five T2
PCMs publish, and an application configures the explicit Speaker DSP at S32
stereo/48 kHz through native virtual mixing into six-channel hardware.

During four quiet calibration pulses, the operator reports hearing tones and
confirms audio output success. This qualifies audible built-in speaker output
from an actual native application through the Linux T2 audio/transport stack.
It does not qualify headphone output, all six individual speaker lanes or
sustained playback timing. The helper still terminates on signal 14 after
18.010 seconds instead of completing its write/drain deadline.

The diagnostic records the real Linux cursor advancing between notifications
while the native cached cursor repeatedly remains near the beginning of its
16,640-frame ring. At three seconds the Speaker hardware has received nine
notifications and has no ready frames while the virtual channel has 32,768
ready bytes. At ten seconds the Linux and cached positions are 1,050 and 86
frames, with 29,887 committed/produced frames and 2,048 ready frames. These are
observations of incomplete native progress, not a measured fix or permission
to synthesize a hardware cursor.

The built-in keyboard is unavailable during this audio-only trial because the
native BCE driver is excluded and Linux VHCI has deliberately not initialized.
That limitation is confirmed when the operator cannot type a desktop password.
It is not a usable desktop configuration. Cleanup successfully removes the
foreign cohort and all seven providers, returning owners and mitigation leases
to zero. A normal reboot then verifies the original default kernel
`e5e28949bcc61c32b677d8261d627b268d39ee8cf7de4baf9e15736e148726b5`
with native `apple_bce` loaded again. No compatibility driver is installed for
automatic loading, and the feature PRs remain unmerged.

The 20-file private physical checkpoint retains the complete trial journals,
application results, operator observation, exact staging/test scripts, recovered
earlier journals and verified return to the original environment. Its SHA-256 is
`137960fa77adf725a50c667c7ef76c38a02762d4493bb38714d4084d6acdda28`.

## Native cursor sampling candidate, 2026-12-27

Following the physical comparison, the native adapter adds a sleepable timeout
task while a PCM is running. It samples the registered driver's actual cursor,
updates the common hardware-pointer accounting and queues normal sound(4)
notification only when that position changes. It does not infer frames from
elapsed time. The nominal sampling interval is a quarter native fragment,
bounded to 1–10 ms. START/STOP serialize through the existing native control
lock; STOP cancels the task and unpublication drains it before deleting channel
storage. The common refresh entry retains stream/card lifetime across dropping
both PCM locks and invoking reentrant native progress/fault callbacks.

Unit coverage exercises cursor progress without a foreign period notification,
unchanged-position coalescing, wrapping, no progress for stopped streams and callback
reentry in both PCM locking modes. All 34 native compatibility tests pass
(three execute and 31 are cached); native PCI/ALSA ASan/UBSan and TSan also pass.
The built candidate ALSA provider is
`baf9c9f9165c86acddbf56ed8d482436602d8942c4350ded54cc5d7d547c1107`.
The fixture and user probe are respectively
`89fe53f8491e5f15ad437d09ac27d2e1240c08d5829af14c1ccae5a2729a818c`
and `ef88b39f8f4e7b832250afe7c478886a96faaa4a6fbf5299f31c9b722edbe79e`.

The synthetic Linux fixture can now suppress ordinary period notifications
while continuing its actual modeled consumption/cursor and explicit fault
injections. Three additional staged VM cases use that mode with S16 mixing,
S24-in-32 mixing and stereo-to-six-channel mixing; their byte, fault/reopen and
cleanup assertions are unchanged. A separate comparison selects the previous
provider. The candidate image builds with all retained input identities checked;
its SHA-256 is
`b4dd7864712627a2a9c9ee217057aadc85369199af767986630f762fa6520c72`.
The first comparison-image staging attempt fails on overwriting a read-only
provider file; a separate corrected attempt preserves that failure and uses
atomic replacement. That corrected comparison image builds successfully with
SHA-256 `aee33040fe6250eacfd29a12e0623764764e8ccc890d48b0040cad4f022ae47f`.

VM execution is pending: the physical hypervisor's measured load exceeds the
existing admission limit, so boot preparation refuses for both images before
starting a guest. Repeated retries are retained and then stopped; both pristine
images remain unchanged and the existing user VM is left running.
No VM or physical acceptance is claimed for this sampling candidate. The
operator-confirmed speaker output above uses the preceding cursor-diagnostic
provider, not this candidate. Physical timing/drain, headphone output, Linux
USB/input and camera acceptance remain open; keep the feature PRs unmerged.

The 67-file private sampling checkpoint retains exact compiled code/artifacts,
native checks, both image builds and the failed staging attempt, input
identities, refused VM admissions and the unchanged pristine-image checks.
Its SHA-256 is
`c0cdbd24e5bc2bd59b105a97ccbd8dc383fb056f815d567f14c8920c15402504`.
Fresh documentation lifecycle checks retain five failures in untouched
documents; Literate AI still reports three failures and two skips. Neither is
reported as a passing project gate.

## Native build artifact identities

SHA-256 of the initial 2026-12-25 unsigned native module outputs (build evidence only;
these modules were not installed or successfully loaded):

| Artifact | SHA-256 |
| --- | --- |
| `linux_common.ko` | `7c3940d5802216c62169ca61a4c5a714d38e31ea7d771ea638fae47b7be79b84` |
| `linuxdrv_loader.ko` | `5af5b26a92a2149bacdb8101005902b57290563f7869a1a2939cfc5df1d4bfa8` |
| `linuxdrv_pci.ko` | `b3ebaa6898d2d8bdcf5284184ed21324a0f80a5b94780852f099b8475be5b558` |
| `linuxdrv_alsa.ko` | `9964048fc57df26eaf4f16f740937d3b5d812c1e6e571d0bce69c7d88628c4e8` |
| `linuxdrv_core.ko` | `b336eb8dc5f1508e610e14029890a6d08b7d88346322cdd94787f366ab9db53d` |
| `linuxdrv_platform_of.ko` | `ccc2fc4f5842d96cb5c57badd77d17379633f7ec8bd9b4781296d4246290da1b` |
| `linuxdrv_drm.ko` | `ce959c41a6f64cd92a71acbf9415abb5fea2e6fcdc5f3ad45bddb823d1ac2ad5` |
| `linuxdrv_rpi_fw.ko` | `120792b6f4af6b31883f3f949c1a88bf72f8bc30a77e392178f283484a693188` |

## Operator-observed hardware result, 2026-12-27

On 2026-12-27 the operator booted the MacBook (MacBookPro16,1) on a temporary
kernel with this driver stack, verified that the Linux T2 driver works, and
heard audio from the MacBook's own speakers. The machine was then returned to
its default kernel. This is the operator's observation (their ears); no
retained journals back it yet. It supersedes the earlier dated statements in
this document that the feature PRs stay unmerged pending a working hardware
application and that the target hardware loses SSH during provider unload: those
describe earlier trials.

Still open unless evidence shows otherwise: headphone output and jack
detection, the camera (a separate PR), input, performance, volume and quality
details, and long-run stability. Nothing here adds packaging, autoload or
physical deployment; the new targets remain manual.
