# Default-enabled closure of the base and desktop manifests

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; this is the first table, from main at `713aed8ab` on 2026-12-21. It is complete when every row reads `in monorepo`, `unpacked`, `fetch-pin` or `wrapper` with owner `main`, and regenerating it shows no entry in section D of [default-closure-unmet.txt](default-closure-unmet.txt)
- **Related:** [required closure](monorepo-closure.md), [distribution manifests](distribution-manifests.md), [import status](monorepo-import-status.md), [language-ecosystem lockfiles](language-ecosystem-lockfiles.md), [recorded lists](default-closure-unmet.txt), [Python removal](python-removal.md)

## Verification note (2026-12-24)

The tables below are the first table of 2026-12-21 (main at `713aed8ab`) and are not refreshed: `build/closure/default_closure.py` was retired on 2026-12-24 ([python-removal](python-removal.md); last in git at `611080faad`), so these tables are the final report; `//build/closure:check_targets` keeps enforcing the default-entry rules. Checked against `main`: many roots listed as `missing` or `open PR` are now in the tree (`pkgs/devel/git`, `pkgs/sysutils/tmux`, `pkgs/security/sudo`, `pkgs/shells/bash`, `pkgs/security/ca_root_nss`, `pkgs/ftp/curl`, `pkgs/net/rsync`, `pkgs/sysutils/nix`, `pkgs/lang/python312`, `pkgs/x11-wm/hyprland`, `pkgs/x11-toolkits/aquamarine`, `pkgs/x11/quickshell`, `pkgs/www/epiphany`); `www/chromium` and `lang/lua54` (the tree has `pkgs/lang/lua` and `lua55`) are not. The two firmware kernel-module ports are `pkgs/graphics/gpu-firmware-kmod` and `pkgs/net/wifi-firmware-kmod`, not under `//drivers`. The installer paths under `overlay/usr/local/...` named below were removed from `main` with the 1.6-only trees (#1131); the installer is now the C++ `pkgs/sysutils/daemonarchy-install/cc/` with `system/installer-ui` and `system/platform-boot`, and the python scripts listed in the Python table were ported (see [Python removal](python-removal.md)). `sys/modules` is `pkgs/drivers-<class>/<module>`. Line references such as `rc.conf:620-632` are as of the table date and unverified now. Origins like `lib/libwrap`, `rc.d/sendmail`, `etc/mail` are ports or `daemonarchy-src` paths.

## Scope

Operator direction (2026-12-21): focus on what base and desktop need **enabled by default**. Parts installed later belong to the app installation workflow and are lower priority. Decided the same day: no MTA (sendmail or any other) and no `share/mk` in the default set; both are optional.

Default-enabled means: the `roots` of `profiles/base.manifest.json` and `profiles/desktop.manifest.json` (desktop includes base), resolved for amd64 and aarch64 with `build/closure/manifest.py`, plus the `//:world` members the manifests name through `world:members`. The desktop manifest's `components` (NVIDIA, BCM4364 wireless, the CUDA lab) are chosen by hardware or by the user; they are listed apart (section B of the recorded lists) and are not default-enabled.

Tool (retired 2026-12-24, in git history): `build/closure/default_closure.py` (static, no make). Status words: `in monorepo` (sources are in the tree and built by Bazel), `unpacked` (an in-tree unpacked upstream source, `SOURCE.json`), `fetch-pin` (a `port()` package that fetches a hash-pinned distfile through `@ports_hub`), `wrapper` (a `py-`, `p5-` or `rubygem-` language wrapper, see the lockfile design), `missing` (not on main and in no open pull request). `(open PR)` means the work is in an open pull request and not merged.

## Result

Port and monorepo roots (46 rows; 45 per architecture: chromium is amd64 only, epiphany aarch64 only): fetch-pin 1, fetch-pin (open PR) 1, in monorepo 2, missing 41, unpacked (open PR) 1.

`//:world`, world tier (2,048 members; 2,000 on amd64, 1,825 on aarch64): 939 on main, 970 in open pull requests (944 kernel modules and CTF tools in PR #755, 22 cddl in PRs #755 and #761, 4 sys), 58 left behind on purpose, and 81 neither on main nor in any open PR. The 81 are 32 MIT Kerberos (`krb5`) members, 39 clang and LLVM tools (the LLVM slice is not started), 5 OpenSSL engines and modules, and `libcom_err`, its two `compile_et` tools, `libgssapi` and `libunbound` (list in section C).

Dependencies of the roots (unconditional `RUN`, `LIB` and `BUILD` lines of the ports Makefiles, read on msibsd from `/usr/ports`): 310 port origins that the default roots need and that are neither on main nor in a pull request, 261 native and 49 language wrappers. The most shared: py-flit-core (16 roots), py-packaging and py-wheel (15), libepoll-shim (12), py-Jinja2, py-pluggy, py-poetry-core, py-setuptools-scm, libdrm, png, hwdata and coreutils (11 each). Of the 310, 37 are listed in a ports slice file of the importer and 78 are in the converted index; 232 are in neither. **None of the missing default roots is in a ports slice file or in the converted index.**

### Table: default-enabled components

The last column is the count of missing origins in the root's transitive dependency closure, then its first direct ones. The counts overlap between roots; the union is the 310 above.

| Component | Origin | Arch | Status | Owner | Blocking dependencies |
|---|---|---|---|---|---|
| `port:textproc/jq` | textproc/jq | both | fetch-pin | main | none |
| `port:sysutils/nix` | sysutils/nix | both | fetch-pin (open PR) | PR #740 | 42 missing: devel/aws-crt-cpp, devel/aws-sdk-cpp, devel/boost-libs, shells/bash |
| `bazel://pkgs/core/shims:shims_nix` | //pkgs/core/shims:shims_nix | both | in monorepo | main | none |
| `bazel://pkgs/sysutils/daemonarchy-install:daemonarchy_install` | //pkgs/sysutils/daemonarchy-install:daemonarchy_install | both | in monorepo | main | none |
| `port:archivers/7-zip` | archivers/7-zip | both | missing | none visible | none |
| `port:audio/cliamp` | audio/cliamp | both | missing | none visible | 9 missing: audio/alsa-lib, audio/alsa-plugins, audio/flac, audio/libogg, audio/libvorbis, audio/mpg123 ... |
| `port:databases/py-sqlite3` | databases/py-sqlite3 | both | missing | none visible | 3 missing: devel/py-wheel |
| `port:devel/git` | devel/git | both | missing | none visible | none |
| `port:devel/tobi-try` | devel/tobi-try | both | missing | none visible | none |
| `port:devel/usage` | devel/usage | both | missing | none visible | none |
| `port:editors/omarchy-nvim` | editors/omarchy-nvim | both | missing | none visible | 8 missing: devel/git, editors/neovim |
| `port:editors/omawrite` | editors/omawrite | both | missing | none visible | 43 missing: deskutils/xdg-desktop-portal |
| `port:graphics/gpu-firmware-kmod` | graphics/gpu-firmware-kmod | both | missing | none visible | 1 missing: graphics/gpu-firmware-radeon-kmod |
| `port:graphics/omasnap` | graphics/omasnap | both | missing | none visible | 83 missing: devel/evdev-proto, devel/xdg-utils, graphics/tesseract, graphics/wayland, graphics/wayland-protocols, x11-wm/hyprland ... |
| `port:graphics/tensaku` | graphics/tensaku | both | missing | none visible | 9 missing: graphics/graphene, x11-fonts/fontconfig, x11-toolkits/gtk4-layer-shell, x11/libxkbcommon |
| `port:lang/lua54` | lang/lua54 | both | missing | none visible | none |
| `port:lang/python3` | lang/python3 | both | missing | none visible | none |
| `port:lang/python312` | lang/python312 | both | missing | none visible | none |
| `port:math/omacalc` | math/omacalc | both | missing | none visible | 43 missing: deskutils/xdg-desktop-portal |
| `port:misc/ttfx` | misc/ttfx | both | missing | none visible | none |
| `port:multimedia/omacut` | multimedia/omacut | both | missing | none visible | 44 missing: deskutils/xdg-desktop-portal, multimedia/ffmpeg |
| `port:net/rsync` | net/rsync | both | missing | none visible | 1 missing: archivers/liblz4 |
| `port:net/tigervnc-viewer` | net/tigervnc-viewer | both | missing | none visible | 7 missing: math/gmp, multimedia/ffmpeg, security/nettle, x11-fonts/fontconfig, x11-toolkits/fltk |
| `port:net/wifi-firmware-kmod` | net/wifi-firmware-kmod | both | missing | none visible | 4 missing: net/wifi-firmware-iwlwifi-kmod, net/wifi-firmware-mt7601u-kmod, net/wifi-firmware-rtw88-kmod, net/wifi-firmware-rtw89-kmod |
| `port:security/ca_root_nss` | security/ca_root_nss | both | missing | none visible | none |
| `port:security/sudo` | security/sudo | both | missing | none visible | none |
| `port:shells/bash` | shells/bash | both | missing | none visible | none |
| `port:sysutils/herdr` | sysutils/herdr | both | missing | none visible | none |
| `port:sysutils/lazydocker` | sysutils/lazydocker | both | missing | none visible | none |
| `port:sysutils/tmux` | sysutils/tmux | both | missing | none visible | none |
| `port:sysutils/tzupdate` | sysutils/tzupdate | both | missing | none visible | none |
| `port:sysutils/udiskie` | sysutils/udiskie | both | missing | none visible | 14 missing: devel/py-docopt, devel/py-pygobject, devel/py-pyyaml, devel/py-wheel, sysutils/bsdisks |
| `port:www/chromium` | www/chromium | amd64 | missing | none visible | 89 missing: accessibility/at-spi2-core, accessibility/speech-dispatcher, audio/flac, audio/opus, audio/speex, devel/dbus ... |
| `port:www/epiphany` | www/epiphany | aarch64 | missing | none visible | 74 missing: deskutils/libportal, deskutils/libportal-gtk4, devel/dbus, devel/gsettings-desktop-schemas, devel/json-glib, devel/libsoup3 ... |
| `port:x11-fonts/ia-writer-fonts` | x11-fonts/ia-writer-fonts | both | missing | none visible | none |
| `port:x11-themes/aether` | x11-themes/aether | both | missing | none visible | 64 missing: devel/libsoup3, devel/xdg-utils, print/harfbuzz, www/npm, www/webkit2-gtk |
| `port:x11-toolkits/aquamarine` | x11-toolkits/aquamarine | both | missing | none visible | 28 missing: devel/evdev-proto, devel/hyprwayland-scanner, graphics/libdrm, graphics/mesa-dri, graphics/wayland, graphics/wayland-protocols ... |
| `port:x11-toolkits/fltk` | x11-toolkits/fltk | both | missing | none visible | 3 missing: graphics/png, x11-fonts/fontconfig |
| `port:x11-wm/daemonarchy` | x11-wm/daemonarchy | both | missing | none visible | 226 missing: accessibility/hyprsunset, audio/pamixer, audio/pipewire-spa-oss, audio/pulseaudio, deskutils/xdg-desktop-portal, devel/py-pygobject ... |
| `port:x11-wm/hyprland` | x11-wm/hyprland | both | missing | none visible | 64 missing: audio/libcanberra, devel/evdev-proto, devel/glaze, devel/hyprwayland-scanner, devel/hyprwire, devel/re2 ... |
| `port:x11-wm/omarchy` | x11-wm/omarchy | both | missing | none visible | 158 missing: audio/virtual_oss_bluetooth, deskutils/xdg-terminal-exec, devel/basu, devel/dbus, devel/git, devel/gum ... |
| `port:x11/hyprland-preview-share-picker` | x11/hyprland-preview-share-picker | both | missing | none visible | 85 missing: x11-toolkits/gtk4-layer-shell, x11/xdg-desktop-portal-hyprland |
| `port:x11/owe` | x11/owe | both | missing | none visible | 17 missing: devel/basu, graphics/libepoxy, graphics/wayland, graphics/wayland-protocols, multimedia/ffmpeg, multimedia/mpv ... |
| `port:x11/owe-lockfeed` | x11/owe-lockfeed | both | missing | none visible | none |
| `port:x11/quickshell` | x11/quickshell | both | missing | none visible | 9 missing: graphics/libdrm, graphics/spirv-tools, graphics/vulkan-headers, x11/libxkbcommon |
| `port:ftp/curl` | ftp/curl | both | unpacked (open PR) | PR #774 | none |

### Table: `//:world` members by source directory

| `//:world` group | on main | in open PR | not landed | left behind | PRs |
|---|---|---|---|---|---|
| sys/modules | 0 | 944 | 0 | 0 | PR #755 |
| usr.bin | 296 | 0 | 41 | 3 | - |
| krb5 | 7 | 0 | 32 | 0 | - |
| cddl | 8 | 22 | 0 | 0 | PR #755, PR #761 |
| secure | 18 | 0 | 5 | 0 | - |
| sys | 2 | 4 | 0 | 0 | PR #755 |
| lib | 184 | 0 | 3 | 0 | - |
| bin | 38 | 0 | 0 | 0 | - |
| contrib | 0 | 0 | 0 | 1 | - |
| kerberos5 | 0 | 0 | 0 | 46 | - |
| libexec | 35 | 0 | 0 | 0 | - |
| optional:mta | 3 | 0 | 0 | 0 | - |
| sbin | 89 | 0 | 0 | 0 | - |
| usr.sbin | 259 | 0 | 0 | 8 | - |

The `optional:mta` row is the MTA family below. `usr.bin` is the 39 clang tools and the 2 `compile_et` tools, `lib` the three libraries, `krb5` and `secure` as above.

## Optional by decision, and what assumes them

**MTA.** Not default: `//usr.sbin/sendmail`, `mailwrapper`, `makemap`, `editmap`, `praliases`, `mailstats`, `libmilter`, `mail.local`, `smrsh`, `vacation`, `rmail` (all left behind except `mailwrapper`) and the `dma` agent. Two optional members are on main and in `//:world` today: `mailwrapper` (it only maps `/usr/sbin/sendmail` to an MTA) and `dma` (`dmagent`, `dma-mbox-create`; an MTA itself). Both should leave the default set.

Default-closure components that assume a local MTA (static reading of main):

| Component | Evidence | Effect with no MTA |
|---|---|---|
| rc defaults | `pkgs/sysutils/rc/rc.conf:620-632`: `sendmail_enable="NONE"`, but `sendmail_submit_enable`, `sendmail_outbound_enable` and `sendmail_msp_queue_enable` are `"YES"`; `rc.d/sendmail` exists; `rc.d/var:48` creates the sendmail directories unless `sendmail_enable` is NONE; `rc.d/virecover:54` pipes recovered files to `sendmail -t` | whether the submit and queue services start with no `/usr/sbin/sendmail` was not determined statically; needs a boot test. Proposal: ship the three flags as `"NO"` |
| cron | `pkgs/sysutils/cron/cron/config.h:51` `MAILARG _PATH_SENDMAIL`; `cron_enable="YES"` by default (`rc.conf:648`) | job output is mailed through sendmail and is lost |
| periodic | `periodic.conf:44` `daily_output="root"`; `periodic.sh:23` pipes to `mail -E -s ...`; `daily/150.clean-hoststat` reads `/etc/mail/mailer.conf`, `daily/210.backup-aliases` reads `/etc/mail/aliases` | daily, weekly and monthly reports are lost. Proposal: default the outputs to files under `/var/log` |
| `mail` (mailx, `//usr.bin/mail`, `move`, on main) | `pkgs/mail/mail/send.c:263,401` runs the `sendmail` program | cannot send; reading a local mbox still works. It is not an MTA; keeping it or making it optional is a decision |
| at and atrun | `pkgs/sysutils/atrun/atrun.c:123-131` mails job output | output lost |
| pw | `pkgs/sysutils/pw/pw_user.c:1491` pipes the welcome message to `_PATH_SENDMAIL -t` (only when a welcome file is used) | no message |
| lpr, lpd (print) | `pkgs/print/lpr/lpd/printjob.c:145,332` mails the user on job errors | no message |
| newsyslog | `newsyslog.conf.d/sendmail.conf` rotates `/var/log/sendmail.st` | harmless |
| installer | `overlay/usr/local/libexec/daemonarchy-installer/install:364` creates a `var/mail` dataset; `:481-489` writes `rc.conf` with `zfs`, `ntpd`, `powerd`, `dumpdev`, `clear_tmp` only | no MTA is enabled or installed by the installer; the empty dataset is harmless |

`smartd` and `aliases`: `smartd` is not in the default closure (no `smartmontools` root or dependency in the scan). `/etc/mail/aliases` is read by `periodic` only (above); the monorepo has no `etc/mail` content to install.

**share/mk.** The monorepo package `//pkgs/core/share/mk` holds only `version_gen.awk` and a `BUILD` file, not the `bsd.*.mk` includes. It is a **build** input: `pkgs/libc/libc/libc.bzl:19-21` and `pkgs/devel/libz/zl.bzl:38` take `//pkgs/core/share/mk:version_gen.awk` to generate symbol-version files. No installed default component loads `/usr/share/mk` at run time: the other matches in non-Makefile files are comments, a man page (`sysconf-targets.8`), a `patch-Makefile` (a patch to a Makefile, not an installed file) and `ncu2openbsd`, a script in the ncurses sources that is not installed. "share/mk optional" is therefore safe for the installed system as long as `version_gen.awk` stays a build input; libc and libz builds break only if that package were removed.

## tcp_wrappers (libwrap, hosts.allow)

Answer: **no default-closure component needs it, and the installer does not use it.**

- **Installer.** `overlay/usr/local/libexec/daemonarchy-installer/`, `system/`, `profiles/` and `scripts/` contain no `libwrap`, `hosts.allow`, `hosts_access` or `tcpd`. The installer enables `zfs`, `ntpd`, `powerd` and, only when asked, `sshd` (`install:996`); it never enables `inetd` or `rpcbind`.
- **Built without it on main**, with the reason in each `BUILD.bazel`: `sshd` and `sshd-session`, `inetd` (`MK_TCP_WRAPPERS` off), `rpcbind`, `ypserv`, `bsnmpd` and its net module, `opensm` (the `tcpd.h` include is inside `#ifdef HAVE_LIBWRAP` within `ENABLE_OSM_CONSOLE_LOOPBACK`, off here). `lib/libwrap`, `tcpdchk` and `tcpdmatch` are left behind (path map).
- **rc and etc defaults.** `rc.conf:313` `inetd_flags="-wW -C 60"`: `inetd_enable` is `NO`, and in `pkgs/net/inetd/inetd.c:374-379` `-w` and `-W` are accepted and only count when `LIBWRAP` is defined, so with libwrap absent they are no-ops. Proposal: drop the flags from the default so they stop implying a check that is not done. `rpcbind_flags` and the NIS flags are empty. No `hosts.allow` or `hosts.deny` is in the tree.
- **Ports in the default closure.** Of 845 origins in the unconditional dependency closure of the roots, none mentions `TCP_WRAPPERS`, `libwrap` or `tcp_wrappers` in `Makefile`, `Makefile.options` or `Makefile.common`. Counting option-added dependencies (2,220 origins) there are two: `net-mgmt/net-snmp` (configured `--without-libwrap`) and `security/openssh-portable` (`TCP_WRAPPERS` is in `OPTIONS_DEFAULT`, but it appears only through an option-added dependency; the default sshd is the in-tree one, built without libwrap).
- **References that are not default.** `pkgs/mail/dovecot/BUILD.bazel:29` passes `--with-libwrap`; dovecot is in no default closure, and with no libwrap in 1.7 it would fail to build, so change it to `--without-libwrap` when it is built. `pkgs/security/stunnel` passes `--disable-libwrap` (fine). `pkgs/net/ypserv` only carries a comment. `sysutils/minimunin`'s install message mentions `tcpd` (text only).

## Optional by later decisions (2026-12-21): Kerberos and Python

**No MTA, no tcp_wrappers: done.** `dma`, `dma-mbox-create` and `mailwrapper` are in `build/world_exclusions.txt` (packages stay in the tree), `rc.conf` ships `sendmail_*_enable` NO and `inetd_flags="-C 60"`, `periodic.conf` writes reports to `/var/log` and has the mailq, queuerun, hoststat, aliases and mail-rejects jobs off, cron logs job output through syslog when `/usr/lib/sendmail` is not executable, `rc.d/virecover` keeps recovery files when there is no `sendmail`. `check_targets` fails if a default config says otherwise. Left as is, for the operator to decide: `at`/`atrun` (job output is mailed, lost without an MTA), `pw` welcome mail (only with a welcome file), `lpd` error mail, `mail(1)` (cannot send; reading mbox works), `newsyslog.conf.d/sendmail.conf` (harmless).

**MTA accounts and directories (decided by default):** `smmsp` and `mailnull` are out of the default `master.passwd` and `group` and `/etc/mail`, `/etc/dma` and `/var/spool/dma` are out of `BSD.root.dist` and `BSD.var.dist`; the optional MTA component carries them in `pkgs/mail/dma/accounts/` (`master.passwd.mta`, `group.mta`, `BSD.mta.dist`). `/var/mail` and the `mail` group stay (mbox for local `login` notices and the installer's dataset). `rc.d/sendmail` is its own group (`rc_d_sendmail`) with `sendmail_enable=NONE`, so it is inert, and `daily/500.queuerun` is shipped but `daily_queuerun_enable=NO`; the checker fails if either default changes.

**Kerberos is optional.** `//pkgs/security/krb5/...` (every member, now and as the servers, clients and plugins land), `pam_krb5.so.6` and the `kgssapi` and `kgssapi_krb5` kernel modules are in `build/world_exclusions.txt`. Defaults checked: `kdc`, `kadmind`, `kpasswdd`, `kfd`, `ipropd_*`, `gssd` are `NO` in `rc.conf`; every `pam_krb5` line in `pkgs/devel/libpam/pam.d` is commented out. `check_targets` fails on a default manifest ref or //:world member that is Kerberos or GSSAPI, and on an enabled Kerberos rc default or `pam_krb5` line. **Decided by default (operator may reverse):** the default `ssh`, `sshd`, `sshd-session`, `sshd-auth` and `libssh` are built without Kerberos and GSSAPI: `pkgs/security/ssh.bzl` has `KERBEROS_SUPPORT = False`, which omits `-include krb5_config.h` (it defines `KRB5` and `GSSAPI`) and `-lgssapi_krb5 -lkrb5`; a Kerberos variant sets it to True. `gssd`, `librpcsec_gss`, `pam_ksu` and `pam_krb5` are excluded from //:world, and `pam_krb5_static` and `pam_ksu_static` are out of `libpam.a`. The kernel NFS modules still carry `opt_kgssapi.h` (empty option).

**No-MTA leftovers, decided by default (operator may reverse):** `mail(1)` (`//pkgs/mail/mail`, with its test) and `comsat` are excluded from //:world as MTA-side components; `biff` and `from` stay (they read local mail only). `periodic` no longer pipes to `mail` by default (outputs are files). `at`/`atrun`, `pw` welcome mail and `lpd` error mail: see the source changes in this PR; each keeps its mail path when an MTA is installed and logs to syslog otherwise.

**Python: none in base, allowlisted in desktop (operator refinement 2026-12-21).** FreeBSD base does not depend on Python, so the base set has no Python entry and no default base port may need it at run time. Python may be installed when really necessary, but it brings a large, version-dependent ecosystem, so avoid it wherever there is an option. The desktop set lists `lang/python3` as a root only while `build/closure/python-allowlist.txt` is not empty; that file names each default desktop component that needs Python and why. `check_targets` fails on any Python or `py-*` ref in base, on a desktop one with an empty allowlist, on a default port whose run or library dependencies (or unconditional `USES=python`, not `build`, `test` or `env`) reach Python and is not allowlisted (with `--ports-tree /usr/ports`), and on stale allowlist entries. Current allowlist, found on msibsd: udiskie, x11-wm/daemonarchy, x11-wm/omarchy, hyprland, aquamarine, hyprland-preview-share-picker (through libinput `python:run`), chromium and aether (through libsecret), epiphany (through graphene); each is a candidate to remove by building the dependency without Python. `devel/git` and `sysutils/nix` no longer match (the git Python is an option; libcpuid's is `python:test`). Python scripts in the default tree itself, for the owning agent to replace or drop:

| Component | Where |
|---|---|
| `sysutils/daemonarchy-pkg` | (as of 2026-12-21) `bin/daemonarchy-pkg` and `bin/daemonarchy-pkg-helper` used a python shebang; now C++ (`pkgs/sysutils/daemonarchy-pkg/dnix`) and the 1.7 shims are `system/farmd-cpp/make_shim.cpp` and `pkgs/sysutils/daemonarchy-pkg`, #1157 |
| `daemonarchy-gpu-report` | C++ (`//system/gpu-report`); no Python |
| installer | (as of 2026-12-21; all ported to C++ or removed since, see [Python removal](python-removal.md)) `progress-dashboard.py`, `progress-model.py`, `platform-boot.py`, `sound.py`, `charm.py`, `debug-events.py`, and the python scripts `login-trace`, `parallel-fetch`, `pkg-events`, `install-trace-sampler` under `overlay/usr/local/libexec/daemonarchy-installer/`; `secureboot-options`, `install-trace`, `dashboard`, `debug-observe`, `charm` and `sound` mention python |
| `daemonarchy-visual`, `daemonarchy-extensions`, `install-views` | C++ (`//system/visual`, `//system/extensions`; extension API 2.0, Lua extensions, C++ bundle verifier, `install-views`); no Python. The old Python package `overlay/usr/local/lib/daemonarchy-visual/` is removed. Dev-only signing tooling: `scripts/extension-bundle.py` and `scripts/seal-games.py` over `scripts/extension_tooling.py` (parity-tested in C++) |
| installer package lists | (removed with `overlay/`, #1131; the Python lines were deleted before that) `overlay/usr/local/share/daemonarchy-installer/profiles/base.packages` listed python3 and python312, which the base set may not |
| `pyzfs` (`zfs allow`, `holds`, `userspace`) | `pkgs/misc/opensolaris/.../pyzfs` (there is no `pkgs/misc/opensolaris`; the OpenZFS contrib is `pkgs/kernel/core/contrib/openzfs/contrib/pyzfs`), python; ships only if //:world or a default root includes it |
| rc and periodic scripts | none use Python (shell only) |

## Items not scheduled to any agent

"None visible" means no open pull request touches the package and no ports slice file lists it; I cannot see assignments that exist only in an agent's queue. Section A of [default-closure-unmet.txt](default-closure-unmet.txt) is the list.

1. **All 41 default roots that are missing**, none in a slice file: git, python3, python312, py-sqlite3 (to be folded into python3), lua54, tmux, rsync, ca_root_nss, sudo, bash, 7-zip, cliamp, tobi-try, usage, omarchy-nvim, omawrite, omasnap, tensaku, omacalc, ttfx, omacut, herdr, lazydocker, tzupdate, udiskie, tigervnc-viewer, fltk, quickshell, aquamarine, hyprland, hyprland-preview-share-picker, omarchy, daemonarchy, owe, owe-lockfeed, aether, ia-writer-fonts, chromium, epiphany, and the two firmware kernel-module ports (`gpu-firmware-kmod`, `wifi-firmware-kmod`, now `pkgs/graphics/gpu-firmware-kmod` and `pkgs/net/wifi-firmware-kmod`). Covered by a pull request: `sysutils/nix` (#740, with 484 missing dependencies in its closure, among them aws-sdk-cpp, boost-libs and bash) and `ftp/curl` (#774); `devel/libgit2` is #773.
2. **232 dependency origins** that are in neither a slice file nor the converted index (section D).
3. **The 81 `//:world` members**: 32 krb5 (overlap with the in-tree MIT Kerberos), 39 clang and LLVM tools (LLVM slice not started), the 5 crypto engines and modules, `libcom_err` with its 2 `compile_et` tools, `libgssapi`, `libunbound`.
4. **Decisions that unblock work, not assignments:** the Kerberos set (`krb5` 32 members plus 46 left-behind `kerberos5` members) is in `//:world`; whether it is default is the operator's call. The default roots need 49 language-wrapper origins (py-flit-core, py-packaging, py-wheel and the rest of the build-system set); the lockfile design proposes a build-tool bundle for those rather than 49 ports.

## Method and limits

Reproduce (with the tool from git history, `611080faad`) on a host with a ports tree:

```
python3 build/closure/default_closure.py --tree <checkout> --ports-tree /usr/ports \
    --pr 740=<changed files of PR 740> --pending 755=<provenance TSVs of PR 755> ... [--format json]
```

Recorded on msibsd (FreeBSD amd64, Python 3.12.16) against `/usr/ports`, with open pull requests #740, #755, #761, #773, #774, #775 and #776 read through `git diff --name-only origin/main...pull/N/head`. Limits:

- Dependencies are the unconditional plain `RUN_DEPENDS`, `LIB_DEPENDS` and `BUILD_DEPENDS` lines outside `.if` blocks; `TEST_DEPENDS` is ignored; variable-named dependencies and `USES=` implications are not seen. The counts are an estimate, neither a floor nor a ceiling.
- Open-PR status is read from changed file lists. Some branches (#755, #773, #774, #775, #776) are older than main, so their lists include files unrelated to the PR title.
- `in monorepo` for a `//:world` member means its `BUILD` is on main, not that it is wired into `//:world` or builds; see [import status](monorepo-import-status.md).
- The tcp_wrappers and MTA findings are static: nothing was booted. Whether the sendmail rc scripts misbehave without `/usr/sbin/sendmail` needs a boot test.
