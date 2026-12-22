#!/usr/bin/env python3
"""The installer screens' hooks into the Extensions menu: the preempt file, the g and x keys, the tmux keys, the welcome entry.

The menu itself, the feed, bundles and verification are C++ (//system/extensions, with its own cc_tests); this file keeps the
checks that belong to the Python installer screen, tmux configuration and configurator scripts."""

import importlib.machinery
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LIBEXEC = ROOT / "overlay/usr/local/libexec/daemonarchy-installer"
GAMES = ROOT / "extensions/games"


class InstallScreenAndHooks(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        loader = importlib.machinery.SourceFileLoader("progress_dashboard_ext", str(LIBEXEC / "progress-dashboard.py"))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        self.ui = importlib.util.module_from_spec(spec)
        loader.exec_module(self.ui)
        self.preempt = Path(self.tmp.name) / "preempt"

    def tearDown(self):
        self.tmp.cleanup()

    def app(self, tmux=False, **env):
        class Monitor:
            result = None

        class Args:
            style = "bars"
        values = {"TERM": "xterm-256color", "DAEMONARCHY_SOUND": "off", "DAEMONARCHY_GAMES_PREEMPT": str(self.preempt)}
        if tmux:
            values.update(TMUX="/tmp/x,1,0", TMUX_PANE="%1")
        values.update(env)
        app = self.ui.App(Monitor(), Args(), values, False, False, False)
        app.remote_status = lambda: {"pending": app.pairing}
        app.pairing = False
        return app

    def test_the_preempt_file_follows_the_installation_and_pairing(self):
        app = self.app()
        app.games_control({"result": None})
        self.assertFalse(self.preempt.exists())
        app.pairing, app.games_checked = True, 0.0
        app.games_control({"result": None})
        self.assertEqual(self.preempt.read_text().strip(), "pairing")
        app.pairing, app.games_checked = False, 0.0
        app.games_control({"result": None})
        self.assertFalse(self.preempt.exists())
        app.games_checked = 0.0
        app.games_control({"result": 0})
        self.assertEqual(self.preempt.read_text().strip(), "finished")
        app.games_checked = 0.0
        app.games_control({"result": 1})
        self.assertEqual(self.preempt.read_text().strip(), "finished")

    def test_a_lingering_menu_window_is_closed_after_the_request(self):
        calls = []
        app = self.app(tmux=True)
        original = self.ui.subprocess.run
        self.ui.subprocess.run = lambda argv, **kw: calls.append(argv) or None
        try:
            app.games_control({"result": 0})
            self.assertEqual(calls, [])
            app.games_checked, app.games_asked = 0.0, app.games_asked - 5
            app.games_control({"result": 0})
            self.assertEqual(calls, [["tmux", "kill-window", "-t", "=extensions"], ["tmux", "kill-window", "-t", "=games"]])
            app.games_checked = 0.0
            app.games_control({"result": 0})
            self.assertEqual(len(calls), 2)
        finally:
            self.ui.subprocess.run = original

    def test_g_and_x_open_the_extensions_menu_only_when_it_is_safe_and_possible(self):
        calls = []
        original = self.ui.subprocess.run
        self.ui.subprocess.run = lambda argv, **kw: calls.append(argv) or None
        try:
            plain = self.app()
            plain.key("g")
            self.assertIn("need the tmux windows", plain.message)
            off = self.app(tmux=True, DAEMONARCHY_GAMES="off")
            off.key("x")
            self.assertIn("turned off", off.message)
            done = self.app(tmux=True)
            done.monitor.result = 0
            done.key("g")
            self.assertIn("has finished", done.message)
            busy = self.app(tmux=True)
            self.preempt.write_text("pairing\n")
            busy.key("x")
            self.assertIn("needs your attention", busy.message)
            self.assertEqual(calls, [])
            self.preempt.unlink()
            ok = self.app(tmux=True)
            ok.key("g")
            ok.key("x")
            self.assertEqual(calls[0][:4], ["tmux", "new-window", "-n", "extensions"])
            self.assertTrue(calls[0][4].endswith("daemonarchy-extensions menu games"))
            self.assertTrue(calls[1][4].endswith("daemonarchy-extensions menu"))
        finally:
            self.ui.subprocess.run = original

    def test_tmux_keys_and_hint_mention_extensions(self):
        conf = (ROOT / "overlay/usr/local/share/daemonarchy-installer/install-tmux.conf").read_text()
        self.assertRegex(conf, r'(?m)^bind -N "[^"]*" g new-window -n extensions ".*daemonarchy-extensions menu games"$')
        self.assertRegex(conf, r'(?m)^bind -N "[^"]*" e new-window -n extensions ".*daemonarchy-extensions menu"$')
        hint = self.app(tmux=True).keys_hint()
        self.assertIn("C-b e extensions", hint)
        self.assertIn("C-b g games", hint)

    def test_the_welcome_options_screen_has_an_extensions_entry(self):
        text = (LIBEXEC / "configurator").read_text()
        self.assertEqual(text.count("'Extensions (games and tools, downloaded when chosen)'"), 2)
        self.assertIn("'Extensions'*) extensions_step ;;", text)
        self.assertIn('"$(dirname "$0")/daemonarchy-extensions" menu || true', text)
        self.assertEqual(subprocess.run(["bash", "-n", str(LIBEXEC / "configurator")]).returncode, 0)

    def test_nothing_extension_shaped_is_baked_into_the_iso(self):
        overlay = ROOT / "overlay"
        self.assertEqual([str(p) for p in overlay.rglob("game.py")], [])
        self.assertEqual([str(p) for p in overlay.rglob("daemonarchy-games")], [])
        self.assertEqual([str(p) for p in overlay.rglob("*.tar.xz")], [])
        self.assertEqual(json.loads((overlay / "usr/local/share/daemonarchy-installer/extensions.json").read_text())["repository"],
                         "jordanhubbard/daemonarchy")
        self.assertTrue((GAMES / "index.json").is_file(), "the game sources live outside the overlay")


if __name__ == "__main__":
    unittest.main()
