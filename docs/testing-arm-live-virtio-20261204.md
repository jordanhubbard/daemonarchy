# ARM live VirtIO desktop check — December 4

This unsigned **1.6 QA image** boots the live installer and a native Wayland
terminal in an ARM64 KVM VM. It is not a published release or physical-board
acceptance. [Exact inputs, observations and evidence hashes](../verification/arm-live-virtio-boot-20261204.json)
bind this result to source `761d8645` and raw image SHA-256
`1f8ac1d526619d9301b55745f91c00a3a02ecbf874e17a6fb140691fa2fcb2f0`.

The early preload correction leaves `virtio_gpu_drm0` attached and exposes real
DRM card/render character nodes. Hyprland 0.57.2 runs as UID 1000 with its DRM
backend at 1280×800. The actual renderer is Mesa 26.2.2 llvmpipe using LLVM 19.1.7;
this is software rendering, with no physical GPU acceleration claim.

The installer's **Open terminal** button launches Foot. Emulated USB keyboard
input runs `uname -m` and visibly returns `arm64`. Normal shell exit closes Foot
and restores the installer; **Next** opens the keyboard-layout page. Both
clients are mapped, visible native Wayland windows in the compositor IPC data.
Initial diagnostic calls lacking an instance signature refuse; selecting the
observed instance with `hyprctl -i 0` succeeds.

![Live installer and Foot displaying arm64](demos/arm-live-virtio-20261204/desktop-terminal.png)

At 624 pixels of tiled client width, installer content and controls clip. Closing
the terminal restores full width and usable controls. Full small-window
acceptance remains open. The screenshot preserves the actual output.

![Installer keyboard page after normal terminal exit and Next](demos/arm-live-virtio-20261204/live-installer-keyboard.png)

A separate fresh default boot keeps live mode off, reaches the 1.6.0 text welcome
screen, and accepts USB Return into installer options. The process and mount
checks show the text configurator, read-only root and no live configuration
overlays or graphical session.

![Default text installer options](demos/arm-live-virtio-20261204/default-installer-options.png)

Both VMs shut down normally with exit zero and release their own reservations.
The full raw input hashes unchanged after both profiles. Sparky and Madmax
independently verify all 124 retained packet members. No installation target was
attached, and no installation, compositor-failure injection, persistent installed
desktop, physical device or full-release acceptance is claimed. The Pi4 session
was untouched. All 18 release goals remain open.
