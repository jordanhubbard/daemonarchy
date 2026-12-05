# Desktop experience and native tools public boundary

Capability: `daemonarchy.desktop`, contract version 1.0.0.

This is a behavioral integration boundary over the retained implementation, not
a newly implemented RPC or JSON API. Consumers must preserve the requirements
in [the Component](../component.md) and use the existing commands/files described
in [HACKING.md](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md).

Dependencies: `daemonarchy.compatibility`.

Live mode runs as root from a RAM-backed root with writable configuration and
home state in memory. Before entering the desktop, validate keyboard and
pointer/touch availability and configure keyboard, locale, timezone and network.
No account, identity or installation-disk setup belongs to this path. The
installer starts only on explicit request. Leaving or failing the live desktop
returns to a root console and cannot enter installation automatically.

Return or record a distinct failure when the required operation fails; absent
capabilities and missing evidence cannot be encoded as success. Changes to this
boundary require review of its consumers and acceptance coverage.

After validating an attached fixed EFI DRM driver and its primary character
device, `daemonarchy_graphics` publishes the root-owned runtime policy
`/var/run/daemonarchy-graphics.full-redraw`, containing `efifb_drm` and a newline,
before declaring graphics ready. It clears stale policy on every start and
leaves it absent for other or mixed drivers, recovery, disabled graphics and
failed prerequisites. Policy publication failure leaves graphics unready.

The installed Omarchy user session and SDDM greeter consume this policy to select
Hyprland whole-monitor redraw (`debug.damage_tracking = 1`). An absent or
unrecognized policy preserves normal damage tracking. The policy is a rendering
workaround, not evidence of GPU acceleration. Acceptance requires both actual
installed sessions to render without mouse-triggered blanking; service and Lua
controls alone do not establish that result.
