#!/bin/sh
# Build-only FreeBSD harness. Writes only a new image through its own md device.
# Uses the host loader and rescue userland to test a candidate kernel and zfs.ko.
set -eu
if [ "$#" -ne 3 ] && [ "$#" -ne 4 ]; then
    echo "usage: $0 KERNEL ZFS_KO WORKDIR [STAGED_ROOT]" >&2
    exit 64
fi
[ "$(uname -s)" = FreeBSD ] && [ "$(id -u)" = 0 ] || {
    echo "Run on FreeBSD as root" >&2; exit 1;
}
kernel=$(realpath "$1")
zfs_ko=$(realpath "$2")
workdir=$(realpath "$3")
staged_root=
if [ "$#" = 4 ]; then
    staged_root=$(realpath "$4")
    [ "$staged_root" != / ]
    cmp -s "$kernel" "$staged_root/boot/kernel/kernel"
    cmp -s "$zfs_ko" "$staged_root/boot/kernel/zfs.ko"
fi
[ -f "$kernel" ] && [ -f "$zfs_ko" ] && [ -d "$workdir" ]
[ "$workdir" != / ] && [ ! -e "$workdir/disk.img" ] && [ ! -e "$workdir/root" ]
[ -f /boot/loader.efi ] && [ -x /rescue/rescue ]
owner_uid=$(stat -f %u "$workdir")
owner_gid=$(stat -f %g "$workdir")
image="$workdir/disk.img"
root="$workdir/root"
esp="$workdir/esp"
pool="dkboot_$$"
unit=
pool_created=0
esp_mounted=0
cleanup() {
    set +e
    if [ "$esp_mounted" = 1 ]; then umount "$esp" || return 1; fi
    if [ "$pool_created" = 1 ]; then zpool export "$pool" || return 1; fi
    if [ -n "$unit" ]; then
        # Do not detach a device whose backing file is no longer ours.
        case "$(mdconfig -l -v -u "$unit")" in
            *"$image"*) mdconfig -d -u "$unit" ;;
            *) echo "Refusing to detach changed md device $unit" >&2; return 1 ;;
        esac
    fi
}
trap cleanup EXIT
mkdir -m 700 "$root" "$esp"
truncate -s 1g "$image"
unit=$(mdconfig -a -t vnode -f "$image")
gpart create -s gpt "$unit"
gpart add -a 1m -s 64m -t efi "$unit"
gpart add -a 1m -t freebsd-zfs "$unit"
newfs_msdos -F 32 -c 1 "/dev/${unit}p1"
mount -t msdosfs "/dev/${unit}p1" "$esp"
esp_mounted=1
mkdir -p "$esp/EFI/BOOT"
cp /boot/loader.efi "$esp/EFI/BOOT/BOOTX64.EFI"
umount "$esp"
esp_mounted=0
# -d keeps the smoke pool at the baseline feature set. The later physical
# boot separately tests the installed pool and its enabled features.
zpool create -d -o cachefile=none -R "$root" -O mountpoint=none "$pool" "/dev/${unit}p2"
pool_created=1
zfs create -o mountpoint=none "$pool/ROOT"
zfs create -o mountpoint=/ -o canmount=noauto "$pool/ROOT/default"
zfs mount "$pool/ROOT/default"
zpool set bootfs="$pool/ROOT/default" "$pool"
mkdir -p "$root/boot/kernel" "$root/bin" "$root/sbin" "$root/dev" \
    "$root/etc" "$root/var/run" "$root/var/log" "$root/tmp"
cp -Rp /boot/lua /boot/defaults "$root/boot/"
cp /boot/device.hints "$root/boot/"
cp "$kernel" "$root/boot/kernel/kernel"
cp "$zfs_ko" "$root/boot/kernel/zfs.ko"
cp /rescue/rescue "$root/bin/rescue"
for name in sh echo; do ln "$root/bin/rescue" "$root/bin/$name"; done
for name in init mount halt sysctl sleep kldload kldstat; do ln "$root/bin/rescue" "$root/sbin/$name"; done
if [ -n "$staged_root" ]; then
    : > "$root/etc/kernel-boot-modules"
    for directory in kernel modules; do
        mkdir -p "$root/boot/$directory"
        for module in "$staged_root/boot/$directory/"*.ko; do
            [ -f "$module" ] || continue
            name=$(basename "$module")
            cp -p "$module" "$root/boot/$directory/$name"
            printf '/boot/%s/%s\n' "$directory" "$name" >> "$root/etc/kernel-boot-modules"
        done
        if [ -f "$staged_root/boot/$directory/linker.hints" ]; then
            cp -p "$staged_root/boot/$directory/linker.hints" "$root/boot/$directory/"
        fi
    done
fi
cat > "$root/boot/loader.conf" <<CONF
console="comconsole"
comconsole_speed="115200"
boot_serial="YES"
autoboot_delay="-1"
zfs_load="YES"
vfs.root.mountfrom="zfs:$pool/ROOT/default"
CONF
cat > "$root/etc/rc" <<'RC'
#!/bin/sh
set -eu
/sbin/mount -t devfs devfs /dev 2>/dev/null || :
/sbin/sysctl kern.version kern.osreldate kern.bootfile
/sbin/mount -u -w /
/bin/echo KERNEL_ZFS_ROOT_WRITE_READ > /kernel-zfs-write-test
/bin/rescue sync
read -r marker < /kernel-zfs-write-test
[ "$marker" = KERNEL_ZFS_ROOT_WRITE_READ ]
if [ -f /etc/kernel-boot-modules ]; then
    while IFS= read -r module; do
        [ "$module" = /boot/kernel/zfs.ko ] && continue
        /sbin/kldload -n "$module"
    done < /etc/kernel-boot-modules
    /sbin/kldstat
    /bin/echo KERNEL_MODULE_VM_LOAD_PASS
fi
/sbin/mount
/bin/echo KERNEL_ZFS_VM_BOOT_PASS
/sbin/halt -p
RC
chmod 755 "$root/etc/rc"
: > "$root/etc/fstab"
: > "$root/etc/ttys"
sync
zpool export "$pool"
pool_created=0
mdconfig -d -u "$unit"
unit=
trap - EXIT
chown "$owner_uid:$owner_gid" "$image"
chmod 600 "$image"
printf 'IMAGE=%s\n' "$image"
sha256 "$kernel" "$zfs_ko" /boot/loader.efi /rescue/rescue "$image"
