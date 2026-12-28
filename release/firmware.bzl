"""Firmware packages of the distribution sets (docs/roadmap/desktop-bringup-hp-20261227.md).

The wifi firmware flavors are daemonarchy_pkg targets of //pkgs/net/wifi-firmware-kmod (linux-firmware, hash-pinned in that package's
SOURCE.json; redistributable). dist_set takes nix packages, so each flavor of the release metaport (wifi-firmware-kmod-release: Intel
iwlwifi, MediaTek mt76 and mt7601u, Realtek rtw88 and rtw89; Qualcomm is left out of the release) gets a nix_pkg here.
"""

load("//build/nix:defs.bzl", "nix_pkg")

_SYSTEM = select({
    "@platforms//cpu:aarch64": "aarch64-freebsd",
    "//conditions:default": "x86_64-freebsd",
})

WIFI_FLAVORS = [
    "iwlwifi-kmod-22000", "iwlwifi-kmod-7000", "iwlwifi-kmod-8000", "iwlwifi-kmod-9000", "iwlwifi-kmod-ax210", "iwlwifi-kmod-bz", "iwlwifi-kmod-sc",
    "mt76-kmod-mt7615", "mt76-kmod-mt7915", "mt76-kmod-mt7921", "mt76-kmod-mt7925", "mt76-kmod-mt7996", "mt76-kmod-mtk_wed", "mt7601u-kmod",
    "rtw88-kmod-rtw8703b", "rtw88-kmod-rtw8723d", "rtw88-kmod-rtw8812a", "rtw88-kmod-rtw8814a", "rtw88-kmod-rtw8821a", "rtw88-kmod-rtw8821c",
    "rtw88-kmod-rtw8822b", "rtw88-kmod-rtw8822c",
    "rtw89-kmod-rtw8851b", "rtw89-kmod-rtw8852a", "rtw89-kmod-rtw8852b", "rtw89-kmod-rtw8852bt", "rtw89-kmod-rtw8852c", "rtw89-kmod-rtw8922a",
]

# Labels of the nix packages, for the pkgs of a dist_set.
WIFI_FIRMWARE = ["//release:fw_" + f.replace("-", "_") for f in WIFI_FLAVORS]

def wifi_firmware_nix():
    for f in WIFI_FLAVORS:
        nix_pkg(
            name = "fw_" + f.replace("-", "_"),
            pkg = "//pkgs/net/wifi-firmware-kmod:wifi-firmware-" + f,
            system = _SYSTEM,
        )
