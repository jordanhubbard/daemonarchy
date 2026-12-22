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
    """The install screen is native C++ now (system/installer-ui); its extension hooks are checked by reading the
    tmux configuration and the configurator here."""

    def test_tmux_keys_and_hint_mention_extensions(self):
        conf = (ROOT / "overlay/usr/local/share/daemonarchy-installer/install-tmux.conf").read_text()
        self.assertRegex(conf, r'(?m)^bind -N "[^"]*" g new-window -n extensions ".*daemonarchy-extensions menu games"$')
        self.assertRegex(conf, r'(?m)^bind -N "[^"]*" e new-window -n extensions ".*daemonarchy-extensions menu"$')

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
