# Apple T2 Linux driver: hardware trial results, 2026-12-27

- **Status:** partial
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd) (HW-T2-001, PR #1197, branch `feat/linuxdrv-pci-alsa`; this document does not edit that branch)
- **Completion / archival evidence:** the Mac's retained per-step journals under `/home/jkh/bz/linuxdrv-audio.8pZgr5/t2-601-kernel1/` (`step-native15/`, `step-native14/`, `cursor-cleanup-evidence1.tar.gz`, `detach-recovered-evidence1.tar.gz`, `detach-startup-recovered1.tar.gz`) and `/var/log/dk-t2-*-probe1/`. Nothing was removed or changed there.
- **Machine:** MacBookPro16,1 (Intel i9-9880H, T2), FreeBSD 16.0-CURRENT, `macdaemon` (also the farm worker `amd64-macdaemon`).

## What this is

The operator ran the hardware trial themselves on 2026-12-27 and reported the
result to the coordinator. A separate agent was asked to run the trials; the
operator's own run superseded it. The agent therefore did not run any trial. It
only read the journals and logs that the operator's run left behind. This
document separates three kinds of statement:

1. **Operator-observed** (reported, not seen by the agent).
2. **Journal-shown** (read by the agent from retained files, quoted below).
3. **Not confirmed** (neither of the above).

## Operator-observed

- The operator booted the Mac once, temporarily, on a trial kernel and
  observed the Linux T2 driver working on 2026-12-27.
- The Linux T2 driver test succeeded with audio from the MacBook's own
  speakers, heard by the operator.
- The Mac is back on the `default` boot environment with farmd running.

The operator did not specify more than that. In particular they did not say
how long the sound lasted, whether it was continuous, or what was played.

## Journal-shown: which trial it was

- Boot environment `dk-t2-cursor-20261227`, created 22:43 PST (`bectl list -c creation`).
  Its staging record `cursor-staged1.json`: kernel SHA-256
  `601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552`, 47 base
  modules verified, IBRS enabled at boot, native `apple_bce` blacklisted, farmd
  disabled, 600 second watchdog. It carries the corrected provider with the
  `linuxdrv_cursor` sysctl (`cursor2-linuxdrv_alsa.ko`).
- `/var/log/messages`: `22:46:14 shutdown: reboot by jkh` (an orderly reboot
  from the previous session, not a crash, panic or power loss; `/var/crash` holds only `minfree`).
  The trial boot started at 22:46:50 (`kern.boottime`).
- The operator's run is journal `step-native15`, 22:47:21 to 22:48:31 PST.
  A second orderly `shutdown: reboot by jkh` followed at 22:48:43. The next
  boot is `default` (`bectl list`: `default NR`), and `zpool status` shows
  `zroot ONLINE`, no errors.
- Only one reboot from `default` into the trial environment is recorded. The
  trial BE is one-shot: after the trial boot `bectl list` showed it `N` (now)
  and `default` `R` (on reboot).

### Initialisation: all green

`events.jsonl` (65 events): loader, core, debugfs, PCI, VM, ALSA and USB
providers load; the compiler guard test and the reclaim/workqueue fixture pass
and unload; then `linuxdrv_t2_hardware` links all four foreign modules
(`t2bce_dma`, `t2bce_core`, `t2bce_audio`, `t2bce_vhci`) and runs steps 1 to 7.
Event `SEVEN_STEPS_AUDIO_READY_VHCI_PENDING` at uptime 34.7 s; `t2_hardware_error: 0`.
The VHCI initializer was held back, so the USB/camera side was not started.
The out-of-order step request is refused (return code 1), as designed.

The audio initializer publishes five PCMs, which `/dev/sndstat` lists:

| PCM | Name | Direction |
| --- | --- | --- |
| pcm6 | Bridge Loopback | play |
| pcm7 | Codec Input | record |
| pcm8 | Speaker | play, six hardware channels, S24-in-32 |
| pcm9 | Codec Output | play |
| pcm10 | Digital Mic | record |

plus `linuxdrv_jack0` on `Codec Output`. pcm0 to pcm5 are the AMD HDMI codecs.

### Cleanup: clean

`cleanup-events.jsonl`: `CLEANUP_BEGIN` at uptime 100.9 s, `CLEANUP_END`
return code 0, `ALL_PROVIDERS_UNLOADED`. The kernel log shows pcm10 to pcm6
`detached`, then `t2bce_audio`, `t2bce_core`, `t2bce_dma` `module exited` and
`NATIVE_T2_HARDWARE_REVERSE_UNLOAD_AND_ZERO_OWNERS_PASS`. Post-cleanup:
`machdep.mitigations.ibrs.leases: 0`, all owner counts 0. This is a complete
provider-unloading cleanup after an audio playback on the physical machine; the
earlier attempts are described in the PR document. SSH to the Mac stayed up for the whole trial (this agent's
sessions at 22:47 and 22:48 were served while the providers were loaded).

### Speaker playback: journal-shown detail

The playback probe (`application-audio-only-play1/`, process
`t2-s24-oss-probe2`, `/dev/dsp8`, stereo, 48000 Hz, OSS format 0x1000 (S24 little-endian) through the default
virtual channel, OSS configured at 22:47:33) ran 18.01 s and ended with return
code -14 (SIGALRM, the probe's own deadline). The retained sleepable cursor
comparison, per sample time:

| Time | Linux cursor (`linux_frame`) | Native cached (`cached_frame`) | Committed = producer frames | Ready frames |
| --- | --- | --- | --- | --- |
| before | 0 | 0 | 0 | 0 |
| 0.1 s | 2776 | 1073 | 3121 | 2048 |
| 0.5 s | 5333 | 77 | 5169 | 2048 |
| 1 s | 12689 | 80 | 5172 | 2048 |
| 2 s | 10771 | 70 | 9269 | 2048 |
| 3 s | 8671 | 71 | 11334 | 2048 |
| 5 s | 5016 | 70 | 15458 | 2048 |
| 10 s | 12055 | 70 | 29871 | 2048 |
| after (18 s) | 0 | 73 | 58615 | 0 |

(ring `buffer_frames=16640`, `period_frames=1`, rate 48000)

Reading it:

- The Linux driver's own cursor advances at real time. Between the 1 s and 2 s
  samples it moves from 12689 to 10771, which is exactly the 48000 frames in a
  second modulo the 16640-frame ring (12689 + 48000 mod 16640 = 10769). The
  same holds between the other samples. The hardware is consuming the ring at
  the right rate.
- The native cached position stays near 70 to 80 frames (about 1680 to 1920
  bytes at 24 bytes per six-channel S24-in-32 frame) from 0.5 s onward. The
  kernel log shows the same number: `pcm8: WARNING: PCMDIR_PLAY DMA completion
  too fast/slow ! hwptr=1680, old=1680 delta=0 amt=0 ready=49152` at 22:47:47,
  1704 at :48, 1680 at :49, 1704 at 22:48:01. `/dev/sndstat` during the run
  shows `interrupts 9` for `dsp8.play.0`, in 18 s.
- Because the native side does not see the cursor move, `ready` stays at 2048
  frames and the producer is throttled to the rate at which that cache gets
  refreshed: about 2900 frames/s (29871 in 10 s) against the 48000/s the
  device consumes. So the hardware runs ahead of what the application can
  write. Whatever the speaker played is, by this accounting, written in bursts
  (1.2 s of audio over 18 s), not continuously. The operator's report that the
  speakers produced audio is not contradicted by this; its quality was not
  specified.
- At the end the drain stalls: from 22:47:59 `chn_sync(): [stalled] ...
  hcount=54 resid=32768` repeats 61 times until `chn_sync(): ... count=0 ...
  ret=35` at 22:48:02, after which the channel is triggered off
  (`go=0xffffffff`). The probe is then killed by its alarm.

## Root cause of the quiet-calibration playback stall (analysis)

This is analysis from the journals above, not a result proven by a code change.

The native PCM layer takes its hardware pointer from a cache
(`cached_frame`) that is refreshed by the foreign driver's period notification
(`snd_pcm_period_elapsed` equivalent: nine of them in 18 s here). The
foreign `pointer` callback is sleepable and is not called from the native
getptr path, so between notifications the cache does not move. The
diagnostic added in PR #1197 proves that the Linux cursor itself is correct
and advances at rate, so the foreign driver and the T2 DMA are working; the
stall is in how the native layer learns the position.

Consistent with that, the earlier non-audible/"quiet" calibration (all
notifications nine, signal 14) matches the same cache starvation: the
producer's headroom is the 2048 ready frames, no more notifications come, the
drain (`chn_sync`) waits for the ring to empty and times out.

## Proposed code fixes (findings for the PR review, not edits to the PR branch)

1. Refresh the native pointer from the sleepable Linux cursor, outside the
   channel lock, on a timer or taskqueue (the same path the `linuxdrv_cursor`
   sysctl already uses), at no less than one refresh per native period, and call
   the normal `chn_intr()` completion with the new pointer. Do not rely only
   on foreign period notifications, which the T2 audio driver delivers about
   once every two seconds in this trial.
2. Keep the notification path as a wake-up hint only; trust the polled
   cursor for the position. This also fixes the drain: `chn_sync()` then sees
   the ring empty.
3. Add a physical acceptance assertion to the probe: at the 1 s, 2 s, 5 s and
   10 s samples, `cached_frame` must be within one period of `linux_frame`
   modulo `buffer_frames`, and `committed_frames` must advance at least 90
   percent of real time. The probe already records every number needed.
4. The `period_frames=1` the cursor reports is suspicious for six-channel
   S24-in-32 on this ring (16640 frames): check whether it is the real period
   the foreign driver programs or a placeholder; the notification cadence
   depends on it.

## Lost SSH after the earlier trial (unresolved; evidence only)

Journal `step-native14` (17:20 to 17:21 PST): after the audio initializer the
VHCI initializer (`t2bce_vhci`) was started; `t2_hardware_ready: 1`,
`devices.device3.name: t2bce_vhci`; the immediate cleanup at uptime 129.6 s
returns `kldunload: can't unload file: Device busy` (the native USB hub was
still attaching). The retained state files show the Mac's only network path
is the USB Ethernet adapter (`ue0`, Apple A1277 on `usbus2`, address
10.11.100.86 on that boot), which sits on the same XHCI controller family the
T2 virtual host controller starts attaching to.

The operator's 22:47 run, which never started VHCI, kept SSH up throughout.
So the data support, but do not prove, the PR's reading: starting the VHCI side
disturbs the USB path that carries SSH, and the cleanup then cannot finish. A
second, independent cause is that the Mac's address and mDNS name move between
boots (10.11.100.86 at 17:20, 10.11.100.186 at 22:47, and `macdaemon.local`
dropping in and out), which made the machine look lost after the watchdog
returned it to `default`. Neither explanation is confirmed. Proving it needs
console or serial output during a VHCI start, which was not available.

Proposed: before any VHCI trial, take the Ethernet path off the XHCI controller
in use or add an out-of-band path (serial, or a second network adapter on
another controller); and make the native cleanup return `EBUSY` by
retry-with-timeout rather than waiting on hub attach.

## Clock on the Mac

Both trial boots of 2026-12-27 started with the wall clock at
00:03:3x UTC on 28 December (16:03 PST), 6 to 7 hours behind the true time of
the boot, and ntpd stepped it to the correct time within a minute
(`/var/log/messages`, the probe `state-0.log`: `Mon Dec 28 00:03:32 UTC 2026`
7 s after boot, then `01:20:18 UTC` at the next sample). The same stale value
on two boots suggests the RTC is not being kept (a T2 machine) and the time comes
from a fixed source until ntpd corrects it. `machdep.wall_cmos_clock` is 0
(RTC in UTC), `/etc/localtime` is the PST zone file, and ntpd is running. This
explains the earlier S3 `RequestTimeTooSkewed` error from farmd after a boot.
Not changed. Proposed for the farm: start the worker's farmd only after ntpd
reports a stepped, synchronised clock (`ntpq -c rv` has `sync_ntp`).

## Not confirmed

Neither the operator's report nor the journals show any of the following, so
they stay open:

- Quality, continuity and loudness of the speaker output (only "audio from the
  speakers" is reported).
- Headphone output and jack detection (`linuxdrv_jack0` registers; nothing
  exercised it).
- Microphones (record PCMs 7 and 10 were not opened).
- USB through the T2 virtual host controller, the camera, and the keyboard and
  trackpad input path (VHCI was not started in the operator's run).
- Performance, latency and sustained playback; the cursor numbers above show
  the stall that fix 1 addresses.
- Repeated load/unload cycles on hardware (one cycle is recorded).
- aarch64 (the machine is x86).

## What the agent did on the Mac

Read only, except for one change. All access was by SSH as the normal user,
with `sudo -n` used only to read root-owned journals and logs.

- Read: `date`, `uptime`, `last reboot`, `bectl list`, `kldstat`, `uname -a`,
  `zpool status`, `zfs list`, `dmesg`, `/var/log/messages`, `/boot/loader.conf`,
  the retained journal directories and their archives (copied to the agent's
  host for reading).
- **One change:** the ZFS snapshot `zroot/ROOT/default@pre-t2-trials-20261227`
  (empty, taken at about 22:47 before the instruction to stand down arrived).
  It is harmless and may be destroyed by the operator; the agent left it.
- Not done: no boot environment was activated, no reboot, no module loaded or
  unloaded, farmd not touched, no file in the retained artifacts changed.
