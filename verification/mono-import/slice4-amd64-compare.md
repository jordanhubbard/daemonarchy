# Slice 4 (usr.bin, usr.sbin, libexec, secure) output comparison, amd64

Method (not a staged-tree `monoimport.py stagecmp`): daemonarchy-src at 13cef3b59 was built for the 610 slice 4 member targets
with `--config=freebsd --//sysroot:hermetic_link=false` (the monorepo `.bazelrc` default); the monorepo was built at main
(`//:world`, then the seven returned programs separately). For each target the built output file under the source layout is
compared with the one under the mapped layout (`slice4-target-pairs.tsv`, produced by `monoimport.py map`):

1. SHA-256 equal: identical.
2. ELF files that differ: `llvm-objdump -d` with addresses, immediates, symbol offsets and comments removed; equal instruction
   streams are "code-identical" (the bytes differ in data layout, because the embedded source paths have other lengths).
3. Non-ELF files that differ: equal strings that contain no `/` is "path-only".
4. Anything else: different.

Tool: `slice4-compare.py PAIRS SRC_BIN MONO_BIN`. Results: `slice4-amd64-compare.txt` (603 pairs of the first build, 7 missing then),
`slice4-amd64-compare-7returned.txt` (the seven programs #760 returned to `//:world`).

| Result | Targets |
|---|---|
| byte-identical | 468 |
| code-identical (paths only) | 131 |
| different | 4 (first build) |
| not built in the monorepo at that head | 7 (kdump, opensm, bhyve, bhyveload, bsnmpd, fstyp, wlanstat; in `world_exclusions.txt` then) |

The 4 different (first build) are sshd, inetd, rpcbind and ypserv, and of the seven returned programs opensm and bsnmpd differ.
All six, and sshd-session (whose instruction stream is equal but whose data differs), contain `hosts_ctl`/`hosts.allow`/`libwrap`
strings in the src build and none in the monorepo build (checked with `strings -a`): the decided removal of libwrap and
`-DLIBWRAP`/`-DTCP_WRAPPER` (tcp_wrappers is left behind). The removed code itself was not diffed.
ntpd and auditdistd differed in bytes but their instruction streams are identical after normalisation (145,748 and 17,953
instructions), so for those two the difference is only data layout, consistent with the changed path lengths.

The other five of the seven programs #760 returned to `//:world` (kdump, bhyve, bhyveload, fstyp, wlanstat) are byte-identical
or code-identical, see `slice4-amd64-compare-7returned.txt`.

Not covered: non-program outputs (man pages, configuration files, libraries other than member targets), which `//:world` stages;
the kernel and LLVM; aarch64 (see the aarch64 file when present). The 603 pairs were compared against the monorepo build of main
c569e0e5, the seven against main 5153caf7.
