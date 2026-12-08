# Installation and target configuration public boundary

Capability: `daemonarchy.installer`, contract version 1.0.0.

This is a behavioral integration boundary over the retained implementation, not
a newly implemented RPC or JSON API. Consumers must preserve the requirements
in [the Component](../component.md) and use the existing commands/files described
in [HACKING.md](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md).

Dependencies: `daemonarchy.package-engine`, `daemonarchy.desktop`, `daemonarchy.diagnostics`, `daemonarchy.verified-boot`.

The live desktop does not require an installation target or account setup.
Account and disk questions belong to an explicitly requested installation.
When no eligible target exists, explain the boot-media and minimum-size
exclusions and permit read-only refresh. Preserve the live-medium protection
and all final disk/partition identity and erasure confirmations.

Return or record a distinct failure when the required operation fails; absent
capabilities and missing evidence cannot be encoded as success. Changes to this
boundary require review of its consumers and acceptance coverage.
