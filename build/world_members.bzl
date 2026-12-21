"""Every native src target that belongs to the world. Keep sorted; build/check-world.sh compares the union of the three lists with the tree.

WORLD_MEMBERS build on both CPUs; WORLD_MEMBERS_AMD64 and WORLD_MEMBERS_AARCH64 are target_compatible_with one CPU and are staged only there.
"""

WORLD_MEMBERS = [
    "//pkgs/core/echo:echo",
]

WORLD_MEMBERS_AMD64 = [
]

WORLD_MEMBERS_AARCH64 = [
]
