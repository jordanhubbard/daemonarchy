"""Install layouts derived from the rule kind of the members of a package by build/nix/gen_nix_components.py; do not edit.
A package with a hand-kept entry in another comp_*.bzl is not repeated here."""

COMPONENTS = [
    {
        "dir": "pkgs/core/data/etc",
        "tests_tree": "//pkgs/core/data:etc",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_colldef",
        "tests_tree": "//pkgs/core/data:share_colldef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_colldef_unicode",
        "tests_tree": "//pkgs/core/data:share_colldef_unicode",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_ctypedef",
        "tests_tree": "//pkgs/core/data:share_ctypedef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_dict",
        "tests_tree": "//pkgs/core/data:share_dict",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_doc",
        "tests_tree": "//pkgs/core/data:share_doc",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_dtrace",
        "tests_tree": "//pkgs/core/data:share_dtrace",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_examples",
        "tests_tree": "//pkgs/core/data:share_examples",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_examples_smbfs",
        "tests_tree": "//pkgs/core/data:share_examples_smbfs",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_firmwares_iwm",
        "tests_tree": "//pkgs/core/data:share_firmwares_iwm",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_i18n_csmapper",
        "tests_tree": "//pkgs/core/data:share_i18n_csmapper",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_i18n_esdb",
        "tests_tree": "//pkgs/core/data:share_i18n_esdb",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_keys",
        "tests_tree": "//pkgs/core/data:share_keys",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_man",
        "tests_tree": "//pkgs/core/data:share_man",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_misc",
        "tests_tree": "//pkgs/core/data:share_misc",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_monetdef",
        "tests_tree": "//pkgs/core/data:share_monetdef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_monetdef_unicode",
        "tests_tree": "//pkgs/core/data:share_monetdef_unicode",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_msgdef",
        "tests_tree": "//pkgs/core/data:share_msgdef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_msgdef_unicode",
        "tests_tree": "//pkgs/core/data:share_msgdef_unicode",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_numericdef",
        "tests_tree": "//pkgs/core/data:share_numericdef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_numericdef_unicode",
        "tests_tree": "//pkgs/core/data:share_numericdef_unicode",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_security",
        "tests_tree": "//pkgs/core/data:share_security",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_skel",
        "tests_tree": "//pkgs/core/data:share_skel",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_snmp",
        "tests_tree": "//pkgs/core/data:share_snmp",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_syscons",
        "tests_tree": "//pkgs/core/data:share_syscons",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_tabset",
        "tests_tree": "//pkgs/core/data:share_tabset",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_termcap",
        "tests_tree": "//pkgs/core/data:share_termcap",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_timedef",
        "tests_tree": "//pkgs/core/data:share_timedef",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_vt",
        "tests_tree": "//pkgs/core/data:share_vt",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/core/data/share_zoneinfo",
        "tests_tree": "//pkgs/core/data:share_zoneinfo",
        "tests_dir": ".",
    },
    {
        "dir": "pkgs/kernel/core/kernel",
        "tests_tree": "//pkgs/kernel/core:kernel",
        "tests_dir": "boot/kernel",
    },
    {
        "dir": "pkgs/drivers-gpu/3dfx",
        "files": {
            "//pkgs/drivers-gpu/3dfx:3dfx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/3dfx_linux",
        "files": {
            "//pkgs/drivers-gpu/3dfx_linux:3dfx_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aac",
        "files": {
            "//pkgs/drivers-storage/aac:aac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aac/aac_linux",
        "files": {
            "//pkgs/drivers-storage/aac/aac_linux:aac_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aacraid",
        "files": {
            "//pkgs/drivers-storage/aacraid:aacraid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aacraid/aacraid_linux",
        "files": {
            "//pkgs/drivers-storage/aacraid/aacraid_linux:aacraid_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/accf_data",
        "files": {
            "//pkgs/net/accf_data:accf_data": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/accf_dns",
        "files": {
            "//pkgs/net/accf_dns:accf_dns": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/accf_http",
        "files": {
            "//pkgs/net/accf_http:accf_http": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/accf_tls",
        "files": {
            "//pkgs/net/accf_tls:accf_tls": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/acl_nfs4",
        "files": {
            "//pkgs/security/acl_nfs4:acl_nfs4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/acl_posix1e",
        "files": {
            "//pkgs/security/acl_posix1e:acl_posix1e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_apple",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_apple:acpi_apple": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_asus",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_asus:acpi_asus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_asus_wmi",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_asus_wmi:acpi_asus_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_dock",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_dock:acpi_dock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_einj",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_einj:acpi_einj": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_fujitsu",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_fujitsu:acpi_fujitsu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_ged",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_ged:acpi_ged": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_hp",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_hp:acpi_hp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_ibm",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_ibm:acpi_ibm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_panasonic",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_panasonic:acpi_panasonic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_rapidstart",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_rapidstart:acpi_rapidstart": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_sbl_wmi",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_sbl_wmi:acpi_sbl_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_sony",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_sony:acpi_sony": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_system76",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_system76:acpi_system76": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_toshiba",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_toshiba:acpi_toshiba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_video",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_video:acpi_video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/acpi_wmi",
        "files": {
            "//pkgs/drivers-platform/acpi/acpi_wmi:acpi_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/acpi/aibs",
        "files": {
            "//pkgs/drivers-platform/acpi/aibs:aibs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/adlink",
        "files": {
            "//pkgs/drivers-platform/adlink:adlink": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/adlngpio",
        "files": {
            "//pkgs/drivers-platform/adlngpio:adlngpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ae",
        "files": {
            "//pkgs/drivers-net/ae:ae": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/age",
        "files": {
            "//pkgs/drivers-net/age:age": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/agp",
        "files": {
            "//pkgs/drivers-gpu/agp:agp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ahci",
        "files": {
            "//pkgs/drivers-storage/ahci:ahci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aic7xxx/ahc",
        "files": {
            "//pkgs/drivers-storage/aic7xxx/ahc:ahc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aic7xxx/ahc/ahc_isa",
        "files": {
            "//pkgs/drivers-storage/aic7xxx/ahc/ahc_isa:ahc_isa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aic7xxx/ahc/ahc_pci",
        "files": {
            "//pkgs/drivers-storage/aic7xxx/ahc/ahc_pci:ahc_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/aic7xxx/ahd",
        "files": {
            "//pkgs/drivers-storage/aic7xxx/ahd:ahd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/alc",
        "files": {
            "//pkgs/drivers-net/alc:alc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ale",
        "files": {
            "//pkgs/drivers-net/ale:ale": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_mmc",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_mmc:aw_mmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_pwm",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_pwm:aw_pwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_rsb",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_rsb:aw_rsb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_rtc",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_rtc:aw_rtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_sid",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_sid:aw_sid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_spi",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_spi:aw_spi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/aw_thermal",
        "files": {
            "//pkgs/drivers-platform/allwinner/aw_thermal:aw_thermal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/axp81x",
        "files": {
            "//pkgs/drivers-platform/allwinner/axp81x:axp81x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/allwinner/if_awg",
        "files": {
            "//pkgs/drivers-platform/allwinner/if_awg:if_awg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/alq",
        "files": {
            "//pkgs/sysutils/alq:alq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amd_ecc_inject",
        "files": {
            "//pkgs/drivers-platform/amd_ecc_inject:amd_ecc_inject": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amdgpio",
        "files": {
            "//pkgs/drivers-platform/amdgpio:amdgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amdsbwd",
        "files": {
            "//pkgs/drivers-platform/amdsbwd:amdsbwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/amdsmb",
        "files": {
            "//pkgs/drivers-bus/amdsmb:amdsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amdsmn",
        "files": {
            "//pkgs/drivers-platform/amdsmn:amdsmn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amdsmu",
        "files": {
            "//pkgs/drivers-platform/amdsmu:amdsmu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/amdtemp",
        "files": {
            "//pkgs/drivers-platform/amdtemp:amdtemp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/apple_bce",
        "files": {
            "//pkgs/drivers-platform/apple_bce:apple_bce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/aq",
        "files": {
            "//pkgs/drivers-net/aq:aq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/arcmsr",
        "files": {
            "//pkgs/drivers-storage/arcmsr:arcmsr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/armv8_rng",
        "files": {
            "//pkgs/drivers-crypto/armv8_rng:armv8_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/asmc",
        "files": {
            "//pkgs/drivers-platform/asmc:asmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atacore",
        "files": {
            "//pkgs/drivers-storage/ata/atacore:atacore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/ataisa",
        "files": {
            "//pkgs/drivers-storage/ata/ataisa:ataisa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci",
        "files": {
            "//pkgs/drivers-storage/ata/atapci:atapci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataacard",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataacard:ataacard": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataacerlabs",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataacerlabs:ataacerlabs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataamd",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataamd:ataamd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataati",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataati:ataati": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atacenatek",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atacenatek:atacenatek": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atacypress",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atacypress:atacypress": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atacyrix",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atacyrix:atacyrix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atahighpoint",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atahighpoint:atahighpoint": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataintel",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataintel:ataintel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataite",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataite:ataite": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atajmicron",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atajmicron:atajmicron": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atamarvell",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atamarvell:atamarvell": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atamicron",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atamicron:atamicron": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atanational",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atanational:atanational": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atanetcell",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atanetcell:atanetcell": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atanvidia",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atanvidia:atanvidia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atapromise",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atapromise:atapromise": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/ataserverworks",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/ataserverworks:ataserverworks": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atasiliconimage",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atasiliconimage:atasiliconimage": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atasis",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atasis:atasis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ata/atapci/chipsets/atavia",
        "files": {
            "//pkgs/drivers-storage/ata/atapci/chipsets/atavia:atavia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath",
        "files": {
            "//pkgs/drivers-wireless/ath:ath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath10k",
        "files": {
            "//pkgs/drivers-wireless/ath10k:ath10k": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_dfs",
        "files": {
            "//pkgs/drivers-wireless/ath_dfs:ath_dfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal",
        "files": {
            "//pkgs/drivers-wireless/ath_hal:ath_hal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal_ar5210",
        "files": {
            "//pkgs/drivers-wireless/ath_hal_ar5210:ath_hal_ar5210": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal_ar5211",
        "files": {
            "//pkgs/drivers-wireless/ath_hal_ar5211:ath_hal_ar5211": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal_ar5212",
        "files": {
            "//pkgs/drivers-wireless/ath_hal_ar5212:ath_hal_ar5212": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal_ar5416",
        "files": {
            "//pkgs/drivers-wireless/ath_hal_ar5416:ath_hal_ar5416": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_hal_ar9300",
        "files": {
            "//pkgs/drivers-wireless/ath_hal_ar9300:ath_hal_ar9300": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_main",
        "files": {
            "//pkgs/drivers-wireless/ath_main:ath_main": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ath_rate",
        "files": {
            "//pkgs/drivers-wireless/ath_rate:ath_rate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/athk_common",
        "files": {
            "//pkgs/drivers-wireless/athk_common:athk_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/autofs",
        "files": {
            "//pkgs/filesystems/autofs:autofs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/axgbe/if_axa",
        "files": {
            "//pkgs/drivers-net/axgbe/if_axa:if_axa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/axgbe/if_axp",
        "files": {
            "//pkgs/drivers-net/axgbe/if_axp:if_axp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/backlight",
        "files": {
            "//pkgs/drivers-gpu/backlight:backlight": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bce",
        "files": {
            "//pkgs/drivers-net/bce:bce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/bcm283x_clkman",
        "files": {
            "//pkgs/drivers-platform/bcm283x_clkman:bcm283x_clkman": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/bcm283x_pwm",
        "files": {
            "//pkgs/drivers-platform/bcm283x_pwm:bcm283x_pwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bfe",
        "files": {
            "//pkgs/drivers-net/bfe:bfe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bge",
        "files": {
            "//pkgs/drivers-net/bge:bge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd",
        "files": {
            "//pkgs/drivers-wireless/bhnd:bhnd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/bcma",
        "files": {
            "//pkgs/drivers-wireless/bhnd/bcma:bcma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/bcma_bhndb",
        "files": {
            "//pkgs/drivers-wireless/bhnd/bcma_bhndb:bcma_bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/bhndb",
        "files": {
            "//pkgs/drivers-wireless/bhnd/bhndb:bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/bhndb_pci",
        "files": {
            "//pkgs/drivers-wireless/bhnd/bhndb_pci:bhndb_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/cores/bhnd_pci",
        "files": {
            "//pkgs/drivers-wireless/bhnd/cores/bhnd_pci:bhnd_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/cores/bhnd_pci_hostb",
        "files": {
            "//pkgs/drivers-wireless/bhnd/cores/bhnd_pci_hostb:bhnd_pci_hostb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/cores/bhnd_pcib",
        "files": {
            "//pkgs/drivers-wireless/bhnd/cores/bhnd_pcib:bhnd_pcib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/siba",
        "files": {
            "//pkgs/drivers-wireless/bhnd/siba:siba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bhnd/siba_bhndb",
        "files": {
            "//pkgs/drivers-wireless/bhnd/siba_bhndb:siba_bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/bios/smbios",
        "files": {
            "//pkgs/drivers-platform/bios/smbios:smbios": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/bios/vpd",
        "files": {
            "//pkgs/drivers-platform/bios/vpd:vpd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bnxt/bnxt_en",
        "files": {
            "//pkgs/drivers-net/bnxt/bnxt_en:bnxt_en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bnxt/bnxt_re",
        "files": {
            "//pkgs/drivers-net/bnxt/bnxt_re:bnxt_re": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/brcm80211/brcmfmac",
        "files": {
            "//pkgs/drivers-wireless/brcm80211/brcmfmac:brcmfmac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/brcm80211/brcmutil",
        "files": {
            "//pkgs/drivers-wireless/brcm80211/brcmutil:brcmutil": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/bridgestp",
        "files": {
            "//pkgs/net/bridgestp:bridgestp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bwi",
        "files": {
            "//pkgs/drivers-wireless/bwi:bwi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/bwn",
        "files": {
            "//pkgs/drivers-wireless/bwn:bwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/bxe",
        "files": {
            "//pkgs/drivers-net/bxe:bxe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/bytgpio",
        "files": {
            "//pkgs/drivers-platform/bytgpio:bytgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/cam",
        "files": {
            "//pkgs/drivers-storage/cam:cam": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/cardbus",
        "files": {
            "//pkgs/drivers-bus/cardbus:cardbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/carp",
        "files": {
            "//pkgs/net/carp:carp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cas",
        "files": {
            "//pkgs/drivers-net/cas:cas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/cbb",
        "files": {
            "//pkgs/drivers-bus/cbb:cbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_cdg",
        "files": {
            "//pkgs/net/cc/cc_cdg:cc_cdg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_chd",
        "files": {
            "//pkgs/net/cc/cc_chd:cc_chd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_cubic",
        "files": {
            "//pkgs/net/cc/cc_cubic:cc_cubic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_dctcp",
        "files": {
            "//pkgs/net/cc/cc_dctcp:cc_dctcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_hd",
        "files": {
            "//pkgs/net/cc/cc_hd:cc_hd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_htcp",
        "files": {
            "//pkgs/net/cc/cc_htcp:cc_htcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_newreno",
        "files": {
            "//pkgs/net/cc/cc_newreno:cc_newreno": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/cc/cc_vegas",
        "files": {
            "//pkgs/net/cc/cc_vegas:cc_vegas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/ccp",
        "files": {
            "//pkgs/drivers-crypto/ccp:ccp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/cd9660",
        "files": {
            "//pkgs/filesystems/cd9660:cd9660": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/cd9660_iconv",
        "files": {
            "//pkgs/filesystems/cd9660_iconv:cd9660_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/cfiscsi",
        "files": {
            "//pkgs/drivers-storage/cfiscsi:cfiscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/chromebook_platform",
        "files": {
            "//pkgs/drivers-platform/chromebook_platform:chromebook_platform": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/chvgpio",
        "files": {
            "//pkgs/drivers-platform/chvgpio:chvgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ciss",
        "files": {
            "//pkgs/drivers-storage/ciss:ciss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/coreboot",
        "files": {
            "//pkgs/drivers-platform/coreboot:coreboot": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/coretemp",
        "files": {
            "//pkgs/drivers-platform/coretemp:coretemp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/cpuctl",
        "files": {
            "//pkgs/drivers-platform/cpuctl:cpuctl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/cpufreq",
        "files": {
            "//pkgs/drivers-platform/cpufreq:cpufreq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/crypto",
        "files": {
            "//pkgs/security/crypto:crypto": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/cryptodev",
        "files": {
            "//pkgs/security/cryptodev:cryptodev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ctl",
        "files": {
            "//pkgs/drivers-storage/ctl:ctl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/cuse",
        "files": {
            "//pkgs/sysutils/cuse:cuse": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgb/cxgb",
        "files": {
            "//pkgs/drivers-net/cxgb/cxgb:cxgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgb/cxgb_t3fw",
        "files": {
            "//pkgs/drivers-net/cxgb/cxgb_t3fw:cxgb_t3fw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/ccr",
        "files": {
            "//pkgs/drivers-net/cxgbe/ccr:ccr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/cxgbei",
        "files": {
            "//pkgs/drivers-net/cxgbe/cxgbei:cxgbei": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_cc",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_cc:if_cc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_ccv",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_ccv:if_ccv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_cxgbe",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_cxgbe:if_cxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_cxgbev",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_cxgbev:if_cxgbev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_cxl",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_cxl:if_cxl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/if_cxlv",
        "files": {
            "//pkgs/drivers-net/cxgbe/if_cxlv:if_cxlv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/iw_cxgbe",
        "files": {
            "//pkgs/drivers-net/cxgbe/iw_cxgbe:iw_cxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/nvmf_che",
        "files": {
            "//pkgs/drivers-net/cxgbe/nvmf_che:nvmf_che": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/cxgbe/tom",
        "files": {
            "//pkgs/drivers-net/cxgbe/tom:tom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/daemonarchy_earlynet",
        "files": {
            "//pkgs/net/daemonarchy_earlynet:daemonarchy_earlynet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/dc",
        "files": {
            "//pkgs/drivers-net/dc:dc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/dcons",
        "files": {
            "//pkgs/drivers-bus/dcons:dcons": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/dcons_crom",
        "files": {
            "//pkgs/drivers-bus/dcons_crom:dcons_crom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/dpaa2",
        "files": {
            "//pkgs/drivers-net/dpaa2:dpaa2": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/dpdk_lpm4",
        "files": {
            "//pkgs/net/dpdk_lpm4:dpdk_lpm4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/dpdk_lpm6",
        "files": {
            "//pkgs/net/dpdk_lpm6:dpdk_lpm6": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/dpms",
        "files": {
            "//pkgs/drivers-gpu/dpms:dpms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtaudit",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtaudit:dtaudit": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtmalloc",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtmalloc:dtmalloc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtnfscl",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtnfscl:dtnfscl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtrace",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtrace:dtrace": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtrace_test",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtrace_test:dtrace_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/dtraceall",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/dtraceall:dtraceall": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/fasttrap",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/fasttrap:fasttrap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/fbt",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/fbt:fbt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/kinst",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/kinst:kinst": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/profile",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/profile:profile": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/prototype",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/prototype:prototype": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/sdt",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/sdt:sdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/systrace",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/systrace:systrace": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/systrace_freebsd32",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/systrace_freebsd32:systrace_freebsd32": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/systrace_linux",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/systrace_linux:systrace_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/dtrace-kmod/systrace_linux32",
        "files": {
            "//pkgs/sysutils/dtrace-kmod/systrace_linux32:systrace_linux32": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/dummymbuf",
        "files": {
            "//pkgs/net/dummymbuf:dummymbuf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/dummynet",
        "files": {
            "//pkgs/net/dummynet:dummynet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/dwwdt",
        "files": {
            "//pkgs/drivers-platform/dwwdt:dwwdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/e6000sw",
        "files": {
            "//pkgs/drivers-net/e6000sw:e6000sw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/efirt",
        "files": {
            "//pkgs/drivers-platform/efirt:efirt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/em",
        "files": {
            "//pkgs/drivers-net/em:em": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ena",
        "files": {
            "//pkgs/drivers-net/ena:ena": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/enetc",
        "files": {
            "//pkgs/drivers-net/enetc:enetc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/enic",
        "files": {
            "//pkgs/drivers-net/enic:enic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/devel/epoch_test",
        "files": {
            "//pkgs/devel/epoch_test:epoch_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/et",
        "files": {
            "//pkgs/drivers-net/et:et": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/etherswitch",
        "files": {
            "//pkgs/drivers-net/etherswitch:etherswitch": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/evdev",
        "files": {
            "//pkgs/drivers-input/evdev:evdev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/exca",
        "files": {
            "//pkgs/drivers-bus/exca:exca": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/ext2fs",
        "files": {
            "//pkgs/filesystems/ext2fs:ext2fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/fdc",
        "files": {
            "//pkgs/drivers-storage/fdc:fdc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/fdescfs",
        "files": {
            "//pkgs/filesystems/fdescfs:fdescfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/fdt/fdt_slicer",
        "files": {
            "//pkgs/drivers-platform/fdt/fdt_slicer:fdt_slicer": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/felix",
        "files": {
            "//pkgs/drivers-net/felix:felix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/fib_dxr",
        "files": {
            "//pkgs/net/fib_dxr:fib_dxr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/filemon-kmod",
        "files": {
            "//pkgs/sysutils/filemon-kmod:filemon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/firewire",
        "files": {
            "//pkgs/drivers-bus/firewire/firewire:firewire": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/fwcam",
        "files": {
            "//pkgs/drivers-bus/firewire/fwcam:fwcam": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/fwdv",
        "files": {
            "//pkgs/drivers-bus/firewire/fwdv:fwdv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/fwe",
        "files": {
            "//pkgs/drivers-bus/firewire/fwe:fwe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/fwip",
        "files": {
            "//pkgs/drivers-bus/firewire/fwip:fwip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/fwisound",
        "files": {
            "//pkgs/drivers-bus/firewire/fwisound:fwisound": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/sbp",
        "files": {
            "//pkgs/drivers-bus/firewire/sbp:sbp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/firewire/sbp_targ",
        "files": {
            "//pkgs/drivers-bus/firewire/sbp_targ:sbp_targ": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/firmware",
        "files": {
            "//pkgs/sysutils/firmware:firmware": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/flash/flexspi",
        "files": {
            "//pkgs/drivers-storage/flash/flexspi:flexspi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ftgpio",
        "files": {
            "//pkgs/drivers-platform/ftgpio:ftgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ftwd",
        "files": {
            "//pkgs/drivers-platform/ftwd:ftwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/fusefs",
        "files": {
            "//pkgs/filesystems/fusefs:fusefs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/fxp",
        "files": {
            "//pkgs/drivers-net/fxp:fxp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/gem",
        "files": {
            "//pkgs/drivers-net/gem:gem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/genet",
        "files": {
            "//pkgs/drivers-net/genet:genet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_cache",
        "files": {
            "//pkgs/drivers-storage/geom/geom_cache:geom_cache": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_ccd",
        "files": {
            "//pkgs/drivers-storage/geom/geom_ccd:geom_ccd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_concat",
        "files": {
            "//pkgs/drivers-storage/geom/geom_concat:geom_concat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_eli",
        "files": {
            "//pkgs/drivers-storage/geom/geom_eli:geom_eli": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_flashmap",
        "files": {
            "//pkgs/drivers-storage/geom/geom_flashmap:geom_flashmap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_gate",
        "files": {
            "//pkgs/drivers-storage/geom/geom_gate:geom_gate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_journal",
        "files": {
            "//pkgs/drivers-storage/geom/geom_journal:geom_journal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_label",
        "files": {
            "//pkgs/drivers-storage/geom/geom_label:geom_label": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_linux_lvm",
        "files": {
            "//pkgs/drivers-storage/geom/geom_linux_lvm:geom_linux_lvm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_mirror",
        "files": {
            "//pkgs/drivers-storage/geom/geom_mirror:geom_mirror": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_mountver",
        "files": {
            "//pkgs/drivers-storage/geom/geom_mountver:geom_mountver": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_multipath",
        "files": {
            "//pkgs/drivers-storage/geom/geom_multipath:geom_multipath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_nop",
        "files": {
            "//pkgs/drivers-storage/geom/geom_nop:geom_nop": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_apm",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_apm:geom_part_apm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_bsd",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_bsd:geom_part_bsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_bsd64",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_bsd64:geom_part_bsd64": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_ebr",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_ebr:geom_part_ebr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_gpt",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_gpt:geom_part_gpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_ldm",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_ldm:geom_part_ldm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_part/geom_part_mbr",
        "files": {
            "//pkgs/drivers-storage/geom/geom_part/geom_part_mbr:geom_part_mbr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_raid",
        "files": {
            "//pkgs/drivers-storage/geom/geom_raid:geom_raid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_raid3",
        "files": {
            "//pkgs/drivers-storage/geom/geom_raid3:geom_raid3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_shsec",
        "files": {
            "//pkgs/drivers-storage/geom/geom_shsec:geom_shsec": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_stripe",
        "files": {
            "//pkgs/drivers-storage/geom/geom_stripe:geom_stripe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_union",
        "files": {
            "//pkgs/drivers-storage/geom/geom_union:geom_union": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_uzip",
        "files": {
            "//pkgs/drivers-storage/geom/geom_uzip:geom_uzip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_virstor",
        "files": {
            "//pkgs/drivers-storage/geom/geom_virstor:geom_virstor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_zero",
        "files": {
            "//pkgs/drivers-storage/geom/geom_zero:geom_zero": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/geom/geom_zoned",
        "files": {
            "//pkgs/drivers-storage/geom/geom_zoned:geom_zoned": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/glxiic",
        "files": {
            "//pkgs/drivers-bus/glxiic:glxiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/glxsb",
        "files": {
            "//pkgs/drivers-crypto/glxsb:glxsb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpioaei",
        "files": {
            "//pkgs/drivers-bus/gpio/gpioaei:gpioaei": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpiobus",
        "files": {
            "//pkgs/drivers-bus/gpio/gpiobus:gpiobus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpioiic",
        "files": {
            "//pkgs/drivers-bus/gpio/gpioiic:gpioiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpiokeys",
        "files": {
            "//pkgs/drivers-bus/gpio/gpiokeys:gpiokeys": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpioled",
        "files": {
            "//pkgs/drivers-bus/gpio/gpioled:gpioled": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpiopps",
        "files": {
            "//pkgs/drivers-bus/gpio/gpiopps:gpiopps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpiospi",
        "files": {
            "//pkgs/drivers-bus/gpio/gpiospi:gpiospi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/gpio/gpioths",
        "files": {
            "//pkgs/drivers-bus/gpio/gpioths:gpioths": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/gve",
        "files": {
            "//pkgs/drivers-net/gve:gve": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/hfsts",
        "files": {
            "//pkgs/drivers-platform/hfsts:hfsts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/appleir",
        "files": {
            "//pkgs/drivers-input/hid/appleir:appleir": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/bcm5974",
        "files": {
            "//pkgs/drivers-input/hid/bcm5974:bcm5974": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hconf",
        "files": {
            "//pkgs/drivers-input/hid/hconf:hconf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hcons",
        "files": {
            "//pkgs/drivers-input/hid/hcons:hcons": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hgame",
        "files": {
            "//pkgs/drivers-input/hid/hgame:hgame": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hid",
        "files": {
            "//pkgs/drivers-input/hid/hid:hid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hidbus",
        "files": {
            "//pkgs/drivers-input/hid/hidbus:hidbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hidmap",
        "files": {
            "//pkgs/drivers-input/hid/hidmap:hidmap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hidquirk",
        "files": {
            "//pkgs/drivers-input/hid/hidquirk:hidquirk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hidraw",
        "files": {
            "//pkgs/drivers-input/hid/hidraw:hidraw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hidwacom",
        "files": {
            "//pkgs/drivers-input/hid/hidwacom:hidwacom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hkbd",
        "files": {
            "//pkgs/drivers-input/hid/hkbd:hkbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hms",
        "files": {
            "//pkgs/drivers-input/hid/hms:hms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hmt",
        "files": {
            "//pkgs/drivers-input/hid/hmt:hmt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hpen",
        "files": {
            "//pkgs/drivers-input/hid/hpen:hpen": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hrfkill",
        "files": {
            "//pkgs/drivers-input/hid/hrfkill:hrfkill": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/hsctrl",
        "files": {
            "//pkgs/drivers-input/hid/hsctrl:hsctrl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/ietp",
        "files": {
            "//pkgs/drivers-input/hid/ietp:ietp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/ps4dshock",
        "files": {
            "//pkgs/drivers-input/hid/ps4dshock:ps4dshock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/ps5dsense",
        "files": {
            "//pkgs/drivers-input/hid/ps5dsense:ps5dsense": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/u2f",
        "files": {
            "//pkgs/drivers-input/hid/u2f:u2f": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/hid/xb360gp",
        "files": {
            "//pkgs/drivers-input/hid/xb360gp:xb360gp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/hptiop",
        "files": {
            "//pkgs/drivers-storage/hptiop:hptiop": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/hwpmc",
        "files": {
            "//pkgs/drivers-platform/hwpmc:hwpmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/hwt",
        "files": {
            "//pkgs/drivers-platform/hwt:hwt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/hid",
        "files": {
            "//pkgs/drivers-virt/hyperv/hid:hid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/hvsock",
        "files": {
            "//pkgs/drivers-virt/hyperv/hvsock:hvsock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/netvsc",
        "files": {
            "//pkgs/drivers-virt/hyperv/netvsc:netvsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/pcib",
        "files": {
            "//pkgs/drivers-virt/hyperv/pcib:pcib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/storvsc",
        "files": {
            "//pkgs/drivers-virt/hyperv/storvsc:storvsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/utilities",
        "files": {
            "//pkgs/drivers-virt/hyperv/utilities:utilities": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/hyperv/vmbus",
        "files": {
            "//pkgs/drivers-virt/hyperv/vmbus:vmbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/ads111x",
        "files": {
            "//pkgs/drivers-bus/i2c/ads111x:ads111x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/alpm",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/alpm:alpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/amdpm",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/amdpm:amdpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/amdsmb",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/amdsmb:amdsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/geni_iic",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/geni_iic:geni_iic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/ichiic",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/ichiic:ichiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/ichsmb",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/ichsmb:ichsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/imcsmb",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/imcsmb:imcsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/intpm",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/intpm:intpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/ismt",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/ismt:ismt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/lpbb",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/lpbb:lpbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/nfsmb",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/nfsmb:nfsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/pcf",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/pcf:pcf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/controllers/viapm",
        "files": {
            "//pkgs/drivers-bus/i2c/controllers/viapm:viapm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/cyapa",
        "files": {
            "//pkgs/drivers-bus/i2c/cyapa:cyapa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/ds1307",
        "files": {
            "//pkgs/drivers-bus/i2c/ds1307:ds1307": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/ds13rtc",
        "files": {
            "//pkgs/drivers-bus/i2c/ds13rtc:ds13rtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/ds1672",
        "files": {
            "//pkgs/drivers-bus/i2c/ds1672:ds1672": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/ds3231",
        "files": {
            "//pkgs/drivers-bus/i2c/ds3231:ds3231": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/htu21",
        "files": {
            "//pkgs/drivers-bus/i2c/htu21:htu21": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/hym8563",
        "files": {
            "//pkgs/drivers-bus/i2c/hym8563:hym8563": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/icee",
        "files": {
            "//pkgs/drivers-bus/i2c/icee:icee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/if_ic",
        "files": {
            "//pkgs/drivers-bus/i2c/if_ic:if_ic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/iic",
        "files": {
            "//pkgs/drivers-bus/i2c/iic:iic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/iicbb",
        "files": {
            "//pkgs/drivers-bus/i2c/iicbb:iicbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/iicbus",
        "files": {
            "//pkgs/drivers-bus/i2c/iicbus:iicbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/iichid",
        "files": {
            "//pkgs/drivers-bus/i2c/iichid:iichid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/iicsmb",
        "files": {
            "//pkgs/drivers-bus/i2c/iicsmb:iicsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/isl",
        "files": {
            "//pkgs/drivers-bus/i2c/isl:isl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/isl12xx",
        "files": {
            "//pkgs/drivers-bus/i2c/isl12xx:isl12xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/jedec_dimm",
        "files": {
            "//pkgs/drivers-bus/i2c/jedec_dimm:jedec_dimm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/max44009",
        "files": {
            "//pkgs/drivers-bus/i2c/max44009:max44009": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/mux/iic_gpiomux",
        "files": {
            "//pkgs/drivers-bus/i2c/mux/iic_gpiomux:iic_gpiomux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/mux/iicmux",
        "files": {
            "//pkgs/drivers-bus/i2c/mux/iicmux:iicmux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/mux/ltc430x",
        "files": {
            "//pkgs/drivers-bus/i2c/mux/ltc430x:ltc430x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/mux/pca954x",
        "files": {
            "//pkgs/drivers-bus/i2c/mux/pca954x:pca954x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/nxprtc",
        "files": {
            "//pkgs/drivers-bus/i2c/nxprtc:nxprtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/pcf8574",
        "files": {
            "//pkgs/drivers-bus/i2c/pcf8574:pcf8574": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/pcf8591",
        "files": {
            "//pkgs/drivers-bus/i2c/pcf8591:pcf8591": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/rs5c372a",
        "files": {
            "//pkgs/drivers-bus/i2c/rs5c372a:rs5c372a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/rtc8583",
        "files": {
            "//pkgs/drivers-bus/i2c/rtc8583:rtc8583": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/rv3032",
        "files": {
            "//pkgs/drivers-bus/i2c/rv3032:rv3032": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/rx8803",
        "files": {
            "//pkgs/drivers-bus/i2c/rx8803:rx8803": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/s35390a",
        "files": {
            "//pkgs/drivers-bus/i2c/s35390a:s35390a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/smb",
        "files": {
            "//pkgs/drivers-bus/i2c/smb:smb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/smbus",
        "files": {
            "//pkgs/drivers-bus/i2c/smbus:smbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/tca64xx",
        "files": {
            "//pkgs/drivers-bus/i2c/tca64xx:tca64xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/tmp461",
        "files": {
            "//pkgs/drivers-bus/i2c/tmp461:tmp461": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/i2c/w83793g",
        "files": {
            "//pkgs/drivers-bus/i2c/w83793g:w83793g": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/iavf",
        "files": {
            "//pkgs/drivers-net/iavf:iavf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/ibcore",
        "files": {
            "//pkgs/drivers-rdma/ibcore:ibcore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ice",
        "files": {
            "//pkgs/drivers-net/ice:ice": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ice_ddp",
        "files": {
            "//pkgs/drivers-net/ice_ddp:ice_ddp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ichwd",
        "files": {
            "//pkgs/drivers-platform/ichwd:ichwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ida",
        "files": {
            "//pkgs/drivers-storage/ida:ida": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_bridge",
        "files": {
            "//pkgs/net/if_bridge:if_bridge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/if_cgem",
        "files": {
            "//pkgs/drivers-net/if_cgem:if_cgem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_disc",
        "files": {
            "//pkgs/net/if_disc:if_disc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_edsc",
        "files": {
            "//pkgs/net/if_edsc:if_edsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_enc",
        "files": {
            "//pkgs/net/if_enc:if_enc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_epair",
        "files": {
            "//pkgs/net/if_epair:if_epair": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_geneve",
        "files": {
            "//pkgs/net/if_geneve:if_geneve": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_gif",
        "files": {
            "//pkgs/net/if_gif:if_gif": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_gre",
        "files": {
            "//pkgs/net/if_gre:if_gre": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/if_infiniband",
        "files": {
            "//pkgs/drivers-net/if_infiniband:if_infiniband": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_lagg",
        "files": {
            "//pkgs/net/if_lagg:if_lagg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_me",
        "files": {
            "//pkgs/net/if_me:if_me": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_ovpn",
        "files": {
            "//pkgs/net/if_ovpn:if_ovpn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_stf",
        "files": {
            "//pkgs/net/if_stf:if_stf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_tuntap",
        "files": {
            "//pkgs/net/if_tuntap:if_tuntap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_vlan",
        "files": {
            "//pkgs/net/if_vlan:if_vlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_vxlan",
        "files": {
            "//pkgs/net/if_vxlan:if_vxlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/if_wg",
        "files": {
            "//pkgs/net/if_wg:if_wg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/iflib",
        "files": {
            "//pkgs/drivers-net/iflib:iflib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/igc",
        "files": {
            "//pkgs/drivers-net/igc:igc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/imgact_binmisc",
        "files": {
            "//pkgs/sysutils/imgact_binmisc:imgact_binmisc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/intel_pmc",
        "files": {
            "//pkgs/drivers-platform/intel_pmc:intel_pmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/intelspi",
        "files": {
            "//pkgs/drivers-bus/intelspi:intelspi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/io",
        "files": {
            "//pkgs/drivers-platform/io:io": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ioat",
        "files": {
            "//pkgs/drivers-platform/ioat:ioat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ip6_mroute_mod",
        "files": {
            "//pkgs/net/ip6_mroute_mod:ip6_mroute_mod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ip_mroute_mod",
        "files": {
            "//pkgs/net/ip_mroute_mod:ip_mroute_mod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipdivert",
        "files": {
            "//pkgs/net/ipdivert:ipdivert": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfilter",
        "files": {
            "//pkgs/net/ipfilter:ipfilter": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfw-kmod",
        "files": {
            "//pkgs/net/ipfw-kmod:ipfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfw_nat",
        "files": {
            "//pkgs/net/ipfw_nat:ipfw_nat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfw_nat64",
        "files": {
            "//pkgs/net/ipfw_nat64:ipfw_nat64": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfw_nptv6",
        "files": {
            "//pkgs/net/ipfw_nptv6:ipfw_nptv6": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/ipfw_pmod",
        "files": {
            "//pkgs/net/ipfw_pmod:ipfw_pmod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ipmi",
        "files": {
            "//pkgs/drivers-platform/ipmi:ipmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ipmi/ipmi_linux",
        "files": {
            "//pkgs/drivers-platform/ipmi/ipmi_linux:ipmi_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/ipoib",
        "files": {
            "//pkgs/drivers-rdma/ipoib:ipoib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ips",
        "files": {
            "//pkgs/drivers-storage/ips:ips": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/ipsec",
        "files": {
            "//pkgs/security/ipsec:ipsec": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ipw",
        "files": {
            "//pkgs/drivers-wireless/ipw:ipw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ipwfw/ipw_bss",
        "files": {
            "//pkgs/drivers-wireless/ipwfw/ipw_bss:ipw_bss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ipwfw/ipw_ibss",
        "files": {
            "//pkgs/drivers-wireless/ipwfw/ipw_ibss:ipw_ibss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ipwfw/ipw_monitor",
        "files": {
            "//pkgs/drivers-wireless/ipwfw/ipw_monitor:ipw_monitor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/irdma",
        "files": {
            "//pkgs/drivers-rdma/irdma:irdma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/isci",
        "files": {
            "//pkgs/drivers-storage/isci:isci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/iscsi",
        "files": {
            "//pkgs/drivers-storage/iscsi:iscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/iser",
        "files": {
            "//pkgs/drivers-rdma/iser:iser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/isp",
        "files": {
            "//pkgs/drivers-storage/isp:isp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/isp_2400",
        "files": {
            "//pkgs/drivers-storage/ispfw/isp_2400:isp_2400": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/isp_2500",
        "files": {
            "//pkgs/drivers-storage/ispfw/isp_2500:isp_2500": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/isp_2600",
        "files": {
            "//pkgs/drivers-storage/ispfw/isp_2600:isp_2600": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/isp_2700",
        "files": {
            "//pkgs/drivers-storage/ispfw/isp_2700:isp_2700": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/isp_2800",
        "files": {
            "//pkgs/drivers-storage/ispfw/isp_2800:isp_2800": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ispfw/ispfw",
        "files": {
            "//pkgs/drivers-storage/ispfw/ispfw:ispfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/itwd",
        "files": {
            "//pkgs/drivers-platform/itwd:itwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwi",
        "files": {
            "//pkgs/drivers-wireless/iwi:iwi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwifw/iwi_bss",
        "files": {
            "//pkgs/drivers-wireless/iwifw/iwi_bss:iwi_bss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwifw/iwi_ibss",
        "files": {
            "//pkgs/drivers-wireless/iwifw/iwi_ibss:iwi_ibss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwifw/iwi_monitor",
        "files": {
            "//pkgs/drivers-wireless/iwifw/iwi_monitor:iwi_monitor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwlwifi",
        "files": {
            "//pkgs/drivers-wireless/iwlwifi:iwlwifi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwm",
        "files": {
            "//pkgs/drivers-wireless/iwm:iwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwn",
        "files": {
            "//pkgs/drivers-wireless/iwn:iwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn100",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn100:iwn100": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn1000",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn1000:iwn1000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn105",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn105:iwn105": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn135",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn135:iwn135": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn2000",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn2000:iwn2000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn2030",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn2030:iwn2030": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn4965",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn4965:iwn4965": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn5000",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn5000:iwn5000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn5150",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn5150:iwn5150": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn6000",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn6000:iwn6000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn6000g2a",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn6000g2a:iwn6000g2a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn6000g2b",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn6000g2b:iwn6000g2b": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwnfw/iwn6050",
        "files": {
            "//pkgs/drivers-wireless/iwnfw/iwn6050:iwn6050": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/iwx",
        "files": {
            "//pkgs/drivers-wireless/iwx:iwx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ix",
        "files": {
            "//pkgs/drivers-net/ix:ix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ixl",
        "files": {
            "//pkgs/drivers-net/ixl:ixl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ixv",
        "files": {
            "//pkgs/drivers-net/ixv:ixv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/jme",
        "files": {
            "//pkgs/drivers-net/jme:jme": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/kbdmux",
        "files": {
            "//pkgs/drivers-input/kbdmux:kbdmux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/khelp/h_ertt",
        "files": {
            "//pkgs/net/khelp/h_ertt:h_ertt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/krpc",
        "files": {
            "//pkgs/net/krpc:krpc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/ksyms",
        "files": {
            "//pkgs/sysutils/ksyms:ksyms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/devel/ktest/ktest",
        "files": {
            "//pkgs/devel/ktest/ktest:ktest": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/devel/ktest/ktest_example",
        "files": {
            "//pkgs/devel/ktest/ktest_example:ktest_example": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/devel/ktest/ktest_netlink_message_writer",
        "files": {
            "//pkgs/devel/ktest/ktest_netlink_message_writer:ktest_netlink_message_writer": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/devel/ktest/ktest_tcphpts",
        "files": {
            "//pkgs/devel/ktest/ktest_tcphpts:ktest_tcphpts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/lge",
        "files": {
            "//pkgs/drivers-net/lge:lge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/libalias",
        "files": {
            "//pkgs/net/libalias-kmod/libalias:libalias": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/dummy",
        "files": {
            "//pkgs/net/libalias-kmod/modules/dummy:dummy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/ftp",
        "files": {
            "//pkgs/net/libalias-kmod/modules/ftp:ftp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/irc",
        "files": {
            "//pkgs/net/libalias-kmod/modules/irc:irc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/nbt",
        "files": {
            "//pkgs/net/libalias-kmod/modules/nbt:nbt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/pptp",
        "files": {
            "//pkgs/net/libalias-kmod/modules/pptp:pptp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/skinny",
        "files": {
            "//pkgs/net/libalias-kmod/modules/skinny:skinny": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libalias-kmod/modules/smedia",
        "files": {
            "//pkgs/net/libalias-kmod/modules/smedia:smedia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/converters/libiconv",
        "files": {
            "//pkgs/converters/libiconv:libiconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/libmchain",
        "files": {
            "//pkgs/net/libmchain:libmchain": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/lindebugfs",
        "files": {
            "//pkgs/linux-compat/lindebugfs:lindebugfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/linprocfs",
        "files": {
            "//pkgs/linux-compat/linprocfs:linprocfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/linsysfs",
        "files": {
            "//pkgs/linux-compat/linsysfs:linsysfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/linux_common",
        "files": {
            "//pkgs/linux-compat/linux_common:linux_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/linux_ntsync",
        "files": {
            "//pkgs/linux-compat/linux_ntsync:linux_ntsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/linuxkpi",
        "files": {
            "//pkgs/linux-compat/linuxkpi:linuxkpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/linuxkpi_hdmi",
        "files": {
            "//pkgs/drivers-gpu/linuxkpi_hdmi:linuxkpi_hdmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/linuxkpi_video",
        "files": {
            "//pkgs/drivers-gpu/linuxkpi_video:linuxkpi_video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/linuxkpi_wlan",
        "files": {
            "//pkgs/drivers-wireless/linuxkpi_wlan:linuxkpi_wlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/lio",
        "files": {
            "//pkgs/drivers-net/lio:lio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/lpt",
        "files": {
            "//pkgs/drivers-serial/lpt:lpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_biba",
        "files": {
            "//pkgs/security/mac_biba:mac_biba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_bsdextended",
        "files": {
            "//pkgs/security/mac_bsdextended:mac_bsdextended": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_ddb",
        "files": {
            "//pkgs/security/mac_ddb:mac_ddb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_do",
        "files": {
            "//pkgs/security/mac_do:mac_do": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_ifoff",
        "files": {
            "//pkgs/security/mac_ifoff:mac_ifoff": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_ipacl",
        "files": {
            "//pkgs/security/mac_ipacl:mac_ipacl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_lomac",
        "files": {
            "//pkgs/security/mac_lomac:mac_lomac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_mls",
        "files": {
            "//pkgs/security/mac_mls:mac_mls": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_none",
        "files": {
            "//pkgs/security/mac_none:mac_none": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_ntpd",
        "files": {
            "//pkgs/security/mac_ntpd:mac_ntpd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_partition",
        "files": {
            "//pkgs/security/mac_partition:mac_partition": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_pimd",
        "files": {
            "//pkgs/security/mac_pimd:mac_pimd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_portacl",
        "files": {
            "//pkgs/security/mac_portacl:mac_portacl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_priority",
        "files": {
            "//pkgs/security/mac_priority:mac_priority": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_seeotheruids",
        "files": {
            "//pkgs/security/mac_seeotheruids:mac_seeotheruids": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_stub",
        "files": {
            "//pkgs/security/mac_stub:mac_stub": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_test",
        "files": {
            "//pkgs/security/mac_test:mac_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_veriexec_sha256",
        "files": {
            "//pkgs/security/mac_veriexec_sha256:mac_veriexec_sha256": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_veriexec_sha384",
        "files": {
            "//pkgs/security/mac_veriexec_sha384:mac_veriexec_sha384": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/mac_veriexec_sha512",
        "files": {
            "//pkgs/security/mac_veriexec_sha512:mac_veriexec_sha512": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/malo",
        "files": {
            "//pkgs/drivers-wireless/malo:malo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mana",
        "files": {
            "//pkgs/drivers-net/mana:mana": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/md",
        "files": {
            "//pkgs/drivers-storage/md:md": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mdio",
        "files": {
            "//pkgs/drivers-net/mdio:mdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/mem",
        "files": {
            "//pkgs/drivers-platform/mem:mem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mfi",
        "files": {
            "//pkgs/drivers-storage/mfi:mfi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mfi/mfi_linux",
        "files": {
            "//pkgs/drivers-storage/mfi/mfi_linux:mfi_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mfi/mfip",
        "files": {
            "//pkgs/drivers-storage/mfi/mfip:mfip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mgb",
        "files": {
            "//pkgs/drivers-net/mgb:mgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mii",
        "files": {
            "//pkgs/drivers-net/mii:mii": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/miiproxy",
        "files": {
            "//pkgs/drivers-net/miiproxy:miiproxy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlx",
        "files": {
            "//pkgs/drivers-rdma/mlx:mlx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlx4",
        "files": {
            "//pkgs/drivers-rdma/mlx4:mlx4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mlx4en",
        "files": {
            "//pkgs/drivers-net/mlx4en:mlx4en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlx4ib",
        "files": {
            "//pkgs/drivers-rdma/mlx4ib:mlx4ib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlx5",
        "files": {
            "//pkgs/drivers-rdma/mlx5:mlx5": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mlx5en",
        "files": {
            "//pkgs/drivers-net/mlx5en:mlx5en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlx5ib",
        "files": {
            "//pkgs/drivers-rdma/mlx5ib:mlx5ib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mlxfw",
        "files": {
            "//pkgs/drivers-rdma/mlxfw:mlxfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mmc",
        "files": {
            "//pkgs/drivers-storage/mmc:mmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mmcsd",
        "files": {
            "//pkgs/drivers-storage/mmcsd:mmcsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mpi3mr",
        "files": {
            "//pkgs/drivers-storage/mpi3mr:mpi3mr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mpr",
        "files": {
            "//pkgs/drivers-storage/mpr:mpr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mps",
        "files": {
            "//pkgs/drivers-storage/mps:mps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mpt",
        "files": {
            "//pkgs/drivers-storage/mpt:mpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/mqueue",
        "files": {
            "//pkgs/sysutils/mqueue:mqueue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mrsas",
        "files": {
            "//pkgs/drivers-storage/mrsas:mrsas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mrsas/mrsas_linux",
        "files": {
            "//pkgs/drivers-storage/mrsas/mrsas_linux:mrsas_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/msdosfs",
        "files": {
            "//pkgs/filesystems/msdosfs:msdosfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/msdosfs_iconv",
        "files": {
            "//pkgs/filesystems/msdosfs_iconv:msdosfs_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/msk",
        "files": {
            "//pkgs/drivers-net/msk:msk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/mthca",
        "files": {
            "//pkgs/drivers-rdma/mthca:mthca": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/mvs",
        "files": {
            "//pkgs/drivers-storage/mvs:mvs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/mwl",
        "files": {
            "//pkgs/drivers-wireless/mwl:mwl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/mwlfw",
        "files": {
            "//pkgs/drivers-wireless/mwlfw:mwlfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mxge/mxge",
        "files": {
            "//pkgs/drivers-net/mxge/mxge:mxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mxge/mxge_eth_z8e",
        "files": {
            "//pkgs/drivers-net/mxge/mxge_eth_z8e:mxge_eth_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mxge/mxge_ethp_z8e",
        "files": {
            "//pkgs/drivers-net/mxge/mxge_ethp_z8e:mxge_ethp_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mxge/mxge_rss_eth_z8e",
        "files": {
            "//pkgs/drivers-net/mxge/mxge_rss_eth_z8e:mxge_rss_eth_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/mxge/mxge_rss_ethp_z8e",
        "files": {
            "//pkgs/drivers-net/mxge/mxge_rss_ethp_z8e:mxge_rss_ethp_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/my",
        "files": {
            "//pkgs/drivers-net/my:my": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/nctgpio",
        "files": {
            "//pkgs/drivers-platform/nctgpio:nctgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/ncthwm",
        "files": {
            "//pkgs/drivers-platform/ncthwm:ncthwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/neta",
        "files": {
            "//pkgs/drivers-net/neta:neta": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/UI",
        "files": {
            "//pkgs/net/netgraph/UI:UI": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/async",
        "files": {
            "//pkgs/net/netgraph/async:async": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/bluetooth",
        "files": {
            "//pkgs/net/netgraph/bluetooth/bluetooth:bluetooth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/hci",
        "files": {
            "//pkgs/net/netgraph/bluetooth/hci:hci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/l2cap",
        "files": {
            "//pkgs/net/netgraph/bluetooth/l2cap:l2cap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/socket",
        "files": {
            "//pkgs/net/netgraph/bluetooth/socket:socket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/ubt",
        "files": {
            "//pkgs/net/netgraph/bluetooth/ubt:ubt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bluetooth/ubtbcmfw",
        "files": {
            "//pkgs/net/netgraph/bluetooth/ubtbcmfw:ubtbcmfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bpf",
        "files": {
            "//pkgs/net/netgraph/bpf:bpf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/bridge",
        "files": {
            "//pkgs/net/netgraph/bridge:bridge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/car",
        "files": {
            "//pkgs/net/netgraph/car:car": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/checksum",
        "files": {
            "//pkgs/net/netgraph/checksum:checksum": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/cisco",
        "files": {
            "//pkgs/net/netgraph/cisco:cisco": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/deflate",
        "files": {
            "//pkgs/net/netgraph/deflate:deflate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/device",
        "files": {
            "//pkgs/net/netgraph/device:device": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/echo",
        "files": {
            "//pkgs/net/netgraph/echo:echo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/eiface",
        "files": {
            "//pkgs/net/netgraph/eiface:eiface": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/etf",
        "files": {
            "//pkgs/net/netgraph/etf:etf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ether",
        "files": {
            "//pkgs/net/netgraph/ether:ether": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ether_echo",
        "files": {
            "//pkgs/net/netgraph/ether_echo:ether_echo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/frame_relay",
        "files": {
            "//pkgs/net/netgraph/frame_relay:frame_relay": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/gif",
        "files": {
            "//pkgs/net/netgraph/gif:gif": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/gif_demux",
        "files": {
            "//pkgs/net/netgraph/gif_demux:gif_demux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/hole",
        "files": {
            "//pkgs/net/netgraph/hole:hole": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/hub",
        "files": {
            "//pkgs/net/netgraph/hub:hub": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/iface",
        "files": {
            "//pkgs/net/netgraph/iface:iface": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ip_input",
        "files": {
            "//pkgs/net/netgraph/ip_input:ip_input": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ipfw",
        "files": {
            "//pkgs/net/netgraph/ipfw:ipfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ksocket",
        "files": {
            "//pkgs/net/netgraph/ksocket:ksocket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/l2tp",
        "files": {
            "//pkgs/net/netgraph/l2tp:l2tp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/lmi",
        "files": {
            "//pkgs/net/netgraph/lmi:lmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/macfilter",
        "files": {
            "//pkgs/net/netgraph/macfilter:macfilter": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/mppc",
        "files": {
            "//pkgs/net/netgraph/mppc:mppc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/nat",
        "files": {
            "//pkgs/net/netgraph/nat:nat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/netflow",
        "files": {
            "//pkgs/net/netgraph/netflow:netflow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/netgraph",
        "files": {
            "//pkgs/net/netgraph/netgraph:netgraph": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/one2many",
        "files": {
            "//pkgs/net/netgraph/one2many:one2many": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/patch",
        "files": {
            "//pkgs/net/netgraph/patch:patch": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/pipe",
        "files": {
            "//pkgs/net/netgraph/pipe:pipe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/ppp",
        "files": {
            "//pkgs/net/netgraph/ppp:ppp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/pppoe",
        "files": {
            "//pkgs/net/netgraph/pppoe:pppoe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/pptpgre",
        "files": {
            "//pkgs/net/netgraph/pptpgre:pptpgre": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/pred1",
        "files": {
            "//pkgs/net/netgraph/pred1:pred1": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/rfc1490",
        "files": {
            "//pkgs/net/netgraph/rfc1490:rfc1490": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/sample",
        "files": {
            "//pkgs/net/netgraph/sample:sample": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/socket",
        "files": {
            "//pkgs/net/netgraph/socket:socket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/source",
        "files": {
            "//pkgs/net/netgraph/source:source": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/split",
        "files": {
            "//pkgs/net/netgraph/split:split": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/tag",
        "files": {
            "//pkgs/net/netgraph/tag:tag": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/tcpmss",
        "files": {
            "//pkgs/net/netgraph/tcpmss:tcpmss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/tee",
        "files": {
            "//pkgs/net/netgraph/tee:tee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/tty",
        "files": {
            "//pkgs/net/netgraph/tty:tty": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/vjc",
        "files": {
            "//pkgs/net/netgraph/vjc:vjc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/vlan",
        "files": {
            "//pkgs/net/netgraph/vlan:vlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netgraph/vlan_rotate",
        "files": {
            "//pkgs/net/netgraph/vlan_rotate:vlan_rotate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/netlink",
        "files": {
            "//pkgs/net/netlink:netlink": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/nfe",
        "files": {
            "//pkgs/drivers-net/nfe:nfe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfscl",
        "files": {
            "//pkgs/filesystems/nfscl:nfscl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfsclrdma",
        "files": {
            "//pkgs/filesystems/nfsclrdma:nfsclrdma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfscommon",
        "files": {
            "//pkgs/filesystems/nfscommon:nfscommon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfsd",
        "files": {
            "//pkgs/filesystems/nfsd:nfsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfslockd",
        "files": {
            "//pkgs/filesystems/nfslockd:nfslockd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nfssvc",
        "files": {
            "//pkgs/filesystems/nfssvc:nfssvc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/nge",
        "files": {
            "//pkgs/drivers-net/nge:nge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/nlsysevent",
        "files": {
            "//pkgs/net/nlsysevent:nlsysevent": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/nmdm",
        "files": {
            "//pkgs/drivers-serial/nmdm:nmdm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/if_ntb",
        "files": {
            "//pkgs/drivers-bus/ntb/if_ntb:if_ntb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb:ntb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb_hw_amd",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb_hw_amd:ntb_hw_amd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb_hw_intel",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb_hw_intel:ntb_hw_intel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb_hw_plx",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb_hw_plx:ntb_hw_plx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb_tool",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb_tool:ntb_tool": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ntb/ntb_transport",
        "files": {
            "//pkgs/drivers-bus/ntb/ntb_transport:ntb_transport": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/linux-compat/ntsync",
        "files": {
            "//pkgs/linux-compat/ntsync:ntsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/nullfs",
        "files": {
            "//pkgs/filesystems/nullfs:nullfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvd",
        "files": {
            "//pkgs/drivers-storage/nvd:nvd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvdimm",
        "files": {
            "//pkgs/drivers-storage/nvdimm:nvdimm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvme",
        "files": {
            "//pkgs/drivers-storage/nvme:nvme": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvmf/nvmf",
        "files": {
            "//pkgs/drivers-storage/nvmf/nvmf:nvmf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvmf/nvmf_tcp",
        "files": {
            "//pkgs/drivers-storage/nvmf/nvmf_tcp:nvmf_tcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvmf/nvmf_transport",
        "files": {
            "//pkgs/drivers-storage/nvmf/nvmf_transport:nvmf_transport": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/nvmf/nvmft",
        "files": {
            "//pkgs/drivers-storage/nvmf/nvmft:nvmft": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/nvram",
        "files": {
            "//pkgs/drivers-platform/nvram:nvram": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/oce",
        "files": {
            "//pkgs/drivers-net/oce:oce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ocs_fc",
        "files": {
            "//pkgs/drivers-storage/ocs_fc:ocs_fc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/opensolaris",
        "files": {
            "//pkgs/filesystems/opensolaris:opensolaris": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/otus",
        "files": {
            "//pkgs/drivers-wireless/otus:otus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/otusfw/otusfw_init",
        "files": {
            "//pkgs/drivers-wireless/otusfw/otusfw_init:otusfw_init": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/otusfw/otusfw_main",
        "files": {
            "//pkgs/drivers-wireless/otusfw/otusfw_main:otusfw_main": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ow/ow",
        "files": {
            "//pkgs/drivers-bus/ow/ow:ow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ow/ow_temp",
        "files": {
            "//pkgs/drivers-bus/ow/ow_temp:ow_temp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/ow/owc",
        "files": {
            "//pkgs/drivers-bus/ow/owc:owc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/p2sb",
        "files": {
            "//pkgs/drivers-platform/p2sb:p2sb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/p9fs",
        "files": {
            "//pkgs/filesystems/p9fs:p9fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/padlock",
        "files": {
            "//pkgs/drivers-crypto/padlock:padlock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/padlock_rng",
        "files": {
            "//pkgs/drivers-crypto/padlock_rng:padlock_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/pcfclock",
        "files": {
            "//pkgs/drivers-serial/pcfclock:pcfclock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/pchtherm",
        "files": {
            "//pkgs/drivers-platform/pchtherm:pchtherm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/pf-kmod",
        "files": {
            "//pkgs/net/pf-kmod:pf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/pflog",
        "files": {
            "//pkgs/net/pflog:pflog": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/pflow",
        "files": {
            "//pkgs/net/pflow:pflow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/pfsync",
        "files": {
            "//pkgs/net/pfsync:pfsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/plip",
        "files": {
            "//pkgs/net/plip:plip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/pms",
        "files": {
            "//pkgs/drivers-input/pms:pms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ppbus",
        "files": {
            "//pkgs/drivers-serial/ppbus:ppbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ppc",
        "files": {
            "//pkgs/drivers-serial/ppc:ppc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ppi",
        "files": {
            "//pkgs/drivers-serial/ppi:ppi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/pps",
        "files": {
            "//pkgs/drivers-platform/pps:pps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/procfs",
        "files": {
            "//pkgs/filesystems/procfs:procfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/proto",
        "files": {
            "//pkgs/drivers-platform/proto:proto": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/pseudofs",
        "files": {
            "//pkgs/filesystems/pseudofs:pseudofs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/pt",
        "files": {
            "//pkgs/drivers-platform/pt:pt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/pty",
        "files": {
            "//pkgs/drivers-serial/pty:pty": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/puc",
        "files": {
            "//pkgs/drivers-serial/puc:puc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/pwm/pwm_backlight",
        "files": {
            "//pkgs/drivers-bus/pwm/pwm_backlight:pwm_backlight": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/pwm/pwmbus",
        "files": {
            "//pkgs/drivers-bus/pwm/pwmbus:pwmbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/pwm/pwmc",
        "files": {
            "//pkgs/drivers-bus/pwm/pwmc:pwmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat/qat",
        "files": {
            "//pkgs/drivers-crypto/qat/qat:qat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat/qat_api",
        "files": {
            "//pkgs/drivers-crypto/qat/qat_api:qat_api": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat/qat_common",
        "files": {
            "//pkgs/drivers-crypto/qat/qat_common:qat_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat/qat_hw",
        "files": {
            "//pkgs/drivers-crypto/qat/qat_hw:qat_hw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat_c2xxx",
        "files": {
            "//pkgs/drivers-crypto/qat_c2xxx:qat_c2xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qat_c2xxxfw",
        "files": {
            "//pkgs/drivers-crypto/qat_c2xxxfw:qat_c2xxxfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_200xx",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_200xx:qat_200xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_4xxx",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_4xxx:qat_4xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_c3xxx",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_c3xxx:qat_c3xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_c4xxx",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_c4xxx:qat_c4xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_c62x",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_c62x:qat_c62x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/qatfw/qat_dh895xcc",
        "files": {
            "//pkgs/drivers-crypto/qatfw/qat_dh895xcc:qat_dh895xcc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlnx/qlnxe",
        "files": {
            "//pkgs/drivers-net/qlnx/qlnxe:qlnxe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlnx/qlnxev",
        "files": {
            "//pkgs/drivers-net/qlnx/qlnxev:qlnxev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlnx/qlnxr",
        "files": {
            "//pkgs/drivers-net/qlnx/qlnxr:qlnxr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlxgb",
        "files": {
            "//pkgs/drivers-net/qlxgb:qlxgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlxgbe",
        "files": {
            "//pkgs/drivers-net/qlxgbe:qlxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/qlxge",
        "files": {
            "//pkgs/drivers-net/qlxge:qlxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ral",
        "files": {
            "//pkgs/drivers-wireless/ral:ral": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ralfw/rt2561",
        "files": {
            "//pkgs/drivers-wireless/ralfw/rt2561:rt2561": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ralfw/rt2561s",
        "files": {
            "//pkgs/drivers-wireless/ralfw/rt2561s:rt2561s": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ralfw/rt2661",
        "files": {
            "//pkgs/drivers-wireless/ralfw/rt2661:rt2661": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/ralfw/rt2860",
        "files": {
            "//pkgs/drivers-wireless/ralfw/rt2860:rt2860": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/random_fortuna",
        "files": {
            "//pkgs/security/random_fortuna:random_fortuna": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/random_other",
        "files": {
            "//pkgs/security/random_other:random_other": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/rc4",
        "files": {
            "//pkgs/security/rc4:rc4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rccgpio",
        "files": {
            "//pkgs/drivers-platform/rccgpio:rccgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-rdma/rdma/krping",
        "files": {
            "//pkgs/drivers-rdma/rdma/krping:krping": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/rdrand_rng",
        "files": {
            "//pkgs/drivers-crypto/rdrand_rng:rdrand_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/rdseed_rng",
        "files": {
            "//pkgs/drivers-crypto/rdseed_rng:rdseed_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/re",
        "files": {
            "//pkgs/drivers-net/re:re": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/rge",
        "files": {
            "//pkgs/drivers-net/rge:rge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/rl",
        "files": {
            "//pkgs/drivers-net/rl:rl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/security/rndtest",
        "files": {
            "//pkgs/security/rndtest:rndtest": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rockchip/rk805",
        "files": {
            "//pkgs/drivers-platform/rockchip/rk805:rk805": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rockchip/rk808",
        "files": {
            "//pkgs/drivers-platform/rockchip/rk808:rk808": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rockchip/rk_dwmmc",
        "files": {
            "//pkgs/drivers-platform/rockchip/rk_dwmmc:rk_dwmmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rockchip/rk_i2c",
        "files": {
            "//pkgs/drivers-platform/rockchip/rk_i2c:rk_i2c": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/rockchip/rk_spi",
        "files": {
            "//pkgs/drivers-platform/rockchip/rk_spi:rk_spi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/rtsx",
        "files": {
            "//pkgs/drivers-storage/rtsx:rtsx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtw88",
        "files": {
            "//pkgs/drivers-wireless/rtw88:rtw88": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtw89",
        "files": {
            "//pkgs/drivers-wireless/rtw89:rtw89": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwn",
        "files": {
            "//pkgs/drivers-wireless/rtwn:rtwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwn_pci",
        "files": {
            "//pkgs/drivers-wireless/rtwn_pci:rtwn_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwn_usb",
        "files": {
            "//pkgs/drivers-wireless/rtwn_usb:rtwn_usb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8188ee",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8188ee:rtwnrtl8188ee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8188eu",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8188eu:rtwnrtl8188eu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8188fu",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8188fu:rtwnrtl8188fu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cE",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cE:rtwnrtl8192cE": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cEB",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cEB:rtwnrtl8192cEB": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cT",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cT:rtwnrtl8192cT": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cU",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8192cU:rtwnrtl8192cU": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8192eu",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8192eu:rtwnrtl8192eu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8723bu",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8723bu:rtwnrtl8723bu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8812au",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8812au:rtwnrtl8812au": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/rtwnfw/rtwnrtl8821au",
        "files": {
            "//pkgs/drivers-wireless/rtwnfw/rtwnrtl8821au:rtwnrtl8821au": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/s3",
        "files": {
            "//pkgs/drivers-gpu/s3:s3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/safe",
        "files": {
            "//pkgs/drivers-crypto/safe:safe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/safexcel",
        "files": {
            "//pkgs/drivers-crypto/safexcel:safexcel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sbni",
        "files": {
            "//pkgs/drivers-net/sbni:sbni": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/scc",
        "files": {
            "//pkgs/drivers-serial/scc:scc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/sctp",
        "files": {
            "//pkgs/net/sctp:sctp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sdhci",
        "files": {
            "//pkgs/drivers-storage/sdhci:sdhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sdhci_acpi",
        "files": {
            "//pkgs/drivers-storage/sdhci_acpi:sdhci_acpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sdhci_fdt",
        "files": {
            "//pkgs/drivers-storage/sdhci_fdt:sdhci_fdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sdhci_pci",
        "files": {
            "//pkgs/drivers-storage/sdhci_pci:sdhci_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sdio",
        "files": {
            "//pkgs/drivers-storage/sdio:sdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/sem",
        "files": {
            "//pkgs/sysutils/sem:sem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/send",
        "files": {
            "//pkgs/net/send:send": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sff",
        "files": {
            "//pkgs/drivers-net/sff:sff": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sfxge",
        "files": {
            "//pkgs/drivers-net/sfxge:sfxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sge",
        "files": {
            "//pkgs/drivers-net/sge:sge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/sgx",
        "files": {
            "//pkgs/drivers-crypto/sgx:sgx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/sgx_linux",
        "files": {
            "//pkgs/drivers-crypto/sgx_linux:sgx_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/siftr",
        "files": {
            "//pkgs/net/siftr:siftr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/siis",
        "files": {
            "//pkgs/drivers-storage/siis:siis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sis",
        "files": {
            "//pkgs/drivers-net/sis:sis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sk",
        "files": {
            "//pkgs/drivers-net/sk:sk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/smartpqi",
        "files": {
            "//pkgs/drivers-storage/smartpqi:smartpqi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/smbfs",
        "files": {
            "//pkgs/filesystems/smbfs:smbfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/snp",
        "files": {
            "//pkgs/net/snp:snp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/als4000",
        "files": {
            "//pkgs/drivers-sound/sound/driver/als4000:als4000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/atiixp",
        "files": {
            "//pkgs/drivers-sound/sound/driver/atiixp:atiixp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/cmi",
        "files": {
            "//pkgs/drivers-sound/sound/driver/cmi:cmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/cs4281",
        "files": {
            "//pkgs/drivers-sound/sound/driver/cs4281:cs4281": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/csa",
        "files": {
            "//pkgs/drivers-sound/sound/driver/csa:csa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/driver",
        "files": {
            "//pkgs/drivers-sound/sound/driver/driver:driver": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/dummy",
        "files": {
            "//pkgs/drivers-sound/sound/driver/dummy:dummy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/emu10k1",
        "files": {
            "//pkgs/drivers-sound/sound/driver/emu10k1:emu10k1": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/emu10kx",
        "files": {
            "//pkgs/drivers-sound/sound/driver/emu10kx:emu10kx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/envy24",
        "files": {
            "//pkgs/drivers-sound/sound/driver/envy24:envy24": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/envy24ht",
        "files": {
            "//pkgs/drivers-sound/sound/driver/envy24ht:envy24ht": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/es137x",
        "files": {
            "//pkgs/drivers-sound/sound/driver/es137x:es137x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/fm801",
        "files": {
            "//pkgs/drivers-sound/sound/driver/fm801:fm801": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/hda",
        "files": {
            "//pkgs/drivers-sound/sound/driver/hda:hda": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/hdsp",
        "files": {
            "//pkgs/drivers-sound/sound/driver/hdsp:hdsp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/hdspe",
        "files": {
            "//pkgs/drivers-sound/sound/driver/hdspe:hdspe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/ich",
        "files": {
            "//pkgs/drivers-sound/sound/driver/ich:ich": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/maestro3",
        "files": {
            "//pkgs/drivers-sound/sound/driver/maestro3:maestro3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/neomagic",
        "files": {
            "//pkgs/drivers-sound/sound/driver/neomagic:neomagic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/solo",
        "files": {
            "//pkgs/drivers-sound/sound/driver/solo:solo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/spicds",
        "files": {
            "//pkgs/drivers-sound/sound/driver/spicds:spicds": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/t4dwave",
        "files": {
            "//pkgs/drivers-sound/sound/driver/t4dwave:t4dwave": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/uaudio",
        "files": {
            "//pkgs/drivers-sound/sound/driver/uaudio:uaudio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/via8233",
        "files": {
            "//pkgs/drivers-sound/sound/driver/via8233:via8233": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/via82c686",
        "files": {
            "//pkgs/drivers-sound/sound/driver/via82c686:via82c686": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/driver/vibes",
        "files": {
            "//pkgs/drivers-sound/sound/driver/vibes:vibes": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/sound/sound",
        "files": {
            "//pkgs/drivers-sound/sound/sound:sound": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/spe",
        "files": {
            "//pkgs/drivers-platform/spe:spe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-sound/speaker",
        "files": {
            "//pkgs/drivers-sound/speaker:speaker": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/spi/at45d",
        "files": {
            "//pkgs/drivers-bus/spi/at45d:at45d": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/spi/atopcase",
        "files": {
            "//pkgs/drivers-bus/spi/atopcase:atopcase": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/spi/mx25l",
        "files": {
            "//pkgs/drivers-bus/spi/mx25l:mx25l": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/spi/spibus",
        "files": {
            "//pkgs/drivers-bus/spi/spibus:spibus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/spigen",
        "files": {
            "//pkgs/drivers-bus/spigen:spigen": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/splash/bmp",
        "files": {
            "//pkgs/drivers-gpu/splash/bmp:bmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/splash/pcx",
        "files": {
            "//pkgs/drivers-gpu/splash/pcx:pcx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/splash/txt",
        "files": {
            "//pkgs/drivers-gpu/splash/txt:txt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ste",
        "files": {
            "//pkgs/drivers-net/ste:ste": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/stge",
        "files": {
            "//pkgs/drivers-net/stge:stge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/sume",
        "files": {
            "//pkgs/drivers-net/sume:sume": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/superio",
        "files": {
            "//pkgs/drivers-bus/superio:superio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/sym",
        "files": {
            "//pkgs/drivers-storage/sym:sym": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/beastie",
        "files": {
            "//pkgs/drivers-gpu/syscons/beastie:beastie": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/blank",
        "files": {
            "//pkgs/drivers-gpu/syscons/blank:blank": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/daemon",
        "files": {
            "//pkgs/drivers-gpu/syscons/daemon:daemon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/dragon",
        "files": {
            "//pkgs/drivers-gpu/syscons/dragon:dragon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/fade",
        "files": {
            "//pkgs/drivers-gpu/syscons/fade:fade": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/fire",
        "files": {
            "//pkgs/drivers-gpu/syscons/fire:fire": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/green",
        "files": {
            "//pkgs/drivers-gpu/syscons/green:green": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/logo",
        "files": {
            "//pkgs/drivers-gpu/syscons/logo:logo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/plasma",
        "files": {
            "//pkgs/drivers-gpu/syscons/plasma:plasma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/rain",
        "files": {
            "//pkgs/drivers-gpu/syscons/rain:rain": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/snake",
        "files": {
            "//pkgs/drivers-gpu/syscons/snake:snake": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/star",
        "files": {
            "//pkgs/drivers-gpu/syscons/star:star": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/syscons/warp",
        "files": {
            "//pkgs/drivers-gpu/syscons/warp:warp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/sysvipc/sysvmsg",
        "files": {
            "//pkgs/sysutils/sysvipc/sysvmsg:sysvmsg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/sysvipc/sysvsem",
        "files": {
            "//pkgs/sysutils/sysvipc/sysvsem:sysvsem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/sysutils/sysvipc/sysvshm",
        "files": {
            "//pkgs/sysutils/sysvipc/sysvshm:sysvshm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/tarfs",
        "files": {
            "//pkgs/filesystems/tarfs:tarfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/tcp/bbr",
        "files": {
            "//pkgs/net/tcp/bbr:bbr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/tcp/hpts",
        "files": {
            "//pkgs/net/tcp/hpts:hpts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/tcp/rack",
        "files": {
            "//pkgs/net/tcp/rack:rack": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/tcp/tcpmd5",
        "files": {
            "//pkgs/net/tcp/tcpmd5:tcpmd5": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tests/fib_lookup",
        "files": {
            "//pkgs/drivers/tests/fib_lookup:fib_lookup": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tests/framework",
        "files": {
            "//pkgs/drivers/tests/framework:framework": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/tglhgpio",
        "files": {
            "//pkgs/drivers-platform/tglhgpio:tglhgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/thunderbolt",
        "files": {
            "//pkgs/drivers-bus/thunderbolt:thunderbolt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/ti",
        "files": {
            "//pkgs/drivers-net/ti:ti": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/tmpfs",
        "files": {
            "//pkgs/filesystems/tmpfs:tmpfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/toecore",
        "files": {
            "//pkgs/drivers-net/toecore:toecore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-crypto/tpm",
        "files": {
            "//pkgs/drivers-crypto/tpm:tpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/tws",
        "files": {
            "//pkgs/drivers-storage/tws:tws": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/uart",
        "files": {
            "//pkgs/drivers-serial/uart:uart": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ubser",
        "files": {
            "//pkgs/drivers-serial/ubser:ubser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/uchcom",
        "files": {
            "//pkgs/drivers-serial/uchcom:uchcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ucycom",
        "files": {
            "//pkgs/drivers-serial/ucycom:ucycom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/udf",
        "files": {
            "//pkgs/filesystems/udf:udf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/udf_iconv",
        "files": {
            "//pkgs/filesystems/udf_iconv:udf_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-serial/ufintek",
        "files": {
            "//pkgs/drivers-serial/ufintek:ufintek": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/ufs",
        "files": {
            "//pkgs/filesystems/ufs:ufs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/ufshci",
        "files": {
            "//pkgs/drivers-storage/ufshci:ufshci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/uinput",
        "files": {
            "//pkgs/drivers-input/uinput:uinput": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/filesystems/unionfs",
        "files": {
            "//pkgs/filesystems/unionfs:unionfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/atp",
        "files": {
            "//pkgs/drivers-bus/usb/atp:atp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/aue",
        "files": {
            "//pkgs/drivers-bus/usb/aue:aue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/axe",
        "files": {
            "//pkgs/drivers-bus/usb/axe:axe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/axge",
        "files": {
            "//pkgs/drivers-bus/usb/axge:axge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/bcm2838_xhci",
        "files": {
            "//pkgs/drivers-bus/usb/bcm2838_xhci:bcm2838_xhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/cdce",
        "files": {
            "//pkgs/drivers-bus/usb/cdce:cdce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/cdceem",
        "files": {
            "//pkgs/drivers-bus/usb/cdceem:cdceem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/cfumass",
        "files": {
            "//pkgs/drivers-bus/usb/cfumass:cfumass": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/cp2112",
        "files": {
            "//pkgs/drivers-bus/usb/cp2112:cp2112": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/cue",
        "files": {
            "//pkgs/drivers-bus/usb/cue:cue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ehci",
        "files": {
            "//pkgs/drivers-bus/usb/ehci:ehci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/g_audio",
        "files": {
            "//pkgs/drivers-bus/usb/g_audio:g_audio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/g_keyboard",
        "files": {
            "//pkgs/drivers-bus/usb/g_keyboard:g_keyboard": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/g_modem",
        "files": {
            "//pkgs/drivers-bus/usb/g_modem:g_modem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/g_mouse",
        "files": {
            "//pkgs/drivers-bus/usb/g_mouse:g_mouse": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/i2ctinyusb",
        "files": {
            "//pkgs/drivers-bus/usb/i2ctinyusb:i2ctinyusb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ipheth",
        "files": {
            "//pkgs/drivers-bus/usb/ipheth:ipheth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/kue",
        "files": {
            "//pkgs/drivers-bus/usb/kue:kue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/mos",
        "files": {
            "//pkgs/drivers-bus/usb/mos:mos": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/mtw",
        "files": {
            "//pkgs/drivers-bus/usb/mtw:mtw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/muge",
        "files": {
            "//pkgs/drivers-bus/usb/muge:muge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ohci",
        "files": {
            "//pkgs/drivers-bus/usb/ohci:ohci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/quirk",
        "files": {
            "//pkgs/drivers-bus/usb/quirk:quirk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/rsu",
        "files": {
            "//pkgs/drivers-bus/usb/rsu:rsu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/rsufw/rsurtl8712fw",
        "files": {
            "//pkgs/drivers-bus/usb/rsufw/rsurtl8712fw:rsurtl8712fw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/rue",
        "files": {
            "//pkgs/drivers-bus/usb/rue:rue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/rum",
        "files": {
            "//pkgs/drivers-bus/usb/rum:rum": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/run",
        "files": {
            "//pkgs/drivers-bus/usb/run:run": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/runfw",
        "files": {
            "//pkgs/drivers-bus/usb/runfw:runfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/smsc",
        "files": {
            "//pkgs/drivers-bus/usb/smsc:smsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/template",
        "files": {
            "//pkgs/drivers-bus/usb/template:template": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/u3g",
        "files": {
            "//pkgs/drivers-bus/usb/u3g:u3g": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uacpi",
        "files": {
            "//pkgs/drivers-bus/usb/uacpi:uacpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uark",
        "files": {
            "//pkgs/drivers-bus/usb/uark:uark": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uath",
        "files": {
            "//pkgs/drivers-bus/usb/uath:uath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ubsa",
        "files": {
            "//pkgs/drivers-bus/usb/ubsa:ubsa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ubser",
        "files": {
            "//pkgs/drivers-bus/usb/ubser:ubser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uchcom",
        "files": {
            "//pkgs/drivers-bus/usb/uchcom:uchcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ucom",
        "files": {
            "//pkgs/drivers-bus/usb/ucom:ucom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ucycom",
        "files": {
            "//pkgs/drivers-bus/usb/ucycom:ucycom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/udav",
        "files": {
            "//pkgs/drivers-bus/usb/udav:udav": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/udbc",
        "files": {
            "//pkgs/drivers-bus/usb/udbc:udbc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/udbp",
        "files": {
            "//pkgs/drivers-bus/usb/udbp:udbp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/udl",
        "files": {
            "//pkgs/drivers-bus/usb/udl:udl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uep",
        "files": {
            "//pkgs/drivers-bus/usb/uep:uep": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uether",
        "files": {
            "//pkgs/drivers-bus/usb/uether:uether": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ufoma",
        "files": {
            "//pkgs/drivers-bus/usb/ufoma:ufoma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uftdi",
        "files": {
            "//pkgs/drivers-bus/usb/uftdi:uftdi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ugensa",
        "files": {
            "//pkgs/drivers-bus/usb/ugensa:ugensa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ugold",
        "files": {
            "//pkgs/drivers-bus/usb/ugold:ugold": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uhci",
        "files": {
            "//pkgs/drivers-bus/usb/uhci:uhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uhid",
        "files": {
            "//pkgs/drivers-bus/usb/uhid:uhid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uhid_snes",
        "files": {
            "//pkgs/drivers-bus/usb/uhid_snes:uhid_snes": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uhso",
        "files": {
            "//pkgs/drivers-bus/usb/uhso:uhso": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uipaq",
        "files": {
            "//pkgs/drivers-bus/usb/uipaq:uipaq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ukbd",
        "files": {
            "//pkgs/drivers-bus/usb/ukbd:ukbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uled",
        "files": {
            "//pkgs/drivers-bus/usb/uled:uled": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ulpt",
        "files": {
            "//pkgs/drivers-bus/usb/ulpt:ulpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umass",
        "files": {
            "//pkgs/drivers-bus/usb/umass:umass": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umb",
        "files": {
            "//pkgs/drivers-bus/usb/umb:umb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umcs",
        "files": {
            "//pkgs/drivers-bus/usb/umcs:umcs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umct",
        "files": {
            "//pkgs/drivers-bus/usb/umct:umct": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umodem",
        "files": {
            "//pkgs/drivers-bus/usb/umodem:umodem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/umoscom",
        "files": {
            "//pkgs/drivers-bus/usb/umoscom:umoscom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ums",
        "files": {
            "//pkgs/drivers-bus/usb/ums:ums": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/upgt",
        "files": {
            "//pkgs/drivers-bus/usb/upgt:upgt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uplcom",
        "files": {
            "//pkgs/drivers-bus/usb/uplcom:uplcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ural",
        "files": {
            "//pkgs/drivers-bus/usb/ural:ural": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/ure",
        "files": {
            "//pkgs/drivers-bus/usb/ure:ure": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/urio",
        "files": {
            "//pkgs/drivers-bus/usb/urio:urio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/urndis",
        "files": {
            "//pkgs/drivers-bus/usb/urndis:urndis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/urtw",
        "files": {
            "//pkgs/drivers-bus/usb/urtw:urtw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/usb",
        "files": {
            "//pkgs/drivers-bus/usb/usb:usb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/usbhid",
        "files": {
            "//pkgs/drivers-bus/usb/usbhid:usbhid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/usfs",
        "files": {
            "//pkgs/drivers-bus/usb/usfs:usfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/usie",
        "files": {
            "//pkgs/drivers-bus/usb/usie:usie": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uslcom",
        "files": {
            "//pkgs/drivers-bus/usb/uslcom:uslcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uvideo",
        "files": {
            "//pkgs/drivers-bus/usb/uvideo:uvideo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uvisor",
        "files": {
            "//pkgs/drivers-bus/usb/uvisor:uvisor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/uvscom",
        "files": {
            "//pkgs/drivers-bus/usb/uvscom:uvscom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/wmt",
        "files": {
            "//pkgs/drivers-bus/usb/wmt:wmt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/wsp",
        "files": {
            "//pkgs/drivers-bus/usb/wsp:wsp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/xhci",
        "files": {
            "//pkgs/drivers-bus/usb/xhci:xhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/usb/zyd",
        "files": {
            "//pkgs/drivers-bus/usb/zyd:zyd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/vesa",
        "files": {
            "//pkgs/drivers-gpu/vesa:vesa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-bus/vf_i2c",
        "files": {
            "//pkgs/drivers-bus/vf_i2c:vf_i2c": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vge",
        "files": {
            "//pkgs/drivers-net/vge:vge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/viawd",
        "files": {
            "//pkgs/drivers-platform/viawd:viawd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/video",
        "files": {
            "//pkgs/drivers-gpu/video:video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/videomode",
        "files": {
            "//pkgs/drivers-gpu/videomode:videomode": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/balloon",
        "files": {
            "//pkgs/drivers-virt/virtio/balloon:balloon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/block",
        "files": {
            "//pkgs/drivers-virt/virtio/block:block": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/console",
        "files": {
            "//pkgs/drivers-virt/virtio/console:console": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/network",
        "files": {
            "//pkgs/drivers-virt/virtio/network:network": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/p9fs",
        "files": {
            "//pkgs/drivers-virt/virtio/p9fs:p9fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/pci",
        "files": {
            "//pkgs/drivers-virt/virtio/pci:pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/random",
        "files": {
            "//pkgs/drivers-virt/virtio/random:random": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/scsi",
        "files": {
            "//pkgs/drivers-virt/virtio/scsi:scsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/virtio/virtio",
        "files": {
            "//pkgs/drivers-virt/virtio/virtio:virtio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-input/vkbd",
        "files": {
            "//pkgs/drivers-input/vkbd:vkbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-storage/vmd",
        "files": {
            "//pkgs/drivers-storage/vmd:vmd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/vmware/pvscsi",
        "files": {
            "//pkgs/drivers-virt/vmware/pvscsi:pvscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/vmware/vmci",
        "files": {
            "//pkgs/drivers-virt/vmware/vmci:vmci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-virt/vmware/vmxnet3",
        "files": {
            "//pkgs/drivers-virt/vmware/vmxnet3:vmxnet3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vnic/mrmlbus",
        "files": {
            "//pkgs/drivers-net/vnic/mrmlbus:mrmlbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vnic/thunder_bgx",
        "files": {
            "//pkgs/drivers-net/vnic/thunder_bgx:thunder_bgx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vnic/thunder_mdio",
        "files": {
            "//pkgs/drivers-net/vnic/thunder_mdio:thunder_mdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vnic/vnicpf",
        "files": {
            "//pkgs/drivers-net/vnic/vnicpf:vnicpf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vr",
        "files": {
            "//pkgs/drivers-net/vr:vr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/vte",
        "files": {
            "//pkgs/drivers-net/vte:vte": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/wbwd",
        "files": {
            "//pkgs/drivers-platform/wbwd:wbwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-platform/wdatwd",
        "files": {
            "//pkgs/drivers-platform/wdatwd:wdatwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan",
        "files": {
            "//pkgs/drivers-wireless/wlan:wlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_acl",
        "files": {
            "//pkgs/drivers-wireless/wlan_acl:wlan_acl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_amrr",
        "files": {
            "//pkgs/drivers-wireless/wlan_amrr:wlan_amrr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_ccmp",
        "files": {
            "//pkgs/drivers-wireless/wlan_ccmp:wlan_ccmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_gcmp",
        "files": {
            "//pkgs/drivers-wireless/wlan_gcmp:wlan_gcmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_rssadapt",
        "files": {
            "//pkgs/drivers-wireless/wlan_rssadapt:wlan_rssadapt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_tkip",
        "files": {
            "//pkgs/drivers-wireless/wlan_tkip:wlan_tkip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_wep",
        "files": {
            "//pkgs/drivers-wireless/wlan_wep:wlan_wep": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wlan_xauth",
        "files": {
            "//pkgs/drivers-wireless/wlan_xauth:wlan_xauth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wpi",
        "files": {
            "//pkgs/drivers-wireless/wpi:wpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wpifw",
        "files": {
            "//pkgs/drivers-wireless/wpifw:wpifw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-wireless/wtap",
        "files": {
            "//pkgs/drivers-wireless/wtap:wtap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-gpu/x86bios",
        "files": {
            "//pkgs/drivers-gpu/x86bios:x86bios": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/net/xdr",
        "files": {
            "//pkgs/net/xdr:xdr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers-net/xl",
        "files": {
            "//pkgs/drivers-net/xl:xl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/archivers/xz-kmod",
        "files": {
            "//pkgs/archivers/xz-kmod:xz": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/archivers/zlib",
        "files": {
            "//pkgs/archivers/zlib:zlib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/kernel/core/crypto",
        "files": {
            "//pkgs/kernel/core/crypto:test00": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/kernel/core/dev/aic7xxx/aicasm",
        "files": {
            "//pkgs/kernel/core/dev/aic7xxx/aicasm:aicasm": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/kernel/core/teken/demo",
        "files": {
            "//pkgs/kernel/core/teken/demo:teken_demo": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/kernel/core/teken/libteken",
        "files": {
            "//pkgs/kernel/core/teken/libteken:libteken.so.0": "usr/lib:444",
        },
    },
    {
        "dir": "pkgs/kernel/core/teken/stress",
        "files": {
            "//pkgs/kernel/core/teken/stress:teken_stress": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/net/bluetooth/bthost",
        "files": {
            "//pkgs/net/bluetooth/bthost:bthost": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/net/bluetooth/btsockstat",
        "files": {
            "//pkgs/net/bluetooth/btsockstat:btsockstat": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/net/bluetooth/rfcomm_sppd",
        "files": {
            "//pkgs/net/bluetooth/rfcomm_sppd:rfcomm_sppd": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/security/libcrypto/engines",
        "files": {
            "//pkgs/security/libcrypto/engines:capi.so": "usr/lib:444",
            "//pkgs/security/libcrypto/engines:devcrypto.so": "usr/lib:444",
            "//pkgs/security/libcrypto/engines:loader_attic.so": "usr/lib:444",
            "//pkgs/security/libcrypto/engines:padlock.so": "usr/lib:444",
        },
    },
    {
        "dir": "pkgs/security/libcrypto/modules",
        "files": {
            "//pkgs/security/libcrypto/modules:legacy.so": "usr/lib:444",
        },
    },
    {
        "dir": "pkgs/sysutils/apple-firmware",
        "files": {
            "//pkgs/sysutils/apple-firmware:import-apple-bcm4364-firmware": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/sysutils/boot-maintenance",
        "files": {
            "//pkgs/sysutils/boot-maintenance:maintenance": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/sysutils/install-trace-sampler",
        "files": {
            "//pkgs/sysutils/install-trace-sampler:install-trace-sampler": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/sysutils/login-trace",
        "files": {
            "//pkgs/sysutils/login-trace:login-trace": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/bugpoint",
        "files": {
            "//pkgs/toolchain/clang-dev/bugpoint:bugpoint": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/clang",
        "files": {
            "//pkgs/toolchain/clang-dev/clang:clang": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/clang-format",
        "files": {
            "//pkgs/toolchain/clang-dev/clang-format:clang-format": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/clang-scan-deps",
        "files": {
            "//pkgs/toolchain/clang-dev/clang-scan-deps:clang-scan-deps": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/libclangextras",
        "files": {
            "//pkgs/toolchain/clang-dev/libclangextras:libprivateclang_extras.so.21": "usr/lib:444",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/libllvmextras",
        "files": {
            "//pkgs/toolchain/clang-dev/libllvmextras:libprivatellvm_extras.so.21": "usr/lib:444",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llc",
        "files": {
            "//pkgs/toolchain/clang-dev/llc:llc": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/lld",
        "files": {
            "//pkgs/toolchain/clang-dev/lld:ld.lld": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/lldb",
        "files": {
            "//pkgs/toolchain/clang-dev/lldb:lldb": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/lldb-server",
        "files": {
            "//pkgs/toolchain/clang-dev/lldb-server:lldb-server": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/lli",
        "files": {
            "//pkgs/toolchain/clang-dev/lli:lli": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-ar",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-ar:llvm-ar": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-as",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-as:llvm-as": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-bcanalyzer",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-bcanalyzer:llvm-bcanalyzer": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-cov",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-cov:llvm-cov": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-cxxdump",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-cxxdump:llvm-cxxdump": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-cxxfilt",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-cxxfilt:llvm-cxxfilt": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-diff",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-diff:llvm-diff": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-dis",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-dis:llvm-dis": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-dwarfdump",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-dwarfdump:llvm-dwarfdump": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-dwarfutil",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-dwarfutil:llvm-dwarfutil": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-dwp",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-dwp:llvm-dwp": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-extract",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-extract:llvm-extract": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-link",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-link:llvm-link": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-lto",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-lto:llvm-lto": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-lto2",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-lto2:llvm-lto2": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-mc",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-mc:llvm-mc": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-mca",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-mca:llvm-mca": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-modextract",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-modextract:llvm-modextract": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-nm",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-nm:llvm-nm": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-objcopy",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-objcopy:llvm-objcopy": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-objdump",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-objdump:llvm-objdump": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-pdbutil",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-pdbutil:llvm-pdbutil": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-profdata",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-profdata:llvm-profdata": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-readobj",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-readobj:llvm-readobj": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-rtdyld",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-rtdyld:llvm-rtdyld": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-size",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-size:llvm-size": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-strings",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-strings:llvm-strings": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-symbolizer",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-symbolizer:llvm-symbolizer": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/llvm-xray",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-xray:llvm-xray": "usr/bin:555",
        },
    },
    {
        "dir": "pkgs/toolchain/clang-dev/opt",
        "files": {
            "//pkgs/toolchain/clang-dev/opt:opt": "usr/bin:555",
        },
    },
    {
        "dir": "sdk/visual",
        "files": {
            "//sdk/visual:sample_host": "usr/bin:555",
        },
    },
    {
        "dir": "system/extensions",
        "files": {
            "//system/extensions:daemonarchy-extension-verify": "usr/bin:555",
            "//system/extensions:daemonarchy-extensions": "usr/bin:555",
            "//system/extensions:install-views": "usr/bin:555",
        },
    },
    {
        "dir": "system/gpu-report",
        "files": {
            "//system/gpu-report:daemonarchy-gpu-report": "usr/bin:555",
        },
    },
    {
        "dir": "system/installer-ui",
        "files": {
            "//system/installer-ui:charm_cli": "usr/bin:555",
            "//system/installer-ui:debug_events": "usr/bin:555",
            "//system/installer-ui:progress_dashboard": "usr/bin:555",
            "//system/installer-ui:progress_model_cli": "usr/bin:555",
            "//system/installer-ui:sound_player": "usr/bin:555",
        },
    },
    {
        "dir": "system/platform-boot",
        "files": {
            "//system/platform-boot:platform-boot": "usr/bin:555",
        },
    },
    {
        "dir": "system/visual",
        "files": {
            "//system/visual:daemonarchy-plugin-child": "usr/bin:555",
            "//system/visual:daemonarchy-plugin-seal": "usr/bin:555",
            "//system/visual:daemonarchy-window-view": "usr/bin:555",
        },
    },
    {
        "dir": "tests/freebsd-tools/diag/prtblknos",
        "files": {
            "//tests/freebsd-tools/diag/prtblknos:prtblknos": "usr/bin:555",
        },
    },
]
