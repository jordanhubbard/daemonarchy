# Desktop sync: upstream 4.0.4 to 4.6.3 (for Daemonarchy 1.7.1)

Upstream is basecamp/omarchy (now omacom/omarchy), MIT. `pkgs/x11-wm/omarchy` moves from v4.0.4 to v4.6.3
(2,642 non-merge commits). The adaptation follows the 1.6.x work: omarchy-freebsd 9533c50 (vendored in
`pkgs/x11-wm/omarchy-freebsd`) and the `x11-wm/omarchy` 4.6.3 port. This ledger is by feature area, from upstream's
release notes and the staged tree; it is not a commit-by-commit review.

## Verification state

| Check | State |
| --- | --- |
| Source sha256, patch application, `result_digest` (`srcref finish`) | done |
| Package recipe run on Linux with stand-ins for `cc`, `rsvg-convert`, `magick`, `sha256` and BSD `sed` | completes |
| Compatibility layer unit tests on Linux | 46 run, 11 skipped (native only), 1 fails: it needs bsdtar |
| Bazel build of the package, on amd64 or aarch64 | **not done** |
| Any session, login screen, panel or upgrade on the operating system | **not done** |

## Features and disposition

"As is" means the code is shipped unchanged apart from paths and naming; none of it has been run on this system.

| Upstream change | Disposition |
| --- | --- |
| greetd login screen and boot splash replace SDDM and Plymouth | Not applicable. SDDM stays; its sources are vendored in `pkgs/x11-wm/omarchy/sddm` (upstream f9ba2ffd918d, the last commit that had them). Only the splash QML the session cover draws is installed. |
| Dock, floating titlebars, transparent bar, Appearance menu (replaces Style) | As is. |
| Icon sets in theme colors, theme intros and background loops | As is (`icons/` is now installed). |
| Rebuilt display panel, touchpad gestures, workspace layout modes, floating layout | As is; needs qualification against the Hyprland version here (0.56.2; the 1.6.x port has 0.57.2). |
| Agents panel, local models, Fantasi, Flowtunes, agent launchers | Left out: agent launch stays blocked and the applications are not packaged. |
| Agent skills | `omarchy-contribute`, `omarchy-diagnose-crash`, `omarchy-make-app` removed (they describe Arch and upstream's repository); theme, plugin and game skills kept. |
| Folio replaces Nautilus | Left out: not packaged. The file manager commands open Nautilus. |
| Omaview replaces imv and mpv | Left out: not packaged. |
| Plain editor for config files | Left out: not packaged; `omarchy-launch-editor` falls back to Neovim, and the menu entry is hidden. |
| Google Chrome as default browser, Ladybird, Spotify, Netflix | Left out: Chromium stays; the Ladybird entry is hidden and the new web apps are not installed. |
| Omasnap replaces Tensaku | As is; `graphics/omasnap` is already in the desktop manifest. |
| Native screensaver surface | Left out: a separate upstream package, not packaged. |
| Drive automounter (`udisksctl`, `lsblk`), encrypted drive keyfiles | Not applicable. Session start keeps `udiskie`. |
| systemd-boot snapshot boot and restore | Not applicable. Menu entries hidden; boot environments are under Daemonarchy Tools. |
| Passwordless login, fingerprint panel, security setup | Not applicable (blocked or hidden). |
| Drive password change in Update > Password | Replaced by `passwd`; `omarchy-drive-password` blocked. |
| Dictation engines (Hex, Superwhisper, Voxtype) | Not applicable; entries and first-run setup disabled. |
| Region > Edition (China mirrors), hostname setup (`hostnamectl`) | Not applicable; hidden. |
| Region > Language and Formats, 50-language catalogs | As is; product name replaced in every catalog. Native menu captions are English. |
| Camera and speaker tunings, new laptop support, sleep/power work, kernels, Wi-Fi radio quirks | Not applicable (Linux drivers and udev). Camera tuning at first run disabled. |
| Remote session indicator (gliff) | Left out: indicator removed. |
| Passwordless sudo, screen recording, dictation, crash capture, hybrid GPU | Not applicable; hidden. |
| `omarchy network` / `omarchy bluetooth` terminal commands | The native adapters (`omarchy-wifi`, `omarchy-bluetooth`) remain what the panels use; upstream's new commands are shipped unqualified. |
| Firmware setup reboot | Adapted: `omarchy-firmware-setup` (efibootmgr). |
| Manual (`omarchy-launch-manual`) | Replaced by the built-in Daemonarchy guide. |
| Arch package, pacman, AUR and keyring maintenance | Not applicable. |

## Upgrading from the 4.0.4 desktop (1.7.0)

Upstream added 351 migrations. `freebsdize` turns every one into a no-op except 20 that only edit the user's own
configuration (bar layout, workspace and monitor state, background selections, web app launchers, keeping Neovim as
the editor). That list, and the default of "no-op" for future migrations, should be checked on each sync. No upgrade
has been exercised.

## Patches

| 4.0.4 patch | 4.6.3 |
| --- | --- |
| `omarchy-dev-benchmark-theme-switcher` | kept |
| `etc/fastfetch/config.jsonc` | rewritten; the OS line still names only Daemonarchy |
| `Menu.qml`, network `Panel.qml` | refreshed |
| Bluetooth `Panel.qml`, `FreeBSDBluetooth.qml`, `FreeBSDWifi.qml` | kept |
| `SystemUpdate` widget and manifest | moved with upstream to `services/system-update` |
| `omarchy-install-hermes-cli` | obsolete: the command is blocked |
| `install/user/mise-work.sh` | obsolete: upstream no longer calls mise there |
| `default/sddm/hyprland.lua` | obsolete: the vendored source already has the change |
| new | default agent title, hardware platform and software rendering probes, Node install, terminal title, keybindings menu, Pi redraw policy, splash logo, session entry, snapper setup, menu and fingerprint panel names |

## Desktop layer

`pkgs/x11-wm/daemonarchy` stays on daemonarchy-desktop ec2a008. The only later change there that affects users moves
the Packages menu to `daemonarchy-pkg`, which this line does not ship. It gains `src/omarchy.ttf`: upstream's 4.6.3
icon font with the logo glyph redrawn as the Daemonarchy mark (1.6.x does this at build time with fontTools, which is
not packaged here). The build fails if upstream's font changes; regenerate with the port's
`daemonarchy-branding.py glyph`.

## Packages

No package was added to a BUILD file: nothing the enabled features need is newly absent from the desktop manifest.
Not packaged, so the features above are left out: Folio, Omaview, Plain, upstream's screensaver, Fantasi,
Flowtunes, gliff, fontTools.

## Open points

- `geo.omarchy.org` is now asked for the weather location and, in the setup form, a timezone guess. This is a request
  to an upstream service at run time, as on 1.6.x.
- The `cliamp` welcome track is fetched from `radio.omarchy.org`.
- Plugin manifests keep `"author": "Omarchy"` as attribution, which the plugin settings may show.
- `omarchy-version` reads the version from `pkg`, as on 4.0.4.
