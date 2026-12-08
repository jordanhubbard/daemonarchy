#!/bin/sh
# The assembly metadata collector does not restore retired version/ABI gates.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
mkdir "$work/bin" "$work/All"
cat >"$work/bin/pkg" <<'EOF'
#!/bin/sh
set -eu
[ "$1" = query ] && [ "$2" = -F ] && [ "$4" = '%n %v' ]
case "$3" in */bad.pkg) exit 17 ;; esac
cat "$3"
EOF
chmod +x "$work/bin/pkg"
printf 'bash 5.2\n' >"$work/All/bash.pkg"
printf 'drm-612-kmod 6.99\n' >"$work/All/drm.pkg"
printf 'gpu-firmware-kmod 20260519\n' >"$work/All/firmware.pkg"
printf 'nvidia-driver 999.0\n' >"$work/All/nvidia.pkg"
printf 'drm-612-kmod 6.99\ngpu-firmware-kmod 20260519\nnvidia-driver 999.0\n' >"$work/expected"
PATH="$work/bin:$PATH" sh "$here/scripts/collect-gpu-packages.sh" "$work/All" >"$work/result"
cmp "$work/expected" "$work/result"
touch "$work/All/bad.pkg"
if PATH="$work/bin:$PATH" sh "$here/scripts/collect-gpu-packages.sh" "$work/All" >"$work/failed"; then
    echo 'Collector masked a failed package read' >&2
    exit 1
fi
[ ! -s "$work/failed" ]
echo 'GPU metadata collection controls passed'
