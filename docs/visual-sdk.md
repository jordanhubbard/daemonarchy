# Visual SDK

The visual SDK draws, animates, reads input actions and asks for sound cues. It is a C++17 library,
`//system/visual:davisual` (public header `system/visual/davisual.hpp`, namespace `davisual`), with the
pixel layer in `system/visual/gfx.hpp`. Its tests are `//system/visual:davisual_test`, `gfx_test`,
`luagfx_test`, `plugin_test`, `windows_test` and `games_test`; the sample host is `//sdk/visual:sample_host`.

The SDK is the one surface every Daemonarchy visual tool uses. The installer is its first consumer, and the
sample host is a second one with nothing to do with installation. The SDK keeps no installation state and
performs no privileged operation: a host passes in observations and decides what an action means.

Built-in Daemonarchy software is C, C++ or Lua. Extensions are Lua only (see [sandboxed-extensions.md](sandboxed-extensions.md)).

Installer-owned renderers, animations and effects use this public surface. Toolkit integrations, such as the
graphical desktop frontend, may implement an SDK backend or host adapter, but they do not define a private
presentation API beside it.

## Versioning

The SDK's API version is `{major, minor}` (`davisual::API_MAJOR`, `API_MINOR`). The current version is **2.1**:

- major 2 makes extension entries Lua only; a manifest with a Python entry, or an API the SDK cannot serve, is refused;
- minor 1 added the pixel layer.

`davisual::compatible("major.minor")` tells a host or plugin whether this SDK can serve the version it was written for.
A minor release only adds names. A major release may remove or change them, and an installed image keeps serving the
old major until it is replaced.

## The model

| Piece | Header | What it is |
| --- | --- | --- |
| Capabilities | `caps` | `Capabilities` negotiates colour depth (none, 8, 16, 256, truecolour), glyph set (Unicode or ASCII), reduced motion, plain output (serial, dumb terminals, pipes) and size. Nothing is silently approximated: a host reads the result. The FreeBSD `vt(4)` console never receives 256-colour or truecolour sequences. |
| Palette | `palette` | named palettes, gradients, `Colors(depth).sgr(style)`, and `Glyphs(unicode)` with an ASCII twin. |
| Canvas and screen | `Canvas`, `Screen` | `Canvas` holds text, fills, lines, boxes, sprites and bars, clipped to its bounds. `Screen` writes only the cells that changed, clears on resize, never writes the bottom-right cell, and restores the terminal on exit. `alt` selects the alternate screen. An overlay (`full` false with an `origin` and `size`) animates part of a screen the host has already printed and leaves the cursor alone. |
| Layout | `layout` | `Rect` with `inset`, `split_h`, `split_v` and `centered`. |
| Motion | `timeline`, `effects` | injected clocks (`MonotonicClock`, `ManualClock`), `Tween` with easing, `Timeline` callbacks, seeded `Particles` and `Fireworks`, typed text and gradient text. |
| Input | `input` | `decode_keys` turns bytes into keys, `KeyMap` turns keys into actions, `FdSource` reads without blocking, and `ListSource` gives scripted input for tests. Actions: `up down left right fire pause select back quit mute help`. |
| Audio | `Audio` | `Audio.cue(name)` never blocks, never raises, is never required, and honours mute. `ThreadedAudio` wraps a blocking backend with a bounded queue. Standard cues: `click select blip laser hit explode bounce pickup levelup gameover win`. |
| Inline effects | `inline` | line-oriented flourishes printed between a host's own prompts: `type_line`, `result_line`, `pulse_line`. Plain terminals and reduced motion get the final text at once. |
| Arcade helpers | `arcade` | a fixed simulation step, a centred playfield, a HUD that compacts on narrow terminals, and banners. |
| Plugins | `plugin` | content-identified, capability-scoped, preemptible, failure-isolated scenes that run in their own process (`daemonarchy-plugin-child`; see [installer-extensions.md](installer-extensions.md)). `daemonarchy-plugin-seal` seals each manifest's entry hash and writes the trusted index. |
| Windows | `windows` | extra windows for extensions, opened, closed, resized, selected, listed and retitled through the host. See below. |
| Scenes | `scene` | `Scene` (`update`, `draw`, `plain_lines`) and `run_scene`, which owns timing, input, resize, pause, mute, preemption and terminal restore. |

## Behaviour a host can rely on

- **Plain terminals** (serial, dumb, pipes, `DAEMONARCHY_CHARM=off`) get `Scene.plain_lines` once; no cursor
  addressing is sent.
- **Reduced motion** (`DAEMONARCHY_REDUCED_MOTION=1`) is visible to scenes as `ctx.reduced`. The SDK's own effects
  stop animating, and scenes should too.
- **Small terminals** (under 40 columns or 16 rows, or below a scene's minimum size) show "Terminal too small" and the
  size needed, instead of the scene. The scene is not updated.
- **Preemption**: `run_scene(..., preempt)` stops at the next frame when the predicate is true. A scene cannot refuse.
  Hosts use this for prompts, errors and completion.
- **Long stalls** (a suspended window) are clamped to 0.1 s of simulation.
- **Sound** is a request. Mute, no device, serial and SSH all mean silence, and nothing in the SDK waits for it.

## Windows for extensions

An extension (a plugin in its own process) can ask for windows. It never talks to tmux or the terminal. It queues
requests with `ctx.windows`; the host validates and performs them, and the answers come back as events on a later tick.

| Verb | `ctx.windows` call | Result |
| --- | --- | --- |
| open | `open(title, cols, rows)` returns a reference | event `opened` (`ref`, `w`, `cols`, `rows`) or `refused` |
| close | `close(w)` | event `closed` (`w`, `by`) |
| resize | `resize(w, cols, rows)` | event `resize` |
| select | `select(w)` makes it the shown window (`0` is the run's own window) | event `selected` |
| list | `list()` returns a reference | event `list` with `windows: [{w, title, cols, rows, selected}]` |
| title | `set_title(w, text)` | none |

Events also arrive when the user closes a window (`closed`, `by: "user"`) or changes its size (`resize`). A Lua scene
receives them through optional hooks: `on_window_event(self, ev, ctx)`, `window_actions(self, wid, actions, ctx)` for input
typed in a window, and `draw_window(self, canvas, wid, ctx)` to paint one. The canvas has the window's size.

**What the host enforces**, whatever the extension asks:

- the `window` capability in the manifest (without it every verb is refused with `no-window-capability`);
- at most `limits.windows` windows per run (1 to 4);
- window sizes of 20 to 200 columns by 6 to 60 rows;
- titles of at most 40 printable characters, with shell metacharacters removed;
- at most 8 requests per tick;
- ownership: an extension can close or resize only windows it opened. It can select, list and retitle window 0 (the run's
  own window), but cannot close or resize it, because it is the terminal.

tmux window ids come from tmux and are held by the host. The extension never supplies or sees one, so the installer's
own windows cannot be addressed.

**Backends**, chosen by `choose_backend(caps, env)`:

- `TmuxBackend`: each window is a tmux window running a viewer that the host feeds validated frames over a private unix
  socket in a 0700 directory. It uses only `new-window`, `resize-window` (with `window-size manual`), `select-window`,
  `rename-window`, `kill-window` and `list-windows`, and only on windows this host created. A resize event is reported only
  after the window has settled at its requested size, so startup noise is not taken for a user resize.
- `InlineBackend`: no tmux. Windows are framed panels drawn inside the one terminal, with a z-order. `select` brings a panel
  to the front, and the front panel receives the keyboard. This is a degradation, and it is shown as one.
- `NoWindows`: serial, plain or headless. Every `open` is refused with the reason `no-windows`.

## The installer is the first consumer

The installation screen draws every frame through `Canvas` and `Screen`, and takes colour depth, glyphs, palettes,
gradients and key decoding from the SDK. It keeps no private copy of them. Its flourishes (title typing, result
sparkles, disk-warning pulses, the first-boot celebration and the welcome animation) are built on `inline`, `Fireworks`,
scenes and an overlay `Screen`. The mascot art and the installer's layout are installer content; how they are drawn is the
SDK's.

## Privilege boundary

The SDK does not read installation state, touch disks, packages or the network, or perform any privileged operation. Scenes
see only a `Context`: capabilities, colours, glyphs, audio and the clock.

## Pixel layer (API 2.1)

`system/visual/gfx.hpp` (`davisual::gfx`) adds the pixel layer beyond the cell canvas; its design is in
[the ANSI UI SDK roadmap](roadmap/ansi-ui-sdk.md). Games and animations draw on a `Surface` of RGBA pixels, and a backend
presents it.

| Piece | What it is |
| --- | --- |
| `Surface` | clear, rect, frame, anti-aliased `line`, `disc`, `ring`, `polygon`, `polyline` and `round_rect`, linear and radial gradients, `blit` (opacity, flip), nearest and bilinear scaling, crop, fade, brightness, sprites from character rows, and `TileMap` |
| Colour | blending, lerp, additive light and brightness in linear light (half the light of white is sRGB 188, not 128), `hsv`, and the vt16 and xterm256 palettes |
| Text | Terminus 8x16 (the `vt(4)` font), whole-number scale, `smooth` (bilinear plus smoothstep, anti-aliased at any size), shadow and gradient text |
| Quantise | `quantize(surface, palette, Dither::{None, Bayer4, Bayer8, FloydSteinberg})` |
| Transitions | `transition(a, b, kind, t, seed)`: fade, wipes in four directions, dissolve, slides, iris, blinds and zoom. `apply_ease` names: out, in_out, smooth, cubic_*, back, bounce, elastic |
| `Sparks` | sub-cell particles with gravity, additive glow and cooling colour |
| Cells | `render_cells(surface, canvas, col, row, CellOptions)`: for each cell, the best (glyph, foreground, background) for a block of pixels. `Half` is 1x2 pixels, `Quad` 2x4 (quadrants and quarter-height blocks), `Braille` 2x4. At depth 16 or 8 the 25, 50 and 75 percent shade glyphs are candidates, so a cell can show a blend of two palette colours. The output is ordinary `Canvas` cells, so `Screen` diffing, overlays and scenes work unchanged |
| `rasterize` | what the `vt(4)` console draws for a `Canvas` (8x16 cells, Terminus glyphs and block elements), as a `Surface`, for previews and screendump-style tests |
| `Framebuffer` | FreeBSD `vt(4)` only: console tty, `FBIOGTYPE`, `KDSETMODE` graphics mode, mmap, 32 bits per pixel. It restores text mode on destruction |
| `write_png`, `hash` | frame snapshots |

Lua scenes get `sdk.gfx` (`luagfx.cpp`): `sdk.gfx.new(w, h)` surfaces with the drawing methods above, `canvas:pixels(mode)`
(the surface size that fills the canvas), `canvas:surface(s, col, row, mode)`, `sdk.gfx.transition`, `quantize`, `sparks`,
`sprite`, `hsv`, `lerp` and `ease`. A surface is at most 1024 by 1024 pixels, and a scene may hold 8 Mpixel at once.

The `gfx-demo DIR` tool writes the showcase scene through every cell mode as PNG files. On an 80x25 console with 16 colours,
a gradient sky without shade glyphs is four flat bands. With them it is a dithered ramp of about 20 steps, and the sun stays round.

## Environment

`DAEMONARCHY_COLOR`, `NO_COLOR`, `DAEMONARCHY_GLYPHS`, `DAEMONARCHY_REDUCED_MOTION`, `DAEMONARCHY_CHARM`,
`DAEMONARCHY_CONSOLE`, `DAEMONARCHY_SOUND=off`.

## Verification

The suites run on FreeBSD with scripted input and a manual clock: capability negotiation, drawing and diffing, motion,
input decoding, audio, the scene loop (pause, mute, preempt, resize, stall), the sample host, the pixel layer, the Lua
plugins and games, and the window backends (which also run against a real tmux server). A plugin started as root runs as
uid and gid 65534 with no groups, in `/`, unable to write or fork. A `vt(4)` console, serial and SSH are checked on real
hardware as part of each release's acceptance.
