# 1.6.2 release assets and feeds

Recorded 2026-12-18 from the staged assets (18 files). The hashes were recomputed on sparky, independently of
the build workers, and every `.sha256` file passed `sha256sum -c`.

| Asset | Bytes | SHA-256 |
| --- | ---: | --- |
| `daemonarchy-1.6.2-aarch64.iso.xz` | 964774976 | `ac3d1f163ab11ab78be93710b1b87305262d057350f813841d9d3fc7d9acdb4b` |
| `daemonarchy-1.6.2-aarch64.iso.xz.sha256` | 99 | `5f3033a4bb57f192c68f0d1e75aa9c133c4dcefc52bc2e6de3711ded850869a0` |
| `daemonarchy-1.6.2-amd64.iso.xz` | 1574225996 | `146c6d96c229e4a2c6d153f5d78d29f6b460513c525b8f135c0bbf84c94a8734` |
| `daemonarchy-1.6.2-amd64.iso.xz.sha256` | 97 | `ba3cbd5979a2ee06a7d1150fcf0c55bda595fc609c593b444e431d47fa4d317d` |
| `daemonarchy-1.6.2-boot.txz` | 10548424 | `e9e4572354f649fd281325f4fdae99acc38101279dd184dfaacfb340503c9f8a` |
| `daemonarchy-1.6.2-boot.txz.sig` | 512 | `e266a0fcbf7da2e9931798ed8a30901f955ca8a6181a02d8767bc06ea446c3ec` |
| `daemonarchy-1.6.2.der` | 1413 | `ee140e7a68d566d37a96ea49ac68238d2e039c1172eb896ab69bff189d70b733` |
| `daemonarchy-1.6.2.pem` | 1968 | `26009db078d352318c06f1ea5cf7b5650dfd32137518f3a6fecd20802de2fb79` |
| `daemonarchy-base-1.6.2-aarch64.iso.xz` | 750378644 | `98f98ea00203e69543bdbb661cbc0978c0380495262f7b4a4022b0e075cdadb8` |
| `daemonarchy-base-1.6.2-aarch64.iso.xz.sha256` | 104 | `7e6bb809a1ed04b92845c71de48f79b8155c6940267e32c9279b85563c7082a3` |
| `daemonarchy-base-1.6.2-amd64.iso.xz` | 820321760 | `4e9c211d897a036cbddaacca3b2542181055000fb2dad1e5c2fcb1aeb9a6c0a0` |
| `daemonarchy-base-1.6.2-amd64.iso.xz.sha256` | 102 | `1d50c5f52fff4b380366ba68b148f9dfd1a7a9b8e6cb6a3c803ead09659d45de` |
| `daemonarchy-hwtrace-1.6.2-aarch64.img.xz` | 15248264 | `2485d09590ce4e2743276b95f2182c86608af78ea853bb92b003e7ac3f521de2` |
| `daemonarchy-hwtrace-1.6.2-aarch64.img.xz.sha256` | 107 | `5bfde63a4630a82410f8378b844e8ee967b4b8a7f60ac85c10846cbd307ecec8` |
| `daemonarchy-hwtrace-1.6.2-amd64.img.xz` | 20243508 | `026d9d9a411896cfd7ec2ab68bb17484851d06894a1ab6904c8bae0e75e3e1ef` |
| `daemonarchy-hwtrace-1.6.2-amd64.img.xz.sha256` | 105 | `45221e2e13e173316cd3fdb96ccda0053a198b78c77ce9637f2d96873f1df493` |
| `daemonarchy-rpi5-1.6.2-aarch64.iso.xz` | 960834824 | `cdcc1ab19de82b5190479b4a2cf95f3ce40cedcf59478907c69c227755f8db82` |
| `daemonarchy-rpi5-1.6.2-aarch64.iso.xz.sha256` | 104 | `7d17326738a9dfeee40c38ee1f399d5b4ae14f55d2dbaea47d8b033f1a1fcb3e` |

Build provenance:

- **Inputs unchanged since 1.6.1.** daemonarchy-ports `233fbf92` (`release/1.6.1` and `release/1.6.2` are the same
  commit), daemonarchy-src `6cbe1e6a`, the kernel and loader inputs, and `secureboot/*`.
- **Desktop images (amd64, aarch64, Pi 5).** Built natively on msibsd (amd64) and the aarch64 builder VM with
  `build-iso.sh`, from the signed `packages-16-ARCH-1.6.1-r4` and `checkouts-16-ARCH-1.6.1-r4` feeds and the two
  `1.6.0-upstream` closure shards (`REQUIRE_PACKAGE_MIRROR=yes`). They also carry the base-profile closure
  (`bazel9` 9.3.3, git, sudo and their dependencies) on the ISO's own repository.
- **Base images (`daemonarchy-base`, new in 1.6.2).** `IMAGE_PROFILE=base`: FreeBSD plus the developer tools in
  `base.packages`, no desktop. The aarch64 base image is the earlier `daemonarchy-1.6.2-r2` build byte for byte.
- **Media layout.** `media-layout.py` found no regression against the 1.5.1 baselines for amd64, aarch64
  (`--require-pi4-esp`) and Pi 5 (`--require-pi5-esp`).
- **Trace images.** Built from the final ISOs' own kernel and loader with `build-hwtrace-image.sh -V 1.6.2 -Z -a ARCH`;
  they carry no keys.
- **Boot bundle.** `daemonarchy-1.6.2-boot.txz` is the signed 1.6.1 bundle re-labelled to 1.6.2 (only `release` in
  `bundle.json` differs) and signed once through `boot-relabel-window.sh`. `openssl dgst -sha256 -verify` against the
  certificate's public key printed "Verified OK". The PEM is byte-identical to 1.6.1's and the DER equals 1.6.1's.
  The amd64 desktop and base ISOs embed exactly this bundle, signature and certificate.
- **Feeds.** The application and checkout feeds are the published, signed `packages-16-ARCH-1.6.1-r4` and
  `checkouts-16-ARCH-1.6.1-r4`; they are reused, not re-signed. `extensions-16-amd64-1.6.2` and
  `extensions-16-aarch64-1.6.2` (12 assets each: five signed extensions and the signed index) were signed with the
  pinned 1.6.1 key through `extensions-window.sh`; all ten bundle signatures equal the published 1.6.1 ones.
