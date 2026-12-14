# atrtc: Leave the RTC alone on UEFI boots when its ports are taken

Status: PREPARED, HELD. Do not submit until the MSI hardware result for
daemonarchy-src PR #46 (hwtrace dev10, product PR #116) is in.

- Patch: `0001-atrtc-Leave-the-RTC-alone-on-UEFI-boots-when-its-por.patch`,
  against FreeBSD main 8fa55fdcae4 (local branch
  `upstream/atrtc-uefi-port-conflict` in ~/Src/daemonarchy-src).
  It is the downstream fix with the boot-trace instrumentation removed.
- Build: amd64 GENERIC kernel builds with no warnings on 8fa55fdcae4.
  checkstyle9.pl: 0 errors, 0 warnings.
- Evidence so far (dev8 on the MSI, recorded in
  https://github.com/jordanhubbard/daemonarchy/blob/work/msi-hwtrace-dev10/docs/testing-msi-dev10-20261028.md):
  stock UEFI boot hangs at `attach atrtc0@acpi0`; with hw.atrtc.enabled=0
  it reaches init and efirtc0 provides the time. devinfo from DUMPS/0002
  shows acpi0 (system resources) owning I/O port 0x70 as a single byte,
  so atrtc's 0x70-0x71 allocation fails ("Couldn't map I/O"), after which
  the stock driver programs the RTC anyway.
- Missing: a hardware run showing that the patched driver, with no
  tunables, reaches init on the MSI. Then submit as a GitHub PR to
  freebsd/freebsd-src (small, one file) with that result.

Suggested PR title: "atrtc: Leave the RTC alone on UEFI boots when its ports are taken".
Override: hw.atrtc.force_on_conflict=1. BIOS boots and i386 unchanged.
