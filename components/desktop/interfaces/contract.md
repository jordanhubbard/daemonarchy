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
