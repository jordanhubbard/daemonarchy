# GPU report

`daemonarchy-gpu-report` says which GPU the desktop renders on and whether that
is accelerated. It is read-only, opens no window and takes a few seconds.

```
daemonarchy-gpu-report            # a readable summary
daemonarchy-gpu-report --json     # the same, for scripts and bug reports
daemonarchy-gpu-report --from DIR # analyse saved outputs instead of running the commands
```

Run it from a terminal inside the desktop session, where `WAYLAND_DISPLAY` and `DISPLAY` are
set, so it sees what the session itself uses. From a console or over SSH it still
reports every GPU and EGL device, but it cannot name the session's renderer.

## What it reports

- The PCI display devices (`pciconf -lv`) and the GPU kernel modules loaded (`kldstat`).
- Every EGL platform and device from `eglinfo -B`, each classified as
  **hardware** (a real GPU driver), **software** (`llvmpipe`, `softpipe`, `lavapipe`,
  `swrast`) or **virtual** (virgl, VMware SVGA, and similar: accelerated by the host).
- `nvidia-smi` name, driver and bus, where present.
- The renderer the session uses (Wayland first, then X11, through `eglinfo -B -p wayland`
  and `glxinfo -B`), its OpenGL version, and the PCI GPU it runs on. On a hybrid laptop
  this is the line that matters.

`--from DIR` reads the saved outputs the command would otherwise collect: `pciconf.txt`,
`kldstat.txt`, `eglinfo-default.txt`, `eglinfo-wayland.txt`, `glxinfo.txt` and
`nvidia-smi.csv`.

The exit status is 0 when the session renders on hardware or a virtual GPU, 2 when it
fell back to software, and 3 when nothing could be determined. A software renderer never
counts as acceleration, even when a real GPU is also present: on a machine that lists
`llvmpipe` as an EGL device, only the session's own renderer decides the verdict.

## Example

A hybrid laptop with an integrated Intel GPU and a discrete NVIDIA GPU, reported from
the running desktop session:

```
GPU report
  PCI vgapci0@pci0:0:2:0 Intel   <integrated graphics>
  PCI vgapci1@pci0:1:0:0 NVIDIA  <discrete GPU>
  Kernel modules: drm, i915kms, nvidia, nvidia-drm, nvidia-modeset
  nvidia-smi: <GPU name> driver <version> bus <bus id>
  EGL Device #0  hardware NVIDIA <GPU name>/PCIe/SSE2
  EGL Device #1  hardware Mesa Intel(R) Graphics
  EGL Device #3  software llvmpipe (LLVM 19.1.7, 256 bits)
  Session renders with: Mesa Intel(R) Graphics  [hardware, via wayland] on <integrated graphics> (vgapci0@pci0:0:2:0)
  API: 4.6 (Core Profile) Mesa <version>
  Hybrid graphics: more than one GPU is present; only the one named above is used by the desktop.
  Verdict: accelerated
```

The desktop renders on the integrated GPU. The discrete GPU is present for compute (CUDA)
and for applications that request it. The software device is listed but unused.

## Frame rates

The report does not measure frame rates. `glmark2` is a FreeBSD package for amd64 and
aarch64 and is not part of the default image; install it to benchmark the GPU.

## Raspberry Pi

On a Raspberry Pi, `daemonarchy-gpu-report` without arguments instead writes the board's step-by-step log to `/var/log/daemonarchy-gpu.log`
and `GPULOG.TXT` on the EFI partition; see [VideoCore on the Pi 5](aarch64.md#videocore-on-the-pi-5).
