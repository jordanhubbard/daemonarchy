# Installer extensions

Extensions are optional extras that do work inside the installer when you choose them: games, tools and visualizers.
They are built on the [visual SDK](visual-sdk.md), loaded as plugins, and **downloaded when chosen, not carried on the
install media**. How they are published and verified is in [extension-feed.md](extension-feed.md).

`daemonarchy-extensions` (C++, in `system/extensions`) provides the commands:

| Command | What it does |
| --- | --- |
| `daemonarchy-extensions menu [category]` | Lists what the feed offers and runs what you choose (`q` leaves). |
| `daemonarchy-extensions run ID` | Runs one extension that is already downloaded and verified. |
| `daemonarchy-extensions list` | Shows what the feed offers and what is already downloaded. |
| `daemonarchy-extensions games [ID]` | Plays the games installed with the system (no feed, no network). `daemonarchy-games` is the same command. |

## The Extensions menu

The menu lists what the feed offers, grouped by category (Games, Tools, Visuals), with each extension's **name,
description, size, source, the window size it needs, its capabilities and whether the network is needed**. It is
reached from:

- the installer's welcome and options screen: **Extensions (games and tools, downloaded when chosen)**;
- the progress screen: `x` for the menu, `g` for the menu at Games;
- any tmux window of the installer: `C-b e` for the menu and `C-b g` for Games.

Choosing an extension that is not downloaded fetches its bundle (the size and source are shown first), verifies it,
and only then runs it. Extensions already downloaded are marked `cached` and need no network.

**Windows.** In the installer's tmux session an extension opens in a new window named after it. The menu stays in its
own window; `C-b w` lists the windows and `C-b 0` returns to the progress view. Without tmux the extension runs in the
same terminal and the menu returns when it ends. An extension with the `window` capability can ask for extra windows of
its own through the SDK ([Windows for extensions](visual-sdk.md)): open, close, resize, select, list and title, mediated
by the host and bounded. The installer's own windows can never be addressed.

**Network.** Listing the feed and downloading need the network. Offline, the menu says so, offers what is already
downloaded, runs nothing it cannot verify, and says to configure the network from the installer's options. An image
without a pinned repository key, or without a release version, says extensions are unavailable and asks the network for
nothing. `DAEMONARCHY_GAMES=off` turns the whole facility off. Everything is kept in the extensions cache
(`DAEMONARCHY_EXTENSIONS_CACHE`) of the live environment and is not installed onto the target system.

## Games installed with the system

`daemonarchy-games [ID]` lists and runs the games that come with the system, from `/usr/local/share/daemonarchy-games`
(`DAEMONARCHY_GAMES_ROOT` overrides the directory). They are sealed like any plugin, so the registry refuses a file that
is not in the trusted index or has been altered. The games are chompers, fishtank, hordeshot, rockdrift, shatter,
stackfall, volley and wyrm, built from `extensions/games`. There is no feed, no network and no preemption by the
installer for these. They draw with the pixel layer ([visual-sdk.md](visual-sdk.md)), so they use the screen's full
resolution and the console's sixteen colours.

The original arcade games have these controls:

| Game | Style | Controls | Needs |
| --- | --- | --- | --- |
| Hordeshot | fixed shooter: a cannon against a descending horde | left/right, space | 50x24 |
| Shatter | brick breaking: a paddle, a ball, a wall | left/right, space to serve | 42x24 |
| Rockdrift | asteroid field: a drifting ship, rocks that split, a wrapping screen | left/right turn, up thrust, space | 58x24 |
| Wyrm | growing serpent | arrows or WASD | 50x20 |

In every game `p` pauses, `m` mutes and `q` leaves. Below a game's minimum size it says what it needs and does not run.

## Installation is authoritative

- An extension is a separate low-priority process in its own window. It does not read installation state and cannot
  start, stop or change progress, prompts or the outcome.
- The install screen asks extensions to stop by creating the preempt file, `/tmp/daemonarchy-games.preempt`
  (`DAEMONARCHY_GAMES_PREEMPT`), when the installation finishes or fails, or when a remote-debugging pairing request
  needs the operator. Every extension window checks it each frame and the process is killed at once, closing its extra
  windows with it. While the file exists the menu will not open; it is removed when the request clears.
- While another tmux window is showing, an extension is suspended: no simulation, no drawing, no CPU.
- Sound goes through the installer's player and follows its mute, volume and quiet mode. Game cues never play in quiet
  mode.

## How extensions are trusted and contained

Trust comes from the feed's signed index and the bundle's own signature, both checked against the public key the image
pins for its package repository ([extension-feed.md](extension-feed.md)). Once downloaded, an extension is a directory
with a `manifest.json` (schema `daemonarchy/extension@1`: id, name, version, type, API, entry file and its SHA-256,
capabilities, minimum size and limits). The capabilities are a non-empty subset of `draw`, `input`, `audio` and `window`,
and `draw` is required. The registry loads an extension only when a local index names the manifest's hash and the
manifest names the entry file's hash. A link, an unlisted or altered file, a bad capability, an unsupported API or an
out-of-bounds limit is refused with a reason.

Each extension runs in its own process: memory, CPU time, open files and file size are limited, and forking is not
allowed. As root it drops to `nobody`, and refuses to run otherwise. It draws to a virtual canvas and talks over a pipe;
the host owns the terminal and validates every frame. A crash, a hang (three missed frame budgets), a malformed or
oversized frame or a limit overrun ends the extension as a failed result, and the host carries on. Capabilities are
enforced on both sides: without `input` it is sent no actions, without `audio` its cues are dropped, and without
`window` every window request is refused. This is process isolation for an extension's bugs, not a sandbox for hostile
code: extensions are signed content from our own feed.

Content we did not write goes in the other runner: a Lua entry file in a sandbox (a separate process, with no
filesystem, network or `os` access, an instruction budget, and host-validated output), described in
[sandboxed-extensions.md](sandboxed-extensions.md). It uses the same manifest, feed, menu and preemption.

## Adding an extension

Put its directory under `extensions/` with a `manifest.json`, seal it with `daemonarchy-plugin-seal extensions/games`
(which seals the games), and add it to the feed with `extension-bundle` (see [extension-feed.md](extension-feed.md)). It
appears in the menu once the feed is published and the image can reach it; nothing in the installation media changes.

## What the installer draws outside the SDK

The installer's own screens draw through the visual SDK: the progress screen, its flourishes, the welcome frame and the
logo, the log and diagnostics views, and this menu. The `gum` prompts of the configurator, the welcome screen's
text-effect, the log's colour prefix, and the live desktop's graphical installer sit outside the SDK. The installer's
sound backend is used directly by its own sounds through an adapter, which is a backend rather than a rendering path.
