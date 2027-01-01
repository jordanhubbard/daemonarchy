# Installer progress

The install screen shows what the installation is doing while it runs. Every counter measures something real. The two
figures that cannot be measured, the overall percentage and the time left, are labelled estimates and say what they
are built from. Only the installer's exit status says whether the installation succeeded.

The screen is `system/installer-ui`, a C++ program. Its parts are the progress model (`progress_model.cc`), which reads
the installer's log and the kernel's counters and produces one snapshot; the dashboard (`dashboard.cc`), which draws
that snapshot; the tmux session (`fullscreen.cc`), which holds the screen and its windows; the charm (`charm.cc`), which
draws the mascot and the flourishes; and the sound player (`sound.cc`, with its cues in `sound-cues.lua`).

## What the log tells the screen

| Marker | Meaning |
| --- | --- |
| `@@phase NAME` | A phase has started (`disk`, `partition`, `base`, `loader`, `config`, `fetch`, `packages`, `install`, `user`, `verify`, `finish`). |
| `@@step NAME` | A stage marker inside a phase. |
| `@@plan {...}` | The package plan, printed once it resolves: the packages to install, the archives to fetch, the bytes to download and the bytes installed. The download total comes from here. |
| `@@fetch {...}` | Bytes and archives fetched so far, against the plan's totals. |
| `@@progress ...` | A measured counter advanced. |
| `@@target NAME` | The target disk and pool, so the meters measure that disk. |
| `@@failed`, `@@cancelled`, `@@rolledback`, `@@withheld` | The screen's end states for a failed, cancelled, rolled-back or withheld step. |

A malformed marker is ignored with a warning. A warning never turns a successful installation into a failure.

## The header

The header is always visible and says where the installation stands:

```
elapsed 0:12:34   stage 7 of 11: Download   ≈27% done (estimate)   about 0:31:20 left (estimate from measured rates)
packages 345 of 1,217 installed   downloaded 1.04 of 3.63 GiB at 1.8 MiB/s
```

| Figure | Kind | How it is made |
| --- | --- | --- |
| elapsed | measured | from the first stage's start |
| stage N of M | measured | the stage list; M includes an optional stage the machine will run (CUDA on an NVIDIA GPU) from the start |
| packages X of Y installed | measured | X is the number of packages pkg reports extracted, clamped to Y; Y is the plan's package count |
| downloaded A of B | measured | A is the bytes received; B is the plan's download total, marked `≈` until the plan exists |
| rate | measured | bytes over the last ten seconds of real time; shown only after at least three seconds of samples |
| overall percent | **estimate** | each stage is weighted by what it took in a real install and counts its measured progress inside it. It only moves forward. 100% only when the installer reports success |
| time left | **estimate** | per unfinished stage, from the measured rate where one exists, otherwise from the baseline. The label says which. Nothing is shown as known before a rate exists |

The baseline is a real complete install; it is only the starting expectation, and measured rates replace it.

## The timeline

Each stage with when it started (offset from the first stage), how long it took or has taken, and how long it is
expected to take. A tall screen shows a table (STAGE, STARTED, TOOK / ELAPSED, EXPECTED); a shorter one shows the same
as chips (`Download 12:34/~34:35`). `t` cycles automatic, table and chips.

## The package ticker belongs to its phase

The ticker (the names pkg is processing and its `n/N`) is shown only in the phase that fed it, the download and the
install. After the install phase it is hidden; the later stages show the latest log line, and the header keeps the
final package count.

## What each element measures

| Element | Measures | Source |
| --- | --- | --- |
| Stage timeline | The running stage, the finished stages and each stage's elapsed time. Encrypt shows as skipped when the disk is not encrypted. | `@@phase` and `@@step` markers, with the installer's own clock. |
| Measured counter and bar | Storage preparation milestones, archives expanded, downloads pkg reported complete, or the package position. The bar fills only as that counter advances. | `@@progress` events and pkg's output. |
| Download bytes | Bytes received for finished archives plus the one in progress, the archives finished, and pkg's rounded total, labelled as pkg's estimate. | `@@fetch` lines from pkg's event pipe. |
| Spectrum | One bar per CPU core (eight at most; more cores are averaged in groups), plus disk write and read, I/O operations per second, network in and out, and ZFS logical writes. Bars scale to the busiest rate seen, on a logarithmic axis; the numbers under them are exact. | Kernel counters sampled four times a second: `kern.cp_times`, `kern.devstat.all`, the interface counters, `vm.stats`, and the ZFS ARC and pool counters. Memory disks and pass-through devices are excluded. |
| Scope | The last minute of disk-write and network-in rates as oscilloscope traces. | The same samples. |
| Activity lines | Exact rates: disk write and read, I/O per second, ZFS write rate, network in and out with the busiest interface, CPU cores and load, memory in use, ZFS ARC size. On an encrypted install, a line notes that every pool write is encrypted by GELI. | As above. |
| Waiting and warning lines | "Waiting for the next progress report" after five seconds without a new counter or package; invalid or out-of-order events; the installer's exit status. | The model's checks. A wait never animates the counter. |

`v` cycles the visual style between spectrum, scope and bars. `DAEMONARCHY_PROGRESS_STYLE=spectrum|scope|bars|plain`
chooses the starting style, and `DAEMONARCHY_REDUCED_MOTION=1` draws static bars and redraws at most once a second.

Animation smooths only between real samples: bars rise quickly and fall slowly toward the latest measurement, peak caps
decay, the ticker slides when a new package is reported, and the scope scrolls as samples arrive. When nothing is
measured, nothing moves except the live activity. The logo appears only on screens with at least 50 rows; smaller
screens show a one-line wordmark.

When no report arrives for twenty seconds, the mascot looks around and a line says "Still working: no new progress
report for" the elapsed time.

## Charm and sound

Every flourish and every sound marks something that really happened, or a wait that really is a wait. None of them
moves along a track, fills, counts or estimates. The progress model turns its observations into numbered events, and
the screen and the sound player both react to the same events.

| Phase | What you see | What you hear |
| --- | --- | --- |
| Welcome screen | The logo's colours drift and the mascot blinks while the screen waits for Return. | The boot chime. |
| Configurator screens | Each screen title types in. | A whoosh. |
| Network bring-up | A mark for each check: adapters, addresses, DNS, clock, firmware, Wi-Fi. | A rising "connected" or a falling "uh-oh". |
| Disk confirmation | The destruction warning pulses red three times. | A two-tone klaxon; on the final "Install" confirmation, a rising launch. |
| Each stage | A card with the stage name opens for a moment; a finished stage is marked on the timeline. | A rising arpeggio when a stage starts, a bell when it finishes. |
| Packages | A note lights beside the ticker; every 50 packages a banner flashes. | A blip whose pitch walks a scale with the package count; a short fanfare every 50. |
| While working | The mascot's trident moves at a pace set by the measured activity. | Optional chiptune that follows CPU, disk and network activity. Silent when nothing is measured. |
| A genuine wait | After 20 seconds with no report the mascot looks around and a line says so. | A soft two-note "still here", once per wait. |
| Warnings and failures | Warning and failure lines. | "Uh-oh" for a warning; a descending trombone for a failure. |
| Completion | Fireworks, a "Daemonarchy is installed" card and a happy mascot for a few seconds. | A fanfare, or the failure sound. Only the installer's exit status starts it. |
| First boot | An animated welcome with the mascot, once. | The greeting chime. |

### Controls

- On the install screen the corner shows the sound state (`♪ 70%`, `♪ muted`, `♪ quiet 70%`, or `♪ off` with the
  reason).
- `C-b m` mutes or unmutes; `C-b +` and `C-b -` change the volume in steps of 10. With the progress pane focused,
  `m`, `+` and `-` work directly.
- `DAEMONARCHY_SOUND=on|quiet|off` sets the mode. `quiet` plays only the major cues: stage changes, network results,
  the warning and the result. `DAEMONARCHY_SOUND_DEVICE` (default `/dev/dsp`) and `DAEMONARCHY_SOUND_DIR` locate the
  device and the cue files. A CIDATA answers file may set `sound=` (see [the answers file](installer-answers.md)).

### When it is silent

- On serial consoles and serial-class terminals, and in a process with no local console.
- Unattended installs, unless `sound=` asks for sound.
- With no audio device: the player stays off if no `/dev/dsp` appears.
- With `DAEMONARCHY_REDUCED_MOTION=1` the sounds keep playing but the flourishes draw as single static frames. Plain
  output and `NO_COLOR` get plain lines.

A sound never delays or fails anything. The player synthesizes every sound from oscillators, noise and envelopes, with
no sample files, and one player process per user owns the device. Front ends send it cues without blocking; with no
player, a full queue or a broken device, a cue is dropped.

## Window controls (tmux)

On the console and over SSH the screen is window 0 of a private tmux session. tmux's own model and default keys
apply, with the `Ctrl-b` prefix. The status line lists the windows and shows `C-b ? help`.

| Keys | Action |
| --- | --- |
| `C-b %` / `C-b "` | Split left/right or top/bottom. The new pane asks what to show: 1 install log, 2 diagnostics, 3 remote debugging, 4 shell. |
| `C-b o`, `C-b` arrow keys | Move between panes. |
| `C-b x` | Close the pane after confirmation. The progress view refuses. |
| `C-b z` | Zoom or unzoom the pane. |
| `C-b c` | New window (the same chooser). |
| `C-b n`, `C-b p`, `C-b 0`–`9` | Next, previous or numbered window. `C-b 0` is the progress view. |
| `C-b &` | Close the window after confirmation. Window 0 refuses. |
| `C-b w` | Window list. |
| `C-b [` | Scroll and copy mode, for example in the log pane; `q` leaves it. |
| `C-b ?` | The key list. |
| `C-b r` | Redraw the screen. Without tmux, `r` in the progress view does the same. |
| `C-b G`, `C-b H`, `C-b R` | Open the install log, diagnostics or remote debugging in a new window. |
| `C-b e`, `C-b g` | Open the extensions menu, or the games, in a window. |
| `C-b d` | Not available: the installer cannot be detached. It shows a message and changes nothing. |
| `C-b C-b` | Sends a literal `Ctrl-b` to the pane. |
| `exit` | In a shell pane, closes that pane. |
| `v`, `t` | Change the visual style; change the timeline form. |

Text written straight to the console, past tmux, would scroll the screen out of step with tmux's redraw. The live image
therefore keeps syslog off the console, and on the vt console the installer redraws the whole screen every few seconds
while the session exists. `C-b r` redraws at once.

Nothing here needs function keys or a virtual console switch: vt(4) binds console switching only to Alt+F1–F12 and
Print Screen, which many laptops do not have.

Closing panes or windows never affects the installation, which runs outside the session. The progress view cannot be
closed while installing; if it exits, tmux starts it again. When the installation finishes while other panes or windows
are open, the progress view shows the result and waits until they are closed; a shell is never killed.

Terminals too small to split are zoom-only: a new split opens as a full-screen window, and `C-b 0` returns to the
progress view.

The diagnostics view refreshes every five seconds with the processes using the most CPU, the partition table, the pool
status, the target's free space, interface addresses and the end of the kernel message buffer. It is read-only.

## Remote debugging during the installation

Console-approved remote debugging keeps running from the configurator through the installation to its end. In the
installer menu, **Remote debug in the background** starts the listener after a confirmation. Every new agent still
needs approval at the console. During the installation the progress view shows "Remote agent pairing request waiting:
press C-b R". `C-b R` opens a window attached to the background listener, where the fingerprint is approved or denied.
The listener runs in its own process group, so a later Ctrl-C or hangup at the console does not stop it.
`daemonarchy-debug stop` stops it and revokes the pairing.

## Terminals and colours

- **System console (vt(4)).** The console uses the sixteen vt colours directly and never sends 24-bit colour, because
  vt(4) reduces `38;5;N` to its sixteen-colour palette and reads `38;2;R;G;B` as separate attributes. Inside tmux the
  installer tells tmux the console has sixteen colours.
- **SSH and other terminals.** `TERM=*256color*` gets 256 colours, and `COLORTERM=truecolor` adds 24-bit colour. Plain
  `xterm` gets 16 colours.
- **Serial-class terminals** (`vt100`, `vt220`, `ansi`, `cons25`) get the progress screen without tmux, in ASCII with
  the eight basic colours.
- `NO_COLOR=1` removes colour. `DAEMONARCHY_COLOR=none|8|16|256|truecolor` overrides detection, but never enables 256 or
  24-bit colour on the console.

The screen reflows on resize, clips to small terminals and restores the cursor and screen on exit or interruption. It
redraws only the cells that changed, at most ten frames a second. Without tmux the installer falls back to the direct
screen, and then to a passive log tail.

## When the installation fails

Only the installer's exit status decides whether the installation succeeded. A progress warning, such as a counter that
went backwards, is printed beside the result and never turns an installer that exited 0 into a failure.

On a failure the progress view keeps its red card and says that the installation failed, with its exit status. It does
not time out: a key brings up the summary, the logs and what to do next. The summary lists the end of the installation
log without progress markers, the stages and the last log lines, the installer's exit status and last recorded stage,
and where the logs are: the installation log and trace on the live system, and the copies on the target disk when it is
mounted. A menu follows: view the full log, open a shell, reboot or power off. Retrying in the same boot is not offered:
a failed run can leave the target pool imported, so the machine is rebooted and the installer started again.

Unattended installs with CIDATA keep their behaviour: the failure card shows for a few seconds, nothing waits for a key,
the same explanation is printed without a menu, and a successful unattended install powers off.

## One progress model

`progress_model.cc` is the single producer. It reads the installation log and the optional acquisition journal, samples
the kernel counters and returns a snapshot: stages with elapsed times, the measured counter, the package ticker, the
activity rates and their history, the target disk and pool, warnings and the result. The dashboard draws the snapshot,
and `system/installer-ui/progress_model.h` is the model's contract with the `@@` markers above.

An optional authenticated-acquisition journal uses the package engine's event contract. Journal events must be ordered
and preserve the pins of the selected transaction. Verified archive bytes are neither network throughput nor
installed-package counts, and acquisition never authorizes installation.

## Tests

The tests are in `system/installer-ui` as `*_test.cc`: the progress model and its replay of a real install log
(`stats_replay_test.cc`), the dashboard in a pseudo-terminal (`dashboard_pty_test.cc`), the charm, and the sound player.
