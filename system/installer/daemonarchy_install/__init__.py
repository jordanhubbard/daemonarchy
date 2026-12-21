"""The Daemonarchy 1.7 installer (INSTALL-001): installs Nix package sets onto a new system.

Modules, in dependency order:

    model    plain data: disks, profiles, set summaries, steps, plans
    config   the installation configuration (a JSON file) and its validation
    catalog  the profile catalog and the summary of a distribution set manifest (DIST-001)
    layout   disk layout: GPT, ESP, swap, ZFS pool, boot environment and datasets
    plan     turns configuration, disks and a verified set into an ordered list of steps
    render   dry-run output, as text and as JSON

Nothing here touches a disk: a plan is data. Executing a plan is a separate step so that the same plan can be
shown, tested and run. Standard library only.
"""
__all__ = ["model", "config", "catalog", "layout", "plan", "render"]
