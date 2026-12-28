# Apple T2 audio: hardware and Linux driver compatibility, 2026-12-25

- **Status:** partial
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** hardware investigation recorded below; built-in speaker, microphone and headphone-jack playback remain unqualified.

Status: investigated on a MacBookPro16,1 running FreeBSD 16.0-CURRENT. Built-in
speaker, microphone and headphone-jack playback are not qualified or working.
This is a driver gap, not an audio mixer or default-output selection fix.

## Observed hardware

`pciconf -lv` reports Apple audio PCI function `106b:1803` without an attached
driver. `/dev/sndstat` lists only six ATI R6xx HDMI playback devices, `pcm0`
through `pcm5`, with `pcm0` the default. There is no Apple PCM device to open
for the internal speakers or the 3.5 mm jack. No successful audible test of
either output is claimed. This confirms the existing
[MacBook sound limitation](../application-note-macbookpro16-1.md#sound).

## Linux driver route

The [upstream Apple BCE driver](https://github.com/t2linux/apple-bce-drv/tree/c7448ca0a58299a78836969ddd3b43761ffac6b1)
was inspected at commit `c7448ca0a58299a78836969ddd3b43761ffac6b1`.
Its Makefile links BCE transport, VHCI and audio into one `apple-bce.ko`.
`apple_bce.c` registers PCI function `1801`; `audio/audio.c` registers `1803`.
The audio sources use ALSA card/PCM objects and callbacks, including
`snd_card_new`, `snd_card_register`, `snd_pcm_new`, `snd_pcm_set_ops` and
`snd_pcm_period_elapsed`. This is a source-level dependency inventory, not an
undefined-symbol report from a built Linux module.

The [newer upstream T2 driver stack](https://github.com/t2linux/linux-t2-patches/blob/main/1001-Add-t2bce-driver-stack.patch)
also separates transport and audio. That is another candidate to pin and
evaluate; no binary or runtime qualification of that stack was performed.

The current [Linux driver loader](linux-driver-loader-spec.md) can parse and
relocate ELF modules, but its existing providers do not implement the ALSA
card/PCM calls above. `pkgs/kernel/linuxdrv/include/linuxdrv_pci.h` and
`kbi_pci.symbols` declare a PCI facet; there is no implementation of
`linuxdrv_pci_register_driver` in the current provider sources. The
`devm_snd_*` and `snd_soc_*` entries in `linuxdrv_platform_of_kbi.c` are
zero-return stubs, not a sound subsystem. Successful symbol lookup against a
stub would not demonstrate a working driver or playback.

No unsupported Linux audio module was inserted into the running kernel. The
older combined driver would also need ownership coordinated with native
`apple_bce`, which currently owns the transport used by the keyboard, trackpad
and camera. Loading a second driver is not an independent audio-only test.

## Required implementation and acceptance

1. Pin an externally built Linux T2 module set and its Linux ABI/configuration,
   record its exact undefined symbols and data-structure requirements, and
   reject unsupported imports before invoking module initialization.
2. Implement the reusable PCI binary interface and an ALSA card/PCM provider
   backed by FreeBSD sound(4), including real buffer allocation, DMA, interrupts,
   stream position, period notifications, start/stop and cleanup. Keep this
   interface in the BSD compatibility layer; retain GPL driver binaries as
   separate packages under the existing loader policy.
3. Define one owner for the BCE PCI function and queue transport. Either provide
   an audited transport interface to a split audio module or qualify a complete
   Linux transport replacement, including keyboard/trackpad and camera regressions.
4. Verify enumeration of an Apple PCM device, its speaker/jack routes, channel
   mapping and gain control. Then perform a short, low-level diagnostic tone
   test and obtain actual listening confirmation. A successful write to an HDMI
   device, an ELF load, or a new PCM node alone does not establish audible
   playback. Speaker processing and model-specific tuning are additional work.

Until those steps pass on the real hardware, retain the unsupported status for
both speakers and headphone jack.
