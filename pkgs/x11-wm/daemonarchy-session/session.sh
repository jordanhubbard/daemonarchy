#!/bin/sh
# Starts the Daemonarchy desktop (Hyprland with the Omarchy shell) for the user who runs it, from a text login.
if [ -f /var/run/daemonarchy-software-rendering ]; then
	# firmware framebuffer: no GPU, Mesa renders on the CPU
	export LIBGL_ALWAYS_SOFTWARE=1
fi
[ -r /usr/share/omarchy/default/bash/env-bootstrap ] && . /usr/share/omarchy/default/bash/env-bootstrap
export LIBSEAT_BACKEND="${LIBSEAT_BACKEND:-seatd}"
exec /usr/libexec/omarchy/compat/uwsm start -D Hyprland hyprland.desktop
