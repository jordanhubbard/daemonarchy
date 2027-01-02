"""Use the real upstream router; set OMARCHY_TEST_ROUTER or install Omarchy."""
import json
import os
from pathlib import Path
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
ROUTER = Path(os.environ.get("OMARCHY_TEST_ROUTER", "/usr/local/bin/omarchy"))


class DesktopDefaults(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.work = Path(self.tmp.name)
        self.tree = self.work / "tree"
        for folder in ("bin", "applications", "default/applications", "default/omarchy", "config"):
            (self.tree / folder).mkdir(parents=True, exist_ok=True)
        self.env = dict(os.environ)
        self.bin = self.work / "tools"
        self.bin.mkdir()
        self.env["PATH"] = f"{self.bin}:{os.environ['PATH']}"
        self.env["TEST_OUTPUT"] = str(self.work / "args.json")

    def command(self, name, body):
        path = self.bin / name
        path.write_text("#!/bin/sh\n" + body)
        path.chmod(0o755)

    def substituted(self, name):
        text = (ROOT / name).read_text()
        substitutions = {"DATADIR": str(self.tree), "PREFIX": "/usr/local",
                         "LOCALBASE": "/usr/local", "PREFIX_SHARE": "applications",
                         "GNU_COREUTILS": "gfind", "PYTHON_CMD": sys.executable,
                         "PERL": shutil.which("perl")}
        for key, value in substitutions.items():
            text = text.replace(f"%%{key}%%", value)
        path = self.work / Path(name).name
        path.write_text(text)
        return path

    def adapt(self):
        result = subprocess.run(["bash", str(self.substituted("freebsdize.in")),
                                 "--in-place", str(self.tree)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_python_runtime_paths_follow_selected_interpreter(self):
        service = self.tree / "shell/plugins/services/idle"
        service.mkdir(parents=True)
        helper = service / "screensaver.py"
        helper.write_text("#!/usr/bin/python3\nprint('native-python')\n")
        helper.chmod(0o755)
        qml = service / "Service.qml"
        qml.write_text('command: ["/usr/bin/python3"]\nother: "/usr/bin/python3-custom"\n')
        launcher = self.tree / "bin/omarchy-python-probe"
        launcher.write_text("#!/bin/bash\nexec /usr/bin/python3 " + str(helper) + "\n")
        self.adapt()
        self.assertEqual(helper.read_text().splitlines()[0], "#!" + sys.executable)
        self.assertIn('command: ["' + sys.executable + '"]', qml.read_text())
        self.assertIn('"/usr/bin/python3-custom"', qml.read_text())
        for argv in ([str(helper)], ["bash", str(launcher)]):
            result = subprocess.run(argv, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.strip(), "native-python")

    def test_arch_only_migrations_and_linux_options_are_neutralized(self):
        migrations = self.tree / "migrations"
        migrations.mkdir()
        # 1796372352 defers forever without a udev rule; 1794341736 only edits
        # the user's own files and 1780000000 predates upstream 4.0.4.
        (migrations / "1796372352.sh").write_text("exit 75\n")
        (migrations / "1794341736.sh").write_text("echo kept\n")
        (migrations / "1780000000.sh").write_text("echo kept\n")
        terminal = self.tree / "bin/omarchy-restart-terminal"
        terminal.write_text("#!/bin/bash\npkill -SIGUSR2 --require-handler -x ghostty\n")
        self.adapt()
        result = subprocess.run(["bash", "-euo", "pipefail", str(migrations / "1796372352.sh")])
        self.assertEqual(result.returncode, 0)
        self.assertEqual((migrations / "1794341736.sh").read_text(), "echo kept\n")
        self.assertEqual((migrations / "1780000000.sh").read_text(), "echo kept\n")
        self.assertIn("pkill -SIGUSR2 -x ghostty", terminal.read_text())

    def test_session_start_keeps_the_native_automounter(self):
        autostart = self.tree / "default/hypr/autostart.lua"
        autostart.parent.mkdir(parents=True, exist_ok=True)
        autostart.write_text('  hl.exec_cmd("sleep 2 && " .. o.launch("omarchy-drive-automount"))\n')
        self.adapt()
        self.assertEqual(autostart.read_text(),
                         '  hl.exec_cmd(o.launch("udiskie --automount --no-notify --no-tray"))\n')

    def test_transient_worker_forwards_named_and_explicit_environment(self):
        shim = self.substituted("compat/systemd-run")
        env = dict(self.env, FORWARD_VALUE="caller value", EXPLICIT_VALUE="stale")
        env.pop("ABSENT_VALUE", None)
        result = subprocess.run(
            ["bash", str(shim), "--wait", "--setenv=PATH",
             "--setenv=FORWARD_VALUE", "--setenv=ABSENT_VALUE",
             "--setenv=EXPLICIT_VALUE=new=value", sys.executable, "-c",
             "import json,os; print(json.dumps(dict(os.environ)))"],
            env=env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        actual = json.loads(result.stdout)
        self.assertEqual(actual["PATH"], env["PATH"])
        self.assertEqual(actual["FORWARD_VALUE"], "caller value")
        self.assertEqual(actual["EXPLICIT_VALUE"], "new=value")
        self.assertNotIn("ABSENT_VALUE", actual)

        result = subprocess.run(
            ["bash", str(shim), "--wait", "--setenv=bad-name=value",
             sys.executable, "-c", "print('worker ran')"],
            env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout, "")

    @unittest.skipUnless(sys.platform.startswith("freebsd"), "requires native daemon and kqueue")
    def test_transient_runtime_limit_terminates_native_worker_and_child(self):
        shim = self.substituted("compat/systemd-run")
        runtime = self.work / "runtime"
        units = runtime / "omarchy-units"
        units.mkdir(parents=True)
        pidfile = units / "runtime-limit.service.pid"
        childfile = units / "actual-child.pid"
        env = dict(self.env, XDG_RUNTIME_DIR=str(runtime))
        watch = select.kqueue()
        self.addCleanup(watch.close)
        directory = os.open(units, os.O_RDONLY)
        self.addCleanup(os.close, directory)
        watch.control([select.kevent(directory, filter=select.KQ_FILTER_VNODE,
                       flags=select.KQ_EV_ADD | select.KQ_EV_CLEAR,
                       fflags=select.KQ_NOTE_WRITE)], 0, 0)

        def stop_owned_unit():
            if pidfile.exists():
                try:
                    os.kill(int(pidfile.read_text()), signal.SIGTERM)
                except ProcessLookupError:
                    pass

        self.addCleanup(stop_owned_unit)
        started = time.monotonic()
        result = subprocess.run(
            ["bash", str(shim), "--user", "--collect", "--quiet",
             "--property=Type=exec", "--property=RuntimeMaxSec=2s",
             "--unit=runtime-limit", sys.executable, "-c",
             "import os,pathlib,time; "
             f"p=pathlib.Path({str(childfile) + '.tmp'!r}); "
             "p.write_text(str(os.getpid())); "
             f"p.rename({str(childfile)!r}); "
             "time.sleep(20)"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        deadline = started + 4
        while not (pidfile.exists() and pidfile.stat().st_size and
                   childfile.exists() and childfile.stat().st_size):
            remaining = deadline - time.monotonic()
            self.assertGreater(remaining, 0, "native worker did not start")
            watch.control([], 1, remaining)
        supervisor = int(pidfile.read_text())
        child = int(childfile.read_text())
        exits = select.kqueue()
        self.addCleanup(exits.close)
        events = exits.control([select.kevent(supervisor, filter=select.KQ_FILTER_PROC,
                               flags=select.KQ_EV_ADD, fflags=select.KQ_NOTE_EXIT)], 1, 6)
        self.assertTrue(events, "runtime limit left the native worker running")
        self.assertGreaterEqual(time.monotonic() - started, 1.8)
        self.assertLess(time.monotonic() - started, 8)
        self.assertFalse(pidfile.exists(), "transient supervisor pidfile survived exit")
        self.assertNotEqual(subprocess.run(
            ["ps", "-p", str(child)], capture_output=True).returncode, 0,
            "timed-out worker left its child running")

    def test_firmware_flag_cannot_fall_through_to_normal_reboot(self):
        self.command("firmware", 'printf "firmware %s\\n" "$*" >>"$TEST_OUTPUT"; exit 23\n')
        self.command("shutdown", 'printf "ordinary reboot\\n" >>"$TEST_OUTPUT"\n')
        shim = self.substituted("compat/systemctl")
        shim.write_text(shim.read_text().replace(
            "/usr/local/bin/omarchy-firmware-setup", str(self.bin / "firmware")).replace(
            "exec shutdown -r now", f'exec "{self.bin / "shutdown"}" -r now'))
        for args, expected in ((["reboot", "--firmware-setup", "--no-wall"], 23),
                               (["--user", "reboot", "--firmware-setup"], 2),
                               (["poweroff", "--firmware-setup"], 2),
                               (["reboot", "--firmware-setup", "unit.service"], 2)):
            result = subprocess.run(["bash", str(shim)] + args, env=self.env,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, expected, result.stderr)
        self.assertEqual(Path(self.env["TEST_OUTPUT"]).read_text(), "firmware --reboot\n")

    def test_real_power_worker_checks_native_firmware_before_closing_apps(self):
        worker = self.tree / "bin/omarchy-system"
        shutil.copyfile(ROUTER.parent / "omarchy-system", worker)
        self.adapt()
        self.command("omarchy-firmware-setup", '''
printf 'firmware %s\\n' "$*" >>"$TEST_OUTPUT"
exit "${FIRMWARE_STATUS:-1}"
''')
        self.command("omarchy-i18n", 'printf "%s\\n" "$1"\n')
        for name in ("omarchy-session", "omarchy-state", "omarchy-hyprland-window-close-all",
                     "omarchy-notification-send", "omarchy-osd", "omarchy-shell", "systemctl"):
            self.command(name, f'printf "{name} %s\\n" "$*" >>"$TEST_OUTPUT"\n')
        output = Path(self.env["TEST_OUTPUT"])
        rejected = subprocess.run(["bash", str(worker), "firmware", "--execute"],
                                  env=self.env, capture_output=True, text=True)
        self.assertNotEqual(rejected.returncode, 0)
        calls = output.read_text()
        self.assertIn("firmware --supported", calls)
        self.assertNotIn("omarchy-hyprland-window-close-all", calls)
        self.assertNotIn("systemctl reboot", calls)
        output.unlink()
        accepted = subprocess.run(["bash", str(worker), "firmware", "--execute"],
                                  env=dict(self.env, FIRMWARE_STATUS="0"),
                                  capture_output=True, text=True)
        self.assertEqual(accepted.returncode, 0, accepted.stderr)
        calls = output.read_text()
        self.assertLess(calls.index("firmware --supported"),
                        calls.index("omarchy-hyprland-window-close-all"))
        self.assertIn("systemctl reboot --firmware-setup --no-wall", calls)

    @unittest.skipUnless(os.geteuid() == 0, "root-only native firmware helper control")
    def test_firmware_request_failure_and_rejected_reboot_preserve_prior_state(self):
        # These fixtures replace only the two native effectful commands. The
        # original helper owns capability validation, ordering and rollback.
        self.command("efibootmgr", '''
printf 'efi %s\\n' "$*" >>"$TEST_OUTPUT"
case "$*" in
  "") printf '%s\\n' "$EFI_STATE"; exit "${EFI_QUERY_EXIT:-0}" ;;
  -f) exit "${EFI_SET_EXIT:-0}" ;;
  -F) exit 0 ;;
  *) exit 99 ;;
esac
''')
        self.command("shutdown", 'printf "shutdown %s\\n" "$*" >>"$TEST_OUTPUT"; exit "${SHUTDOWN_EXIT:-0}"\n')
        helper = self.substituted("freebsd-bin/omarchy-firmware-setup")
        helper.write_text(helper.read_text().replace(
            "/usr/sbin/efibootmgr", str(self.bin / "efibootmgr")).replace(
            "/sbin/shutdown", str(self.bin / "shutdown")))
        output = Path(self.env["TEST_OUTPUT"])
        cases = (
            ({"EFI_STATE": "BootCurrent: 0000"}, 1, ["efi "]),
            ({"EFI_QUERY_EXIT": "7"}, 1, ["efi "]),
            ({"EFI_SET_EXIT": "9"}, 1, ["efi ", "efi -f"]),
            ({"SHUTDOWN_EXIT": "42"}, 42,
             ["efi ", "efi -f", "shutdown -r now", "efi -F"]),
            ({"EFI_STATE": "Boot to FW : true", "SHUTDOWN_EXIT": "42"}, 42,
             ["efi ", "efi -f", "shutdown -r now"]),
            ({}, 0, ["efi ", "efi -f", "shutdown -r now"]),
        )
        for changes, expected, calls in cases:
            with self.subTest(changes=changes):
                output.unlink(missing_ok=True)
                env = dict(self.env, EFI_STATE="Boot to FW : false") | changes
                result = subprocess.run(["bash", "-p", str(helper), "--reboot"],
                                        env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, expected, result.stderr)
                self.assertEqual(output.read_text().splitlines(), calls)

    def test_real_router_help_dispatch_metadata_and_exit_status(self):
        self.assertTrue(ROUTER.is_file(), "Set OMARCHY_TEST_ROUTER to the upstream router")
        shutil.copyfile(ROUTER, self.tree / "bin/omarchy")
        probe = self.tree / "bin/omarchy-probe"
        probe.write_text(f'#!{shutil.which("bash")}\n' + '''
# omarchy:summary=Inspect argument forwarding
# omarchy:args=[values...]
# omarchy:examples=omarchy probe example
# omarchy:aliases=omarchy inspect
printf '%s\\n' "$@"
exit 23
''')
        probe.chmod(0o755)
        for name in ("vm", "dev-setup"):
            native = self.tree / ("bin/daemonarchy-" + name)
            native.write_text(f'#!{shutil.which("bash")}\n' + '''
# omarchy:summary=Native FreeBSD helper
# omarchy:args=[values...]
printf '%s\\n' "$@"
exit 17
''')
            native.chmod(0o755)
        self.adapt()
        command = ["bash", str(self.tree / "bin/daemonarchy")]
        help_result = subprocess.run(command + ["--help"], capture_output=True, text=True)
        self.assertEqual(help_result.returncode, 0, help_result.stderr)
        self.assertIn("Daemonarchy command center", help_result.stdout)
        self.assertNotIn("omarchy ", help_result.stdout)
        for route in ("probe", "inspect"):
            result = subprocess.run(command + [route, "a b", "$(literal)", "--private"],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 23, result.stderr)
            self.assertEqual(result.stdout.splitlines(), ["a b", "$(literal)", "--private"])
        result = subprocess.run(command + ["probe", "--help"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("daemonarchy probe example", result.stdout)
        self.assertNotIn("omarchy ", result.stdout)
        result = subprocess.run(command + ["commands", "--json"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("daemonarchy probe", json.dumps(json.loads(result.stdout)))
        self.assertIn("daemonarchy vm", result.stdout)
        for route in (("vm",), ("dev", "setup")):
            result = subprocess.run(command + list(route) + ["native argument"], capture_output=True, text=True)
            self.assertEqual(result.returncode, 17, result.stderr)
            self.assertEqual(result.stdout, "native argument\n")
            result = subprocess.run(command + list(route) + ["--help"], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("daemonarchy " + " ".join(route), result.stdout)
        result = subprocess.run(command + ["dev", "--help"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("daemonarchy dev setup", result.stdout)

    def test_no_message_or_title_carries_another_projects_name(self):
        script = self.tree / "bin/omarchy-probe"
        script.write_text('#!/bin/sh\n# omarchy:summary=Update Omarchy\n'
                          'echo "FreeBSD kernel updated" "\\e[32mOmarchy dev"\n'
                          'pkg info -e FreeBSD-runtime; [ "$(uname -s)" = FreeBSD ]\n')
        session = self.tree / "default/wayland-sessions/omarchy.desktop"
        session.parent.mkdir(parents=True)
        session.write_text('Name=Omarchy (Hyprland uwsm)\nExec=/usr/share/omarchy/x\n"author": "Omarchy"\n')
        skill = self.tree / "default/agents/skills/omarchy/SKILL.md"
        skill.parent.mkdir(parents=True)
        skill.write_text("Omarchy is a Linux distribution\n")
        self.adapt()
        text = script.read_text()
        for kept in ("# omarchy:summary=Update Daemonarchy", "pkg info -e FreeBSD-runtime", '= FreeBSD ]',
                     '"Daemonarchy kernel updated"', "[32mDaemonarchy dev"):
            self.assertIn(kept, text)
        self.assertIn("Name=Daemonarchy (Hyprland uwsm)", session.read_text())
        self.assertIn('"author": "Omarchy"', session.read_text())
        self.assertFalse(skill.exists())

    def test_linux_docker_entries_removed_and_browser_ids_adapted(self):
        (self.tree / "applications/Docker.desktop").write_text("[Desktop Entry]\nName=Docker\n")
        menu = self.tree / "default/omarchy/omarchy-menu.jsonc"
        menu.write_text('''{
"install.development.docker-dbs": {"action":"docker"},
"setup.security.sudoless-docker": {"action":"docker"},
"remove.security.sudoless-docker": {"action":"docker"},
"system.reboot": {"action":"systemctl reboot"}
}
''')
        mime = self.tree / "default/applications/mimeapps.list"
        mime.write_text("[Default Applications]\nx-scheme-handler/https=chromium.desktop\n")
        self.adapt()
        self.assertFalse((self.tree / "applications/Docker.desktop").exists())
        self.assertNotIn("docker", menu.read_text())
        self.assertIn("system.reboot", menu.read_text())
        self.assertIn("chromium-browser.desktop", mime.read_text())

    def test_real_upstream_menu_has_native_package_paths(self):
        source = Path(os.environ["OMARCHY_TEST_MENU"])
        menu = self.tree / "default/omarchy/omarchy-menu.jsonc"
        shutil.copyfile(source, menu)
        shutil.copyfile(ROUTER, self.tree / "bin/omarchy")
        # Unknown future upstream apps are excluded until reviewed.
        (self.tree / "applications/NewLinuxApp.desktop").write_text("[Desktop Entry]\n")
        unsafe = self.tree / "bin/omarchy-windows-vm"
        unsafe.write_text("#!/bin/sh\necho should-not-run\n")
        unsafe.chmod(0o755)
        linux_probes = ("omarchy-network-band", "omarchy-network-speedtest", "omarchy-disk-speedtest",
                        "omarchy-network-password", "omarchy-dev-install-ydoo", "omarchy-dev-pkg-test",
                        "omarchy-pkg-aur-add", "omarchy-update-aur-pkgs", "omarchy-plymouth-set",
                        "omarchy-hibernation-setup", "omarchy-reinstall-configs", "omarchy-upgrade-to-quattro",
                        "omarchy-refresh-limine", "omarchy-refresh-pacman", "omarchy-install-hermes-cli",
                        "omarchy-launch-openclaw", "omarchy-openclaw-onboard", "omarchy-voxtype-install",
                        "omarchy-install-service-sunshine", "omarchy-remove-service-1password",
                        "omarchy-install-gaming-gpu-lib32", "omarchy-agent",
                        "omarchy-kernel", "omarchy-boot-direct", "omarchy-sudo-passwordless")
        for name in linux_probes:
            path = self.tree / "bin" / name
            path.write_text("#!/bin/sh\n# omarchy:summary=Unsupported Linux action\necho should-not-run\n")
            path.chmod(0o755)
        hooks = self.tree / "install/user/first-run"
        hooks.mkdir(parents=True)
        for name in ("setup-agent.hook", "install-voxtype.hook", "setup-fingerprint.hook"):
            (hooks / name).write_text("#!/bin/sh\necho should-not-run\n")
        shared = self.tree / "bin/omarchy-launch-floating-terminal-with-presentation"
        shared.write_text("#!/bin/sh\necho native-terminal\n")
        bindings = self.tree / "default/hypr/bindings"
        bindings.mkdir(parents=True)
        (bindings / "applications.lua").write_text(
            Path(os.environ.get("OMARCHY_TEST_BINDINGS", str(Path(os.environ["OMARCHY_TEST_MENU"]).parent / "upstream/default/hypr/bindings/applications.lua"))).read_text())
        self.adapt()
        self.assertNotIn('"Docker"', (bindings / "applications.lua").read_text())
        self.assertNotIn('omarchy = "spotify"', (bindings / "applications.lua").read_text())
        self.assertIn('"Browser"', (bindings / "applications.lua").read_text())
        result = subprocess.run([str(unsafe), "install"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn("not supported on Daemonarchy", result.stderr)
        self.assertNotIn("should-not-run", result.stdout)
        for name in linux_probes:
            result = subprocess.run([str(self.tree / "bin" / name)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn("not supported on Daemonarchy", result.stderr)
            self.assertNotIn("should-not-run", result.stdout)
        self.assertIn("native-terminal", shared.read_text())
        routes = subprocess.run(["bash", str(self.tree / "bin/daemonarchy"), "commands", "--json"],
                                capture_output=True, text=True)
        self.assertEqual(routes.returncode, 0, routes.stderr)
        visible = {row['binary'] for row in json.loads(routes.stdout)['commands']}
        self.assertFalse(visible.intersection(linux_probes), visible.intersection(linux_probes))
        for hook in hooks.iterdir():
            result = subprocess.run(["sh", str(hook)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, "")
        entries = {}
        for line in menu.read_text().splitlines():
            if line.strip().startswith('"'):
                entries.update(json.loads("{" + line.strip().rstrip(",") + "}"))
        for key, value in entries.items():
            action = value.get("action", "")
            self.assertNotIn("omarchy-install-browser", action)
            self.assertNotIn("omarchy-install-dev-env", action)
            self.assertNotIn("omarchy-pkg-aur", action)
            self.assertFalse(key.startswith("update.channel"))
            self.assertFalse(key.startswith("setup.default.agent"))
            self.assertNotIn("plymouth", action)
            self.assertNotIn("cryptsetup", action)
            self.assertNotEqual(value.get("provider"), "kernels")
        self.assertEqual(entries["install.package"]["action"], "uwsm-app -- octopkg")
        self.assertEqual(entries["remove.package"]["action"], "uwsm-app -- octopkg")
        self.assertEqual(entries["learn.arch"]["label"], "Daemonarchy Handbook")
        for key in ("system.snapshots", "setup.network.hostname", "setup.default.dictation",
                    "trigger.toggle.crash-capture-on", "setup.region.edition.cn"):
            self.assertNotIn(key, entries)
        self.assertNotIn("drive-password", entries.get("update.password", {}).get("action", ""))
        self.assertEqual(entries["learn.omarchy"]["action"], "daemonarchy-help")
        self.assertFalse((self.tree / "applications/NewLinuxApp.desktop").exists())
        self.assertEqual(entries["setup.default.editor.helix"]["action"], "omarchy-default-editor hx")
        self.assertIn("zedit", entries["setup.default.editor.zed"]["when"])
        self.assertIn("system.reboot", entries)
        self.assertIn("trigger.capture.screenshot", entries)
        self.assertNotIn("trigger.tests.network-speedtest", entries)
        self.assertNotIn("trigger.tests.disk-speedtest", entries)

    @unittest.skipUnless(shutil.which("node"), "Node needed to exercise upstream menu translations")
    def test_translation_catalog_cannot_restore_linux_menu_labels(self):
        upstream = Path(os.environ["OMARCHY_TEST_MENU"]).parents[2]
        shutil.copyfile(upstream / "default/omarchy/omarchy-menu.jsonc",
                        self.tree / "default/omarchy/omarchy-menu.jsonc")
        for language in ("en", "de"):
            destination = self.tree / "default/i18n" / language
            destination.mkdir(parents=True)
            shutil.copyfile(upstream / "default/i18n" / language / "menu.json",
                            destination / "menu.json")
        self.adapt()
        self.adapt()
        self.assertEqual((self.tree / "default/omarchy/omarchy-menu.jsonc").read_text().count('"learn.arch":'), 1)
        # Exercise upstream's real translation function, which runs after the
        # FreeBSD menu rewrite, rather than just inspecting the rewritten JSON.
        result = subprocess.run(["node", "-e", '''
const fs = require('fs'), vm = require('vm');
const model = vm.runInNewContext(fs.readFileSync(process.argv[1], 'utf8') +
  '\\n({parseMenuJsonc, applyTranslations})');
const rows = model.parseMenuJsonc(fs.readFileSync(process.argv[2], 'utf8'));
const catalog = JSON.parse(fs.readFileSync(process.argv[3], 'utf8'));
console.log(JSON.stringify(Object.fromEntries(model.applyTranslations(rows, catalog).map(row => [row.id, row.label]))));
''', str(upstream / "shell/plugins/menu/MenuModel.js"),
                str(self.tree / "default/omarchy/omarchy-menu.jsonc"),
                str(self.tree / "default/i18n/en/menu.json")], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        labels = json.loads(result.stdout)
        self.assertEqual(labels["learn.arch"], "Daemonarchy Handbook")
        self.assertEqual(labels["learn.omarchy"], "Daemonarchy Guide")
        self.assertEqual(labels["update.omarchy"], "Daemonarchy")
        german = json.loads((self.tree / "default/i18n/de/menu.json").read_text())
        self.assertNotIn("label", german.get("learn.arch", {}))

    @unittest.skipUnless(shutil.which("node"), "Node needed to exercise the QML settings functions")
    def test_bar_excludes_unqualified_indicators_from_defaults_and_existing_settings(self):
        source = Path(os.environ["OMARCHY_TEST_MENU"]).parents[2] / "shell/plugins/bar/widgets"
        widgets = self.tree / "shell/plugins/bar/widgets"
        widgets.mkdir(parents=True)
        for name in ("Indicators.qml", "Indicators.manifest.json"):
            shutil.copyfile(source / name, widgets / name)
        self.adapt()
        text = (widgets / "Indicators.qml").read_text()
        defaults = re.search(r'defaultIndicatorEntries:\s*(\[[^\n]+\])', text).group(1)
        functions = "\n".join(re.search(r'^  function ' + name + r'\(.*?^  }', text,
                                      re.MULTILINE | re.DOTALL).group(0)
                              for name in ("entryId", "indicatorEntriesFromSettings"))
        program = "const assert = require('node:assert/strict');\n"
        program += "const Util = { isPlainObject: x => x !== null && typeof x === 'object' && !Array.isArray(x) };\n"
        program += "const defaultIndicatorEntries = " + defaults + ";\n" + functions
        program += """
assert.deepEqual(indicatorEntriesFromSettings({}), ['Reminder', 'NightLight', 'Dnd', 'StayAwake']);
const old = {items: ['Dictation', 'Reminder', {id:'ScreenRecording'}, 'PasswordlessSudo', {id:'RemoteSession'}, {id:'NightLight', detail:7}, 'UserPlugin']};
assert.deepEqual(indicatorEntriesFromSettings(old), ['Reminder', {id:'NightLight', detail:7}, 'UserPlugin']);
assert.equal(old.items.length, 7);
assert.deepEqual(indicatorEntriesFromSettings({items:['PasswordlessLogin', {id:'PasswordlessLogin'}, 'Reminder']}), ['Reminder']);
assert.deepEqual(indicatorEntriesFromSettings({indicators:['Dictation','ScreenRecording']}), []);
"""
        subprocess.run(["node", "-e", program], check=True, capture_output=True, text=True)
        manifest = json.loads((widgets / "Indicators.manifest.json").read_text())
        options = next(row["options"] for row in manifest["barWidget"]["schema"] if row["key"] == "items")
        self.assertEqual({row["value"] for row in options}, {"Reminder", "NightLight", "Dnd", "StayAwake"})

    def browser(self, desktop, *args):
        self.command("xdg-settings", 'printf "%s" "$TEST_DESKTOP"\n')
        self.command("xdg-mime", "exit 1\n")
        applications = self.work / "data/applications"
        applications.mkdir(parents=True, exist_ok=True)
        capture = self.work / "capture.py"
        capture.write_text('import json,os,sys\nopen(os.environ["TEST_OUTPUT"],"w").write(json.dumps(sys.argv[1:]))\n')
        for name in ("chromium-browser.desktop", "firefox.desktop"):
            (applications / name).write_text(
                f'[Desktop Entry]\nType=Application\nName=Test browser\n'
                f'Exec="{sys.executable}" "{capture}" "--configured=a b" %U\n')
        self.env["XDG_DATA_HOME"] = str(applications.parent)
        self.env["TEST_DESKTOP"] = desktop
        Path(self.env["TEST_OUTPUT"]).unlink(missing_ok=True)
        result = subprocess.run([sys.executable, str(ROOT / "freebsd-bin/omarchy-launch-browser"), *args],
                                env=self.env, capture_output=True, text=True)
        if result.returncode == 0:
            deadline = time.monotonic() + 5
            while not Path(self.env["TEST_OUTPUT"]).exists() and time.monotonic() < deadline:
                time.sleep(0.02)
            self.assertTrue(Path(self.env["TEST_OUTPUT"]).exists(), "GIO did not execute the browser")
        return result

    @unittest.skipUnless(sys.platform.startswith("freebsd"), "Native GIO launch test on FreeBSD")
    def test_browser_fallback_and_argument_boundaries(self):
        result = self.browser("", "https://example.test/a?x=a b", "--private")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(Path(self.env["TEST_OUTPUT"]).read_text()),
                         ["--configured=a b", "https://example.test/a?x=a b", "--incognito"])
        result = self.browser("firefox.desktop", "--private")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(Path(self.env["TEST_OUTPUT"]).read_text()),
                         ["--configured=a b", "--private-window"])

    @unittest.skipUnless(sys.platform.startswith("freebsd"), "Native GIO launch test on FreeBSD")
    def test_webapp_uses_chromium_and_preserves_url(self):
        url = 'https://example.test/a%20b?x="quoted"&y=$(literal)&z=`literal`'
        result = self.browser("firefox.desktop", "--webapp", url)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(Path(self.env["TEST_OUTPUT"]).read_text()),
                         ["--configured=a b", "--app=" + url])
        self.assertNotEqual(self.browser("", "--webapp", "file:///tmp/a").returncode, 0)

    @unittest.skipUnless(sys.platform.startswith("freebsd"), "Native GIO launch test on FreeBSD")
    def test_browser_rejects_invalid_desktop_id(self):
        for desktop in ("/tmp/browser.desktop", "--help.desktop", "bad\nvalue.desktop"):
            self.assertNotEqual(self.browser(desktop).returncode, 0)
        self.assertFalse(Path(self.env["TEST_OUTPUT"]).exists())

    # The provisioning step as shipped (upstream mise-work.sh after the port's
    # Node.js patch), reduced to its mise operations.
    MISE_WORK = """# Setup default work directory (and tries)
mkdir -p "$HOME/Work"
mkdir -p "$HOME/Work/tries"

cat >"$HOME/Work/.mise.toml" <<'TOML'
[env]
_.path = "{{ cwd }}/bin"
TOML

mise trust ~/Work/.mise.toml

case ${OMARCHY_SETUP_CONTEXT:-runtime} in
  iso-chroot) NODE_PACKAGE_DIR=/opt/packages ;;
  *) NODE_PACKAGE_DIR="" ;;
esac
if [[ -n $NODE_PACKAGE_DIR ]]; then
  mise use -g node@latest
elif ! command -v node >/dev/null; then
  echo "Warning: Node.js is not installed" >&2
fi
"""

    def mise_tree(self):
        user = self.tree / "install/user"
        user.mkdir(parents=True)
        (user / "mise-work.sh").write_text(self.MISE_WORK)
        (user / "mise.sh").write_text("mise settings set upgrade.auto_prune false\n"
                                      "omarchy-mise-install claude\n")
        self.adapt()
        return user

    def provision_step(self, name, path_dirs):
        """Run a step the way omarchy-provision-user's run_logged does."""
        home = self.work / "home"
        home.mkdir(exist_ok=True)
        env = {**self.env, "HOME": str(home), "PATH": ":".join(map(str, path_dirs))}
        return home, subprocess.run(
            [shutil.which("bash"), "-eE", "-c", 'source "$1"', "bash",
             str(self.tree / "install/user" / name)],
            env=env, capture_output=True, text=True)

    def system_path(self):
        """Only the base tools the step uses, so a host mise is never found."""
        tools = self.work / "system"
        if not tools.is_dir():
            tools.mkdir()
            for name in ("mkdir", "cat"):
                (tools / name).symlink_to(shutil.which(name))
        return tools

    def test_provisioning_skips_mise_steps_when_mise_is_absent(self):
        user = self.mise_tree()
        home, result = self.provision_step("mise-work.sh", [self.system_path()])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("omarchy-freebsd: mise is not installed; skipped mise-work.sh", result.stderr)
        self.assertTrue((home / "Work/tries").is_dir())
        self.assertFalse((home / "Work/.mise.toml").exists())
        # The FreeBSD mise.sh installs reviewed package wrappers and never runs mise.
        self.assertNotRegex((user / "mise.sh").read_text(), r"(?m)^\s*mise\s")
        # Adapting an already adapted tree adds the guard only once.
        self.adapt()
        self.assertEqual((user / "mise-work.sh").read_text().count("# omarchy-freebsd: optional mise"), 1)

    def test_provisioning_runs_mise_steps_when_mise_is_installed(self):
        self.mise_tree()
        self.command("mise", 'printf "%s\\n" "$*" >>"$HOME/mise.log"\n')
        home, result = self.provision_step("mise-work.sh", [self.bin, self.system_path()])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("skipped mise-work.sh", result.stderr)
        self.assertTrue((home / "Work/.mise.toml").is_file())
        self.assertEqual((home / "mise.log").read_text().splitlines(),
                         [f"trust {home}/Work/.mise.toml"])

    def test_provisioning_still_fails_when_installed_mise_fails(self):
        self.mise_tree()
        self.command("mise", "exit 3\n")
        _, result = self.provision_step("mise-work.sh", [self.bin, self.system_path()])
        self.assertEqual(result.returncode, 3, result.stderr)

    def test_seed_existing_home_keeps_choices_and_completes(self):
        home = self.work / "home"
        (home / ".config").mkdir(parents=True)
        home.chmod(0o700)
        (home / ".config/choice").write_text("custom")
        skel = self.tree / "skel"
        (skel / ".config").mkdir(parents=True)
        (skel / ".config/choice").write_text("upstream")
        (skel / ".config/added").write_text("new")
        extra = self.tree / "skel.d/daemonarchy/.config"
        extra.mkdir(parents=True)
        (extra / "added").write_text("native")
        result = subprocess.run(["bash", str(self.substituted("seed-user"))],
                                env={**self.env, "HOME": str(home)}, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual((home / ".config/choice").read_text(), "custom")
        self.assertEqual((home / ".config/added").read_text(), "native")
        self.assertEqual(home.stat().st_mode & 0o777, 0o700)
        self.assertTrue((home / ".local/state/omarchy/freebsd-seeded").is_file())

    def test_already_seeded_home_migration_preserves_custom_settings(self):
        home = self.work / "home"
        apps = home / ".local/share/applications"
        apps.mkdir(parents=True)
        marker = home / ".local/state/omarchy/freebsd-seeded"
        marker.parent.mkdir(parents=True)
        marker.touch()
        source = self.tree / "default/applications/mimeapps.list"
        source.write_text("[Default Applications]\nx-scheme-handler/https=chromium-browser.desktop\n")
        docker = apps / "Docker.desktop"
        docker.write_text("[Desktop Entry]\nExec=xdg-terminal-exec --app-id=TUI.tile -e omarchy-launch-docker-tui\n")
        seed = self.substituted("seed-user")
        env = dict(self.env, HOME=str(home))
        subprocess.run(["bash", str(seed)], env=env, check=True)
        self.assertFalse(docker.exists())
        mime = home / ".config/mimeapps.list"
        self.assertEqual(mime.read_text(), source.read_text())
        mime.write_text("custom browser\n")
        docker.write_text("[Desktop Entry]\nExec=docker --host ssh://remote ps\n")
        subprocess.run(["bash", str(seed)], env=env, check=True)
        self.assertEqual(mime.read_text(), "custom browser\n")
        self.assertTrue(docker.exists())


if __name__ == "__main__":
    unittest.main()
