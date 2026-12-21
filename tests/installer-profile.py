#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""The base image profile: its package list, build-iso.sh's IMAGE_PROFILE check and the installer's guards."""
import re, subprocess, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INSTALL = ROOT / "overlay/usr/local/libexec/daemonarchy-installer/install"
PROFILES = ROOT / "overlay/usr/local/share/daemonarchy-installer/profiles"
BASE = PROFILES / "base.packages"
DESKTOP_PACKAGES = {"daemonarchy", "omarchy", "sddm", "hyprland", "chromium", "epiphany", "octopkg", "xwayland",
                    "wifi-firmware-kmod", "if_brcmfmac-kmod", "quickshell", "seatd"}


def base_packages():
    return manifest(BASE)


def manifest(path):
    """Parse a manifest the way the installer does: '#' comments, blank lines and surrounding space ignored."""
    out = []
    for line in path.read_text().splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            out.append(line)
    return out


class BaseProfileList(unittest.TestCase):
    def test_has_the_developer_tools(self):
        pkgs = base_packages()
        for tool in ("git", "bazel9", "lua54", "tmux"):
            self.assertIn(tool, pkgs)

    def test_base_carries_no_python(self):
        # Operator rule 2026-12-21: FreeBSD base and the base image do not depend on Python.
        self.assertEqual([p for p in base_packages() if p.startswith(("python", "py3", "py-"))], [])

    def test_no_desktop_packages_and_no_duplicates(self):
        pkgs = base_packages()
        self.assertEqual(sorted(set(pkgs) & DESKTOP_PACKAGES), [])
        self.assertEqual(len(pkgs), len(set(pkgs)))

    def test_names_are_plain_package_names(self):
        for pkg in base_packages():
            self.assertRegex(pkg, r"^[A-Za-z0-9][A-Za-z0-9._+-]*$")

    def test_sudo_bash_pkg_are_added_by_the_installer_not_listed(self):
        self.assertTrue({"pkg", "bash", "sudo"}.isdisjoint(base_packages()))
        self.assertIn("packages=(pkg bash sudo)", INSTALL.read_text())


class DesktopIsBasePlusDesktopManifests(unittest.TestCase):
    NAMES = ("desktop", "desktop.amd64", "desktop.aarch64", "desktop.macbook", "desktop.cuda")

    def test_every_manifest_exists_and_is_nonempty(self):
        for name in self.NAMES:
            self.assertTrue(manifest(PROFILES / f"{name}.packages"), name)

    def test_desktop_manifests_do_not_repeat_base(self):
        for name in self.NAMES:
            self.assertEqual(sorted(set(manifest(PROFILES / f"{name}.packages")) & set(base_packages())), [], name)

    def test_the_desktop_core_is_in_the_desktop_manifest(self):
        self.assertIn("daemonarchy", manifest(PROFILES / "desktop.packages"))
        self.assertIn("chromium", manifest(PROFILES / "desktop.amd64.packages"))
        self.assertIn("epiphany", manifest(PROFILES / "desktop.aarch64.packages"))

    def test_the_installer_hardcodes_no_manifest_package(self):
        # Outside the manifests and the installer's own pkg/bash/sudo, no package name appears in a package list.
        text = INSTALL.read_text()
        for name in ("daemonarchy", "octopkg", "chromium", "epiphany", "xwayland", "bazel9", "git"):
            self.assertNotRegex(text, rf"packages\+?=\([^)]*\b{name}\b")
        self.assertNotRegex(text, r"packages\+=\((chromium|epiphany|xwayland|if_brcmfmac-kmod)\)")


class InstallerGuards(unittest.TestCase):
    def setUp(self):
        self.text = INSTALL.read_text()

    def test_profile_is_validated(self):
        self.assertIn("desktop|base) ;;", self.text)
        self.assertIn("Unsupported image profile", self.text)

    def test_desktop_only_steps_are_guarded(self):
        for step in ("gpu_select ", "gpu_write_config", "cuda_options_prepare", "windows_apps_install_support",
                     "var/lib/sddm/state.conf"):
            index = self.text.index(step)
            before = self.text[max(0, index - 400):index]
            self.assertIn("install_profile", before, step + " must sit under an install_profile guard")

    def test_default_profile_is_desktop(self):
        self.assertIn("install_profile=desktop\n", self.text)

    def test_syntax(self):
        subprocess.run(["bash", "-n", str(INSTALL)], check=True)


class BuildIsoProfile(unittest.TestCase):
    def run_build(self, profile):
        return subprocess.run(["sh", str(ROOT / "build-iso.sh")], capture_output=True, text=True,
                              env={"PATH": "/usr/bin:/bin", "IMAGE_PROFILE": profile, "ARCH": "amd64"}, timeout=60)

    def test_rejects_an_unknown_profile(self):
        r = self.run_build("bogus")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("IMAGE_PROFILE must be desktop or base", r.stderr)

    def test_accepts_the_known_profiles_past_that_check(self):
        for profile in ("desktop", "base"):
            r = self.run_build(profile)
            self.assertNotIn("IMAGE_PROFILE must be", r.stderr)

    def test_writes_the_profile_and_names_the_base_image(self):
        text = (ROOT / "build-iso.sh").read_text()
        self.assertIn('printf \'%s\\n\' "$IMAGE_PROFILE" >"$share/profile"', text)
        self.assertIn("daemonarchy-base-$VERSION-$ARCH", text)


class BaseIsoRepository(unittest.TestCase):
    def test_build_iso_collects_the_base_closure_not_iso_origins(self):
        text = (ROOT / "build-iso.sh").read_text()
        self.assertIn("copy_base_closure() {", text)
        self.assertIn('if [ "$IMAGE_PROFILE" = base ]; then\n\tcopy_base_closure\nelse', text)
        self.assertIn("profiles/base.packages", text)

    def test_desktop_image_also_carries_the_base_closure(self):
        text = (ROOT / "build-iso.sh").read_text()
        self.assertIn("done\ncopy_base_closure\nfi\npkg repo", text)

    def test_base_needs_an_omarchy_package_file_for_the_setup_form(self):
        text = (ROOT / "build-iso.sh").read_text()
        self.assertIn("OMARCHY_PACKAGE_FILE", text)
        self.assertIn("The base profile needs OMARCHY_PACKAGE_FILE", text)


if __name__ == "__main__":
    unittest.main()
