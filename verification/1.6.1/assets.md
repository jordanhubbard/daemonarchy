# 1.6.1 release assets and feeds

Recorded 2026-12-16 from the staged assets. The hashes were recomputed on sparky, independently of the
build workers, and every `.sha256` file passed `sha256sum -c`.

| Asset | Bytes | SHA-256 |
| --- | ---: | --- |
| `daemonarchy-1.6.1-aarch64.iso.xz` | 643745136 | `aa0fc1b5bc688dd54758cf67d1b7f92d4603a3262cd7f7c5e5b8b297cefe7ab1` |
| `daemonarchy-1.6.1-aarch64.iso.xz.sha256` | 99 | `abdfd9fa35910efd8e832c43d06df591f373505e3632358827d06dea86e9a54d` |
| `daemonarchy-1.6.1-amd64.iso.xz` | 1248538080 | `5ee3fafa98e9e3bc927fc607f5e122ef4a98767cf6378ca4df5a9dc7c997a7a2` |
| `daemonarchy-1.6.1-amd64.iso.xz.sha256` | 97 | `d55cc54208090b8520f957ca05f8901fde5c5e92b90589a78cee94a2ebc155c0` |
| `daemonarchy-1.6.1-boot.txz` | 10547444 | `655e6d7553abecaf29415c9a761b5ef22d738f08d89ad4b66b665b2c95706a6b` |
| `daemonarchy-1.6.1-boot.txz.sig` | 512 | `98ed1c363adb06522d1709b5bbdcfe38e96a48f2c1a4fa654aa977fdea7e03ba` |
| `daemonarchy-1.6.1.der` | 1413 | `ee140e7a68d566d37a96ea49ac68238d2e039c1172eb896ab69bff189d70b733` |
| `daemonarchy-1.6.1.pem` | 1968 | `26009db078d352318c06f1ea5cf7b5650dfd32137518f3a6fecd20802de2fb79` |
| `daemonarchy-hwtrace-1.6.1-aarch64.img.xz` | 15247148 | `3fcf1e5c2d4118ed8168b706b14081ecc137f2747c89562b2bb99a2370acfcf8` |
| `daemonarchy-hwtrace-1.6.1-aarch64.img.xz.sha256` | 107 | `6cd26de1edd5955ea68c6dfcbb34f9197a9dc1d049a1a17b772444c0d95f069a` |
| `daemonarchy-hwtrace-1.6.1-amd64.img.xz` | 20245872 | `a757a3e4b9769fd79ea8a5a7f34c0979fd1f7feb034e19d62864f2ba22bb9fb6` |
| `daemonarchy-hwtrace-1.6.1-amd64.img.xz.sha256` | 105 | `fb318fa9cb1af826c1e0c327597b62dc4f3c8a1b7bfffbc025bc12875ba32cc2` |
| `daemonarchy-rpi5-1.6.1-aarch64.iso.xz` | 639776104 | `45f323ae9013d7ad4c610cbc2a4f0d53088d5cb5c00cfd3cab402b0e26bb40eb` |
| `daemonarchy-rpi5-1.6.1-aarch64.iso.xz.sha256` | 104 | `6d12f6572909f9fc364ebdf4a3149b016ef37b2dbfc04c19f6e6ead45558c5a2` |

Build provenance (each image built natively from product `2b746dea` with the signed r4 feeds and
`REQUIRE_PACKAGE_MIRROR=yes`):

- **amd64 r9 (madmax):**
  - `build-iso.sh` and `master-release.sh verify` passed.
  - `media-layout.py` found no regression against `release/media-baseline/daemonarchy-1.5.1-amd64.json`.
  - A QEMU boot smoke reached the installer's serial `login:` and the welcome screen.
  - Raw ISO `4ada7a34…`.
- **aarch64 r6, Pi 4 and generic (sparky):**
  - Verify passed.
  - `media-layout.py --require-pi4-esp` found no regression: 16 pftf files plus `BOOTAA64.EFI`.
  - A QEMU boot smoke reached the installer login.
  - Raw ISO `c8495f8d…`.
- **rpi5 r5 (sparky):**
  - Verify passed.
  - `media-layout.py --require-pi5-esp` found no regression (`config.txt` `ece3612b…`, `RPI_EFI.fd` `fda5ef5a…`).
  - A QEMU boot smoke reached the installer login.
  - Raw ISO `45b66f30…`.
- **What every ISO carries:**
  - The product's `disk-layout` and `daemonarchy-linux-cuda` from `2b746dea`.
  - `omarchy-4.6.0_5`, byte-identical to the signed feed.
  - Its feed's `checkouts.json`, byte-identical to the signed one.
  - The repository tag `packages-16-<arch>-1.6.1-r4`.
- **Trace images:** built in the same guests from the r9 and r6 ISOs' kernel and loader, with the `step_hwtrace` commands (`-V 1.6.1 -Z`, no keys).
- **Boot bundle:**
  - The amd64 ISO embeds the bundle `655e6d75…`.
  - Its `.sig` verifies with `openssl dgst -sha256 -verify` against the certificate's public key.
  - The PEM is byte-identical to 1.5.1's. The DER is derived from it and equals 1.5.1's DER.
  - The certificate is valid until 2036-10-21.

Feeds (GitHub releases, none draft or pre-release; each asset's name and size match the local signed
files; `packagesite.pkg` downloaded from GitHub is byte-identical to the local copy for both architectures):

- `packages-16-amd64-1.6.1-r4` (30 assets), `checkouts-16-amd64-1.6.1-r4` (8)
- `packages-16-aarch64-1.6.1-r4` (30 assets), `checkouts-16-aarch64-1.6.1-r4` (8)
- `extensions-16-amd64-1.6.1` and `extensions-16-aarch64-1.6.1` (12 assets each: five signed extensions
  and the signed index)

The feeds were signed on madmax in the operator's key window: both architectures exited 0 with
"both feeds signed and verified".
