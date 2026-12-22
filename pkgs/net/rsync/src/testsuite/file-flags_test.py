#!/usr/bin/env python3
# Test the FreeBSD "File system flags" patch: --file-flags and the
# --force-change / --force-uchange / --force-schange family.
#
# --file-flags copies a file's BSD st_flags (chflags(2)) to the receiver.
# --force-change lets the receiver update or delete a file/dir whose
# immutable flag would otherwise make the operation fail with EPERM.
#
# Both need a chflags(2) platform AND a filesystem that actually stores the
# flag, so everything here is gated behind a set-then-clear probe: ZFS, for
# instance, keeps the system flags (schg/sappnd) but rejects the user ones
# (uchg/uappnd), and a non-root run or securelevel >= 1 can set neither.

import atexit
import os
import stat

from rsyncfns import (
    FROMDIR, SCRATCHDIR, TODIR,
    makepath, run_rsync, test_fail, test_skipped,
)


if not hasattr(os, 'chflags'):
    test_skipped("no chflags(2) on this platform")

vv = run_rsync('-VV', check=True, capture_output=True).stdout
if '"file_flags": true' not in vv:
    test_skipped("rsync is configured without file-flags support")


# --- flag probing ----------------------------------------------------------

def clear_flags_tree(top) -> None:
    """Drop every st_flag under `top` so the tree can be rewritten/removed.

    Registered with atexit as well as called between sub-tests: an immutable
    file left behind would defeat not just this test's cleanup but the
    runner's removal of the whole scratch directory.
    """
    for root, dirs, files in os.walk(top, topdown=False):
        for name in files + dirs:
            try:
                os.chflags(os.path.join(root, name), 0)
            except OSError:
                pass
    try:
        os.chflags(top, 0)
    except OSError:
        pass


atexit.register(clear_flags_tree, SCRATCHDIR)

makepath(FROMDIR, TODIR)


def probe_flag():
    """Return (flag_bit, name) for an immutable flag this filesystem stores,
    or (None, None).  Must survive a set *and* a clear: securelevel >= 1
    makes the system flags one-way, which would strand the scratch tree."""
    probe = SCRATCHDIR / '.flagprobe'
    probe.write_text('x\n')
    try:
        for bit, name in (stat.SF_IMMUTABLE, 'schg'),(stat.UF_IMMUTABLE, 'uchg'):
            try:
                os.chflags(probe, bit)
            except (OSError, AttributeError):
                continue
            if not os.lstat(probe).st_flags & bit:
                continue
            try:
                os.chflags(probe, 0)
            except OSError:
                continue        # cannot be cleared -- unusable for testing
            return bit, name
        return None, None
    finally:
        try:
            os.chflags(probe, 0)
        except OSError:
            pass
        probe.unlink(missing_ok=True)


IMMUTABLE, FLAGNAME = probe_flag()
if IMMUTABLE is None:
    test_skipped("this filesystem does not store a settable/clearable "
                 "immutable flag (tried uchg and schg)")

print(f"using the {FLAGNAME} flag")


def flags_of(path) -> int:
    return os.lstat(path).st_flags


def reset() -> None:
    """Empty from/ and to/ for the next sub-test."""
    for d in (FROMDIR, TODIR):
        clear_flags_tree(d)
        for root, dirs, files in os.walk(d, topdown=False):
            for name in files:
                os.unlink(os.path.join(root, name))
            for name in dirs:
                os.rmdir(os.path.join(root, name))
    makepath(FROMDIR / 'sub', TODIR)


# --- 1: --file-flags propagates the flag to the receiver -------------------

reset()
(FROMDIR / 'sub' / 'f').write_text("hello\n")
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)

run_rsync('-a', '--file-flags', f'{FROMDIR}/', f'{TODIR}/')
if not flags_of(TODIR / 'sub' / 'f') & IMMUTABLE:
    test_fail(f"--file-flags did not copy the {FLAGNAME} flag to the receiver")
print("ok: --file-flags propagates the flag")


# --- 2: without --file-flags the receiver keeps no flag --------------------

reset()
(FROMDIR / 'sub' / 'f').write_text("hello\n")
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)

run_rsync('-a', f'{FROMDIR}/', f'{TODIR}/')
if flags_of(TODIR / 'sub' / 'f') & IMMUTABLE:
    test_fail("plain -a propagated a file flag; --file-flags is opt-in")
print("ok: plain -a leaves receiver flags alone")


# --- 3: an immutable destination blocks an update without --force-change ---

reset()
(FROMDIR / 'sub' / 'f').write_text("new-content\n")
makepath(TODIR / 'sub')
(TODIR / 'sub' / 'f').write_text("old\n")
os.chflags(TODIR / 'sub' / 'f', IMMUTABLE)

proc = run_rsync('-a', f'{FROMDIR}/', f'{TODIR}/', check=False,
                 capture_output=True)
kept = (TODIR / 'sub' / 'f').read_text()
clear_flags_tree(TODIR)
if kept != "old\n":
    test_fail("an immutable destination file was updated without "
              f"--force-change (content is now {kept!r})")
if proc.returncode == 0:
    test_fail("rsync reported success while failing to update an "
              "immutable destination file")
print(f"ok: immutable destination blocks the update (exit {proc.returncode})")


# --- 4: --force-change pushes the update through ---------------------------

reset()
(FROMDIR / 'sub' / 'f').write_text("new-content\n")
makepath(TODIR / 'sub')
(TODIR / 'sub' / 'f').write_text("old\n")
os.chflags(TODIR / 'sub' / 'f', IMMUTABLE)

proc = run_rsync('-a', '--force-change', f'{FROMDIR}/', f'{TODIR}/',
                 check=False, capture_output=True)
got = (TODIR / 'sub' / 'f').read_text()
clear_flags_tree(TODIR)
if got != "new-content\n":
    test_fail("--force-change did not update the immutable destination file "
              f"(content is {got!r}, rsync said: {proc.stderr.strip()})")
if proc.returncode != 0:
    test_fail(f"--force-change exited {proc.returncode}: {proc.stderr.strip()}")
print("ok: --force-change updates an immutable destination file")


# --- 5: --delete needs --force-change to remove an immutable file ----------

reset()
(FROMDIR / 'sub' / 'f').write_text("keep\n")
makepath(TODIR / 'sub')
(TODIR / 'sub' / 'f').write_text("keep\n")
(TODIR / 'sub' / 'extra').write_text("gone\n")
os.chflags(TODIR / 'sub' / 'extra', IMMUTABLE)

run_rsync('-a', '--delete', f'{FROMDIR}/', f'{TODIR}/', check=False)
survived = (TODIR / 'sub' / 'extra').exists()
if not survived:
    clear_flags_tree(TODIR)
    test_fail("--delete removed an immutable file without --force-change")
print("ok: --delete alone leaves an immutable file in place")

# Same tree, now with --force-change: it must go.
proc = run_rsync('-a', '--delete', '--force-change', f'{FROMDIR}/', f'{TODIR}/',
                 check=False, capture_output=True)
still_there = (TODIR / 'sub' / 'extra').exists()
clear_flags_tree(TODIR)
if still_there:
    test_fail("--force-change --delete did not remove the immutable file "
              f"(rsync said: {proc.stderr.strip()})")
if proc.returncode != 0:
    test_fail(f"--force-change --delete exited {proc.returncode}: "
              f"{proc.stderr.strip()}")
print("ok: --force-change --delete removes an immutable file")


# --- 6: an immutable *directory* is a documented limitation ----------------
#
# The patch clears the immutable flag on the object it is about to touch, but
# unlinking a file also needs write permission on its *parent*, and nothing
# makes an immutable parent directory mutable first.  do_unlink() in syscall.c
# says so outright:
#
#     /* TODO: handle immutable directories */
#
# So --force-change does NOT descend into an immutable directory.  This test
# pins that behaviour rather than wishing it away: if someone teaches the
# patch to handle immutable parents, this is the test that should fail and be
# rewritten into a positive assertion.

reset()
(FROMDIR / 'sub' / 'f').write_text("keep\n")
makepath(TODIR / 'sub', TODIR / 'doomed')
(TODIR / 'sub' / 'f').write_text("keep\n")
(TODIR / 'doomed' / 'inner').write_text("x\n")
os.chflags(TODIR / 'doomed' / 'inner', IMMUTABLE)
os.chflags(TODIR / 'doomed', IMMUTABLE)

proc = run_rsync('-a', '--delete', '--force-change', f'{FROMDIR}/', f'{TODIR}/',
                 check=False, capture_output=True)
still_there = (TODIR / 'doomed').exists()
clear_flags_tree(TODIR)
if not still_there:
    test_fail("--force-change --delete removed a file under an immutable "
              "directory -- immutable parents are now handled, so this "
              "known-limitation test needs to become a positive assertion")
print("ok: immutable parent directory still blocks deletion "
      "(known limitation, see do_unlink()'s TODO)")


# --- 7: the itemized output grows an 'f' column for a flag change ----------

reset()
(FROMDIR / 'sub' / 'f').write_text("hello\n")
run_rsync('-a', '--file-flags', f'{FROMDIR}/', f'{TODIR}/')

# Change nothing but the source's flags.
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)
proc = run_rsync('-a', '--file-flags', '-i', f'{FROMDIR}/', f'{TODIR}/',
                 capture_output=True)
line = next((ln for ln in proc.stdout.splitlines() if ln.endswith('sub/f')), None)
clear_flags_tree(FROMDIR)
clear_flags_tree(TODIR)
if line is None:
    test_fail("a flags-only change was not itemized at all:\n" + proc.stdout)
if 'f' not in line.split()[0]:
    test_fail(f"itemized output has no 'f' flag column: {line!r}")
print(f"ok: itemize reports the flag change ({line})")


# --- 8: a second --file-flags pass is a no-op ------------------------------

reset()
(FROMDIR / 'sub' / 'f').write_text("hello\n")
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)
run_rsync('-a', '--file-flags', f'{FROMDIR}/', f'{TODIR}/')
proc = run_rsync('-a', '--file-flags', '-i', f'{FROMDIR}/', f'{TODIR}/',
                 capture_output=True)
changed = [ln for ln in proc.stdout.splitlines() if ln.strip()]
clear_flags_tree(FROMDIR)
clear_flags_tree(TODIR)
if changed:
    test_fail("a second --file-flags pass was not a no-op:\n"
              + '\n'.join(changed))
print("ok: a second --file-flags pass is a no-op")


# --- 9: --force-change can descend into an immutable directory ------------------------------

reset()
(FROMDIR / 'sub' / 'f').write_text("old\n")
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)
os.chflags(FROMDIR / 'sub', IMMUTABLE)
run_rsync('-a', '--file-flags', '--force-schange', f'{FROMDIR}/', f'{TODIR}/')

copied = (TODIR / 'sub' / 'f').exists()
if not copied:
    test_fail("file not copied: \n")

os.chflags(FROMDIR / 'sub' / 'f', 0)
(FROMDIR / 'sub' / 'f').write_text("new\n")
os.chflags(FROMDIR / 'sub' / 'f', IMMUTABLE)

run_rsync('-a', '-c', '--file-flags', '--force-schange', f'{FROMDIR}/', f'{TODIR}/')

kept = (TODIR / 'sub' / 'f').read_text()
if kept != "new\n":
    test_fail("--force-change cannot descend into an immutable directory: \n" + kept)

clear_flags_tree(FROMDIR)
clear_flags_tree(TODIR)

print("ok: --force-change descend into an immutable directory")

