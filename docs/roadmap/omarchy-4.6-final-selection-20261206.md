# Final Omarchy 4.6 selection for planned Daemonarchy 1.6

- **Status:** active
- **Scope:** development selection; native package, desktop and final-media acceptance pending.
- **Owning queue item:** [SYNC-001](active-work.md#sync-001-synchronize-final-omarchy-v460-and-freebsd-current-source-and-ports-for-16)
- **Completion / archival evidence:** [Source import audit in PR #9](https://github.com/jordanhubbard/omarchy/pull/9) and [focused compatibility controls in PR #8](https://github.com/jordanhubbard/omarchy-freebsd/pull/8); native package, desktop and final-media acceptance remain pending.
- **Related platform work:** [SPARK-001](release-1.6.0.md).

The operator confirmed on December 6 that Daemonarchy 1.6 uses FreeBSD CURRENT and final Omarchy 4.6. The audit found that the previously staged package was `omarchy-4.6.0.r1_4`, pinned to upstream 4.6.0-rc1. Final upstream 4.6.0 is 372 commits beyond that selected RC1 revision. The older [November 27 selection](rc1-upstream-selection-20261127.md) and all package/image observations retain their original source identities.

| Input | Selected revision or review | Scope |
| --- | --- | --- |
| FreeBSD source | `6cbe1e6a71567c05f7ec119775a60a51a9968f18` | FreeBSD 16.0-CURRENT, ABI `1600032`; unchanged matched source selection. |
| Upstream Omarchy | [`v4.6.0`](https://github.com/omacom/omarchy/releases/tag/v4.6.0), peeled `1b37ae97a9c2f52ed8ad156182f6b6505175d10e` | Exact final upstream release; no moving branch selection. |
| Owned Omarchy | `3d897781b81579154f993e3bef3738ebb865fd9e`, [PR #9](https://github.com/jordanhubbard/omarchy/pull/9) | Reviewed merge preserves upstream and owned histories. |
| FreeBSD compatibility | `4b1fd0708d2ebaaf136e6fd1fcf6b1b0bcc78b37`, [PR #8](https://github.com/jordanhubbard/omarchy-freebsd/pull/8) | Restore the native Handbook menu and exclude the unqualified passwordless-login indicator. |
| Ports | `fd03c10003d92d3d9fa68308b6498f20a8bb4183`, [PR #156](https://github.com/jordanhubbard/daemonarchy-ports/pull/156) | Final version and immutable distfiles, native greeter retention, patch and file-list updates. |
| Installed acceptance | [PR #465](https://github.com/jordanhubbard/daemonarchy/pull/465) | Require absence of commands retired by the selected version; retain refusal checks for shipped unsupported commands and cover the new passwordless-login setup command. |

## Source and adaptation evidence

Complete Git-tree comparison covers 2,223 upstream-changed paths and 72 owned paths. Ten paths overlap. Two manual resolutions retain bounded session preparation alongside upstream shutdown-cover handling and retain both sets of English labels. Upstream bytes, modes and deletions outside owned changes, and owned bytes and modes outside upstream changes, match exactly.

Focused Linux aarch64 controls cover platform detection, translations, session exit and configuration against exact December 2 upstream package recipes. The original CLI run reached a missing-font failure on the controller's ImageMagick build, which lacks Fontconfig support. Its unchanged failing assertion passes with the shipped font supplied through a private ImageMagick type configuration; no full CLI pass is inferred.

The original compatibility controls reproduce the missing Handbook row and unqualified passwordless-login indicator. Both focused controls pass after the source repair, including repeated menu adaptation and saved indicator settings. BSD sed/tar and native-only cases still require FreeBSD execution. All 14 original port patches apply with zero fuzz on the controller after the reviewed context changes. Native construction, stage/plist QA, package consumers, rendered desktop and required broader regression/security gates remain open.

The first final-source native producer reached stage QA after successful checksum, extraction, patch, compile and stage steps. The unchanged QA rejected Linux splash executable interpreters and the new idle helper's Python path. The follow-up source excludes only the Linux boot/login programs and configuration under `default/splash`, retaining `default/splash/ui` for the actual desktop startup cover. The selected native Python now serves both the helper shebang and its QML launch command. Focused native controls fail on the old interpreter path and pass on the corrected helper and launcher; the original shebang function likewise rejects the baseline fixture and accepts the corrected fixture. All original complete stage/plist QA remains mandatory in the fresh producer. No ignore flags or native build-user changes were introduced.

Final upstream replaced SDDM with a Linux greetd flow. The FreeBSD port retains only its previous 12 SDDM theme/configuration inputs from the immutable older source, then applies the existing native greeter patch. The desktop otherwise selects final 4.6.0. Native snapshots continue to use bectl; Linux Snapper configuration stays guarded. No upstream Linux GPU driver or firmware procedure is treated as FreeBSD hardware qualification.

## Physical ASUS target discovery

The operator-designated target reports ASUS ProArt P16 H7607BA, board revision 1.0 and Insyde BIOS H7607BA.303. Windows 11 ARM64 reports 18 CPU cores, the N1X GPU `10de:2e06`, NVIDIA I2C controllers `NVDA0200`, MediaTek MT7925 Wi-Fi and a 512 GB Samsung NVMe system disk. SMBIOS reports 24 GiB installed memory; Windows exposes 15,999,098,880 bytes. The source of that difference requires firmware memory-map evidence and is not asserted to be a GPU reservation. Secure Boot is disabled at this observation.

These are read-only Windows discovery results. They establish neither a FreeBSD boot nor display/input/network/storage acceptance. Upstream's ASUS H7407BA-specific quirks must be reviewed individually against this H7607BA; a shared N1X detector does not make the two boards interchangeable. No Windows, firmware, boot-policy or disk changes were made. Physical console/recovery, installation-media and destination-disk choices remain separate acceptance prerequisites.

## Release boundary

Keep the completed unsigned QA receipts bound to their original RC1 package and image bytes. Rebuild the changed package closures through the original native workflow, reuse qualified unchanged products subject to its normal archive/dependency checks, and generate new image evidence for the final selection. Complete the existing install/desktop/update/recovery, integrity and signing gates before publication. The release-manager GO remains recorded; no signing or publication is claimed here. The Bazel/Nix transformation remains planned for 1.7.
