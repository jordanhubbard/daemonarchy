#!/usr/bin/env bash
# The release package build rebuilds what is kernel-bound or changed, and nothing else.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
script=$here/scripts/build-release-packages.sh
bash -n "$script"
# shellcheck disable=SC1090
source "$script"

# Kernel-bound and release-changed origins are rebuilt ...
for origin in graphics/drm-612-kmod graphics/gpu-firmware-amd-kmod net/wifi-firmware-iwlwifi-kmod \
              net/if_brcmfmac-kmod x11/nvidia-driver x11/nvidia-kmod graphics/nvidia-drm-612-kmod \
              x11/linux-nvidia-libs x11-wm/omarchy x11-wm/daemonarchy; do
  must_rebuild_origin "$origin" || { echo "$origin must be rebuilt" >&2; exit 1; }
done
# ... and the retained userland is not (chromium would take many hours).
for origin in www/chromium multimedia/obs-studio net/tigervnc-viewer x11-toolkits/fltk x11/quickshell \
              x11-toolkits/aquamarine devel/usage archivers/7-zip security/sudo; do
  ! must_rebuild_origin "$origin" || { echo "$origin must be retained" >&2; exit 1; }
done

# The bulk list is the ISO's origins plus the live root's, once each.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ORIGINS_FILE=$work/origins bash "$script" origins >/dev/null
[[ $(sort "$work/origins" | uniq -d | wc -l) -eq 0 ]]
for origin in net/tigervnc-viewer x11-toolkits/fltk x11-wm/daemonarchy x11-wm/omarchy net/if_brcmfmac-kmod \
              x11/nvidia-kmod graphics/drm-612-kmod security/sudo archivers/7-zip x11/quickshell \
              databases/py-sqlite3@py312; do
  grep -qx "$origin" "$work/origins" || { echo "$origin missing from the bulk list" >&2; exit 1; }
done
[[ $(wc -l <"$work/origins") -ge 30 ]]

# A top-level make.conf under -e is silently ignored by Poudriere. Refuse it
# before invoking Poudriere or creating a bulk result, even if another file is valid.
mkdir -p "$work/config/poudriere.d" "$work/bin"
printf 'MAKE_JOBS_NUMBER=4\n' >"$work/config/make.conf"
printf 'MAKE_JOBS_NUMBER=3\n' >"$work/config/poudriere.d/make.conf"
cat >"$work/bin/poudriere" <<'EOF'
#!/bin/sh
echo invoked >>"$PROBE"
echo 'Ports to build: fixture'
EOF
chmod +x "$work/bin/poudriere"
for action in plan bulk; do
  if PATH="$work/bin:$PATH" PROBE="$work/probe" POUDRIERE_ETC="$work/config" \
      EVIDENCE="$work/evidence-$action" bash "$script" "$action" >"$work/$action.out" 2>&1; then
    echo "$action accepted ignored top-level make.conf" >&2
    exit 1
  fi
  [[ ! -e "$work/probe" && ! -e "$work/evidence-$action" ]]
  grep -q 'poudriere.d/make.conf' "$work/$action.out"
done
mv "$work/config/make.conf" "$work/config/poudriere.d/make.conf"
for action in plan bulk; do
  PATH="$work/bin:$PATH" PROBE="$work/probe" POUDRIERE_ETC="$work/config" \
    EVIDENCE="$work/evidence-$action" bash "$script" "$action" >/dev/null
done
[[ $(wc -l <"$work/probe") -eq 2 ]]

# A new release cannot reach Poudriere when native bootstrap preparation fails.
# The fixture has no poudriere.conf; this fails on FreeBSD as well as other hosts.
for action in plan bulk; do
  if PATH="$work/bin:$PATH" PROBE="$work/probe" POUDRIERE_ETC="$work/config" \
      RELEASE=1.6.0 ARCH=aarch64 EVIDENCE="$work/new-$action" \
      bash "$script" "$action" >"$work/new-$action.out" 2>&1; then
    echo "$action continued after missing native bootstrap context" >&2
    exit 1
  fi
  [[ $(wc -l <"$work/probe") -eq 2 ]]
done

# Unknown commands print usage and fail.
! bash "$script" nonsense >/dev/null 2>&1
echo 'build-release-packages checks passed'
