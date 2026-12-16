# 1.6.1 feature parity with 1.5.1

`scripts/feature-parity.py check release/parity-1.5.1.json` passes. The record accounts for all 29
capabilities 1.5.1 shipped:

- **4 results:** the images, the trace images, the Secure Boot bundle and the feeds
  ([assets.md](assets.md)).
- **2 waivers for retired features:** the live desktop and the graphical installer (operator decision,
  2026-12-11).
- **23 operator waivers of 2026-12-16:** the operator validated the platforms on the release candidates
  without another physical run of the final images, because the last changes were small and incremental.
  Each waiver names its evidence: the physical installs in [hardware.md](hardware.md), the unchanged
  1.5.1 boot media (`scripts/media-layout.py`), and the portable tests that pass at `2b746dea`.

QEMU installs of the final images (UEFI with VirGL and checkouts, BIOS, GELI, USB-disk boot, the
Extensions menu, shared-disk modes, and arm64 under EDK2) were still running at publication. Their
results are recorded here when they finish and do not change what was published.
