# The graphical package manager

`daemonarchy-pkg` has a graphical window as well as the command line. It installs, upgrades and removes
applications through the same plan and transaction engine the installer uses, and it shows the plan before
anything changes. The command-line and graphical front ends share one set of layers, so what the text
commands print is what the window shows.

The window is C++ over GTK 4 (`pkgs/sysutils/daemonarchy-pkg/dnix/gui/window.cc`). Its toolkit-free model is
`dnix/pkgui.{h,cc}`, which is tested by `pkgui_test`, including a real run of `daemonarchy-pkg-helper`. The window
starts the helper with `sudo -A` when `SUDO_ASKPASS` is set, so the desktop's askpass prompt appears, and with
`sudo -n` otherwise.

## Layers

1. **Catalogue** reads the repositories' package data read-only (`dnix/repo.cc`, `dnix/apps.cc`) into one in-memory
   index. Search is incremental, by name, comment and category. The window never asks for a search per keystroke.
2. **Plan** turns a request (install, upgrade or remove) into an object: the packages to install, upgrade or remove,
   the exact download and installed sizes, the repository each archive comes from, and an identity, the SHA-256 of
   the canonical plan (`daemonarchy/install-plan@1`). The installer and the window use the same plan format.
3. **Transaction** runs a plan by identity. `daemonarchy-pkg-helper` runs as root on arguments the user chose. It
   recomputes the plan and refuses to run if its identity differs from the one the user approved. It then acquires
   the archives and makes the change as a new system generation (see the [packages chapter](handbook/packages.md)).
   It emits the installer's progress vocabulary, ending in one `@@result` line (`daemonarchy/gui-result@1`). A failed
   archive is retried by the download pool. A failed step offers Retry, which re-plans and shows the new identity if
   anything changed.
4. **Window** (GTK 4, `dnix/gui/`): a sidebar of views (Browse, Installed, Updates, Queue, Repositories), a results
   list, a detail pane, and a transaction sheet that shows the plan and then the progress. Progress counts and bytes
   mean what they mean in the installer: distinct packages, bytes banked across steps, measured rates, and labelled
   estimates.

Colour comes from the SDK palette (`daemonarchy_visual.palette`), turned into one CSS file, so the window matches the
installer and the terminal tools. The SDK supplies the palette, formatting and the shared progress model; it does not
draw the window. Motion follows reduced motion (`DAEMONARCHY_REDUCED_MOTION=1` or GTK's `gtk-enable-animations` off):
the same information, with no animation.

Without a display, `daemonarchy-pkg` prints plans and status as text, which is also what the tests drive.

## Signed repositories

Each repository shows its name, URL, enabled state, signature type, and the fingerprint of its pinned public key. A
repository without a verified signature is marked, and its packages carry a warning in the plan. Installing from it
needs an explicit confirmation that names the repository. The plan says which repository supplies each archive.

## Responsiveness

The window is built to these responsiveness targets on the installed desktop:

- the first window appears within one second of launch, with a warm catalogue;
- search results appear within one frame of a keystroke, over the full catalogue;
- no blocking call runs on the UI thread. Catalogue loading, plan computation and the transaction run on worker
  threads and post their results back to the main loop.

## Text commands

```
daemonarchy-pkg search editor            # ranked: exact name, prefix, substring, then comment and category
daemonarchy-pkg list                     # what the sources offer
daemonarchy-pkg list --installed         # what the current generation has
daemonarchy-pkg info NAME                # version, kind, requirements, download and installed size
daemonarchy-pkg info NAME --json
```

## The transaction helper

`daemonarchy-pkg-helper` accepts the actions `install`, `remove`, `upgrade`, `refresh`, `rollback` and `gc`.
Installs, removals and upgrades take the plan identity:

```
daemonarchy-pkg-helper install --identity SHA256 [--allow-unsigned REPO]... NAME...
```

It recomputes the plan and runs only if the identity matches the one the user approved. A repository without a
verified signature must also be named. Exit status:

| Status | Meaning |
| --- | --- |
| 0 | done |
| 1 | the transaction failed |
| 2 | usage: a name, option or identity was not accepted |
| 3 | refused: the plan changed, or there was nothing to do |
| 4 | refused: an unsigned repository was not named |
| 5 | the sources could not be fetched |

Retry runs the whole transaction again, so it re-plans and reuses archives already in the cache.

The helper runs as root, so it accepts only plain package names, repository names and a 64-hex identity. It has no
option that points it at another database, configuration directory or engine directory.

For the generation model, the store layout and rollback, see the [packages chapter](handbook/packages.md).
