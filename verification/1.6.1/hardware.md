# 1.6.1 physical hardware results

Recorded 2026-12-16. Each machine was installed by the operator from a USB stick. The installed
system was then checked over the installer's approved remote-debug connection (SSH on port 2222,
key approved on the console). The raw sessions are not committed. They held debugging output and
private addresses.

**Operator decision, 2026-12-16.** These machines are validated for 1.6.1 on the candidates below.
The release images were not installed on them again. Each was rebuilt from the same or a later
product commit, with one revised package (`x11-wm/omarchy` 4.6.0_4 to 4.6.0_5). That change is the
Raspberry Pi first-load fix described for the Pi 4 below.

| Machine | Image installed | Product | Release image | Result |
| --- | --- | --- | --- | --- |
| MSI Raider 18 HX (amd64, RTX 5080) | amd64 r7, ISO `000fdd29…` | `790e3a08` | amd64 r9, ISO `4ada7a34…` | Installed and reached the desktop on `nvidia-drm` with driver 620.73.04. CUDA 13.5 setup installed `cuda-toolkit-13-5`; `nvidia-smi` reported the RTX 5080; Cudalab built and launched on the GPU (operator confirmed). The installer wrongly reported "CUDA and cudalab could not be installed". `2b746dea` fixes that report, covered by `tests/linux-cuda.sh`. |
| MacBookPro16,1 (amd64, Radeon Pro 5500M, BCM4364) | amd64 r8, ISO `1359a031…` | `2b746dea` | amd64 r9 | Installed with no "GPT table is corrupt" messages. The desktop ran on `amdgpu` with full effects, Hyprland at about 0.2% CPU. BCM4364 firmware was acquired and installed, and `wlan0` came up. Only the known Mac firmware messages appeared in the log. |
| Raspberry Pi 4 Model B | aarch64 r5, ISO `2f9fa825…` | `2b746dea` | aarch64 r6, ISO `c8495f8d…` | Booted from USB and installed. The installed disk booted on its own to the desktop (`efifb_drm`, llvmpipe), and onboard Ethernet `genet0` worked. With omarchy 4.6.0_4 the board shut down at 85.7 °C while the shell redrew continuously. The 4.6.0_5 fix was applied to that installed system and checked after a fresh login: Hyprland idle, 80–88% CPU idle, 55–60 °C. The release image carries 4.6.0_5. |
| Raspberry Pi 5 Model B | rpi5 r3, ISO `b41ce8e7…` | `790e3a08` | rpi5 r5, ISO `45b66f30…` | Booted from USB and installed, and the installed disk booted on its own to the desktop with the lighter look. Hyprland ran at about 0% CPU, and keyboard and mouse were normal (operator). The install logged 30 "GPT table is corrupt" messages from the capacity check. `0edd7a5b` fixes that (0 on the later Pi 4 and MacBook installs). |

The release images in the "Release image" column are the published ones. Their hashes are in
[release-1.6.1.md](../../docs/release-1.6.1.md#what-you-download).
