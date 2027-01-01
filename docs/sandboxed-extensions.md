# Sandboxed Lua extensions

Installer extensions are Lua scripts run in a sandbox. A Lua extension is a **Lua entry file inside a real
sandbox**, so a community author can write one without the installer having to trust the author's code. It goes through
the same manifest, the same signed feed and bundle checks, and the same menu, window, preemption and
mute rules as every other extension. Only the runner differs, so a toy or a game can be published on a
release page.

The extension API is **2.0** (entries are Lua only; a manifest with a Python entry or an older API is refused).
The pixel layer is API 2.1 (see [visual-sdk.md](visual-sdk.md)).

## What an author writes

A manifest as for any extension, with `"entry": "name.lua"`, `"api"` and a type, plus capabilities from
`draw`, `input`, `audio`. A Lua extension may also ask for `window`, and then opens extra windows through
`ctx.windows` as described in [visual-sdk.md](visual-sdk.md). A Lua extension defines `init()` and `tick(dt)`
and sees:

- a fixed **64x40 pixel surface**, 16 colours, colour 0 transparent; `W` and `H`; `gfx.clear()`,
  `gfx.pixel(x, y, c)`, `gfx.rect(x, y, w, h, c)`;
- `input.held(name)` for `left`, `right`, `up`, `down`, `fire` (also `space`) and `select`;
- `sfx.blip(freq, ms, wave, vol)`: a synthesized tone, `wave` one of `sq`, `tri`, `noise`;
- `math`, `string`, `table`, `utf8`, `tostring`, `tonumber`, `pairs`, `ipairs`, `select` and the other
  basic functions listed under [The sandbox](#the-sandbox). Nothing else.

The host draws the surface as half-blocks (two pixels per terminal row), scaled by whole numbers and centred.
The minimum terminal is 64x22 cells; below that the loop shows its usual "terminal too small". ASCII
terminals get `#`.

## The sandbox

Each extension runs in its own process, the **plugin child** (`daemonarchy-plugin-child`,
`system/visual/child_main.cpp`), started only by the host (`system/visual/plugin.cpp`). The child embeds
Lua 5.4 (`system/visual/luascene.cpp`). The host owns the process, and the output is the only channel back.

Before the entry file is loaded, the child lowers its own limits and privileges:

- address space capped at the manifest's `memory_mb`; CPU time capped at `cpu_seconds`;
- 32 open descriptors at most; no file writes (`RLIMIT_FSIZE` 0); no core files; no child processes (`RLIMIT_NPROC` 0);
- the working directory is `/`;
- run as root, it drops to `nobody` (uid and gid 65534) with no supplementary groups, and refuses to continue
  if it is still root.

Inside Lua the environment is built from an explicit list. It contains `assert`, `error`, `ipairs`, `next`,
`pairs`, `select`, `tonumber`, `tostring`, `type`, `setmetatable`, the `math`, `string`, `table` and `utf8`
libraries, and the pixel, sound and input tables. It does not contain `os`, `io`, `require`, `load`, `dofile`,
`debug`, `getmetatable`, `pcall` or coroutines. `string.dump` is removed and `string.rep` is bounded. Source
text only: a precompiled chunk (one starting with an escape byte) is refused, and the source is limited to
64 KiB. Each tick runs under an instruction-count budget, and the drawing operations in one frame are capped at
4096.

The host treats the child's output as hostile. Each frame must arrive within the manifest's `frame_ms`
deadline (250 ms when the manifest does not say, 20 to 1000 ms allowed). Audio requests are limited to 16 cues
and 16 tones per tick. A breach, a malformed frame or a timeout kills the process group, and the extension ends
as a failed result (`{"failed": reason}`), the same as any other extension. The host and the installation carry on.

The in-Lua restrictions are the second wall. The first is the process boundary, the limits and the host's
validation. The child does not enter capability mode, so its protection against a sandbox escape is the process
boundary, the user and descriptor limits, and the absence of file and network functions in the Lua environment.

## Refusals

Lua support is part of the plugin child, so no separate Lua runtime is needed on the system. The Extensions menu lists
every extension in the signed index and downloads and verifies one when the user chooses it. If the manifest's
API is not supported by the installed SDK, the extension is refused with the reason and nothing runs. Run directly
(`daemonarchy-extensions run ID`), a refused or failed extension prints the reason and exits non-zero.

## Sound

`sfx.blip` maps to `Audio.blip(freq, ms, wave, volume)`, beside the named cues. The Extensions launcher routes
it to the installer's sound player as a `blip` message. Blips play only in mode `on`: `quiet` keeps the moments
that matter and a toy is not one; `off`, mute and a missing device are silent. Values are bounded (30 to 8000 Hz,
5 to 400 ms, loudness never above a cue's), non-finite or mistyped values are refused, the client allows 20 a
second (burst 8), and the player sounds at most 4 blips and 12 voices at once, dropping the rest rather than
queueing them. Rendered blips are cached under a 64-entry cap.

## Input

Terminals report key repeat but not release, so an action counts as held for a short time after a press: 0.40 s
after the first press and 0.12 s after each repeat. Without the `input` capability the extension sees nothing.

## Where it lives

| Path | What |
|---|---|
| `system/visual/luascene.cpp`, `child_main.cpp` | surface, protocol, sandbox environment, held keys, the scene |
| `system/visual/davisual.hpp`, `plugin.cpp` | `Audio.blip`; `.lua` entry rules in the manifest; the host's process handling and validation |
| `system/extensions/extensions.cpp` | the tone route to the player |
| `extensions/games/fishtank/` | a Lua extension, type `animation` ("Visuals" in the menu): fish chase food (space) |
| `system/visual/plugin_test.cpp`, `games_test.cpp` | surface, protocol, sandbox escapes and limits, blip sound, the registry path, the bundled games |

## Risks

- Lua sandbox escapes: process isolation, limits and host validation are the first wall; the Lua environment is the second.
- CPU on slow hardware: a CPU-time limit, a frame deadline and a per-tick budget; the installation preempts a running extension at any frame.
- Console font coverage of block characters: `vt(4)` has them and there is an ASCII fallback.
