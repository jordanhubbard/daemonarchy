"""An unsigned installer image for a UEFI machine (amd64 now; aarch64 uses the same rule with arch = "aarch64"), from Bazel outputs (docs/roadmap/installer-media.md).

installer_image writes a raw GPT disk image (dd it to a USB stick) with
  1. an EFI System Partition (FAT32, label EFISYS) holding EFI/BOOT/BOOTX64.EFI (BOOTAA64.EFI on aarch64), the loader, and
  2. a UFS partition (GPT label DAROOT) that is the live installer system: the files of a distribution set laid out as the installer
     lays them out (real modes and owners; /boot with the loader, its Lua files and defaults is part of the set), the set itself (the chunk
     store `daemonarchy-install` installs from) and the live-session files.
and the manifest of the SHA-256 of every part.

A Raspberry Pi image (platform_board = "pi4" or "pi5") also carries the board's first-stage firmware, from the pinned upstream release ZIP: the Pi's own boot
ROM starts nothing from an EFI partition that lacks config.txt, RPI_EFI.fd and the device tree. `platform-boot stage` checks the ZIP against its SHA-256 and
writes the payload; the ESP carries it so the stick boots on a Pi with no other firmware, and the live root carries it (usr/local/share/daemonarchy-installer/
platform-boot) so the installer copies it to the installed disk's EFI partition. One board per image: both firmwares keep their UEFI variables in RPI_EFI.fd. Nothing is signed and no key is involved: signing is a release step outside the build.

The tools are all built from the monorepo and run in the exec configuration, so the image is the same on any worker: makefs(8) (//pkgs/filesystems/makefs),
mkimg(8) (//pkgs/filesystems/mkimg), pwd_mkdb(8) (//pkgs/sysutils/pwd_mkdb), and `mkroot` (//release:mkroot), which makes the file system's mtree
specification from the set's store so that no root is needed and, where the file system allows it, nothing is copied (the files are hard-linked into a staging tree).
"""

def _one(files, name):
    for f in files:
        if f.basename == name:
            return f
    fail("no %s among %s" % (name, [f.path for f in files]))

def _installer_image_impl(ctx):
    sets = ctx.attr.set[DefaultInfo].files.to_list()
    store = _one(sets, "store")  # the set's packages, one directory each (dist_set)
    dist = _one(sets, "dist")  # the set as the installer reads it from a source directory
    report = _one(sets, ctx.attr.set.label.name + ".report")
    loader = ctx.file.loader  # loader.efi, the ESP's EFI/BOOT file; the root's /boot/loader.efi is a file of the set
    img = ctx.actions.declare_file(ctx.label.name + ".img")
    manifest = ctx.actions.declare_file(ctx.label.name + ".manifest.json")
    provenance = ctx.actions.declare_file(ctx.label.name + ".provenance.tsv")  # every file of the root: its path and the package file it is made from
    args = ["--store", store.path, "--tree", "usr/local/share/daemonarchy-installer/dist=" + dist.path]
    inputs = [store, dist, report, loader] + ctx.files._manifests
    for target, spec in ctx.attr.files.items():
        dest, _, mode = spec.rpartition(":")
        f = target[DefaultInfo].files.to_list()[0]
        inputs.append(f)
        args += ["--file", "%s=%s:%s" % (dest, f.path, mode)]
    for dest, mode in ctx.attr.dirs.items():
        args += ["--dir", "%s:%s" % (dest, mode)]
    for dest, target in ctx.attr.links.items():
        args += ["--link", "%s=%s" % (dest, target)]
    pb = bool(ctx.file.platform_firmware)
    if pb:
        if not ctx.attr.platform_board or not ctx.attr.platform_sha256 or ctx.attr.arch != "aarch64":
            fail("platform_firmware needs arch = aarch64, platform_board and platform_sha256")
        inputs.append(ctx.file.platform_firmware)
    elif ctx.attr.platform_board or ctx.attr.platform_sha256:
        fail("platform_board and platform_sha256 need platform_firmware")
    script = """set -eu
T=$(mktemp -d "${TMPDIR:-/tmp}/image.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir "$T/esp"
@PBSTAGE@
S=$(head -n 1 @REPORT@)
M=$(basename "$(ls @DIST@/manifests/*.json | head -n 1)" .json)
@DISTTOOL@ catalog "@PROFILE@:@ARCH@:$S:$M" --dir @PROFILES@ --out "$T/catalog.json"
MEDIA=usr/local/share/daemonarchy-installer/manifests
# the account databases: the set carries master.passwd and group but nothing makes passwd, pwd.db and spwd.db
mkdir "$T/pw"
cp "$(ls -d @STORE@/*-etc-defaults-*/etc/master.passwd | head -n 1)" "$T/pw/master.passwd"
@PWDMKDB@ -p -d "$T/pw" "$T/pw/master.passwd"
@MKROOT@ --out "$T/root.mtree" --stage "$T/stage" --provenance @PROV@ @ARGS@ @PBTREE@ \\
    --file "etc/passwd=$T/pw/passwd:644" --file "etc/pwd.db=$T/pw/pwd.db:644" --file "etc/spwd.db=$T/pw/spwd.db:600" --file "$MEDIA/catalog.json=$T/catalog.json:644" --file "$MEDIA/$M.json=@DIST@/manifests/$M.json:644"
mkdir -p "$T/esp/EFI/BOOT"
cp @LOADER@ "$T/esp/EFI/BOOT/@EFINAME@"
@PBESP@
@MAKEFS@ -T 0 -t msdos -s @ESP@ -o fat_type=32 -o sectors_per_cluster=1 -o volume_label=EFISYS "$T/esp.img" "$T/esp" >/dev/null
@MAKEFS@ -T 0 -t ffs -s @ROOT@ -o version=2 -o label=DAROOT -F "$T/root.mtree" "$T/root.ufs" "$T/stage" >/dev/null
@MKIMG@ -s gpt -f raw -y -p efi/ESP:="$T/esp.img" -p freebsd-ufs/DAROOT:="$T/root.ufs" -o @IMG@
{
  printf '{\\n "format": "daemonarchy-installer-image/1",\\n "name": "@NAME@",\\n "signed": false,\\n "set": "@SET@",\\n'
  printf ' "image": {"file": "%s", "bytes": %s, "sha256": "%s"},\\n' "$(basename @IMG@)" "$(stat -f %z @IMG@)" "$(/sbin/sha256 -q @IMG@)"
  printf ' "esp": {"bytes": %s, "sha256": "%s"},\\n' "$(stat -f %z "$T/esp.img")" "$(/sbin/sha256 -q "$T/esp.img")"
  printf ' "root": {"bytes": %s, "sha256": "%s"},\\n' "$(stat -f %z "$T/root.ufs")" "$(/sbin/sha256 -q "$T/root.ufs")"
  @PBMANIFEST@
  printf ' "loader_efi": "%s",\\n' "$(/sbin/sha256 -q "$T/esp/EFI/BOOT/@EFINAME@")"
  printf ' "root_mtree": "%s",\\n' "$(/sbin/sha256 -q "$T/root.mtree")"
  printf ' "provenance": {"file": "%s", "files": %s, "sha256": "%s"},\\n' "$(basename @PROV@)" "$(wc -l < @PROV@ | tr -d ' ')" "$(/sbin/sha256 -q @PROV@)"
  printf ' "set_report": %s\\n}\\n' "$(cat @REPORT@ | tr '\\n' ' ' | sed 's/"/\\\\"/g; s/^/"/; s/$/"/')"
} > @MANIFEST@
"""
    subs = {
        "@LOADER@": loader.path,
        "@MAKEFS@": ctx.executable._makefs.path,
        "@MKIMG@": ctx.executable._mkimg.path,
        "@PWDMKDB@": ctx.executable._pwd_mkdb.path,
        "@MKROOT@": ctx.executable._mkroot.path,
        "@ARGS@": " ".join(["'%s'" % a for a in args]),
        "@ESP@": ctx.attr.esp_size,
        "@ROOT@": ctx.attr.root_size,
        "@IMG@": img.path,
        "@MANIFEST@": manifest.path,
        "@PROV@": provenance.path,
        "@NAME@": ctx.label.name,
        "@SET@": ctx.attr.set.label.name,
        "@REPORT@": report.path,
        "@DIST@": dist.path,
        "@STORE@": store.path,
        "@DISTTOOL@": ctx.executable._disttool.path,
        "@PROFILE@": ctx.attr.profile,
        "@EFINAME@": {"amd64": "BOOTX64.EFI", "aarch64": "BOOTAA64.EFI"}[ctx.attr.arch],
        "@ARCH@": ctx.attr.arch,
        "@PROFILES@": ctx.files._manifests[0].dirname,
        "@PBSTAGE@": "",
        "@PBTREE@": "",
        "@PBESP@": "",
        "@PBMANIFEST@": ":",
    }
    tools = [ctx.executable._mkroot, ctx.executable._disttool, ctx.executable._makefs, ctx.executable._mkimg, ctx.executable._pwd_mkdb]
    if pb:
        payload = "usr/local/share/daemonarchy-installer/platform-boot"
        tools.append(ctx.executable._platform_boot)
        # platform-boot opens its ZIP with O_NOFOLLOW, and a sandboxed input is a symlink: give it a real copy.
        subs["@PBSTAGE@"] = "mkdir \"$T/pb\"\ncp -L %s \"$T/firmware.zip\"\n%s stage --root \"$T/pb\" --firmware-zip \"$T/firmware.zip\" --sha256 %s --board %s >/dev/null" % (
            ctx.file.platform_firmware.path,
            ctx.executable._platform_boot.path,
            ctx.attr.platform_sha256,
            ctx.attr.platform_board,
        )
        subs["@PBTREE@"] = "--tree \"%s=$T/pb/%s\"" % (payload, payload)
        subs["@PBESP@"] = "cp -R \"$T/pb/%s/files/.\" \"$T/esp/\"" % payload
        subs["@PBMANIFEST@"] = "printf ' \"platform\": {\"board\": \"%s\", \"firmware_sha256\": \"%s\"},\\n'" % (ctx.attr.platform_board, ctx.attr.platform_sha256)
    for k, v in subs.items():
        script = script.replace(k, v)
    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [img, manifest, provenance],
        tools = tools,
        command = script,
        mnemonic = "InstallerImage",
        progress_message = "Writing the installer image %s" % ctx.label.name,
        use_default_shell_env = True,
    )
    return [DefaultInfo(files = depset([img, manifest, provenance]))]

installer_image = rule(
    implementation = _installer_image_impl,
    attrs = {
        "set": attr.label(mandatory = True, doc = "A dist_set: the packages of the installed system and the set the installer installs."),
        "loader": attr.label(mandatory = True, allow_single_file = True, doc = "The EFI loader (loader.efi) the ESP carries as EFI/BOOT/BOOTX64.EFI (BOOTAA64.EFI)."),
        "files": attr.label_keyed_string_dict(allow_files = True, doc = "Extra files: label -> 'dest:mode'."),
        "dirs": attr.string_dict(doc = "Directories no package installs (the mount points): dest -> mode."),
        "links": attr.string_dict(doc = "Symbolic links: dest -> target."),
        "arch": attr.string(mandatory = True, values = ["amd64", "aarch64"], doc = "The architecture of the medium: names the EFI loader file (BOOTX64.EFI, BOOTAA64.EFI) and the catalog entry."),
        "profile": attr.string(mandatory = True, doc = "Name of the distribution manifest the set was made from (profiles/NAME.manifest.json)."),
        "esp_size": attr.string(default = "100m"),
        "platform_firmware": attr.label(allow_single_file = True, doc = "A Raspberry Pi board's pinned UEFI release ZIP (pi4: pftf RPi4, pi5: worproject rpi5-uefi); aarch64 only."),
        "platform_board": attr.string(values = ["", "pi4", "pi5"], doc = "The board platform_firmware is for."),
        "platform_sha256": attr.string(doc = "The SHA-256 pin of platform_firmware; platform-boot refuses a ZIP that differs."),
        "_platform_boot": attr.label(default = "//system/platform-boot:platform-boot", executable = True, cfg = "exec"),
        "root_size": attr.string(mandatory = True, doc = "Size of the root file system, as makefs -s takes it."),
        "_mkroot": attr.label(default = "//release:mkroot", executable = True, cfg = "exec"),
        "_makefs": attr.label(default = "//pkgs/filesystems/makefs:makefs", executable = True, cfg = "exec"),
        "_mkimg": attr.label(default = "//pkgs/filesystems/mkimg:mkimg", executable = True, cfg = "exec"),
        "_pwd_mkdb": attr.label(default = "//pkgs/sysutils/pwd_mkdb:pwd_mkdb", executable = True, cfg = "exec"),
        "_disttool": attr.label(default = "//build/tools:disttool", executable = True, cfg = "exec"),
        "_manifests": attr.label(default = "//profiles:manifests", allow_files = True),
    },
)
