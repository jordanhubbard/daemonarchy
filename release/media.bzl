"""An unsigned installer image for a UEFI machine (amd64 now; aarch64 uses the same rule with arch = "aarch64"), from Bazel outputs (docs/roadmap/installer-media.md).

installer_image writes a raw GPT disk image (dd it to a USB stick) with
  1. an EFI System Partition (FAT32, label EFISYS) holding EFI/BOOT/BOOTX64.EFI (BOOTAA64.EFI on aarch64), the loader, and
  2. a UFS partition (GPT label DAROOT) that is the live installer system: the files of a distribution set laid out as the installer
     lays them out (real modes and owners), the loader's /boot files, the set itself (the chunk store `daemonarchy-install` installs from)
     and the live-session files.
and the manifest of the SHA-256 of every part. Nothing is signed and no key is involved: signing is a release step outside the build.

The only tools are the ones the image rule of build/nix/world already uses: makefs(8) and mkimg(8) of the build host, and `mkroot`
(//release:mkroot), which makes the file system's mtree specification from the set's store so that no root is needed and, where the file system allows it, nothing is copied (the files are hard-linked into a staging tree).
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
    boot = ctx.file.boot  # tar of boot/ for the loader
    img = ctx.actions.declare_file(ctx.label.name + ".img")
    manifest = ctx.actions.declare_file(ctx.label.name + ".manifest.json")
    args = ["--store", store.path, "--tree", "usr/local/share/daemonarchy-installer/dist=" + dist.path]
    inputs = [store, dist, report, boot] + ctx.files._manifests
    for target, spec in ctx.attr.files.items():
        dest, _, mode = spec.rpartition(":")
        f = target[DefaultInfo].files.to_list()[0]
        inputs.append(f)
        args += ["--file", "%s=%s:%s" % (dest, f.path, mode)]
    for dest, mode in ctx.attr.dirs.items():
        args += ["--dir", "%s:%s" % (dest, mode)]
    for dest, target in ctx.attr.links.items():
        args += ["--link", "%s=%s" % (dest, target)]
    script = """set -eu
T=$(mktemp -d "${TMPDIR:-/tmp}/image.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir "$T/boot" "$T/esp"
tar -xf @BOOT@ -C "$T/boot"
S=$(head -n 1 @REPORT@)
M=$(basename "$(ls @DIST@/manifests/*.json | head -n 1)" .json)
@DISTTOOL@ catalog "@PROFILE@:@ARCH@:$S:$M" --dir @PROFILES@ --out "$T/catalog.json"
MEDIA=usr/local/share/daemonarchy-installer/manifests
# the account databases: the set carries master.passwd and group but nothing makes passwd, pwd.db and spwd.db
mkdir "$T/pw"
cp "$(ls -d @STORE@/*-etc-defaults-*/etc/master.passwd | head -n 1)" "$T/pw/master.passwd"
/usr/sbin/pwd_mkdb -p -d "$T/pw" "$T/pw/master.passwd"
@MKROOT@ --out "$T/root.mtree" --stage "$T/stage" --tree boot="$T/boot/boot" @ARGS@ \\
    --file "etc/passwd=$T/pw/passwd:644" --file "etc/pwd.db=$T/pw/pwd.db:644" --file "etc/spwd.db=$T/pw/spwd.db:600" --file "$MEDIA/catalog.json=$T/catalog.json:644" --file "$MEDIA/$M.json=@DIST@/manifests/$M.json:644"
mkdir -p "$T/esp/EFI/BOOT"
cp "$T/boot/boot/loader.efi" "$T/esp/EFI/BOOT/@EFINAME@"
/usr/sbin/makefs -T 0 -t msdos -s @ESP@ -o fat_type=32 -o sectors_per_cluster=1 -o volume_label=EFISYS "$T/esp.img" "$T/esp" >/dev/null
/usr/sbin/makefs -T 0 -t ffs -s @ROOT@ -o version=2 -o label=DAROOT -F "$T/root.mtree" "$T/root.ufs" "$T/stage" >/dev/null
/usr/bin/mkimg -s gpt -f raw -y -p efi/ESP:="$T/esp.img" -p freebsd-ufs/DAROOT:="$T/root.ufs" -o @IMG@
{
  printf '{\\n "format": "daemonarchy-installer-image/1",\\n "name": "@NAME@",\\n "signed": false,\\n "set": "@SET@",\\n'
  printf ' "image": {"file": "%s", "bytes": %s, "sha256": "%s"},\\n' "$(basename @IMG@)" "$(stat -f %z @IMG@)" "$(/sbin/sha256 -q @IMG@)"
  printf ' "esp": {"bytes": %s, "sha256": "%s"},\\n' "$(stat -f %z "$T/esp.img")" "$(/sbin/sha256 -q "$T/esp.img")"
  printf ' "root": {"bytes": %s, "sha256": "%s"},\\n' "$(stat -f %z "$T/root.ufs")" "$(/sbin/sha256 -q "$T/root.ufs")"
  printf ' "loader_efi": "%s",\\n' "$(/sbin/sha256 -q "$T/esp/EFI/BOOT/@EFINAME@")"
  printf ' "root_mtree": "%s",\\n' "$(/sbin/sha256 -q "$T/root.mtree")"
  printf ' "set_report": %s\\n}\\n' "$(cat @REPORT@ | tr '\\n' ' ' | sed 's/"/\\\\"/g; s/^/"/; s/$/"/')"
} > @MANIFEST@
"""
    subs = {
        "@BOOT@": boot.path,
        "@MKROOT@": ctx.executable._mkroot.path,
        "@ARGS@": " ".join(["'%s'" % a for a in args]),
        "@ESP@": ctx.attr.esp_size,
        "@ROOT@": ctx.attr.root_size,
        "@IMG@": img.path,
        "@MANIFEST@": manifest.path,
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
    }
    for k, v in subs.items():
        script = script.replace(k, v)
    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [img, manifest],
        tools = [ctx.executable._mkroot, ctx.executable._disttool],
        command = script,
        mnemonic = "InstallerImage",
        progress_message = "Writing the installer image %s" % ctx.label.name,
        use_default_shell_env = True,
    )
    return [DefaultInfo(files = depset([img, manifest]))]

installer_image = rule(
    implementation = _installer_image_impl,
    attrs = {
        "set": attr.label(mandatory = True, doc = "A dist_set: the packages of the installed system and the set the installer installs."),
        "boot": attr.label(mandatory = True, allow_single_file = True, doc = "tar of boot/ (loader.efi, lua/, defaults/, ...)."),
        "files": attr.label_keyed_string_dict(allow_files = True, doc = "Extra files: label -> 'dest:mode'."),
        "dirs": attr.string_dict(doc = "Directories no package installs (the mount points): dest -> mode."),
        "links": attr.string_dict(doc = "Symbolic links: dest -> target."),
        "arch": attr.string(mandatory = True, values = ["amd64", "aarch64"], doc = "The architecture of the medium: names the EFI loader file (BOOTX64.EFI, BOOTAA64.EFI) and the catalog entry."),
        "profile": attr.string(mandatory = True, doc = "Name of the distribution manifest the set was made from (profiles/NAME.manifest.json)."),
        "esp_size": attr.string(default = "100m"),
        "root_size": attr.string(mandatory = True, doc = "Size of the root file system, as makefs -s takes it."),
        "_mkroot": attr.label(default = "//release:mkroot", executable = True, cfg = "exec"),
        "_disttool": attr.label(default = "//build/tools:disttool", executable = True, cfg = "exec"),
        "_manifests": attr.label(default = "//profiles:manifests", allow_files = True),
    },
)
