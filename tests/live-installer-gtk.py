#!/usr/bin/env python3
"""Exercise real GTK controls without privileged requests or a native boot."""
import importlib.machinery
import importlib.util
from pathlib import Path
import unittest

try:
    import gi
    gi.require_version('Gtk', '3.0')
    from gi.repository import GLib, Gtk
    HAS_GTK = Gtk.init_check()[0]
except (ImportError, ValueError):
    HAS_GTK = False

ROOT = Path(__file__).resolve().parents[1]
loader = importlib.machinery.SourceFileLoader(
    'live_installer', str(ROOT/'overlay/usr/local/libexec/daemonarchy-installer/live-installer'))
spec = importlib.util.spec_from_loader(loader.name, loader)
gui = importlib.util.module_from_spec(spec)
loader.exec_module(gui)


@unittest.skipUnless(HAS_GTK, 'GTK 3 and a display are required (use xvfb-run)')
class LiveDesktopChoice(unittest.TestCase):
    def test_refresh_and_return_to_live_never_start_installation(self):
        calls, errors = [], []
        disks = []

        class Backend:
            def call(self, command, *args, **kwargs):
                calls.append(command)
                if command == 'facts':
                    return dict(ok=True, disks=list(disks), keyboards=[dict(code='us', label='US')],
                                timezones=['UTC'], checkouts={}, minimum_disk_mib=20480)
                if command == 'partitions':
                    return dict(table='test table', partitions=[], free=[], efi=[],
                                minimum_mib=20480, gpt=True, snapshot='a'*64)
                raise AssertionError('Unexpected backend operation: ' + command)

        def descendants(widget):
            yield widget
            if isinstance(widget, Gtk.Container):
                for child in widget.get_children():
                    yield from descendants(child)

        def check():
            window = next(w for w in Gtk.Window.list_toplevels() if w.get_title() == 'Install Daemonarchy')
            try:
                widgets = list(descendants(window))
                buttons = {w.get_label(): w for w in widgets if isinstance(w, Gtk.Button)}
                stack = next(w for w in widgets if isinstance(w, Gtk.Stack))
                self.assertEqual(calls, ['facts'])
                self.assertEqual(stack.get_visible_child_name(), 'welcome')
                stack.set_visible_child_name('disk')
                forward = buttons['Start installation']
                buttons['Refresh disks'].clicked()
                self.assertFalse(forward.get_sensitive())
                self.assertTrue(any(isinstance(w, Gtk.Label) and 'No eligible installation disks' in w.get_text()
                                    for w in widgets))
                disks.append(dict(name='mmcsd0', size='63 GB', description='SD card'))
                buttons['Refresh disks'].clicked()
                disk = next(w for w in descendants(stack.get_child_by_name('disk'))
                            if isinstance(w, Gtk.ComboBoxText))
                self.assertEqual(disk.get_active_id(), 'mmcsd0')
                self.assertTrue(forward.get_sensitive())
                disks.clear()
                buttons['Refresh disks'].clicked()
                self.assertIsNone(disk.get_active_id())
                self.assertFalse(forward.get_sensitive())
                buttons['Try the live desktop'].clicked()
            except BaseException as error:
                errors.append(error)
                window.destroy()
            return False

        def expired():
            errors.append(AssertionError('GTK control test exceeded its bound'))
            for window in Gtk.Window.list_toplevels():
                window.destroy()
            return False

        old_backend, old_sound = gui.Backend, gui.sound
        gui.Backend, gui.sound = Backend, None
        timer = GLib.timeout_add_seconds(10, expired)
        GLib.idle_add(check)
        try:
            gui.run_gui()
        finally:
            GLib.source_remove(timer)
            gui.Backend, gui.sound = old_backend, old_sound
        if errors:
            raise errors[0]
        self.assertNotIn('install', calls)
        self.assertNotIn('write-conf', calls)


if __name__ == '__main__':
    unittest.main()
