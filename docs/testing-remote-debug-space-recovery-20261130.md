# Approved debugger recovery on full storage

This planned 1.6 development change keeps an approved SSH attachment usable
when the debugger's state filesystem runs out of space. It also ends the
current command tree when its attachment lease expires. These are native
FreeBSD ARM64 results, not physical Pi4 or release-image acceptance.

## Failure and behavior

During physical Pi4 bring-up, a diagnostic archive exhausted temporary storage.
The old ForceCommand could not create its attachment marker, so an otherwise
approved agent could not reconnect to recover space. The candidate reserves
256 KiB in a private, fully written random-data file while at least 1 MiB is
available. Random bytes prevent filesystem compression from eliminating the
reserved allocation. An approved attachment may reclaim that file if its
bookkeeping write fails; it must create its marker and heartbeat before running
the requested command. Healthy reconnects replenish the reserve. Recovery never
deletes user files or permits a command without attachment tracking.

Only an active grant and an owned, regular, single-link, mode-0600 reserve of
the exact expected size permit reclamation. A symlink or malformed reserve
fails closed. Unknown keys, console approval, host pins and explicit Unpair
retain their existing boundaries. Optional progress publication follows
attachment bookkeeping, so its failure cannot consume the recovery path first.

The original native lease test exposed a second problem: signaling its forced
shell alone could leave a foreground `sleep 300` alive while the shell deferred
its trap. Both the unchanged baseline and an earlier candidate printed their
PASS message but then exited 124 at the original timeout. Those are failures.
The candidate rechecks the exact private helper command, snapshots that
attachment's current descendants using FreeBSD `ps -D down`, and sends HUP to
the collected process IDs. It does not signal a whole login session or a reused
PID whose command no longer matches the helper.

## Native checks

On a fresh 4-CPU, 4-GiB FreeBSD ARM64 VM accelerated on an ARM macOS host:

| Check | Bound | Result |
| --- | --- | --- |
| `bash tests/remote-debug-progress.sh` | 180 s | Exit 0 |
| `bash tests/remote-debug-space.sh` as root | 180 s | Exit 0 |
| Original `bash tests/remote-debug-session.sh` | 300 s | Exit 0 |
| Original `bash tests/remote-debug-lease.sh` | 300 s | Exit 0 |
| Original `bash tests/remote-debug-background.sh` | 300 s | Exit 0 |
| `bash tests/remote-debug-cli.sh`, separate case | 180 s | Exit 0 |

The first five commands completed in 154.88 seconds within the unchanged
600-second campaign bound. The separate CLI command completed in 0.16 seconds.
The new storage test fills only a separate 2-MiB tmpfs, verifies actual ENOSPC,
and exercises real pinned SSH: unknown-key refusal without reserve consumption,
tracked approved recovery, reserve replenishment, symlink refusal and Unpair.
Package-provider rows and mount tables are identical before and after each
case. No native test assertion was deleted or deadline increased.

Two stale portable fixtures were corrected: the progress unit replaces the
out-of-scope diagnostics collector with a no-op; the CLI's mocked successful
listener start creates the active grant that the actual implementation creates.
The latter failed on the unchanged base as well. All original assertions remain.
The production helper and the five previous native test bodies were hash-checked
unchanged before the separate CLI case. Earlier failed cases and original source
archives are retained, including the misleading PASS-before-timeout results.

The source-and-result archive contains 48 regular files. Every file and the
complete archive were independently reopened and hash-checked on a second
physical host. The VM then shut down with all buffers synced, QEMU exit 0, and
unchanged source/ancestor images, in 953.99 seconds of its original 1,800-second
allocation. Exact hashes and bounds are in the
[development record](../verification/remote-debug-space-recovery-20261130.json).

## Remaining acceptance

The candidate is separate from the already-built R14 Pi4 image. The running
Pi4 still has the old helper and requires console cleanup; this test does not
claim it was repaired remotely. Read-only or otherwise unwritable storage,
physical reboot/resume, interrupted writes, current packaged-image integration,
and complete DEBUG-002/release acceptance remain separate gates. The retained
native evidence is not a canonical Literate AI lifecycle receipt.
