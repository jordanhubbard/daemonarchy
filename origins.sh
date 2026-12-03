# Ports whose packages Daemonarchy publishes itself rather than taking from
# pkg.FreeBSD.org: the Omarchy ports, and ports carrying fixes the official
# packages lack yet (x11/quickshell; net/tigervnc-viewer with the fltk 1.3 it
# links, because pkg.FreeBSD.org moved fltk to 1.4 and dropped the viewer).
# Sourced by build-iso.sh and pkg-repo.sh.
OMARCHY_ORIGINS="
audio/cliamp devel/tobi-try devel/usage editors/omarchy-nvim editors/omawrite
graphics/omasnap graphics/tensaku math/omacalc misc/ttfx multimedia/omacut
sysutils/herdr sysutils/lazydocker sysutils/tzupdate sysutils/udiskie
x11-fonts/ia-writer-fonts x11-themes/aether x11-wm/omarchy
x11-wm/daemonarchy ports-mgmt/daemonarchy-pkg x11/hyprland-preview-share-picker x11/owe
x11/owe-lockfeed x11/quickshell
net/tigervnc-viewer x11-toolkits/fltk
"

# The ISO also carries kernel modules built for its own kernel. They stay off
# the online repository, which installed systems on older kernels also use.
# The installer explicitly selects this image's matched desktop pair before
# writing a disk; transitive build dependencies alone are not copied to the ISO.
ISO_ORIGINS="$OMARCHY_ORIGINS
archivers/7-zip
x11-wm/hyprland x11-toolkits/aquamarine
graphics/drm-612-kmod graphics/gpu-firmware-kmod net/wifi-firmware-kmod
net/if_brcmfmac-kmod
x11/nvidia-driver x11/nvidia-kmod graphics/nvidia-drm-612-kmod x11/linux-nvidia-libs
"

# Kernel and driver ports above that are amd64-only (ONLY_FOR_ARCHS=amd64:
# NVIDIA and the Apple T2 BCM4364 driver). An aarch64 bulk list and image omit
# them; see docs/aarch64.md. graphics/drm-612-kmod is not listed: it builds on
# aarch64 too, but only the core and the VirtIO GPU driver (a KMS device for
# QEMU and UTM guests), not amdgpu, radeon or i915.
ISO_ORIGINS_AMD64_ONLY="
net/if_brcmfmac-kmod
x11/nvidia-driver x11/nvidia-kmod graphics/nvidia-drm-612-kmod x11/linux-nvidia-libs
"

# The live desktop's packages (build-iso.sh live-packages) are installed into
# the live root from the same poudriere repository. The desktop's own
# dependencies already bring Hyprland, seatd, D-Bus, Mesa, foot, DejaVu, GTK 3
# and PyGObject into the bulk; these origins are needed only by the live root
# (sudo, and py312-sqlite3 for parallel-fetch's exact install plan).
# Add them to the bulk list with ISO_ORIGINS. They are not copied into the
# ISO's package repository.
LIVE_ORIGINS="
security/sudo databases/py-sqlite3@py312
"
