# Ports Nix glue check and the aarch64 diagnoses

Nix glue (`build/nix/ports`): `ORIGIN_PKG` and the ports index no longer list the excluded origins (source wins over ports), so
`nix_ports` / `names_of` skip rows of origins the monorepo does not carry; before this, a row of an excluded port was a KeyError at load.
The wiring edits of `extensions.bzl` and `nix_port.bzl` are now `replace_text` rules of the `ports-build` slice (a re-import no longer
reverts them). Check: `bazel query //build/nix/ports:all` on amd64 (Bazel 9.3.3) loads every row and lists the targets (log of the run:
exit 0). `build/tests/test_ports_glue.py` and `test_monoimport.py` pass. Two table rows name ports that are not in ports.list
(sysutils/bhyve-firmware, x11-fonts/noto-basic); they are skipped.

aarch64 failures of the previous run, cause and re-run (VM, private tool root in ~/ptools/root):
- devel/pkgconf, devel/pcre2, security/libsodium: `port_build: tool 'meson' is not provided by a toolchain port`. Cause: meson was not usable in the action
  (its Python modules and the action PATH were the private tool root's, which Bazel actions do not see without
  `--action_env`). With PATH, LD_LIBRARY_PATH and PYTHONPATH passed through `--action_env`, all three build and are hash-identical
  between daemonarchy-ports and the monorepo (pkg.root file hashes and plist: pkgconf 27, pcre2 244, libsodium 86 entries).
- devel/automake: still fails in both trees, `configure: error: The installed version of autoconf does not work.` Cause: the autoconf
  unpacked into the private root has `/usr/local/...` paths compiled in (autom4te, m4sugar, trailer.m4) and is not relocatable. It
  needs a real install; no workaround applied (sudo not used on the VM). Not a monorepo difference: the baseline fails the same way.
