#!/bin/sh

# Build the Daemonarchy installer ISO with poudriere image.
#
# Prerequisites on the build host (run as root):
#   - a poudriere jail ($JAIL) made from the FreeBSD snapshot the ISO installs,
#     with its kernel and 32-bit libraries (kernel.txz/lib32.txz) extracted
#   - a ports tree ($PTREE) pinned to the commit of the official package set
#     plus the Omarchy ports, bulk-built with -b latest so only the Omarchy
#     ports and the GPU and Wi-Fi kernel modules are built locally
#
# The ISO carries the live installer, the snapshot's base and kernel sets,
# and a package repository with what pkg.FreeBSD.org does not publish (the
# Omarchy ports, and GPU modules built for this kernel). Everything else is
# fetched from pkg.FreeBSD.org during the install.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
# ARCH (amd64 or aarch64) selects every architecture default below. The build
# host must be a native worker of that architecture.
ARCH=${ARCH:-amd64}
# IMAGE_PROFILE selects what the installed system is: "desktop" (the default, the standard image) or "base"
# (developer tools from overlay/.../profiles/base.packages, no desktop, GPU, firmware or CUDA steps).
IMAGE_PROFILE=${IMAGE_PROFILE:-desktop}
case "$IMAGE_PROFILE" in
    desktop|base) ;;
    *) echo "IMAGE_PROFILE must be desktop or base, not $IMAGE_PROFILE" >&2; exit 1 ;;
esac
. "$here/scripts/image-architecture.sh"
image_architecture_select "$ARCH"
JAIL=${JAIL:-$image_jail}
PTREE=${PTREE:-omarchyiso}
SNAPSHOT_URL=${SNAPSHOT_URL:-$image_snapshot_url}
SET_CACHE_DIR=${SET_CACHE_DIR:-$image_set_cache_dir}
# POUDRIERE_DATA must match the selected Poudriere configuration's own
# setting, so an isolated configuration reads its own package repository.
POUDRIERE_DATA=${POUDRIERE_DATA:-/usr/local/poudriere/data}
OUTDIR=${OUTDIR:-$POUDRIERE_DATA/images}
ABI=${ABI:-$image_abi}
[ "$ABI" = "$image_abi" ] || { echo "ABI $ABI does not match ARCH $ARCH" >&2; exit 1; }
# Raspberry Pi boot firmware, one board per aarch64 image (docs/aarch64.md).
# PLATFORM_BOARD=pi4 (the default) is the aarch64 installer image: it must name
# the pinned pftf RPi4 UEFI release ZIP and its SHA-256. PLATFORM_BOARD=pi5 is
# the separate Pi 5 image, daemonarchy-rpi5-VERSION-aarch64: it must name the
# pinned rpi5-uefi release ZIP and its SHA-256. The two cannot share an ESP:
# both UEFIs write their variables back into the file named RPI_EFI.FD. Only an
# explicit PLATFORM_BOOT_FIRMWARE=none builds a generic-only (Pi 4 board)
# image, which the release verify gate then refuses. amd64 never carries either.
PLATFORM_BOARD=${PLATFORM_BOARD:-}
PLATFORM_BOOT_FIRMWARE=${PLATFORM_BOOT_FIRMWARE:-}
PLATFORM_BOOT_FIRMWARE_SHA256=${PLATFORM_BOOT_FIRMWARE_SHA256:-}
if [ "$ARCH" != aarch64 ]; then
    [ -z "$PLATFORM_BOARD$PLATFORM_BOOT_FIRMWARE$PLATFORM_BOOT_FIRMWARE_SHA256" ] || {
        echo "PLATFORM_BOARD and PLATFORM_BOOT_FIRMWARE are for the aarch64 image only, not $ARCH" >&2; exit 1;
    }
else
    PLATFORM_BOARD=${PLATFORM_BOARD:-pi4}
    case "$PLATFORM_BOARD" in
        pi4) platform_name='Pi 4' ;;
        pi5) platform_name='Pi 5' ;;
        *) echo "Unsupported PLATFORM_BOARD: $PLATFORM_BOARD (expected pi4 or pi5)" >&2; exit 1 ;;
    esac
    if [ "$PLATFORM_BOOT_FIRMWARE" = none ]; then
        [ -z "$PLATFORM_BOOT_FIRMWARE_SHA256" ] || {
            echo 'PLATFORM_BOOT_FIRMWARE=none takes no PLATFORM_BOOT_FIRMWARE_SHA256' >&2; exit 1;
        }
        [ "$PLATFORM_BOARD" = pi4 ] || {
            echo 'The Pi 5 image exists to carry the Pi 5 firmware: PLATFORM_BOOT_FIRMWARE=none is for pi4 only' >&2; exit 1;
        }
        echo 'WARNING: building an aarch64 image without Raspberry Pi 4 firmware' >&2
        PLATFORM_BOOT_FIRMWARE=
    else
        [ -n "$PLATFORM_BOOT_FIRMWARE" ] && [ -n "$PLATFORM_BOOT_FIRMWARE_SHA256" ] || {
            echo "Set PLATFORM_BOOT_FIRMWARE and PLATFORM_BOOT_FIRMWARE_SHA256 to the pinned $platform_name UEFI firmware ZIP (or PLATFORM_BOOT_FIRMWARE=none for a generic pi4 image)" >&2
            exit 1
        }
        [ -f "$PLATFORM_BOOT_FIRMWARE" ] && [ ! -L "$PLATFORM_BOOT_FIRMWARE" ] || {
            echo "PLATFORM_BOOT_FIRMWARE is not a regular file: $PLATFORM_BOOT_FIRMWARE" >&2; exit 1;
        }
        platform_digest=$(sha256 -q "$PLATFORM_BOOT_FIRMWARE" 2>/dev/null ||
            sha256sum "$PLATFORM_BOOT_FIRMWARE" | cut -d' ' -f1)
        [ "$platform_digest" = "$PLATFORM_BOOT_FIRMWARE_SHA256" ] || {
            echo "PLATFORM_BOOT_FIRMWARE digest $platform_digest differs from its pin" >&2; exit 1;
        }
    fi
fi
# The image's product word: the Pi 5 image names itself, as the hwtrace image does.
platform_product=
[ "$PLATFORM_BOARD" != pi5 ] || platform_product=rpi5
# master-release.sh and the release records tell the images apart by this word.
case "${NAME:-}" in
    '') ;;
    daemonarchy-rpi5-*) [ "$platform_product" = rpi5 ] || { echo 'Only the PLATFORM_BOARD=pi5 image is named daemonarchy-rpi5-*' >&2; exit 1; } ;;
    *) [ -z "$platform_product" ] || { echo 'The PLATFORM_BOARD=pi5 image must be named daemonarchy-rpi5-*' >&2; exit 1; } ;;
esac
# make-efi-iso.sh takes a board only together with its firmware.
[ -n "$PLATFORM_BOOT_FIRMWARE" ] || PLATFORM_BOARD=
export PLATFORM_BOARD PLATFORM_BOOT_FIRMWARE PLATFORM_BOOT_FIRMWARE_SHA256
POUDRIERE_ETC=${POUDRIERE_ETC:-}

poudriere_run() {
  if [ -n "$POUDRIERE_ETC" ]; then
    poudriere -e "$POUDRIERE_ETC" "$@"
  else
    poudriere "$@"
  fi
}

. "$here/overlay/usr/local/libexec/daemonarchy-installer/package-repository"
PACKAGE_REPOSITORY_TAG=${PACKAGE_REPOSITORY_TAG:-$image_package_repository_tag}
package_repository_tag_validate "$PACKAGE_REPOSITORY_TAG" "$ARCH"
PACKAGE_REPOSITORY_PUBLIC_KEY=${PACKAGE_REPOSITORY_PUBLIC_KEY:-}
if [ -n "$PACKAGE_REPOSITORY_PUBLIC_KEY" ]; then
    [ "$PACKAGE_REPOSITORY_TAG" != "$image_package_repository_tag" ] || {
        echo 'An alternate package key requires a versioned repository tag' >&2
        exit 1
    }
    [ -s "$PACKAGE_REPOSITORY_PUBLIC_KEY" ] || {
        echo 'PACKAGE_REPOSITORY_PUBLIC_KEY must name a nonempty public key' >&2
        exit 1
    }
    openssl pkey -pubin -in "$PACKAGE_REPOSITORY_PUBLIC_KEY" -noout >/dev/null 2>&1 || {
        echo 'PACKAGE_REPOSITORY_PUBLIC_KEY is not a valid public key' >&2
        exit 1
    }
fi
CHECKOUT_CATALOG=${CHECKOUT_CATALOG:-$here/overlay/usr/local/share/daemonarchy-installer/checkouts.json}
packages=$POUDRIERE_DATA/packages/$JAIL-$PTREE
[ -d "$packages/All" ] || { echo "No package repository at $packages; set POUDRIERE_DATA to the configuration's data directory" >&2; exit 1; }
[ -n "$CHECKOUT_CATALOG" ] && [ -s "$CHECKOUT_CATALOG" ] || {
  echo 'Set CHECKOUT_CATALOG to the published, signed checkout repository catalogue' >&2
  exit 1
}
jq -e '.schema == 1 and (.trees.ports.depth >= 1) and (.trees.src.depth >= 1)' "$CHECKOUT_CATALOG" >/dev/null
# A checkout feed built for another architecture installs, then fails on the first checkout a user chooses
# (pkg: wrong architecture). Its signed catalogue sits beside the checkout catalogue.
sh "$here/scripts/check-checkout-feed-abi.sh" "$(dirname "$CHECKOUT_CATALOG")" "$ABI"
# I keep each attempt private and retain its staging for inspection on failure.
. "$here/scripts/iso-stage.sh"
stage=$(iso_stage_create)
echo "==> ISO staging: $stage"
cache=$SET_CACHE_DIR

. "$here/origins.sh"

mkdir -p "$cache" "$OUTDIR"
cp -R "$here/overlay" "$stage/overlay"
mkdir -p "$stage/overlay/boot/firmware"
if [ -n "${LIVE_EXTRA_OVERLAY:-}" ]; then
    [ -d "$LIVE_EXTRA_OVERLAY" ] || { echo 'LIVE_EXTRA_OVERLAY must be a directory' >&2; exit 1; }
    cp -R "$LIVE_EXTRA_OVERLAY/." "$stage/overlay/"
fi
share=$stage/overlay/usr/local/share/daemonarchy-installer
cp "$CHECKOUT_CATALOG" "$share/checkouts.json"
printf '%s\n' "$PACKAGE_REPOSITORY_TAG" >"$share/package-repository-tag"
if [ -n "$PACKAGE_REPOSITORY_PUBLIC_KEY" ]; then
    cp "$PACKAGE_REPOSITORY_PUBLIC_KEY" "$share/daemonarchy.pub"
fi
# PACKAGE_MIRROR_URLS: the release-feed shards of the signed upstream snapshot
# (scripts/package-feed-stage.py), space separated. The installer prefers them to
# pkg.FreeBSD.org and falls back when one does not answer. Signed with the key
# above, so it needs one. Unset, the image is unchanged.
if [ -n "${PACKAGE_MIRROR_URLS:-}" ]; then
    [ -n "$PACKAGE_REPOSITORY_PUBLIC_KEY" ] || {
        echo 'PACKAGE_MIRROR_URLS needs PACKAGE_REPOSITORY_PUBLIC_KEY to verify the snapshot' >&2; exit 1; }
    : >"$share/package-mirror"
    for mirror_url in $PACKAGE_MIRROR_URLS; do
        case "$mirror_url" in
        https://github.com/jordanhubbard/daemonarchy/releases/download/packages-16-*-?*) ;;
        *) echo "PACKAGE_MIRROR_URLS entry is not one of our release feeds: $mirror_url" >&2; exit 1 ;;
        esac
        case "${mirror_url##*/}" in
        *[!A-Za-z0-9._-]*) echo "Invalid package mirror URL: $mirror_url" >&2; exit 1 ;;
        esac
        printf '%s\n' "$mirror_url" >>"$share/package-mirror"
    done
fi

# Copy the closure of the base manifest (profiles/base.packages plus pkg, bash and sudo), found by
# following each package file's dependencies, into the image repository. The base image carries only
# this; the desktop image installs base.packages too, so it carries it beside its own packages.
copy_base_closure() {
	# The base image's repository is the closure of its manifest (profiles/base.packages plus
	# pkg, bash and sudo), found by following each package file's dependencies. Nothing else
	# in the bulk repository is copied.
	want=$( { echo pkg; echo bash; echo sudo; sed -e 's/#.*//' "$share/profiles/base.packages"; } | awk 'NF { print $1 }')
	seen=
	while [ -n "$want" ]; do
		next=
		for name in $want; do
			case " $seen " in *" $name "*) continue ;; esac
			seen="$seen $name"
			pkgfile=$(ls "$packages/All/$name"-[0-9]*.pkg 2>/dev/null | head -n 1)
			[ -n "$pkgfile" ] || { echo "Base package $name is not in $packages" >&2; exit 1; }
			cp "$pkgfile" "$share/repo/All/"
			next="$next $(pkg query -F "$pkgfile" '%dn')"
		done
		want=$next
	done
}

echo "==> Collecting the Omarchy package repository"
mkdir -p "$share/repo/All"
if [ "$IMAGE_PROFILE" = base ]; then
	copy_base_closure
else
for pkgfile in "$packages"/All/*.pkg; do
	origin=$(pkg query -F "$pkgfile" '%o')
	case " $(echo $ISO_ORIGINS) " in
	*" $origin "*) cp "$pkgfile" "$share/repo/All/" ;;
	*)
		# GPU and Wi-Fi firmware modules, built for this kernel.
		case "$origin" in
		graphics/gpu-firmware-*-kmod | net/wifi-firmware-*-kmod | net/wifi-firmware-kmod)
			cp "$pkgfile" "$share/repo/All/" ;;
		esac
		;;
	esac
done
copy_base_closure
fi
pkg repo -q "$share/repo" >/dev/null
# The Apple T2 BCM4364 driver is an amd64-only (Intel Mac) port.
[ "$ARCH" != amd64 ] || [ "$IMAGE_PROFILE" = base ] || ls "$share"/repo/All/if_brcmfmac-kmod-*.pkg >/dev/null 2>&1 || {
  echo 'The kernel-matched BCM4364 driver package is absent from this ISO build' >&2
  exit 1
}
echo "    $(ls "$share/repo/All" | wc -l | tr -d ' ') packages"
echo "$ABI" >"$share/ABI"

# A release image must carry a closure feed that works (PKG-002, HACKING.md):
# every shard answers, its catalogue is signed with this release's key, and the
# installer's roots resolve from the ISO, our application feed and the shards with
# pkg.FreeBSD.org disabled. REQUIRE_PACKAGE_MIRROR=yes makes a missing or broken
# feed fatal; release builds set it.
if [ "${REQUIRE_PACKAGE_MIRROR:-no}" = yes ]; then
    [ -n "${PACKAGE_MIRROR_URLS:-}" ] || {
        echo 'REQUIRE_PACKAGE_MIRROR=yes needs PACKAGE_MIRROR_URLS: a release image must carry its closure feed' >&2; exit 1; }
    dependencies_url=
    [ "$PACKAGE_REPOSITORY_TAG" = "packages-16-$ARCH" ] ||
        dependencies_url=https://github.com/jordanhubbard/daemonarchy/releases/download/$PACKAGE_REPOSITORY_TAG
    echo "==> Checking the closure feed resolves the installer's packages"
    ISO_REPO="$share/repo" PUBKEY="$PACKAGE_REPOSITORY_PUBLIC_KEY" MIRROR_URLS="$PACKAGE_MIRROR_URLS" \
        ABI="$ABI" DEPENDENCIES_URL="$dependencies_url" sh "$here/scripts/check-closure-feed.sh"
fi

# Accounts the packages create, which the installer must not hand to a user.
for pkgfile in "$packages"/All/*.pkg; do
	pkg query -F "$pkgfile" '%U'
done | sort -u >"$share/reserved-users"
echo "    $(wc -l <"$share/reserved-users" | tr -d ' ') package accounts reserved"

echo "==> Taking the setup form from the omarchy package"
# The release version is the repository's VERSION file (scripts/version.py),
# not the daemonarchy package's: that package is reused across releases.
VERSION=$(tr -d '[:space:]' <"$here/VERSION")
case $VERSION in
    [0-9]*.[0-9]*.[0-9]*) ;;
    *) echo "VERSION must hold X.Y.Z, found '$VERSION'" >&2; exit 1 ;;
esac
if [ "$IMAGE_PROFILE" = base ]; then
    NAME=${NAME:-daemonarchy-base-$VERSION-$ARCH}
else
    NAME=${NAME:-daemonarchy-${platform_product:+$platform_product-}$VERSION-$ARCH}
fi
image=$(printf '%s' "$NAME" | tr -cd '[:alnum:]')
[ -n "$image" ] && [ "${#image}" -le 32 ] || {
    echo 'NAME must produce an alphanumeric ISO volume label of 1..32 characters' >&2; exit 1;
}
echo "$VERSION${PREVIEW_LABEL:+ ($PREVIEW_LABEL)}" >"$share/version"
printf '%s\n' "$IMAGE_PROFILE" >"$share/profile"
# Every package on the image comes from a manifest: base for both profiles, plus the desktop
# manifests for the desktop profile.
for manifest in base $([ "$IMAGE_PROFILE" = desktop ] && echo desktop desktop.amd64 desktop.aarch64 desktop.macbook desktop.cuda); do
    [ -s "$share/profiles/$manifest.packages" ] || {
        echo "The $IMAGE_PROFILE profile needs $share/profiles/$manifest.packages" >&2; exit 1; }
done
# The installer's network check treats a clock earlier than the build as wrong.
echo "${SOURCE_DATE_EPOCH:-$(date -u +%s)}" >"$share/build-epoch"
echo "    Daemonarchy $VERSION"

# The base image does not carry the omarchy package; the installer's setup form is taken from
# the package file named by OMARCHY_PACKAGE_FILE (an omarchy package of this release's ports).
if [ "$IMAGE_PROFILE" = base ]; then
	[ -s "${OMARCHY_PACKAGE_FILE:-}" ] || { echo 'The base profile needs OMARCHY_PACKAGE_FILE: an omarchy package to take the setup form from' >&2; exit 1; }
	omarchy_pkg=$OMARCHY_PACKAGE_FILE
else
	omarchy_pkg=$(ls "$share"/repo/All/omarchy-[0-9]*.pkg | head -n 1)
fi
extract=$(mktemp -d)
tar -xf "$omarchy_pkg" -C "$extract" \
	/usr/local/share/omarchy/install/provisioning/setup-form.sh \
	/usr/local/share/omarchy/install/provisioning/language-defaults.json \
	/usr/local/share/omarchy/default/i18n \
	/usr/local/libexec/omarchy/compat/timedatectl \
	/usr/local/bin/omarchy-wifi-enterprise
# Same questions as the Omarchy ISO; only the suggested hostname differs.
sed -e "s/OMARCHY_HOSTNAME_DEFAULT='omarchy'/OMARCHY_HOSTNAME_DEFAULT='daemonarchy'/" \
	-e "s/(or return for 'omarchy')/(or return for 'daemonarchy')/" \
	"$extract/usr/local/share/omarchy/install/provisioning/setup-form.sh" >"$share/setup-form.sh"
# The relocated form reads these at runtime; keeping only its shell functions
# makes its prompts fall back to untranslated setupForm.* keys (1.6, 9e428350).
cp -Rp "$extract/usr/local/share/omarchy/default/i18n" "$share/i18n"
cp "$extract/usr/local/share/omarchy/install/provisioning/language-defaults.json" "$share/language-defaults.json"
jq -e '[.["setupForm.keyboardHeader"], .["setupForm.timezoneHeader"], .["setupForm.timezonePlaceholder"]] |
    all(.[]; type == "string" and length > 0)' "$share/i18n/en/cli.json" >/dev/null || {
    echo 'The Omarchy setup form requires its packaged English prompt catalogue' >&2
    exit 1
}
mkdir -p "$share/compat"
cp "$extract/usr/local/libexec/omarchy/compat/timedatectl" "$share/compat/"
cp "$extract/usr/local/bin/omarchy-wifi-enterprise" "$share/omarchy-wifi-enterprise"
# The importer is the C++ binary //pkgs/sysutils/apple-firmware:import-apple-bcm4364-firmware (no Python on the media).
apple_importer=${APPLE_FIRMWARE_IMPORTER_BIN:-$here/bazel-bin/pkgs/sysutils/apple-firmware/import-apple-bcm4364-firmware}
[[ -x $apple_importer ]] || {
    echo "Build the Apple firmware importer first (bazel build //pkgs/sysutils/apple-firmware:import-apple-bcm4364-firmware) or set APPLE_FIRMWARE_IMPORTER_BIN" >&2
    exit 1
}
cp "$apple_importer" "$share/import-apple-bcm4364-firmware"
# omarchy-wifi-enterprise (third party) keeps its own interpreter dependency.
live_python=$(pkg query -F "$omarchy_pkg" '%dn' | awk '/^python3[0-9]+$/ { print }')
case "$live_python" in python3[0-9][0-9]) ;; *) echo 'Need one Python interpreter dependency for enterprise Wi-Fi' >&2; exit 1 ;; esac
live_python_exe=$(printf '%s' "$live_python" | sed -E 's/^python3([0-9][0-9])$/python3.\1/')
chmod 0755 "$share/omarchy-wifi-enterprise" "$share/import-apple-bcm4364-firmware"
rm -rf "$extract"

if [ -n "${TEST_LOADER_BUNDLE:-}" ]; then
    [ -z "${SECUREBOOT_BUNDLE:-}${SECUREBOOT_SIGNATURE:-}${SECUREBOOT_CERTIFICATE:-}" ] || {
        echo 'TEST_LOADER_BUNDLE cannot be combined with Secure Boot artifacts' >&2; exit 1;
    }
    /usr/local/bin/python3.12 "$here/scripts/test-loader.py" prepare \
        --bundle "$TEST_LOADER_BUNDLE" --destination "$share/test-loader"
fi

# Only public, already signed artifacts belong on the authoring worker/image.
# The private release key is never an input to this script.
if [ -n "${SECUREBOOT_BUNDLE:-}${SECUREBOOT_SIGNATURE:-}${SECUREBOOT_CERTIFICATE:-}" ]; then
    [ "$ARCH" = amd64 ] || { echo 'Secure Boot artifacts are built and qualified for amd64 only' >&2; exit 1; }
    for input in "${SECUREBOOT_BUNDLE:-}" "${SECUREBOOT_SIGNATURE:-}" "${SECUREBOOT_CERTIFICATE:-}"; do
        [ -n "$input" ] && [ -s "$input" ] || { echo 'Set all three SECUREBOOT public artifact paths' >&2; exit 1; }
    done
    if grep -q 'PRIVATE KEY' "$SECUREBOOT_CERTIFICATE"; then
        echo 'SECUREBOOT_CERTIFICATE must contain public material only' >&2; exit 1
    fi
    mkdir -p "$share/secureboot"
    cp "$SECUREBOOT_BUNDLE" "$share/secureboot/bundle.txz"
    cp "$SECUREBOOT_SIGNATURE" "$share/secureboot/bundle.txz.sig"
    cp "$SECUREBOOT_CERTIFICATE" "$share/secureboot/certificate.pem"
    # The maintenance tool is the C++ binary //pkgs/sysutils/boot-maintenance:maintenance (no Python on the media).
    boot_maintenance=${BOOT_MAINTENANCE_BIN:-$here/bazel-bin/pkgs/sysutils/boot-maintenance/maintenance}
    [ -x "$boot_maintenance" ] || {
        echo 'Build the boot maintenance tool first (bazel build //pkgs/sysutils/boot-maintenance:maintenance) or set BOOT_MAINTENANCE_BIN' >&2
        exit 1
    }
    cp "$boot_maintenance" "$share/secureboot/maintenance"
    chmod 0755 "$share/secureboot/maintenance"
fi

echo "==> Collecting the cached FreeBSD release sets"
# The sets must be the snapshot the jail was made from, since the packages and
# kernel modules on the image are built against it. $SNAPSHOT_URL always has
# the newest snapshot, so the sets are fetched once and kept. Use a separate
# SET_CACHE_DIR when moving to a new snapshot, retaining the older inputs.
SET_CACHE_DIR="$cache" SNAPSHOT_URL="$SNAPSHOT_URL" sh "$here/scripts/cache-release-sets.sh"
mkdir -p "$stage/overlay/usr/freebsd-dist"
for set in base kernel lib32; do
	cp "$cache/$set.txz" "$stage/overlay/usr/freebsd-dist/"
done
cp "$cache/MANIFEST" "$stage/overlay/usr/freebsd-dist/"
jail_root=$(poudriere_run jail -l -q | awk -v j="$JAIL" '$1 == j { print $NF }')
version() { awk '/^#define __FreeBSD_version/ { print $3 }'; }
jail_version=$(version <"$jail_root/usr/include/sys/param.h")
set_version=$(tar -xOf "$cache/base.txz" ./usr/include/sys/param.h | version)
if [ "$set_version" != "$jail_version" ]; then
	echo "base.txz is FreeBSD $set_version but jail $JAIL is $jail_version: empty $cache, or update the jail and rebuild the packages" >&2
	exit 1
fi

# The optional source checkout must describe the kernel in these release sets.
source_revision=$(jq -er '.trees.src.revision' "$CHECKOUT_CATALOG")
# Extract only the embedded build identity, not the build worker's running kernel.
kernel_identity=$(tar -xOf "$cache/kernel.txz" ./boot/kernel/kernel | strings | awk '/^FreeBSD [^[:space:]]+ #[0-9]+ / { if (!found++) print }')
if ! bash -c 'source "$1"; checkout_kernel_identity_matches "$2" "$3"' \
    kernel-check "$here/overlay/usr/local/sbin/daemonarchy-checkouts" "$source_revision" "$kernel_identity"; then
  echo "Source checkout $source_revision does not match image kernel: $kernel_identity" >&2
  exit 1
fi

# Keep NVIDIA and AMD/Intel on the same explicit DRM family. Validate every
# kernel module against the snapshot ABI before generating the image.
if [ "$IMAGE_PROFILE" = desktop ]; then
    sh "$here/scripts/check-gpu-packages.sh" "$share/repo/All" "$set_version" "$ABI" >"$share/gpu-packages"
else
    : >"$share/gpu-packages"   # the base profile installs no GPU packages
fi

chmod 0755 "$stage"/overlay/usr/local/libexec/daemonarchy-installer/* \
	"$stage"/overlay/usr/local/bin/* "$stage"/overlay/usr/local/sbin/* \
	"$share/keymap" "$share/compat/timedatectl"

echo "==> Building the image"
# shellcheck disable=SC2086 # the architecture's kernel driver packages, if any
printf '%s\n' bash gum tmux jq ttfx tzupdate pkg wifi-firmware-kmod $image_kernel_packages 7-zip >"$stage/live-packages"
printf '%s\n' "$live_python" >>"$stage/live-packages"
# The live desktop and graphical installer were retired in 1.6.1; the medium
# carries only the text installer. py-sqlite3: the live Python's sqlite3
# module, which parallel-fetch reads pkg's repository databases with, so the
# install plan carries exact byte totals.
printf '%s\n' "py$(printf '%s' "$live_python" | sed 's/^python//')-sqlite3" >>"$stage/live-packages"
# poudriere image installs these from the bulk repository; name a missing
# one here instead of failing inside the image build.
while read -r live_package; do
    ls "$packages/All/$live_package"-[0-9]*.pkg >/dev/null 2>&1 || {
        echo "The live package $live_package is not in $packages; bulk-build ISO_ORIGINS and LIVE_ORIGINS" >&2
        exit 1
    }
done <"$stage/live-packages"
# Trim only the live root. The untouched base.txz still installs a complete
# development system, and optional source/ports checkouts remain downloadable.
cp "$here/scripts/live-image-excludes" "$stage/exclude"

# poudriere image names (also the ISO volume label) are alphanumeric only.
rm -f "$OUTDIR/$NAME.iso.sha256" "$OUTDIR/$NAME.iso.xz" "$OUTDIR/$NAME.iso.xz.sha256"
if [ "$image_type" = hybridiso ]; then
poudriere_run image -t hybridiso -j "$JAIL" -p "$PTREE" -n "$image" \
	-h daemonarchy-installer -c "$stage/overlay" -f "$stage/live-packages" \
	-A "$here/live-post.sh" -X "$stage/exclude" -o "$OUTDIR"
else
	# poudriere's ISO types embed x86 BIOS boot code. Build the same live root
	# as a tar image, then a UEFI-only hybrid ISO with this architecture's loader.
	poudriere_run image -t tar -j "$JAIL" -p "$PTREE" -n "$image" \
		-h daemonarchy-installer -c "$stage/overlay" -f "$stage/live-packages" \
		-A "$here/live-post.sh" -X "$stage/exclude" -o "$stage"
	rm -f "$OUTDIR/$image.iso"
	sh "$here/scripts/make-efi-iso.sh" "$stage/$image.txz" "$image" "$OUTDIR/$image.iso" \
		"$stage/efi-iso" "$image_efi_boot_file"
fi

iso=$OUTDIR/$NAME.iso
[ "$image" = "$NAME" ] || mv "$OUTDIR/$image.iso" "$iso"
# The raw budget fails before compression; the published .xz is checked below.
sh "$here/scripts/check-image-size.sh" "$iso"
digest=$(sha256 -q "$iso")
printf '%s  %s\n' "$digest" "$(basename "$iso")" >"$iso.sha256"

# Releases publish the image xz-compressed with a checksum of the compressed
# bytes. Keep the raw image and its checksum for local VM QA and native evidence.
echo "==> Compressing the image"
xz -T0 -9 -k "$iso"
xz -t "$iso.xz"
if [ "$(xz -dc "$iso.xz" | sha256 -q)" != "$digest" ]; then
  echo "$iso.xz does not decompress to the built image" >&2
  exit 1
fi
sh "$here/scripts/check-image-size.sh" "$iso" "$iso.xz"
printf '%s  %s\n' "$(sha256 -q "$iso.xz")" "$(basename "$iso.xz")" >"$iso.xz.sha256"
ls -lh "$iso" "$iso.xz"
cat "$iso.sha256" "$iso.xz.sha256"
