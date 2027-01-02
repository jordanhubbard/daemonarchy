"""The aarch64 side of the installer medium (docs/roadmap/arm64-port-status-20261227.md): the kernel, ZFS, the loader.conf files and the mount
points as packages of the aarch64 sets, and `installer_image_arm64_*`. amd64 has its own definitions in BUILD.bazel; this macro is the same
list with the arm64 kernel, the arm64 loader (//pkgs/boot/stand, efi-app binary with BOOTAA64.EFI as its ESP name) and "aarch64-freebsd".
"""

load("//build/nix/world:install.bzl", "nix_install")
load(":media.bzl", "installer_image")

_VERSION = "1.7.0-dev"
_SYSTEM = "aarch64-freebsd"

def arm64_system():
    """Declares kernel_install_arm64, zfs_kmod_install_arm64, loader_conf_install_arm64, skeleton_install_arm64, installer_image_arm64_{base,desktop}."""
    native.genrule(
        name = "kernel_file_arm64",
        srcs = ["//pkgs/kernel/core:kernel_arm64"],
        outs = ["kernel_arm64/kernel"],
        cmd = "cp $(location //pkgs/kernel/core:kernel_arm64)/kernel $@",
        tags = ["manual"],
    )
    nix_install(
        name = "kernel_install_arm64",
        files = {
            ":kernel_file_arm64": "boot/kernel:555",
            "//pkgs/kernel/core:arm64/conf/GENERIC.hints": "boot:444",
        },
        renames = {"GENERIC.hints": "device.hints"},
        pname = "kernel",
        system = _SYSTEM,
        version = _VERSION,
        tags = ["manual"],
    )
    nix_install(
        name = "zfs_kmod_install_arm64",
        files = {"//pkgs/filesystems/zfs-kmod:zfs": "boot/modules:555"},
        pname = "zfs-kmod",
        system = _SYSTEM,
        version = _VERSION,
        tags = ["manual"],
    )
    nix_install(
        name = "loader_conf_install_arm64",
        files = {"//release:live/installed-loader.conf": "boot:444"},
        renames = {"installed-loader.conf": "loader.conf"},
        pname = "loader-conf",
        system = _SYSTEM,
        version = _VERSION,
        tags = ["manual"],
    )
    native.genrule(name = "keep_arm64", outs = ["keep_arm64/keep"], cmd = "printf '' > $@", tags = ["manual"])
    nix_install(
        name = "skeleton_install_arm64",
        files = {":keep_arm64": "dev:444"},
        renames = {"keep": ".keep"},
        pname = "skeleton",
        system = _SYSTEM,
        version = _VERSION,
        tags = ["manual"],
    )

    # "" is the generic UEFI image (QEMU, servers); a Raspberry Pi needs its own board's first-stage firmware on the ESP, one board per image.
    for board, fw, sha in [
        ("", None, ""),
        ("pi4", "@rpi4_uefi//file", "ca9973e2a7a546b3df871cfb7382e656829114b6dfa424f40dc67cc90a217d88"),
        ("pi5", "@rpi5_uefi//file", "2337df318845448ebcc8a6a587d15dccec44b54c665ece21250d2f6170732724"),
    ]:
        for m in ["base", "desktop"]:
            installer_image(
                name = "installer_image_arm64_" + (board + "_" if board else "") + m,
                platform_board = board,
                platform_firmware = fw,
                platform_sha256 = sha,
                arch = "aarch64",
                loader = "//pkgs/boot/stand/efi/loader:loader.efi",
                files = {
                    "//release:live/loader.conf": "boot/loader.conf:644",
                    "//release:live/fstab": "etc/fstab:644",
                    "//release:live/ttys": "etc/ttys:644",
                    "//release:live/gettytab": "etc/gettytab:644",
                    "//release:live/rc.conf": "etc/rc.conf:644",
                    "//release:live/fsck": "etc/rc.d/fsck:555",
                    "//release:live/liveroot": "etc/rc.d/liveroot:755",
                    "//release:live/farmd.json": "etc/farmd/farmd.json:644",
                    "//pkgs/sysutils/daemonarchy-live:daemonarchy-live": "usr/local/libexec/daemonarchy-installer/daemonarchy-live:755",
                    "//pkgs/sysutils/daemonarchy-live:daemonarchy-live-shell": "usr/local/libexec/daemonarchy-installer/daemonarchy-live-shell:755",
                    "//release:live/logo.txt": "usr/local/share/daemonarchy-installer/logo.txt:644",
                    # Raspberry Pi 5 V3D reachability probe, loaded only by daemonarchy-gpu-report (docs/aarch64.md).
                    "//pkgs/drivers-gpu/rpi-v3d-probe:v3dprobe": "boot/modules/v3dprobe.ko:555",
                },
                dirs = {
                    "dev": "755",
                    "tmp": "1777",
                    "mnt": "755",
                    "media": "755",
                    "proc": "555",
                    "home": "755",
                    "var/tmp": "1777",
                    "var/run": "755",
                    "var/log": "755",
                    "var/db": "755",
                    "var/empty": "555",
                    "var/mail": "775",
                    "var/cron/tabs": "700",
                    "var/db/daemonarchy-install": "700",
                },
                profile = m,
                root_size = "3g",
                set = "//build/nix/world:%s_set" % m,
                tags = ["manual"],
            )
    native.alias(name = "installer_image_arm64", actual = ":installer_image_arm64_base", tags = ["manual"])
