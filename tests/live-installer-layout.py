#!/usr/bin/env python3
"""Exercise the real GTK layout on an existing display, without backend writes.

Run with GDK_BACKEND=x11 xvfb-run -a /usr/bin/python3 on a host with GTK 3,
PyGObject and Xvfb. Native Wayland tiling needs its own compositor check. This tests widget geometry, not compositor or install
acceptance. --installer selects an unchanged baseline for negative controls.
"""
import argparse
import importlib.machinery
import importlib.util
import os
from pathlib import Path
import sys
import tempfile

import gi

gi.require_version('Gtk', '3.0')
gi.require_version('Gdk', '3.0')
from gi.repository import Gdk, GLib, Gtk

parser = argparse.ArgumentParser()
parser.add_argument('--installer', type=Path, default=Path(__file__).resolve().parents[1] /
                    'overlay/usr/local/libexec/daemonarchy-installer/live-installer')
options = parser.parse_args()
display = Gdk.Display.get_default()
if display is None or display.__gtype__.name != 'GdkX11Display':
    sys.exit('Run under an isolated X11 display: GDK_BACKEND=x11 xvfb-run -a python3 tests/live-installer-layout.py')
loader = importlib.machinery.SourceFileLoader('installer_layout', str(options.installer))
spec = importlib.util.spec_from_loader(loader.name, loader)
installer = importlib.util.module_from_spec(spec)
loader.exec_module(installer)


def descendants(widget):
    yield widget
    if isinstance(widget, Gtk.Container):
        for child in widget.get_children():
            yield from descendants(child)


def assert_inside(window, widget):
    x, y = widget.translate_coordinates(window, 0, 0)
    width, height = window.get_allocated_width(), window.get_allocated_height()
    assert 0 <= x <= x + widget.get_allocated_width() <= width, (widget, x, width)
    assert 0 <= y <= y + widget.get_allocated_height() <= height, (widget, y, height)


def navigation(window, stack):
    for width, height in ((624, 420), (480, 300), (900, 640)):
        window.resize(width, height)
        yield
        assert tuple(window.get_size()) == (width, height), window.get_size()
        for name in installer.PAGES:
            stack.set_visible_child_name(name)
            forward = next(w for w in descendants(window)
                           if isinstance(w, Gtk.Button) and w.get_label() in ('Next', 'Start installation', 'Install Daemonarchy'))
            forward.set_label('Install Daemonarchy' if name == 'review' else 'Next')
            yield
            for widget in descendants(window):
                if isinstance(widget, Gtk.Button) and widget.get_label() in (
                        'Open terminal', 'Try the live desktop', 'Back', 'Next', 'Start installation', 'Install Daemonarchy', 'Mute'):
                    assert_inside(window, widget)
                if isinstance(widget, Gtk.Scale):
                    assert_inside(window, widget)


def oversized(window, stack):
    window.resize(480, 300)
    stack.set_visible_child_name('review')
    page = stack.get_visible_child()
    fixture = Gtk.Label(label=('Partition details ' * 100 + '\n') * 40)
    page.pack_start(fixture, False, False, 0)
    fixture.show()
    try:
        yield
        assert tuple(window.get_size()) == (480, 300), window.get_size()
        scroller = next((w for w in descendants(window)
                         if isinstance(w, Gtk.ScrolledWindow) and stack.is_ancestor(w)), None)
        assert scroller is not None, 'Every page needs a scrollable viewport'
        for adjustment in (scroller.get_hadjustment(), scroller.get_vadjustment()):
            assert adjustment.get_upper() > adjustment.get_page_size()
            end = adjustment.get_upper() - adjustment.get_page_size()
            adjustment.set_value(end)
            yield
            assert abs(adjustment.get_value() - end) <= 1
        for widget in descendants(window):
            if isinstance(widget, Gtk.Button) and widget.get_label() in ('Back', 'Next', 'Open terminal'):
                assert_inside(window, widget)
    finally:
        page.remove(fixture)


if __name__ == '__main__':
    import json
    import traceback

    directory = tempfile.TemporaryDirectory()
    os.environ['DAEMONARCHY_SOUND_DIR'] = directory.name
    calls, results = [], []

    def facts(_self, *args, **kwargs):
        calls.append(args)
        assert args == ('facts',), f'Unexpected backend request: {args!r}'
        return dict(disks=[], keyboards=[dict(code='us', label='English (US)')],
                    timezones=['UTC'], checkouts={}, macbook=False,
                    hostname_default='daemonarchy', version='1.6.0')

    def no_player():
        raise OSError('layout fixture has no sound player')

    original_main = Gtk.main

    def test_main():
        window = next(w for w in Gtk.Window.list_toplevels()
                      if w.get_title() == 'Install Daemonarchy')
        stack = next(w for w in descendants(window) if isinstance(w, Gtk.Stack))
        cases = iter((('navigation-and-sound', navigation(window, stack)),
                      ('oversized-page', oversized(window, stack))))
        active = [None]

        def tick():
            if active[0] is None:
                active[0] = next(cases, None)
                if active[0] is None:
                    assert calls == [('facts',)], calls
                    window.destroy()
                    return False
            name, steps = active[0]
            try:
                next(steps)
            except StopIteration:
                results.append(dict(case=name, passed=True))
                active[0] = None
            except Exception:
                results.append(dict(case=name, passed=False, error=traceback.format_exc()))
                active[0] = None
            return True

        # Return to GTK between each resize/page/scroll operation. A nested
        # blocking loop inside a callback can stall frame-clock allocations.
        def timed_out():
            results.append(dict(case='outer-deadline', passed=False))
            window.destroy()
            return False

        GLib.timeout_add_seconds(30, timed_out)
        GLib.timeout_add(200, tick)
        original_main()

    installer.Backend.call = facts
    installer.sound.ensure = no_player
    Gtk.main = test_main
    try:
        installer.run_gui()
    finally:
        directory.cleanup()
    print(json.dumps(dict(cases=results, backend_calls=calls, installation_attempted=False), indent=2))
    sys.exit(0 if len(results) == 2 and all(row['passed'] for row in results) else 1)
