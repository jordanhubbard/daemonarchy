# ANSI graphics SDK, installer dashboard and arcade games (1.7)

Operator order (2026-12-29): bring back the 1.6.1 artwork and flow, the ANSI graphics SDK, and the games built on it;
port the dashboard and transitions but do not port them verbatim; raise the apparent resolution of games and
animations; add what the SDK lacks; make the games more faithful to the classics they clone, using the screen
resolution and colour shading (fades, dithering) for a higher apparent resolution.

## 1. What 1.6.1 had, and what main already carries

The sibling repositories hold nothing for this: the 1.6.1 installer and SDK live in this repository at tag
`daemonarchy-1.6.1`, and most of it was already ported to C++/Lua on `main` while the Python was retired. Only the
tmux dashboard and the 1.6.1 look were not brought to the 1.7 media (#1305, #1306 added the logo, the boot splash and the
`daemonarchy-tui` screens).

| Piece | 1.6.1 (tag `daemonarchy-1.6.1`) | On main now |
| --- | --- | --- |
| SDK | `overlay/usr/local/lib/daemonarchy-visual/daemonarchy_visual/*.py`: caps, palette, glyphs, `Canvas`/`Screen` (cell grid, changed-cell diff), layout, `Timeline`/`Tween`/`Particles`/`Fireworks`, input actions, `Audio.cue/blip`, inline flourishes, `Scene`/`run_scene`, arcade helpers, plugin runtime + sandboxed Lua, windows (tmux/inline/none) | `system/visual` (`davisual`, API 2.0): the same, in C++17; `luascene.cpp` runs Lua scenes in a sandbox |
| Installer screens | `configurator` (bash + gum), `install-screen` (tmux session, window 0), `install-views`, `dashboard` | `pkgs/sysutils/daemonarchy-tui` (our screens), `pkgs/sysutils/daemonarchy-install` (engine, interview, `CharmPrompter`) |
| Transitions, mascot, fireworks | `charm.py` | `system/installer-ui/charm.cc` (`transition`, `result`, `cheer`, `attract`, `welcome`, mascot) |
| Dashboard | `progress-dashboard.py` + `progress-model.py` in a tmux window with `install-tmux.conf` (window 0 progress, C-b splits/windows for log, diagnostics, remote debug, extensions; status line with sound state) | `system/installer-ui`: `progress_model.cc`, `fullscreen.cc` (the full-screen view: header, timeline, ticker, spectrum/scope/bars), `dashboard.cc`, `progress_dashboard` binary. Not started by the 1.7 engine or on the media; the tmux session is not carried |
| Sound | `sound.py` | `system/installer-ui/sound.cc`, `sound-cues.lua` |
| Artwork | `usr/local/share/daemonarchy-installer/logo.txt`, `brand-daemonarchy.lua` (loader brand), mascot frames in `charm.py` | `release/live/logo.txt`, `mklogo.cc` (boot splash), loader banner |
| Games | `extensions/games/*` (four Python games, `fishtank.lua`), feed in `daemonarchy-extensions` | `extensions/games/*` (Lua, API 2.0), `system/extensions` (registry, bundle, views) |

### Games that exist (exactly)

All are original names and code (GAME-001: no ROMs, no copied assets), 20 fps, drawn as text cells at roughly 40x20 cells
(`min_size` 42x24), seeded rules in a `Game` table and a scene that draws it.

| Game | Clones | Notes |
| --- | --- | --- |
| Hordeshot (`hordeshot`) | Space Invaders | 8x4 horde of 3-cell sprites, one shot at a time |
| Shatter (`shatter`) | Breakout | 10x5 bricks, 7-cell paddle, ball in slices |
| Rockdrift (`rockdrift`) | Asteroids | wrapping field, splitting rocks, thrust and drag |
| Wyrm (`wyrm`) | Snake | grid snake, two columns per cell |
| Fish tank (`fishtank`) | toy | 64x40 pixel-shape scene (16 colours, half blocks); unchanged |

There is no Pong, Tetris or Pac-Man. The roster below adds them (section 4).

### What 1.6.1's SDK lacked

Everything is cell based: one glyph and one foreground/background pair per cell, 40x20 cells of play field.
Missing: a true pixel surface; alpha and gamma-correct blending; anti-aliased lines, circles and polygons; gradients;
scaling; sprites with palettes and flips; tile maps; a bitmap font larger than one cell and smooth scaled text;
dithering and palette quantisation; colour fades and cross-fades; a transition library (wipes, dissolve, slides, iris, zoom);
more easings; sub-cell particles; a framebuffer backend; frame snapshots (PNG) for tests; pixel access from Lua.
The existing pixel plugin shape (64x40, 16 colours) is the only sub-cell surface.

## 2. Design: how to get high apparent resolution on the console

Evidence read from this tree (`pkgs/kernel/core`) and from the 1.6.1 record:

- **Colours on vt(4).** `teken_subr.h` parses `38;5;n`/`48;5;n` but not `38;2;r;g;b`; `kern/subr_terminal.c`
  (`TCHAR_CREATE`, `TCOLOR_256TO16`) reduces any index of 16 or more with `teken_256to16` to the vt palette, with brightness
  carried as bold (foreground) and blink (background). The palette is `NCOLORS` = 16 (`dev/vt/colors/vt_termcolors.c`: black,
  dark red 128/0/0, ..., dark blue 51/102/163, light gray 191, dark gray 46/51/54, ... white). So the console has exactly 16 colours;
  24-bit sequences are misread as separate attributes. This matches the 1.6.1 record in `docs/installer-progress.md`.
- **Glyphs on the default font.** `dev/vt/font/vt_font_default.c` (Terminus 8x16, BSD) maps U+2550..2593 (box drawing, half
  blocks U+2580 and U+2584, full block, the three shades U+2591..2593), U+2596..25A0 (the ten quadrants), and all 255 Braille
  patterns U+2801..28FF. It has no sextants (U+1FB00 is outside its BMP-only tables) and no U+2594/2595.
- **Pixels on the framebuffer.** `vtterm_mmap` and `vt_fb_ioctl` serve `FBIOGTYPE`, `FBIO_GETLINEWIDTH` and `FBIO_GETRGBOFFS`
  and mmap of the EFI/VBE/simple framebuffer through the console's tty (the scfb path); `KDSETMODE` `KD_GRAPHICS` stops vt from
  drawing text, `KD_TEXT` restores it. Pixels are therefore reachable on the media, 32 bpp on EFI GOP.
- **Serial.** `console="comconsole,efi"`: the serial line is a VT100-class terminal; `TERM` decides colour (plain, 8 or 16 colours),
  no Unicode beyond what the terminal has.

Decision: a layered design. A device-independent RGBA pixel surface (`davisual::gfx::Surface`) is what games and
animations draw on, at a resolution chosen from the target; pluggable backends present it:

1. **Framebuffer** (`gfx::Framebuffer`, FreeBSD vt only, opened on the console tty): true pixels, our 8x16 bitmap font
   scaled and smoothed. Entered on request and left on every exit path (KD_TEXT restored, signals handled); used by the
   dashboard and the games on the console when the framebuffer reports 32 bpp.
2. **Terminal cells** (`gfx::render_cells`), the path for SSH, tmux, serial-attached terminals and a vt console without
   framebuffer access: one cell shows a block of pixels. Half block (1x2 pixels per cell), quadrants (2x2) and Braille (2x4,
   one colour) are chosen per cell by best fit of the pixel block to a (glyph, foreground, background) triple, with
   truecolor, 256-colour or 16-colour palettes. In 16 colours the three shade glyphs (25/50/75 percent) join the candidates:
   one cell then shows a blend of two palette colours (about 700 apparent colours from 16) and a fade is a ramp of shade
   levels rather than a jump between palette entries. Blending is done in linear light.
3. **Plain ANSI** (existing `Canvas`/`Screen`): 8/16 colours, ASCII glyphs, serial-class terminals.

Auto-selection by capability: framebuffer if the console tty exposes one and the caller asked for it; else cells at the depth
`detect()` reports (16 on vt(4), never 24-bit there); else plain. The cell backend produces ordinary `Canvas` cells, so
`Screen` diffing, overlays, plugins, `run_scene` and windows keep working unchanged.

Dithering and quantisation (`gfx::quantize`) are ordered (Bayer 4x4 and 8x8) and error-diffusion (Floyd-Steinberg), to
any palette (vt16, xterm256 cube, custom); gradients and fades can be dithered at the source.

## 3. SDK additions (C++17, in `system/visual`)

`gfx.hpp`: `Px`, linear-light `lerp`/`over`; `Surface` (clear, rect, line and capsule, circle, disc, ring, polygon with
coverage anti-aliasing, rounded rectangle, linear and radial gradients, blit with opacity and flip, nearest and bilinear
scaling, tint and fade, sprites from character rows and a palette, tile maps); `Font` (Terminus 8x16 ASCII, integer scale and
smooth scale); dithering and quantisation; transitions (fade, wipe in four directions, dissolve, slide, iris, blinds, zoom);
easings (cubic, back, bounce, elastic); PNG writer for frame snapshots; `Sparks` sub-cell particles with additive glow;
`render_cells` to `Canvas`; `Framebuffer`. Lua: a `pixel2` scene shape exposing the surface to scripts.

## 4. Installer, games (later chunks)

Installer: the 1.7 engine stays authoritative. The dashboard becomes an in-process, SDK-driven view fed by the engine's
`progress_model` events (no tmux, no Python): phases with progress, live log pane, disk/partition view, throughput and
ETA, hardware summary, an animated logo intro and transitions between steps drawn with the new transitions; the plain
screens remain the fallback; `brand` and the acceptance cases must keep passing and gain screendump checks for the
dashboard and transitions frames.

Games: port the five that exist onto the pixel surface (full resolution, shaded sprites, gradients, fades), refit each to its
classic (Space Invaders: 5x11 formation stepping faster as it thins, mystery ship, shields that erode, fire rate by score;
Breakout: eight rows with speed-ups at fixed brick counts and the paddle shrinking after the top is touched; Asteroids:
the classic wave, saucer and hyperspace rules, score table; Snake: speed curve and bonus food), add Pong, Tetris (7-bag
or classic RNG, gravity table, line scoring) and Pac-Man-style maze chase if the budget allows; attract mode, high-score table,
sound events; a launcher from the installed system and the live environment. Tests: seeded deterministic rule tests and
renderer frame snapshots.

## 5. Status

Done in the first pull request: the roadmap, the pixel layer and its cell and framebuffer backends, `sdk.gfx`, and the
games below. Each game has an attract mode (it plays itself until Space), an in-session high-score table (not persisted: the
sandbox has no storage), sound events through `ctx.audio`, scripted rule tests (`extensions/games/NAME/rules_test.lua`,
run by `//system/visual:games_test`) and draws on the pixel surface at the terminal's full resolution
(`canvas:pixels("quad")`), with a bevelled, tinted look at 256 colours or more and the console's own saturated colours
and shade glyphs on the 16-colour vt(4) console.

| Game | Classic | Rules followed |
| --- | --- | --- |
| Shatter | Breakout (1976) | 8 rows of 14, 1/1/3/3/5/5/7/7 points, speed steps at the 4th and 12th hit and at the orange and red rows, paddle halves on the first ceiling touch, angle by where the ball lands, five balls |
| Hordeshot | Space Invaders (1978) | 11 x 5 formation, a sweep takes one tick per invader left, edge drop, 30/20/20/10/10, one shot, three bombs, eroding shields, saucer 50-300 by shot count, extra cannon at 1500, lower start each wave |
| Rockdrift | Asteroids (1979) | wrap-around, four shots with range, 20/50/100, 4 to 11 rocks, large and aimed small saucers (200/1000), hyperspace risk, extra ship each 10000, quickening heartbeat |
| Wyrm | Snake | queued turns, grow by one, level every ten pellets with a faster step, bonus pellet every fifth with decaying value |
| Stackfall | Tetris (1984) | 10 x 20, 7-bag, gravity table by level, 40/100/300/1200 x (level+1), lock delay, ghost, hold, preview |
| Volley | Pong (1972) | angle by hit position, every return faster, first to 11, a beatable machine, alternating serve |
| Chompers | Pac-Man (1980) | a 19 x 21 maze of our own, four ghosts with their own targets (chase, ahead, mirrored, shy), scatter and chase schedule with turn-arounds, power pellets and the 200-1600 chain, eyes return to the house, tunnel, fruit at 70 and 170 dots, speeds up each level |

Installer (second pull request): `daemonarchy-tui` (the interview's screens) gains `fx.h`: the logo arrives with a sweep of light
(frames drawn on the pixel layer, a gradient from the 1.6.1 logo colours) and each new screen is reached by a transition (dissolve,
wipe, iris, blinds in turn) between the bytes of the old and the new screen, replayed through `ansi_replay`, rendered to pixels,
mixed and put back as best-fit cells for the terminal's depth (16 colours with shade glyphs on the vt(4) console). It runs only on
a terminal that can show it (a tty, colour, Unicode, no `DAEMONARCHY_REDUCED_MOTION`, at least 40 x 16; `DAEMONARCHY_FX=off|on`
overrides); serial lines and pipes get the screens as before, and the last frame written is always the real screen.
`daemonarchy-install` shows the 1.6.1 dashboard (`progress_dashboard` of `system/installer-ui`: stage timeline, measured counters,
activity meters, mascot, finale) while the install job runs, fed by the job's event file, with the job's own lines going to the
log; the result file is written when the job ends, a failure waits for a key. Progress bars are eight times finer
(eighth-width blocks). `daemonarchy-games [ID]` (`daemonarchy-extensions games`) plays the games installed in
`/usr/local/share/daemonarchy-games` with no feed or network; they are part of the world components (`extensions/games` in
`build/nix/world/comp_hand.bzl`). The acceptance tool has a `ui` case (screendump series kept for review) and `blank` checks
that the install ran under the dashboard.

Not yet done: the dashboard's disk and partition pane and hardware summary (the engine's events
do not carry them yet); transitions between the dashboard's own views; persisted high scores; the framebuffer backend has been
compiled and unit-tested on FreeBSD but not run on a console. Limits: everything under "Done" was seen through `scene-preview` and `gfx-demo` (a rasteriser of
the vt(4) cell grid, not a real console) and in unit tests; no game has been played on real hardware or on a QEMU console.
