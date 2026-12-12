#!/usr/local/bin/bash
# Master a Daemonarchy release image: packages, signed feed, ISO, verification, QEMU QA
# and the USB sticks, in resumable steps. docs/mastering-1.4.1.md explains each step.
#
#   master-release.sh [--dry-run] [--force] [--config FILE] STEP...
#
#   preflight   tools, the main commit, disk space, the state file     (builder)
#   packages    kernel-bound modules, NVIDIA, omarchy, daemonarchy      (builder, hours)
#   secureboot  regenerate the module inventory; re-sign the boot bundle only if it changed (builder)
#   feed        collect and sign the application feed, print the upload plan (builder)
#   resolve     prove the MSI and MacBook selections resolve from the image's own repositories (builder)
#   catalogue   check the checkout catalogue against the source and ports revisions (builder)
#   iso         build the ISO from a clean checkout of MAIN_COMMIT      (builder, ~26 min)
#   verify      xz test, hashes, size budget, version string, ISO contents (builder)
#   hwtrace     build the hardware trace image from the verified ISO's own kernel and loader (builder, ~10 s)
#   qa          copy the ISO to QA_HOST and run test-qemu.sh there      (QA host, ~35 min)
#   parity      refuse publication until every 1.5.1 capability has a result or waiver
#   sticks      write the ISO to the named USB sticks and verify by read-back (workstation)
#   all         preflight packages secureboot feed resolve catalogue iso verify hwtrace qa parity  (never sticks, never publishes)
#   status      print the state file
#
# Nothing here uploads to GitHub or signs with a release key except `feed`, which signs
# on the builder with the key already there. Publishing is a separate, approved step.
#
# sticks takes explicit devices, each with the serial the operator read from the machine:
#   master-release.sh sticks --iso FILE.iso.xz --raw-sha256 HEX --raw-size N \
#       --device /dev/sdb:SERIAL --device /dev/sdc:SERIAL
# It refuses a device that is not a whole USB disk, is mounted, is too small, is larger
# than STICK_MAX_BYTES, is on the deny list (the scratch disk), or whose serial differs.
#
# aarch64 has two images, one per Raspberry Pi board (docs/aarch64.md). PLATFORM_BOARD=pi4
# (the default) masters daemonarchy-VERSION-aarch64; PLATFORM_BOARD=pi5 masters the
# separate daemonarchy-rpi5-VERSION-aarch64 from the same WORK, with its own iso, verify
# and qa state. PLATFORM_BOOT_FIRMWARE and PLATFORM_BOOT_FIRMWARE_SHA256 name that
# board's pinned UEFI ZIP and are passed to build-iso.sh.
set -euo pipefail

here=$(cd "$(dirname "$0")/.." && pwd)
DRY_RUN=false
FORCE=false
CONFIG=${MASTER_CONFIG:-}

# ---- configuration (override in the config file or the environment) ------------------
WORK=${WORK:-/usr/daemonarchy/rev2-20261030}
REPO_URL=${REPO_URL:-https://github.com/jordanhubbard/daemonarchy.git}
MAIN_COMMIT=${MAIN_COMMIT:-}
JAIL=${JAIL:-16r2303b36}
PTREE=${PTREE:-daports141}
SET_CACHE_DIR=${SET_CACHE_DIR:-$WORK/inputs/source-sets}
RELEASE=${RELEASE:-1.5.0}                            # the release being mastered: names its feeds and boot bundle
CLOSURE_SHARD_TAG=${CLOSURE_SHARD_TAG:-packages-16-amd64-1.4.1-upstream}   # the signed upstream snapshot the image prefers
CHECKOUT_CATALOG=${CHECKOUT_CATALOG:-$WORK/checkout-feed-$RELEASE/checkouts.json}
SOURCE_REVISION=${SOURCE_REVISION:-303b3646270ffa4bf7cec65c5c1d28bd8000cbce}
PORTS_REVISION=${PORTS_REVISION:-b7f50a91973f73db047775a010237cae3455596a}
PACKAGE_REPOSITORY_TAG=${PACKAGE_REPOSITORY_TAG:-packages-16-amd64-$RELEASE}
SECUREBOOT_BUNDLE=${SECUREBOOT_BUNDLE:-/usr/daemonarchy/sb16/daemonarchy-$RELEASE-boot.txz}
SECUREBOOT_CERTIFICATE=${SECUREBOOT_CERTIFICATE:-/usr/daemonarchy/boot-replacement-candidate-public-20261024/daemonarchy-1.3.1.pem}
SIGN_KEY=${SIGN_KEY:-/usr/local/etc/daemonarchy/pkg-repo-next.key}
BUILT_PACKAGES_FILE=${BUILT_PACKAGES_FILE:-$WORK/built-141.txt}
CLOSURE_DIR=${CLOSURE_DIR:-/tmp/closure/out/$CLOSURE_SHARD_TAG}
# resolve can run against the published releases instead of the staged directories:
APP_FEED_URL=${APP_FEED_URL:-}
CLOSURE_URL=${CLOSURE_URL:-}
REQUIRE_PACKAGE_MIRROR=${REQUIRE_PACKAGE_MIRROR:-yes}
SB_DIR=${SB_DIR:-/usr/daemonarchy/sb16}
XZ_BUDGET=${XZ_BUDGET:-2147483648}                # a GitHub release asset must stay under 2 GiB
ASSETS_DIR=${ASSETS_DIR:-$WORK/assets-$RELEASE}      # where the release assets this script builds (the hwtrace image) are collected
QA_HOST=${QA_HOST:-madmax.local}
QA_USER=${QA_USER:-jkh}
QA_DIR=${QA_DIR:-/tmp/daemonarchy-qa}
QA_VIRGL_RENDER_NODE=${QA_VIRGL_RENDER_NODE:-/dev/dri/renderD128}   # the desktop check renders through VirGL
STICK_MAX_BYTES=${STICK_MAX_BYTES:-137438953472}  # 128 GiB: refuses the 239 GB scratch disk and anything larger
DENY_SERIALS=${DENY_SERIALS:-03A0423110011698}    # sda "toolscratch" (Samsung, 239 GB): never written
LSBLK=${LSBLK:-lsblk}
PLATFORM_BOARD=${PLATFORM_BOARD:-}                 # aarch64: pi4 (default) or pi5, one image per board

fail() { echo "master-release: $*" >&2; exit 1; }

run() {
  printf '+ %s\n' "$*"
  $DRY_RUN || "$@"
}

short() { printf '%s' "${MAIN_COMMIT:0:12}"; }

# The Raspberry Pi 5 image: its own state keys, log and layout record beside the Pi 4 image.
board_suffix() { [ "${PLATFORM_BOARD:-pi4}" = pi5 ] && printf '%s' -rpi5 || true; }

# The .iso.xz this run masters: daemonarchy-rpi5-* for PLATFORM_BOARD=pi5, else the
# installer image. Never the other board's image from the same output directory.
board_image() {
  local x
  for x in "$1"/*.iso.xz; do
    [ -e "$x" ] || continue
    case ${x##*/} in
      daemonarchy-rpi5-*) [ "${PLATFORM_BOARD:-pi4}" != pi5 ] || { echo "$x"; return 0; } ;;
      *) [ "${PLATFORM_BOARD:-pi4}" = pi5 ] || { echo "$x"; return 0; } ;;
    esac
  done
}

# ---- state: each step records when it last succeeded, so a rerun resumes -------------
state_mark() { $DRY_RUN || { mkdir -p "$(dirname "$STATE")"; printf '%s\t%s\t%s\n' "$1" "ok" "$(date -u +%FT%TZ)" >>"$STATE"; }; }
state_done() { [ -f "$STATE" ] && grep -q "^$1	ok	" "$STATE"; }
step_enabled() {
  # Skip a step already done unless --force; a dry run always shows it.
  if ! $FORCE && ! $DRY_RUN && state_done "$1"; then echo "== $1: done before (use --force to redo)"; return 1; fi
  echo "== $1"
}

# ---- steps ---------------------------------------------------------------------------
step_preflight() {
  step_enabled preflight || return 0
  local tool
  for tool in git xz jq; do command -v "$tool" >/dev/null || fail "missing tool: $tool"; done
  command -v sha256 >/dev/null || command -v sha256sum >/dev/null || fail 'missing sha256/sha256sum'
  [[ $MAIN_COMMIT =~ ^[0-9a-f]{40}$ ]] || fail 'MAIN_COMMIT must be the full 40-hex commit to master'
  if ! $DRY_RUN; then
    git ls-remote "$REPO_URL" "$MAIN_COMMIT" >/dev/null || fail "cannot reach $REPO_URL"
    [ -d "$WORK" ] || fail "work directory $WORK does not exist"
    local free_kb
    free_kb=$(df -k "$WORK" | awk 'NR == 2 { print $4 }')
    [ "$free_kb" -gt 31457280 ] || fail "less than 30 GB free in $WORK"
  fi
  state_mark preflight
}

fetch_product() {
  local dir=$WORK/product-$(short)
  [ -d "$dir" ] && return 0
  run git clone -q "$REPO_URL" "$dir.git"
  run git -C "$dir.git" checkout -q "$MAIN_COMMIT"
  run mkdir -p "$dir"
  if ! $DRY_RUN; then
    git -C "$dir.git" archive HEAD | tar -xf - -C "$dir"
    echo "$MAIN_COMMIT" >"$dir/.selected-commit"
  fi
}

step_packages() {
  step_enabled packages || return 0
  fetch_product
  local product=$WORK/product-$(short)
  for sub in origins seed plan bulk built identity; do
    run env WORK="$WORK" JAIL="$JAIL" PTREE="$PTREE" BUILT_OUT="$BUILT_PACKAGES_FILE" "$product/scripts/build-release-packages.sh" "$sub"
  done
  state_mark packages
}

step_secureboot() {
  step_enabled secureboot || return 0
  fetch_product
  local product=$WORK/product-$(short)
  run env S="$SB_DIR" CACHE="$SET_CACHE_DIR" PACKAGES="$WORK/poudriere-data/packages/$JAIL-$PTREE/.latest/All" \
      REV="$SOURCE_REVISION" "$product/scripts/resign-boot-bundle.sh" sign
  state_mark secureboot
}

step_resolve() {
  step_enabled resolve || return 0
  fetch_product
  local product=$WORK/product-$(short)
  run "$product/scripts/check-install-resolution.sh" "$WORK/poudriere-data/packages/$JAIL-$PTREE" "${APP_FEED_URL:-$FEED_OUT}" "${CLOSURE_URL:-$CLOSURE_DIR}" all
  state_mark resolve
}

step_feed() {
  step_enabled feed || return 0
  # pkg-repo.sh build empties its output directory first: never aim it at a staged feed.
  if ! $DRY_RUN && [ -n "$(ls -A "$FEED_OUT" 2>/dev/null)" ]; then
    fail "$FEED_OUT already holds a staged feed; use another PACKAGE_REPOSITORY_TAG or FEED_OUT"
  fi
  fetch_product
  local product=$WORK/product-$(short) plan=$FEED_OUT.plan.txt
  run env ARCH=amd64 JAIL="$JAIL" PTREE="$PTREE" TAG="$PACKAGE_REPOSITORY_TAG" KEY="$SIGN_KEY" OUT="$FEED_OUT" \
      PACKAGES_DIR="$WORK/poudriere-data/packages/$JAIL-$PTREE" \
      BUILT_PACKAGES_FILE="$BUILT_PACKAGES_FILE" sh "$product/pkg-repo.sh" build
  if ! $DRY_RUN; then
    {
      echo "Application feed $PACKAGE_REPOSITORY_TAG (stage only; nothing uploaded)"
      echo "directory: $FEED_OUT"
      echo "assets: $(ls "$FEED_OUT" | wc -l | tr -d ' '), bytes: $(du -sk "$FEED_OUT" | cut -f1) KiB"
      ( cd "$FEED_OUT" && for f in *; do printf '%s  %s\n' "$(sha256 -q "$f" 2>/dev/null || sha256sum "$f" | cut -d' ' -f1)" "$f"; done )
      echo "upload: gh release create $PACKAGE_REPOSITORY_TAG --latest=false, then every package, then the catalogue files"
    } >"$plan"
    echo "upload plan: $plan"
  fi
  state_mark feed
}

step_catalogue() {
  step_enabled catalogue || return 0
  if $DRY_RUN; then echo "+ jq checks of $CHECKOUT_CATALOG against $SOURCE_REVISION and $PORTS_REVISION"; return 0; fi
  [ -s "$CHECKOUT_CATALOG" ] || fail "no checkout catalogue at $CHECKOUT_CATALOG"
  jq -e --arg src "$SOURCE_REVISION" --arg ports "$PORTS_REVISION" \
      '.schema == 1 and .trees.src.revision == $src and .trees.ports.revision == $ports' "$CHECKOUT_CATALOG" >/dev/null \
    || fail "$CHECKOUT_CATALOG does not name source $SOURCE_REVISION and ports $PORTS_REVISION: rebuild the checkout feed (scripts/build-checkout-packages.py, make-checkout-catalog.py) and stage it first"
  state_mark catalogue
}

step_iso() {
  step_enabled "iso$(board_suffix)" || return 0
  fetch_product
  local product=$WORK/product-$(short) out=$WORK/out-$(short) board=() log
  log=$WORK/evidence/build-iso-$(short)$(board_suffix).log
  # The board and its pinned firmware, only when the config names them.
  [ -z "$PLATFORM_BOARD" ] || board+=(PLATFORM_BOARD="$PLATFORM_BOARD")
  [ -z "${PLATFORM_BOOT_FIRMWARE:-}" ] || board+=(PLATFORM_BOOT_FIRMWARE="$PLATFORM_BOOT_FIRMWARE")
  [ -z "${PLATFORM_BOOT_FIRMWARE_SHA256:-}" ] || board+=(PLATFORM_BOOT_FIRMWARE_SHA256="$PLATFORM_BOOT_FIRMWARE_SHA256")
  run mkdir -p "$out"
  if $DRY_RUN; then
    echo "+ (cd $product && env JAIL=$JAIL PTREE=$PTREE PACKAGE_MIRROR_URLS=$PACKAGE_MIRROR_URLS REQUIRE_PACKAGE_MIRROR=$REQUIRE_PACKAGE_MIRROR ${board[*]+${board[*]} }... sh ./build-iso.sh)"
    return 0
  fi
  ( cd "$product" && env ${board[@]+"${board[@]}"} \
      JAIL="$JAIL" PTREE="$PTREE" \
      POUDRIERE_ETC="$WORK/poudriere-etc" POUDRIERE_DATA="$WORK/poudriere-data" \
      PACKAGES_DIR="$WORK/poudriere-data/packages/$JAIL-$PTREE" \
      SET_CACHE_DIR="$SET_CACHE_DIR" OUTDIR="$out" ISO_STAGE_PARENT="$WORK/stage" \
      CHECKOUT_CATALOG="$CHECKOUT_CATALOG" \
      PACKAGE_REPOSITORY_TAG="$PACKAGE_REPOSITORY_TAG" \
      PACKAGE_MIRROR_URLS="$PACKAGE_MIRROR_URLS" REQUIRE_PACKAGE_MIRROR="$REQUIRE_PACKAGE_MIRROR" \
      PACKAGE_REPOSITORY_PUBLIC_KEY="$product/keys/pkg-repo-1.3.1.pub" \
      SECUREBOOT_BUNDLE="$SECUREBOOT_BUNDLE" SECUREBOOT_SIGNATURE="$SECUREBOOT_BUNDLE.sig" \
      SECUREBOOT_CERTIFICATE="$SECUREBOOT_CERTIFICATE" \
      sh ./build-iso.sh ) >"$log" 2>&1 || fail "build-iso.sh failed; see $log"
  state_mark "iso$(board_suffix)"
}

# On a FreeBSD builder as root: mount the built image read-only and import sqlite3 with the live
# root's own Python (parallel-fetch needs it for exact install-plan byte totals).
live_root_import_check() {
  local iso=$1 md mnt status=1
  if [ "$(uname -s)" != FreeBSD ] || [ "$(id -u)" != 0 ]; then
    echo "live-root import check skipped (needs a FreeBSD builder and root)" >&2
    return 0
  fi
  mnt=$(mktemp -d)
  md=$(mdconfig -a -t vnode -o readonly -f "$iso") || return 1
  # Clean up by hand: a RETURN trap set here outlives the function and fires on later returns.
  if mount -t cd9660 -o ro "/dev/$md" "$mnt"; then
    chroot "$mnt" /usr/local/bin/python3.12 -c 'import sqlite3; c = sqlite3.connect(":memory:"); assert c.execute("select 42").fetchone()[0] == 42; print("live root: import sqlite3 ok, sqlite", sqlite3.sqlite_version)' && status=0
    umount "$mnt" 2>/dev/null || true
  fi
  mdconfig -d -u "${md#md}" 2>/dev/null || true
  rmdir "$mnt" 2>/dev/null || true
  return $status
}

step_verify() {
  step_enabled "verify$(board_suffix)" || return 0
  local out=$WORK/out-$(short) xz iso want got size version layout
  if $DRY_RUN; then echo "+ verify $out/*.iso.xz: xz -t, sha256, size under $XZ_BUDGET, version"; return 0; fi
  if [ "${PLATFORM_BOARD:-pi4}" = pi5 ] && [ "${ARCH:-amd64}" != aarch64 ]; then
    fail 'PLATFORM_BOARD=pi5 is an aarch64 image: set ARCH=aarch64'
  fi
  xz=$(board_image "$out")
  [ -n "$xz" ] || fail "no ${PLATFORM_BOARD:-pi4} image (.iso.xz) in $out"
  iso=${xz%.xz}
  xz -t "$xz" || fail 'xz stream is damaged'
  size=$(wc -c <"$xz" | tr -d ' ')
  [ "$size" -lt "$XZ_BUDGET" ] || fail "$xz is $size bytes, over the $XZ_BUDGET release asset budget"
  want=$(awk '{ print $1 }' "$xz.sha256")
  got=$(sha256 -q "$xz" 2>/dev/null || sha256sum "$xz" | cut -d' ' -f1)
  [ "$want" = "$got" ] || fail "sha256 of $xz does not match its .sha256 file"
  want=$(awk '{ print $1 }' "$iso.sha256" 2>/dev/null || true)
  got=$(xz -dc "$xz" | { sha256 -q 2>/dev/null || sha256sum | cut -d' ' -f1; })
  [ -z "$want" ] || [ "$want" = "$got" ] || fail 'decompressed image does not match the raw .sha256'
  echo "raw_sha256=$got raw_size=$(xz -l --robot "$xz" | awk '/^totals/ { print $5 }')"
  # No boot-media regression against the previous release (1.6.0 shipped a
  # 2 MiB FAT12 amd64 ESP that Apple firmware ignored). Waivers must name the
  # field and a reason in release/media-baseline/waivers-$RELEASE.json.
  local baseline=$WORK/product-$(short)/release/media-baseline/daemonarchy-${MEDIA_BASELINE:-1.5.1}-${ARCH:-amd64}.json
  local waivers=$WORK/product-$(short)/release/media-baseline/waivers-$RELEASE.json
  [ -f "$baseline" ] || fail "no media-layout baseline $baseline"
  command -v mdir >/dev/null || fail 'mtools (mdir, mtype) is required for the media-layout gate'
  layout=$out/media-layout$(board_suffix).json
  python3 "$WORK/product-$(short)/scripts/media-layout.py" manifest "$xz" --out "$layout" \
    || fail 'could not record the media layout'
  # The aarch64 image must also boot a Raspberry Pi 4: its ESP carries the
  # pinned Pi UEFI firmware (build-iso.sh PLATFORM_BOOT_FIRMWARE). The Pi 5
  # image instead carries the pinned rpi5-uefi files and no Pi 4 files. It has
  # no 1.5.1 counterpart, so the 1.5.1 aarch64 baseline is its generic floor.
  # Neither requirement is waivable.
  local layout_args=()
  [ -f "$waivers" ] && layout_args+=(--waivers "$waivers")
  if [ "${ARCH:-amd64}" = aarch64 ]; then
    if [ "${PLATFORM_BOARD:-pi4}" = pi5 ]; then layout_args+=(--require-pi5-esp); else layout_args+=(--require-pi4-esp); fi
  fi
  python3 "$WORK/product-$(short)/scripts/media-layout.py" compare "$baseline" "$layout" \
    ${layout_args[@]+"${layout_args[@]}"} || fail 'boot-media layout regressed against the previous release or lacks required boot files'
  # The version of the commit being mastered, not of wherever this script runs from.
  version=$(tr -d '[:space:]' <"$WORK/product-$(short)/VERSION")
  if command -v bsdtar >/dev/null; then
    [ "$(bsdtar -xOf "$iso" ./usr/local/share/daemonarchy-installer/version 2>/dev/null | head -1)" = "$version" ] \
      || fail "the image's installer version is not $version"
    # parallel-fetch reads pkg's databases with the live Python's sqlite3 module (exact @@plan byte totals).
    bsdtar -tf "$iso" 2>/dev/null | grep -q '_sqlite3' \
      || fail "the image's live Python has no sqlite3 module: add py312-sqlite3 to the live packages"
    live_root_import_check "$iso" || fail "import sqlite3 fails in the image's live root"
  else
    echo "bsdtar not found: image version not checked" >&2
  fi
  state_mark "verify$(board_suffix)"
}

step_hwtrace() {
  # One trace image per architecture, from the Pi 4 (installer) image's kernel and
  # loader; the Pi 5 image carries the same ones.
  if [ "${PLATFORM_BOARD:-pi4}" = pi5 ]; then echo '== hwtrace: from the aarch64 installer image, not the Pi 5 image'; return 0; fi
  step_enabled hwtrace || return 0
  fetch_product
  local product=$WORK/product-$(short) out=$WORK/out-$(short) iso xz tmp name=daemonarchy-hwtrace-$RELEASE-${ARCH:-amd64}.img.xz
  if $DRY_RUN; then
    echo "+ (cd $out && nice -n 19 sh $product/build-hwtrace-image.sh -I ISO -k boot/kernel/kernel -l boot/loader_lua.efi -L boot/lua -V $RELEASE -Z -a ${ARCH:-amd64} -o TMP)  # from the ISO, minus brand-daemonarchy.lua and local.lua"
    echo "+ cp TMP/$name TMP/$name.sha256 $ASSETS_DIR/"
    return 0
  fi
  xz=$(board_image "$out")
  [ -n "$xz" ] || fail "no .iso.xz in $out"
  [ ! -e "$ASSETS_DIR/$name" ] || fail "$ASSETS_DIR/$name exists: published tags are immutable, move it away first"
  tmp=$(mktemp -d "$WORK/hwtrace.XXXXXX")
  iso=${xz%.xz}
  [ -f "$iso" ] || { iso=$tmp/image.iso; xz -dc "$xz" >"$iso"; }
  # The image carries the ISO's own boottrace kernel and loader, so its provenance is the final ISO.
  # The Daemonarchy brand and a local.lua stay out: the trace image has its own loader screen.
  # boot/loader_lua.efi is a hard link to boot/loader.efi in the ISO: extract the target too, or tar refuses the link.
  tar -xf "$iso" -C "$tmp" boot/kernel/kernel boot/loader.efi boot/loader_lua.efi boot/lua
  rm -f "$tmp/boot/lua/brand-daemonarchy.lua" "$tmp/boot/lua/local.lua"
  mkdir "$tmp/out"
  nice -n 19 sh "$product/build-hwtrace-image.sh" -I "$iso" -k "$tmp/boot/kernel/kernel" -l "$tmp/boot/loader_lua.efi" \
      -L "$tmp/boot/lua" -V "$RELEASE" -Z -a "${ARCH:-amd64}" -o "$tmp/out" >"$WORK/evidence/build-hwtrace-$(short).log" 2>&1 \
    || fail "build-hwtrace-image.sh failed; see $WORK/evidence/build-hwtrace-$(short).log"
  [ -s "$tmp/out/$name" ] && [ -s "$tmp/out/$name.sha256" ] || fail "no $name with its .sha256 in $tmp/out"
  mkdir -p "$ASSETS_DIR"
  cp "$tmp/out/$name" "$tmp/out/$name.sha256" "$ASSETS_DIR/"
  rm -rf "$tmp"
  echo "hwtrace: $ASSETS_DIR/$name $(wc -c <"$ASSETS_DIR/$name" | tr -d ' ') bytes, $(cat "$ASSETS_DIR/$name.sha256")"
  state_mark hwtrace
}

step_qa() {
  step_enabled "qa$(board_suffix)" || return 0
  fetch_product
  local product=$WORK/product-$(short) out=$WORK/out-$(short) xz
  run ssh "$QA_USER@$QA_HOST" "rm -rf $QA_DIR && mkdir -p $QA_DIR"
  if $DRY_RUN; then
    echo "+ scp image and $product to $QA_HOST:$QA_DIR; test-qemu.sh with EXPECTED_PACKAGE_REPOSITORY_TAG=$PACKAGE_REPOSITORY_TAG POST_INSTALL_CHECK=$QA_DIR/repo/tests/qemu-desktop.py VIRGL_RENDER_NODE=$QA_VIRGL_RENDER_NODE"
    return 0
  fi
  xz=$(board_image "$out")
  [ -n "$xz" ] || fail "no ${PLATFORM_BOARD:-pi4} image (.iso.xz) in $out"
  scp -q "$xz" "$QA_USER@$QA_HOST:$QA_DIR/"
  tar -cf - -C "$product" . | ssh "$QA_USER@$QA_HOST" "mkdir -p $QA_DIR/repo && tar -xf - -C $QA_DIR/repo"
  ssh "$QA_USER@$QA_HOST" "cd $QA_DIR && xz -dk $(basename "$xz") && cd repo && \
      EXPECTED_PACKAGE_REPOSITORY_TAG=$PACKAGE_REPOSITORY_TAG POST_INSTALL_CHECK=$QA_DIR/repo/tests/qemu-desktop.py VIRGL_RENDER_NODE=$QA_VIRGL_RENDER_NODE \
      WORK=$QA_DIR/work sh ./test-qemu.sh ../$(basename "${xz%.xz}")" || fail 'QEMU QA failed'
  state_mark "qa$(board_suffix)"
}

# ---- sticks --------------------------------------------------------------------------
# Echo "SIZE_BYTES TRAN SERIAL TYPE" for one device, or fail.
stick_info() {
  local dev=$1 name line
  name=${dev#/dev/}
  line=$($LSBLK -dnbo NAME,SIZE,TRAN,SERIAL,TYPE "/dev/$name" 2>/dev/null) || return 1
  [ -n "$line" ] || return 1
  # NAME SIZE TRAN SERIAL TYPE (SERIAL may be empty: collapse by position from the ends)
  set -- $line
  local n=$#
  local size=$2 tran=$3 serial=- type
  type=${!n}
  if [ "$n" -ge 5 ]; then serial=$4; fi
  echo "$size $tran $serial $type"
}

stick_check() {
  local dev=$1 want_serial=$2 raw_size=$3 info size tran serial type s
  [[ $dev =~ ^/dev/(sd[a-z]+|nvme[0-9]+n[0-9]+|mmcblk[0-9]+)$ ]] || fail "$dev is not a whole-disk device path (no partitions)"
  info=$(stick_info "$dev") || fail "cannot read $dev (is it attached?)"
  read -r size tran serial type <<<"$info"
  [ "$type" = disk ] || fail "$dev is a $type, not a whole disk"
  [ "$tran" = usb ] || fail "$dev is not a USB device (transport '$tran')"
  for s in $DENY_SERIALS; do [ "$serial" != "$s" ] || fail "$dev is on the deny list (serial $serial): never written"; done
  [ "$size" -le "$STICK_MAX_BYTES" ] || fail "$dev is $size bytes, over the $STICK_MAX_BYTES limit for a stick"
  [ "$size" -ge "$raw_size" ] || fail "$dev is $size bytes, smaller than the $raw_size byte image"
  [ "$serial" = "$want_serial" ] || fail "$dev has serial '$serial', not the '$want_serial' you named"
  if grep -qE "^$dev[0-9p]* " /proc/mounts 2>/dev/null || mount 2>/dev/null | grep -qE "^$dev[0-9p]* "; then
    fail "$dev has a mounted filesystem; unmount it first"
  fi
}

sha256_of() { if command -v sha256sum >/dev/null; then sha256sum | cut -d' ' -f1; else sha256 -q; fi; }

step_sticks() {
  local iso='' raw_sha='' raw_size='' devices=() spec
  while [ $# -gt 0 ]; do
    case $1 in
      --iso) iso=$2; shift 2 ;;
      --raw-sha256) raw_sha=$2; shift 2 ;;
      --raw-size) raw_size=$2; shift 2 ;;
      --device) devices+=("$2"); shift 2 ;;
      *) fail "sticks: unknown option $1" ;;
    esac
  done
  [ -f "$iso" ] || fail 'sticks: --iso FILE.iso.xz is required'
  [[ $raw_sha =~ ^[0-9a-f]{64}$ ]] || fail 'sticks: --raw-sha256 must be the 64-hex digest of the decompressed image'
  [[ $raw_size =~ ^[0-9]+$ ]] || fail 'sticks: --raw-size must be the image size in bytes'
  [ "${#devices[@]}" -gt 0 ] || fail 'sticks: name at least one --device /dev/sdX:SERIAL'
  for spec in "${devices[@]}"; do
    [[ $spec == /dev/*:* ]] || fail "sticks: '$spec' is not /dev/NAME:SERIAL"
    stick_check "${spec%%:*}" "${spec#*:}" "$raw_size"
  done
  xz -t "$iso" || fail 'the image is damaged'
  echo "== writing ${#devices[@]} stick(s); every named device passed the safety checks"
  for spec in "${devices[@]}"; do
    local dev=${spec%%:*}
    run sh -c "xz -dc '$iso' | sudo dd of='$dev' bs=4M iflag=fullblock conv=fsync status=none"
    run sync
    if ! $DRY_RUN; then
      local got
      got=$(sudo head -c "$raw_size" "$dev" | sha256_of)
      [ "$got" = "$raw_sha" ] || fail "$dev read back $got, not $raw_sha"
      echo "$dev: written and verified ($raw_sha)"
    fi
  done
  state_mark "sticks"
}

# Publication is blocked until every capability of the previous release has a
# committed result for these images or an operator waiver with a reason
# (release/parity-$MEDIA_BASELINE.json). Physical boots on hardware the previous
# release ran on are part of it; "untested" is not a waiver.
step_parity() {
  step_enabled parity || return 0
  fetch_product
  local product=$WORK/product-$(short) list
  list=$product/release/parity-${MEDIA_BASELINE:-1.5.1}.json
  if $DRY_RUN; then echo "+ python3 $product/scripts/feature-parity.py check $list"; return 0; fi
  [ -f "$list" ] || fail "no feature-parity list $list"
  python3 "$product/scripts/feature-parity.py" check "$list" --repo "$product" ||
    fail 'feature parity with the previous release is incomplete; publication is blocked'
  state_mark parity
}

main() {
  local steps=()
  while [ $# -gt 0 ]; do
    case $1 in
      --dry-run) DRY_RUN=true; shift ;;
      --force) FORCE=true; shift ;;
      --config) CONFIG=$2; shift 2 ;;
      sticks) shift; [ -z "$CONFIG" ] || . "$CONFIG"; STATE=${STATE:-$WORK/master-state.tsv}; step_sticks "$@"; return ;;
      -h | --help | help) sed -n '2,35p' "$0"; return 0 ;;
      *) steps+=("$1"); shift ;;
    esac
  done
  # shellcheck disable=SC1090
  [ -z "$CONFIG" ] || . "$CONFIG"
  # Defaults that follow the tag or the work directory come after the config, which sets them.
  STATE=${STATE:-$WORK/master-state.tsv}
  FEED_OUT=${FEED_OUT:-$WORK/feed-$PACKAGE_REPOSITORY_TAG}
  # A release image carries its closure feed (PKG-002): the installer prefers it to pkg.FreeBSD.org, and
  # build-iso.sh refuses the build unless that feed resolves the installer's packages on its own.
  # The closure shard is named explicitly (CLOSURE_SHARD_TAG): an application tag, plain or with a revision suffix, does not name one.
  PACKAGE_MIRROR_URLS=${PACKAGE_MIRROR_URLS:-https://github.com/jordanhubbard/daemonarchy/releases/download/$CLOSURE_SHARD_TAG}
  [ "${#steps[@]}" -gt 0 ] || { sed -n '2,35p' "$0" >&2; exit 2; }
  local s
  for s in "${steps[@]}"; do
    case $s in
      all) step_preflight; step_packages; step_secureboot; step_feed; step_resolve; step_catalogue; step_iso; step_verify; step_hwtrace; step_qa; step_parity ;;
      status) [ -f "$STATE" ] && cat "$STATE" || echo 'no state yet' ;;
      preflight | packages | secureboot | feed | resolve | catalogue | iso | verify | hwtrace | qa | parity) "step_$s" ;;
      *) fail "unknown step: $s" ;;
    esac
  done
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then main "$@"; fi
