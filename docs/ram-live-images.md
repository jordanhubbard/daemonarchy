# RAM-root installer image authoring

The shared `scripts/make-ram-iso.sh` helper authors a complete, already-admitted
Poudriere live-root archive as a compressed UFS2 memory disk. It supports ARM64
EFI and amd64 BIOS/EFI media through the existing shared ISO/trace assembler.
Run it as root on an allocated FreeBSD worker so archive ownership, modes and
hardlinks survive extraction and filesystem creation. Authoring uses native
filesystem utilities and does not execute target binaries; the authoring host
and target architecture must be recorded separately.

Prepare and qualify the selected full world, kernel/modules, installer sets,
package inventory and offline repository first. This helper preserves that
input; file-presence/ELF checks are not package-closure, signature or lifecycle
admission. Record the input archive hash and retain the original bytes.

Use fresh output and work paths:

```sh
sh scripts/make-ram-iso.sh /build/live/amd64.txz DAEMAMD64 \
    /build/output/amd64.iso /build/work/amd64-ram BOOTX64.EFI bios
sh scripts/make-ram-iso.sh /build/live/arm64.txz DAEMARM64 \
    /build/output/arm64.iso /build/work/arm64-ram BOOTAA64.EFI
```

For an amd64 RAM root whose EFI loader cannot grow its initial staging area,
`RAM_EFI_LOADER_BUNDLE` selects an independently built loader for the outer
installer media. The bundle contains `loader.efi` and `selection.json`:

```json
{
  "schema": "daemonarchy/ram-efi-loader@1",
  "scope": "amd64-outer-live-media-only",
  "source_revision": "<exact 40-character FreeBSD source commit>",
  "staging_mib": 1792,
  "loader": {"bytes": 1178112, "sha256": "<exact loader SHA-256>"}
}
```

The builder checks the selected bytes and amd64 PE architecture, replaces only
the outer loader and its existing hardlinked alias, and records the selection
in `.ram.json`. The packed root and installation sets retain their own loader.
An existing Secure Boot bundle or a second test-loader override is refused;
prepare a matching signed boot selection through the existing signing workflow.
The declared reservation must exceed the packed root itself. That bound does
not prove enough room for the kernel, modules, firmware data or loader slop;
native boot and affected live-desktop acceptance remain required.

The retained RC1 controlled comparison held the native source, kernel, packed
root and VM hardware constant: a 64 MiB loader reported seven staging errors,
whereas 1792 MiB reported none and reached the RAM root and userspace. This
supports selecting that native-built loader for the next candidate; it does
not establish desktop, Secure Boot or release acceptance.

The helper requires the declared FreeBSD ABI to match the EFI selection, checks
actual kernel, shell and UZIP-module ELF machines, requires the owned brand and
profile Lua hooks, retains the complete live
root, and seeds its packaged `/var` before rc.d/var mounts writable memory.
The archive must declare its root directory explicitly. The helper applies that
entry's exact owner/group/mode because extraction can retain the staging mode.
The default ISO producer selects umask 022 for public live-root content, while
its enclosing staging directory remains private. A worker's private umask must
not become the live root's permissions.
The root inode must be owned by root and have mode 0555 or 0755; an omitted
archive root entry must not turn a private staging mode into the live root mode.
It changes the private root's fstab and appends the seed configuration; the
outer loader configuration selects `/dev/md0.uzip`. The original archive is
unchanged. Existing work, images and RAM manifests are refused and preserved.

Native UFS2 construction and read-only fsck precede LZMA UZIP packing. The
existing 4 GiB compressed-bootstrap profile and media size limits remain in
force. The shared ISO helper retains BIOS/EFI optical and USB entries on amd64,
creates a fresh declared boot identity, and appends the standard trace volume.
The `.ram.json` sibling records actual source, root, packed-root and final-image
hashes, root-directory mode/owner/group and explicitly leaves VM/install/desktop/recovery/physical/signing gates false.

For a Pi4 variant, stage the verified platform payload in the live root and
select its exact `PLATFORM_BOOT_ESP` and `PLATFORM_BOOT_ESP_SHA256`. The RAM
assembler also carries that payload, ABI and the two bound installer helpers
into the outer archive, where the shared EFI producer verifies the firmware and
loader binding. A staged payload requires its explicit pinned ESP. Native image
readback and physical boot/install acceptance remain separate checks.

Retain failed work and logs. Independently inspect the actual ISO's nested
packed filesystem, compare the complete payload and metadata, and boot the exact
result. Verify its live package inventory after the `/var` mount, read back any
same-medium diagnostic write after shutdown, and run the unchanged raw and
compressed size checks. Earlier fixtures and source images cannot qualify a
new final artifact. TCG, native hardware, manual writes and automatic diagnostic
capture retain separate evidence scopes.

The default live-root archive producer and ARM-specific kernel/package refresh
helper retain their existing roles. Final default media selection and complete
CURRENT installer qualification remain tracked in the
[1.6 release plan](roadmap/release-1.6.0.md) and
[normal tracing plan](roadmap/default-install-tracing.md).

The earlier [retained amd64 control](../verification/full-ram-live-control-20261110.json)
records native assembly, descendant-only nested-filesystem readback, EFI USB
boot, 269 live-package identities, SQLite import and same-medium trace writes.
Those runtime commands ran as root. Both owned Lua hooks survive unchanged;
returned FAT checks, raw size and compressed round-trip identity pass. Its
retained 1.5.1 world/kernel and new EFI are not final CURRENT media, and the
later root-inode defect below limits that observation. ARM use of the shared
helper, installation, desktop, signing and physical qualification remain open.
Failed incomplete inputs and host emulator aborts remain recorded.

A later BIOS run exposed a root-inode defect in that retained preparation: ISO
archive extraction omitted the root entry, leaving the private staging mode
0700. The earlier per-entry inventory excluded the root inode. Root-only package
checks passed, but non-root service execution failed. The helper now refuses
that input before filesystem authoring. Independent readback must include the
root inode, and runtime acceptance must execute as a non-root account. Retain
the original failed preparation and obtain replacement metadata from the actual
source filesystem; do not normalize ownership or permissions by assumption.

The [large BIOS handoff control](../verification/bios-large-ram-handoff-20261110.json)
reaches the kernel and native init after replacing the repeated first-GiB
bootstrap mapping with a two-GiB window. Its 269-package inventory, SQLite import
and returned manual trace files pass. The input still has the bad root inode,
and its final shutdown console oracle is missing, so full runtime qualification
remains open. The corrected native loader fits the unchanged 505,000-byte bound;
preload data outside its two-GiB kernel window is refused at handoff.

The [repaired full-root control](../verification/full-ram-root-corrected-20261110.json)
now passes actual ISO/nested-filesystem readback of 62,776 entries including the
root inode. Mode 0755, UID 0 and GID 1002 match the original ISO; both inner and
outer BIOS products match the new native build. BIOS USB boot verifies all 269
package identities and SQLite as root and UID 65534. A guest-requested shutdown
and retained VGA buffer prove the final sync, and returned-media comparison
finds only 19,892 DATRACE bytes changed. Native FreeBSD and Linux FAT checks
pass. The 2,555,396,608-byte raw image and 1,882,668,424-byte xz asset pass existing
budgets with exact round-trip identity. The same-image EFI USB regression also
passes root/UID-65534 inventory and SQLite, loader-ready/pre-exit nonce binding
through userspace kenv, synced shutdown and both returned-FAT checks. Only 20,430
DATRACE bytes change. Current-source, installation, desktop, signing and physical
gates remain open. This checkpoint does not qualify a different source/image selection.
