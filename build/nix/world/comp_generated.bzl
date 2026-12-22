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
        "dir": "pkgs/drivers/3dfx",
        "files": {
            "//pkgs/drivers/3dfx:3dfx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/3dfx_linux",
        "files": {
            "//pkgs/drivers/3dfx_linux:3dfx_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aac",
        "files": {
            "//pkgs/drivers/aac:aac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aac/aac_linux",
        "files": {
            "//pkgs/drivers/aac/aac_linux:aac_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aacraid",
        "files": {
            "//pkgs/drivers/aacraid:aacraid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aacraid/aacraid_linux",
        "files": {
            "//pkgs/drivers/aacraid/aacraid_linux:aacraid_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/accf_data",
        "files": {
            "//pkgs/drivers/accf_data:accf_data": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/accf_dns",
        "files": {
            "//pkgs/drivers/accf_dns:accf_dns": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/accf_http",
        "files": {
            "//pkgs/drivers/accf_http:accf_http": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/accf_tls",
        "files": {
            "//pkgs/drivers/accf_tls:accf_tls": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acl_nfs4",
        "files": {
            "//pkgs/drivers/acl_nfs4:acl_nfs4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acl_posix1e",
        "files": {
            "//pkgs/drivers/acl_posix1e:acl_posix1e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_apple",
        "files": {
            "//pkgs/drivers/acpi/acpi_apple:acpi_apple": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_asus",
        "files": {
            "//pkgs/drivers/acpi/acpi_asus:acpi_asus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_asus_wmi",
        "files": {
            "//pkgs/drivers/acpi/acpi_asus_wmi:acpi_asus_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_dock",
        "files": {
            "//pkgs/drivers/acpi/acpi_dock:acpi_dock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_einj",
        "files": {
            "//pkgs/drivers/acpi/acpi_einj:acpi_einj": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_fujitsu",
        "files": {
            "//pkgs/drivers/acpi/acpi_fujitsu:acpi_fujitsu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_ged",
        "files": {
            "//pkgs/drivers/acpi/acpi_ged:acpi_ged": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_hp",
        "files": {
            "//pkgs/drivers/acpi/acpi_hp:acpi_hp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_ibm",
        "files": {
            "//pkgs/drivers/acpi/acpi_ibm:acpi_ibm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_panasonic",
        "files": {
            "//pkgs/drivers/acpi/acpi_panasonic:acpi_panasonic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_rapidstart",
        "files": {
            "//pkgs/drivers/acpi/acpi_rapidstart:acpi_rapidstart": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_sbl_wmi",
        "files": {
            "//pkgs/drivers/acpi/acpi_sbl_wmi:acpi_sbl_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_sony",
        "files": {
            "//pkgs/drivers/acpi/acpi_sony:acpi_sony": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_system76",
        "files": {
            "//pkgs/drivers/acpi/acpi_system76:acpi_system76": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_toshiba",
        "files": {
            "//pkgs/drivers/acpi/acpi_toshiba:acpi_toshiba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_video",
        "files": {
            "//pkgs/drivers/acpi/acpi_video:acpi_video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/acpi_wmi",
        "files": {
            "//pkgs/drivers/acpi/acpi_wmi:acpi_wmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/acpi/aibs",
        "files": {
            "//pkgs/drivers/acpi/aibs:aibs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/adlink",
        "files": {
            "//pkgs/drivers/adlink:adlink": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/adlngpio",
        "files": {
            "//pkgs/drivers/adlngpio:adlngpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ae",
        "files": {
            "//pkgs/drivers/ae:ae": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/age",
        "files": {
            "//pkgs/drivers/age:age": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/agp",
        "files": {
            "//pkgs/drivers/agp:agp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ahci",
        "files": {
            "//pkgs/drivers/ahci:ahci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aic7xxx/ahc",
        "files": {
            "//pkgs/drivers/aic7xxx/ahc:ahc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aic7xxx/ahc/ahc_isa",
        "files": {
            "//pkgs/drivers/aic7xxx/ahc/ahc_isa:ahc_isa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aic7xxx/ahc/ahc_pci",
        "files": {
            "//pkgs/drivers/aic7xxx/ahc/ahc_pci:ahc_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aic7xxx/ahd",
        "files": {
            "//pkgs/drivers/aic7xxx/ahd:ahd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/alc",
        "files": {
            "//pkgs/drivers/alc:alc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ale",
        "files": {
            "//pkgs/drivers/ale:ale": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_mmc",
        "files": {
            "//pkgs/drivers/allwinner/aw_mmc:aw_mmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_pwm",
        "files": {
            "//pkgs/drivers/allwinner/aw_pwm:aw_pwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_rsb",
        "files": {
            "//pkgs/drivers/allwinner/aw_rsb:aw_rsb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_rtc",
        "files": {
            "//pkgs/drivers/allwinner/aw_rtc:aw_rtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_sid",
        "files": {
            "//pkgs/drivers/allwinner/aw_sid:aw_sid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_spi",
        "files": {
            "//pkgs/drivers/allwinner/aw_spi:aw_spi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/aw_thermal",
        "files": {
            "//pkgs/drivers/allwinner/aw_thermal:aw_thermal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/axp81x",
        "files": {
            "//pkgs/drivers/allwinner/axp81x:axp81x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/allwinner/if_awg",
        "files": {
            "//pkgs/drivers/allwinner/if_awg:if_awg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/alq",
        "files": {
            "//pkgs/drivers/alq:alq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amd_ecc_inject",
        "files": {
            "//pkgs/drivers/amd_ecc_inject:amd_ecc_inject": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdgpio",
        "files": {
            "//pkgs/drivers/amdgpio:amdgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdsbwd",
        "files": {
            "//pkgs/drivers/amdsbwd:amdsbwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdsmb",
        "files": {
            "//pkgs/drivers/amdsmb:amdsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdsmn",
        "files": {
            "//pkgs/drivers/amdsmn:amdsmn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdsmu",
        "files": {
            "//pkgs/drivers/amdsmu:amdsmu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/amdtemp",
        "files": {
            "//pkgs/drivers/amdtemp:amdtemp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/apple_bce",
        "files": {
            "//pkgs/drivers/apple_bce:apple_bce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/aq",
        "files": {
            "//pkgs/drivers/aq:aq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/arcmsr",
        "files": {
            "//pkgs/drivers/arcmsr:arcmsr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/armv8_rng",
        "files": {
            "//pkgs/drivers/armv8_rng:armv8_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/asmc",
        "files": {
            "//pkgs/drivers/asmc:asmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atacore",
        "files": {
            "//pkgs/drivers/ata/atacore:atacore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/ataisa",
        "files": {
            "//pkgs/drivers/ata/ataisa:ataisa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci",
        "files": {
            "//pkgs/drivers/ata/atapci:atapci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataacard",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataacard:ataacard": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataacerlabs",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataacerlabs:ataacerlabs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataamd",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataamd:ataamd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataati",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataati:ataati": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atacenatek",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atacenatek:atacenatek": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atacypress",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atacypress:atacypress": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atacyrix",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atacyrix:atacyrix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atahighpoint",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atahighpoint:atahighpoint": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataintel",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataintel:ataintel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataite",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataite:ataite": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atajmicron",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atajmicron:atajmicron": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atamarvell",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atamarvell:atamarvell": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atamicron",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atamicron:atamicron": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atanational",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atanational:atanational": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atanetcell",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atanetcell:atanetcell": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atanvidia",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atanvidia:atanvidia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atapromise",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atapromise:atapromise": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/ataserverworks",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/ataserverworks:ataserverworks": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atasiliconimage",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atasiliconimage:atasiliconimage": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atasis",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atasis:atasis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ata/atapci/chipsets/atavia",
        "files": {
            "//pkgs/drivers/ata/atapci/chipsets/atavia:atavia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath",
        "files": {
            "//pkgs/drivers/ath:ath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath10k",
        "files": {
            "//pkgs/drivers/ath10k:ath10k": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_dfs",
        "files": {
            "//pkgs/drivers/ath_dfs:ath_dfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal",
        "files": {
            "//pkgs/drivers/ath_hal:ath_hal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal_ar5210",
        "files": {
            "//pkgs/drivers/ath_hal_ar5210:ath_hal_ar5210": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal_ar5211",
        "files": {
            "//pkgs/drivers/ath_hal_ar5211:ath_hal_ar5211": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal_ar5212",
        "files": {
            "//pkgs/drivers/ath_hal_ar5212:ath_hal_ar5212": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal_ar5416",
        "files": {
            "//pkgs/drivers/ath_hal_ar5416:ath_hal_ar5416": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_hal_ar9300",
        "files": {
            "//pkgs/drivers/ath_hal_ar9300:ath_hal_ar9300": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_main",
        "files": {
            "//pkgs/drivers/ath_main:ath_main": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ath_rate",
        "files": {
            "//pkgs/drivers/ath_rate:ath_rate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/athk_common",
        "files": {
            "//pkgs/drivers/athk_common:athk_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/autofs",
        "files": {
            "//pkgs/drivers/autofs:autofs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/axgbe/if_axa",
        "files": {
            "//pkgs/drivers/axgbe/if_axa:if_axa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/axgbe/if_axp",
        "files": {
            "//pkgs/drivers/axgbe/if_axp:if_axp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/backlight",
        "files": {
            "//pkgs/drivers/backlight:backlight": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bce",
        "files": {
            "//pkgs/drivers/bce:bce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bcm283x_clkman",
        "files": {
            "//pkgs/drivers/bcm283x_clkman:bcm283x_clkman": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bcm283x_pwm",
        "files": {
            "//pkgs/drivers/bcm283x_pwm:bcm283x_pwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bfe",
        "files": {
            "//pkgs/drivers/bfe:bfe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bge",
        "files": {
            "//pkgs/drivers/bge:bge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd",
        "files": {
            "//pkgs/drivers/bhnd:bhnd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/bcma",
        "files": {
            "//pkgs/drivers/bhnd/bcma:bcma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/bcma_bhndb",
        "files": {
            "//pkgs/drivers/bhnd/bcma_bhndb:bcma_bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/bhndb",
        "files": {
            "//pkgs/drivers/bhnd/bhndb:bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/bhndb_pci",
        "files": {
            "//pkgs/drivers/bhnd/bhndb_pci:bhndb_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/cores/bhnd_pci",
        "files": {
            "//pkgs/drivers/bhnd/cores/bhnd_pci:bhnd_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/cores/bhnd_pci_hostb",
        "files": {
            "//pkgs/drivers/bhnd/cores/bhnd_pci_hostb:bhnd_pci_hostb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/cores/bhnd_pcib",
        "files": {
            "//pkgs/drivers/bhnd/cores/bhnd_pcib:bhnd_pcib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/siba",
        "files": {
            "//pkgs/drivers/bhnd/siba:siba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bhnd/siba_bhndb",
        "files": {
            "//pkgs/drivers/bhnd/siba_bhndb:siba_bhndb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bios/smbios",
        "files": {
            "//pkgs/drivers/bios/smbios:smbios": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bios/vpd",
        "files": {
            "//pkgs/drivers/bios/vpd:vpd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bnxt/bnxt_en",
        "files": {
            "//pkgs/drivers/bnxt/bnxt_en:bnxt_en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bnxt/bnxt_re",
        "files": {
            "//pkgs/drivers/bnxt/bnxt_re:bnxt_re": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/brcm80211/brcmfmac",
        "files": {
            "//pkgs/drivers/brcm80211/brcmfmac:brcmfmac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/brcm80211/brcmutil",
        "files": {
            "//pkgs/drivers/brcm80211/brcmutil:brcmutil": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bridgestp",
        "files": {
            "//pkgs/drivers/bridgestp:bridgestp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bwi",
        "files": {
            "//pkgs/drivers/bwi:bwi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bwn",
        "files": {
            "//pkgs/drivers/bwn:bwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bxe",
        "files": {
            "//pkgs/drivers/bxe:bxe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/bytgpio",
        "files": {
            "//pkgs/drivers/bytgpio:bytgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cam",
        "files": {
            "//pkgs/drivers/cam:cam": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cardbus",
        "files": {
            "//pkgs/drivers/cardbus:cardbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/carp",
        "files": {
            "//pkgs/drivers/carp:carp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cas",
        "files": {
            "//pkgs/drivers/cas:cas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cbb",
        "files": {
            "//pkgs/drivers/cbb:cbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_cdg",
        "files": {
            "//pkgs/drivers/cc/cc_cdg:cc_cdg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_chd",
        "files": {
            "//pkgs/drivers/cc/cc_chd:cc_chd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_cubic",
        "files": {
            "//pkgs/drivers/cc/cc_cubic:cc_cubic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_dctcp",
        "files": {
            "//pkgs/drivers/cc/cc_dctcp:cc_dctcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_hd",
        "files": {
            "//pkgs/drivers/cc/cc_hd:cc_hd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_htcp",
        "files": {
            "//pkgs/drivers/cc/cc_htcp:cc_htcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_newreno",
        "files": {
            "//pkgs/drivers/cc/cc_newreno:cc_newreno": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cc/cc_vegas",
        "files": {
            "//pkgs/drivers/cc/cc_vegas:cc_vegas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ccp",
        "files": {
            "//pkgs/drivers/ccp:ccp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cd9660",
        "files": {
            "//pkgs/drivers/cd9660:cd9660": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cd9660_iconv",
        "files": {
            "//pkgs/drivers/cd9660_iconv:cd9660_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cfiscsi",
        "files": {
            "//pkgs/drivers/cfiscsi:cfiscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/chromebook_platform",
        "files": {
            "//pkgs/drivers/chromebook_platform:chromebook_platform": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/chvgpio",
        "files": {
            "//pkgs/drivers/chvgpio:chvgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ciss",
        "files": {
            "//pkgs/drivers/ciss:ciss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/coreboot",
        "files": {
            "//pkgs/drivers/coreboot:coreboot": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/coretemp",
        "files": {
            "//pkgs/drivers/coretemp:coretemp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cpuctl",
        "files": {
            "//pkgs/drivers/cpuctl:cpuctl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cpufreq",
        "files": {
            "//pkgs/drivers/cpufreq:cpufreq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/crypto",
        "files": {
            "//pkgs/drivers/crypto:crypto": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cryptodev",
        "files": {
            "//pkgs/drivers/cryptodev:cryptodev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ctl",
        "files": {
            "//pkgs/drivers/ctl:ctl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cuse",
        "files": {
            "//pkgs/drivers/cuse:cuse": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgb/cxgb",
        "files": {
            "//pkgs/drivers/cxgb/cxgb:cxgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgb/cxgb_t3fw",
        "files": {
            "//pkgs/drivers/cxgb/cxgb_t3fw:cxgb_t3fw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/ccr",
        "files": {
            "//pkgs/drivers/cxgbe/ccr:ccr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/cxgbei",
        "files": {
            "//pkgs/drivers/cxgbe/cxgbei:cxgbei": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_cc",
        "files": {
            "//pkgs/drivers/cxgbe/if_cc:if_cc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_ccv",
        "files": {
            "//pkgs/drivers/cxgbe/if_ccv:if_ccv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_cxgbe",
        "files": {
            "//pkgs/drivers/cxgbe/if_cxgbe:if_cxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_cxgbev",
        "files": {
            "//pkgs/drivers/cxgbe/if_cxgbev:if_cxgbev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_cxl",
        "files": {
            "//pkgs/drivers/cxgbe/if_cxl:if_cxl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/if_cxlv",
        "files": {
            "//pkgs/drivers/cxgbe/if_cxlv:if_cxlv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/iw_cxgbe",
        "files": {
            "//pkgs/drivers/cxgbe/iw_cxgbe:iw_cxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/nvmf_che",
        "files": {
            "//pkgs/drivers/cxgbe/nvmf_che:nvmf_che": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/cxgbe/tom",
        "files": {
            "//pkgs/drivers/cxgbe/tom:tom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/daemonarchy_earlynet",
        "files": {
            "//pkgs/drivers/daemonarchy_earlynet:daemonarchy_earlynet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dc",
        "files": {
            "//pkgs/drivers/dc:dc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dcons",
        "files": {
            "//pkgs/drivers/dcons:dcons": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dcons_crom",
        "files": {
            "//pkgs/drivers/dcons_crom:dcons_crom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dpaa2",
        "files": {
            "//pkgs/drivers/dpaa2:dpaa2": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dpdk_lpm4",
        "files": {
            "//pkgs/drivers/dpdk_lpm4:dpdk_lpm4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dpdk_lpm6",
        "files": {
            "//pkgs/drivers/dpdk_lpm6:dpdk_lpm6": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dpms",
        "files": {
            "//pkgs/drivers/dpms:dpms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtaudit",
        "files": {
            "//pkgs/drivers/dtrace/dtaudit:dtaudit": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtmalloc",
        "files": {
            "//pkgs/drivers/dtrace/dtmalloc:dtmalloc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtnfscl",
        "files": {
            "//pkgs/drivers/dtrace/dtnfscl:dtnfscl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtrace",
        "files": {
            "//pkgs/drivers/dtrace/dtrace:dtrace": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtrace_test",
        "files": {
            "//pkgs/drivers/dtrace/dtrace_test:dtrace_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/dtraceall",
        "files": {
            "//pkgs/drivers/dtrace/dtraceall:dtraceall": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/fasttrap",
        "files": {
            "//pkgs/drivers/dtrace/fasttrap:fasttrap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/fbt",
        "files": {
            "//pkgs/drivers/dtrace/fbt:fbt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/kinst",
        "files": {
            "//pkgs/drivers/dtrace/kinst:kinst": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/profile",
        "files": {
            "//pkgs/drivers/dtrace/profile:profile": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/prototype",
        "files": {
            "//pkgs/drivers/dtrace/prototype:prototype": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/sdt",
        "files": {
            "//pkgs/drivers/dtrace/sdt:sdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/systrace",
        "files": {
            "//pkgs/drivers/dtrace/systrace:systrace": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/systrace_freebsd32",
        "files": {
            "//pkgs/drivers/dtrace/systrace_freebsd32:systrace_freebsd32": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/systrace_linux",
        "files": {
            "//pkgs/drivers/dtrace/systrace_linux:systrace_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dtrace/systrace_linux32",
        "files": {
            "//pkgs/drivers/dtrace/systrace_linux32:systrace_linux32": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dummymbuf",
        "files": {
            "//pkgs/drivers/dummymbuf:dummymbuf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dummynet",
        "files": {
            "//pkgs/drivers/dummynet:dummynet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/dwwdt",
        "files": {
            "//pkgs/drivers/dwwdt:dwwdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/e6000sw",
        "files": {
            "//pkgs/drivers/e6000sw:e6000sw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/efirt",
        "files": {
            "//pkgs/drivers/efirt:efirt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/em",
        "files": {
            "//pkgs/drivers/em:em": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ena",
        "files": {
            "//pkgs/drivers/ena:ena": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/enetc",
        "files": {
            "//pkgs/drivers/enetc:enetc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/enic",
        "files": {
            "//pkgs/drivers/enic:enic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/epoch_test",
        "files": {
            "//pkgs/drivers/epoch_test:epoch_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/et",
        "files": {
            "//pkgs/drivers/et:et": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/etherswitch",
        "files": {
            "//pkgs/drivers/etherswitch:etherswitch": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/evdev",
        "files": {
            "//pkgs/drivers/evdev:evdev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/exca",
        "files": {
            "//pkgs/drivers/exca:exca": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ext2fs",
        "files": {
            "//pkgs/drivers/ext2fs:ext2fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fdc",
        "files": {
            "//pkgs/drivers/fdc:fdc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fdescfs",
        "files": {
            "//pkgs/drivers/fdescfs:fdescfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fdt/fdt_slicer",
        "files": {
            "//pkgs/drivers/fdt/fdt_slicer:fdt_slicer": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/felix",
        "files": {
            "//pkgs/drivers/felix:felix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fib_dxr",
        "files": {
            "//pkgs/drivers/fib_dxr:fib_dxr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/filemon",
        "files": {
            "//pkgs/drivers/filemon:filemon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/firewire",
        "files": {
            "//pkgs/drivers/firewire/firewire:firewire": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/fwcam",
        "files": {
            "//pkgs/drivers/firewire/fwcam:fwcam": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/fwdv",
        "files": {
            "//pkgs/drivers/firewire/fwdv:fwdv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/fwe",
        "files": {
            "//pkgs/drivers/firewire/fwe:fwe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/fwip",
        "files": {
            "//pkgs/drivers/firewire/fwip:fwip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/fwisound",
        "files": {
            "//pkgs/drivers/firewire/fwisound:fwisound": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/sbp",
        "files": {
            "//pkgs/drivers/firewire/sbp:sbp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firewire/sbp_targ",
        "files": {
            "//pkgs/drivers/firewire/sbp_targ:sbp_targ": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/firmware",
        "files": {
            "//pkgs/drivers/firmware:firmware": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/flash/flexspi",
        "files": {
            "//pkgs/drivers/flash/flexspi:flexspi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ftgpio",
        "files": {
            "//pkgs/drivers/ftgpio:ftgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ftwd",
        "files": {
            "//pkgs/drivers/ftwd:ftwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fusefs",
        "files": {
            "//pkgs/drivers/fusefs:fusefs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/fxp",
        "files": {
            "//pkgs/drivers/fxp:fxp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gem",
        "files": {
            "//pkgs/drivers/gem:gem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/genet",
        "files": {
            "//pkgs/drivers/genet:genet": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_cache",
        "files": {
            "//pkgs/drivers/geom/geom_cache:geom_cache": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_ccd",
        "files": {
            "//pkgs/drivers/geom/geom_ccd:geom_ccd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_concat",
        "files": {
            "//pkgs/drivers/geom/geom_concat:geom_concat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_eli",
        "files": {
            "//pkgs/drivers/geom/geom_eli:geom_eli": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_flashmap",
        "files": {
            "//pkgs/drivers/geom/geom_flashmap:geom_flashmap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_gate",
        "files": {
            "//pkgs/drivers/geom/geom_gate:geom_gate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_journal",
        "files": {
            "//pkgs/drivers/geom/geom_journal:geom_journal": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_label",
        "files": {
            "//pkgs/drivers/geom/geom_label:geom_label": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_linux_lvm",
        "files": {
            "//pkgs/drivers/geom/geom_linux_lvm:geom_linux_lvm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_mirror",
        "files": {
            "//pkgs/drivers/geom/geom_mirror:geom_mirror": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_mountver",
        "files": {
            "//pkgs/drivers/geom/geom_mountver:geom_mountver": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_multipath",
        "files": {
            "//pkgs/drivers/geom/geom_multipath:geom_multipath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_nop",
        "files": {
            "//pkgs/drivers/geom/geom_nop:geom_nop": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_apm",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_apm:geom_part_apm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_bsd",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_bsd:geom_part_bsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_bsd64",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_bsd64:geom_part_bsd64": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_ebr",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_ebr:geom_part_ebr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_gpt",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_gpt:geom_part_gpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_ldm",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_ldm:geom_part_ldm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_part/geom_part_mbr",
        "files": {
            "//pkgs/drivers/geom/geom_part/geom_part_mbr:geom_part_mbr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_raid",
        "files": {
            "//pkgs/drivers/geom/geom_raid:geom_raid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_raid3",
        "files": {
            "//pkgs/drivers/geom/geom_raid3:geom_raid3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_shsec",
        "files": {
            "//pkgs/drivers/geom/geom_shsec:geom_shsec": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_stripe",
        "files": {
            "//pkgs/drivers/geom/geom_stripe:geom_stripe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_union",
        "files": {
            "//pkgs/drivers/geom/geom_union:geom_union": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_uzip",
        "files": {
            "//pkgs/drivers/geom/geom_uzip:geom_uzip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_virstor",
        "files": {
            "//pkgs/drivers/geom/geom_virstor:geom_virstor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_zero",
        "files": {
            "//pkgs/drivers/geom/geom_zero:geom_zero": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/geom/geom_zoned",
        "files": {
            "//pkgs/drivers/geom/geom_zoned:geom_zoned": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/glxiic",
        "files": {
            "//pkgs/drivers/glxiic:glxiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/glxsb",
        "files": {
            "//pkgs/drivers/glxsb:glxsb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpioaei",
        "files": {
            "//pkgs/drivers/gpio/gpioaei:gpioaei": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpiobus",
        "files": {
            "//pkgs/drivers/gpio/gpiobus:gpiobus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpioiic",
        "files": {
            "//pkgs/drivers/gpio/gpioiic:gpioiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpiokeys",
        "files": {
            "//pkgs/drivers/gpio/gpiokeys:gpiokeys": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpioled",
        "files": {
            "//pkgs/drivers/gpio/gpioled:gpioled": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpiopps",
        "files": {
            "//pkgs/drivers/gpio/gpiopps:gpiopps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpiospi",
        "files": {
            "//pkgs/drivers/gpio/gpiospi:gpiospi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gpio/gpioths",
        "files": {
            "//pkgs/drivers/gpio/gpioths:gpioths": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/gve",
        "files": {
            "//pkgs/drivers/gve:gve": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hfsts",
        "files": {
            "//pkgs/drivers/hfsts:hfsts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/appleir",
        "files": {
            "//pkgs/drivers/hid/appleir:appleir": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/bcm5974",
        "files": {
            "//pkgs/drivers/hid/bcm5974:bcm5974": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hconf",
        "files": {
            "//pkgs/drivers/hid/hconf:hconf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hcons",
        "files": {
            "//pkgs/drivers/hid/hcons:hcons": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hgame",
        "files": {
            "//pkgs/drivers/hid/hgame:hgame": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hid",
        "files": {
            "//pkgs/drivers/hid/hid:hid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hidbus",
        "files": {
            "//pkgs/drivers/hid/hidbus:hidbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hidmap",
        "files": {
            "//pkgs/drivers/hid/hidmap:hidmap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hidquirk",
        "files": {
            "//pkgs/drivers/hid/hidquirk:hidquirk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hidraw",
        "files": {
            "//pkgs/drivers/hid/hidraw:hidraw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hidwacom",
        "files": {
            "//pkgs/drivers/hid/hidwacom:hidwacom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hkbd",
        "files": {
            "//pkgs/drivers/hid/hkbd:hkbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hms",
        "files": {
            "//pkgs/drivers/hid/hms:hms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hmt",
        "files": {
            "//pkgs/drivers/hid/hmt:hmt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hpen",
        "files": {
            "//pkgs/drivers/hid/hpen:hpen": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hrfkill",
        "files": {
            "//pkgs/drivers/hid/hrfkill:hrfkill": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/hsctrl",
        "files": {
            "//pkgs/drivers/hid/hsctrl:hsctrl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/ietp",
        "files": {
            "//pkgs/drivers/hid/ietp:ietp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/ps4dshock",
        "files": {
            "//pkgs/drivers/hid/ps4dshock:ps4dshock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/ps5dsense",
        "files": {
            "//pkgs/drivers/hid/ps5dsense:ps5dsense": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/u2f",
        "files": {
            "//pkgs/drivers/hid/u2f:u2f": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hid/xb360gp",
        "files": {
            "//pkgs/drivers/hid/xb360gp:xb360gp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hptiop",
        "files": {
            "//pkgs/drivers/hptiop:hptiop": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hwpmc",
        "files": {
            "//pkgs/drivers/hwpmc:hwpmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hwt",
        "files": {
            "//pkgs/drivers/hwt:hwt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/hid",
        "files": {
            "//pkgs/drivers/hyperv/hid:hid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/hvsock",
        "files": {
            "//pkgs/drivers/hyperv/hvsock:hvsock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/netvsc",
        "files": {
            "//pkgs/drivers/hyperv/netvsc:netvsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/pcib",
        "files": {
            "//pkgs/drivers/hyperv/pcib:pcib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/storvsc",
        "files": {
            "//pkgs/drivers/hyperv/storvsc:storvsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/utilities",
        "files": {
            "//pkgs/drivers/hyperv/utilities:utilities": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/hyperv/vmbus",
        "files": {
            "//pkgs/drivers/hyperv/vmbus:vmbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/ads111x",
        "files": {
            "//pkgs/drivers/i2c/ads111x:ads111x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/alpm",
        "files": {
            "//pkgs/drivers/i2c/controllers/alpm:alpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/amdpm",
        "files": {
            "//pkgs/drivers/i2c/controllers/amdpm:amdpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/amdsmb",
        "files": {
            "//pkgs/drivers/i2c/controllers/amdsmb:amdsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/geni_iic",
        "files": {
            "//pkgs/drivers/i2c/controllers/geni_iic:geni_iic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/ichiic",
        "files": {
            "//pkgs/drivers/i2c/controllers/ichiic:ichiic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/ichsmb",
        "files": {
            "//pkgs/drivers/i2c/controllers/ichsmb:ichsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/imcsmb",
        "files": {
            "//pkgs/drivers/i2c/controllers/imcsmb:imcsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/intpm",
        "files": {
            "//pkgs/drivers/i2c/controllers/intpm:intpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/ismt",
        "files": {
            "//pkgs/drivers/i2c/controllers/ismt:ismt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/lpbb",
        "files": {
            "//pkgs/drivers/i2c/controllers/lpbb:lpbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/nfsmb",
        "files": {
            "//pkgs/drivers/i2c/controllers/nfsmb:nfsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/pcf",
        "files": {
            "//pkgs/drivers/i2c/controllers/pcf:pcf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/controllers/viapm",
        "files": {
            "//pkgs/drivers/i2c/controllers/viapm:viapm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/cyapa",
        "files": {
            "//pkgs/drivers/i2c/cyapa:cyapa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/ds1307",
        "files": {
            "//pkgs/drivers/i2c/ds1307:ds1307": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/ds13rtc",
        "files": {
            "//pkgs/drivers/i2c/ds13rtc:ds13rtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/ds1672",
        "files": {
            "//pkgs/drivers/i2c/ds1672:ds1672": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/ds3231",
        "files": {
            "//pkgs/drivers/i2c/ds3231:ds3231": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/htu21",
        "files": {
            "//pkgs/drivers/i2c/htu21:htu21": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/hym8563",
        "files": {
            "//pkgs/drivers/i2c/hym8563:hym8563": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/icee",
        "files": {
            "//pkgs/drivers/i2c/icee:icee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/if_ic",
        "files": {
            "//pkgs/drivers/i2c/if_ic:if_ic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/iic",
        "files": {
            "//pkgs/drivers/i2c/iic:iic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/iicbb",
        "files": {
            "//pkgs/drivers/i2c/iicbb:iicbb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/iicbus",
        "files": {
            "//pkgs/drivers/i2c/iicbus:iicbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/iichid",
        "files": {
            "//pkgs/drivers/i2c/iichid:iichid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/iicsmb",
        "files": {
            "//pkgs/drivers/i2c/iicsmb:iicsmb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/isl",
        "files": {
            "//pkgs/drivers/i2c/isl:isl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/isl12xx",
        "files": {
            "//pkgs/drivers/i2c/isl12xx:isl12xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/jedec_dimm",
        "files": {
            "//pkgs/drivers/i2c/jedec_dimm:jedec_dimm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/max44009",
        "files": {
            "//pkgs/drivers/i2c/max44009:max44009": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/mux/iic_gpiomux",
        "files": {
            "//pkgs/drivers/i2c/mux/iic_gpiomux:iic_gpiomux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/mux/iicmux",
        "files": {
            "//pkgs/drivers/i2c/mux/iicmux:iicmux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/mux/ltc430x",
        "files": {
            "//pkgs/drivers/i2c/mux/ltc430x:ltc430x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/mux/pca954x",
        "files": {
            "//pkgs/drivers/i2c/mux/pca954x:pca954x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/nxprtc",
        "files": {
            "//pkgs/drivers/i2c/nxprtc:nxprtc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/pcf8574",
        "files": {
            "//pkgs/drivers/i2c/pcf8574:pcf8574": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/pcf8591",
        "files": {
            "//pkgs/drivers/i2c/pcf8591:pcf8591": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/rs5c372a",
        "files": {
            "//pkgs/drivers/i2c/rs5c372a:rs5c372a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/rtc8583",
        "files": {
            "//pkgs/drivers/i2c/rtc8583:rtc8583": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/rv3032",
        "files": {
            "//pkgs/drivers/i2c/rv3032:rv3032": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/rx8803",
        "files": {
            "//pkgs/drivers/i2c/rx8803:rx8803": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/s35390a",
        "files": {
            "//pkgs/drivers/i2c/s35390a:s35390a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/smb",
        "files": {
            "//pkgs/drivers/i2c/smb:smb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/smbus",
        "files": {
            "//pkgs/drivers/i2c/smbus:smbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/tca64xx",
        "files": {
            "//pkgs/drivers/i2c/tca64xx:tca64xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/tmp461",
        "files": {
            "//pkgs/drivers/i2c/tmp461:tmp461": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/i2c/w83793g",
        "files": {
            "//pkgs/drivers/i2c/w83793g:w83793g": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iavf",
        "files": {
            "//pkgs/drivers/iavf:iavf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ibcore",
        "files": {
            "//pkgs/drivers/ibcore:ibcore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ice",
        "files": {
            "//pkgs/drivers/ice:ice": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ice_ddp",
        "files": {
            "//pkgs/drivers/ice_ddp:ice_ddp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ichwd",
        "files": {
            "//pkgs/drivers/ichwd:ichwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ida",
        "files": {
            "//pkgs/drivers/ida:ida": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_bridge",
        "files": {
            "//pkgs/drivers/if_bridge:if_bridge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_cgem",
        "files": {
            "//pkgs/drivers/if_cgem:if_cgem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_disc",
        "files": {
            "//pkgs/drivers/if_disc:if_disc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_edsc",
        "files": {
            "//pkgs/drivers/if_edsc:if_edsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_enc",
        "files": {
            "//pkgs/drivers/if_enc:if_enc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_epair",
        "files": {
            "//pkgs/drivers/if_epair:if_epair": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_geneve",
        "files": {
            "//pkgs/drivers/if_geneve:if_geneve": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_gif",
        "files": {
            "//pkgs/drivers/if_gif:if_gif": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_gre",
        "files": {
            "//pkgs/drivers/if_gre:if_gre": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_infiniband",
        "files": {
            "//pkgs/drivers/if_infiniband:if_infiniband": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_lagg",
        "files": {
            "//pkgs/drivers/if_lagg:if_lagg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_me",
        "files": {
            "//pkgs/drivers/if_me:if_me": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_ovpn",
        "files": {
            "//pkgs/drivers/if_ovpn:if_ovpn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_stf",
        "files": {
            "//pkgs/drivers/if_stf:if_stf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_tuntap",
        "files": {
            "//pkgs/drivers/if_tuntap:if_tuntap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_vlan",
        "files": {
            "//pkgs/drivers/if_vlan:if_vlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_vxlan",
        "files": {
            "//pkgs/drivers/if_vxlan:if_vxlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/if_wg",
        "files": {
            "//pkgs/drivers/if_wg:if_wg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iflib",
        "files": {
            "//pkgs/drivers/iflib:iflib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/igc",
        "files": {
            "//pkgs/drivers/igc:igc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/imgact_binmisc",
        "files": {
            "//pkgs/drivers/imgact_binmisc:imgact_binmisc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/intel_pmc",
        "files": {
            "//pkgs/drivers/intel_pmc:intel_pmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/intelspi",
        "files": {
            "//pkgs/drivers/intelspi:intelspi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/io",
        "files": {
            "//pkgs/drivers/io:io": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ioat",
        "files": {
            "//pkgs/drivers/ioat:ioat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ip6_mroute_mod",
        "files": {
            "//pkgs/drivers/ip6_mroute_mod:ip6_mroute_mod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ip_mroute_mod",
        "files": {
            "//pkgs/drivers/ip_mroute_mod:ip_mroute_mod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipdivert",
        "files": {
            "//pkgs/drivers/ipdivert:ipdivert": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfilter",
        "files": {
            "//pkgs/drivers/ipfilter:ipfilter": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfw",
        "files": {
            "//pkgs/drivers/ipfw:ipfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfw_nat",
        "files": {
            "//pkgs/drivers/ipfw_nat:ipfw_nat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfw_nat64",
        "files": {
            "//pkgs/drivers/ipfw_nat64:ipfw_nat64": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfw_nptv6",
        "files": {
            "//pkgs/drivers/ipfw_nptv6:ipfw_nptv6": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipfw_pmod",
        "files": {
            "//pkgs/drivers/ipfw_pmod:ipfw_pmod": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipmi",
        "files": {
            "//pkgs/drivers/ipmi:ipmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipmi/ipmi_linux",
        "files": {
            "//pkgs/drivers/ipmi/ipmi_linux:ipmi_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipoib",
        "files": {
            "//pkgs/drivers/ipoib:ipoib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ips",
        "files": {
            "//pkgs/drivers/ips:ips": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipsec",
        "files": {
            "//pkgs/drivers/ipsec:ipsec": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipw",
        "files": {
            "//pkgs/drivers/ipw:ipw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipwfw/ipw_bss",
        "files": {
            "//pkgs/drivers/ipwfw/ipw_bss:ipw_bss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipwfw/ipw_ibss",
        "files": {
            "//pkgs/drivers/ipwfw/ipw_ibss:ipw_ibss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ipwfw/ipw_monitor",
        "files": {
            "//pkgs/drivers/ipwfw/ipw_monitor:ipw_monitor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/irdma",
        "files": {
            "//pkgs/drivers/irdma:irdma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/isci",
        "files": {
            "//pkgs/drivers/isci:isci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iscsi",
        "files": {
            "//pkgs/drivers/iscsi:iscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iser",
        "files": {
            "//pkgs/drivers/iser:iser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/isp",
        "files": {
            "//pkgs/drivers/isp:isp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/isp_2400",
        "files": {
            "//pkgs/drivers/ispfw/isp_2400:isp_2400": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/isp_2500",
        "files": {
            "//pkgs/drivers/ispfw/isp_2500:isp_2500": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/isp_2600",
        "files": {
            "//pkgs/drivers/ispfw/isp_2600:isp_2600": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/isp_2700",
        "files": {
            "//pkgs/drivers/ispfw/isp_2700:isp_2700": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/isp_2800",
        "files": {
            "//pkgs/drivers/ispfw/isp_2800:isp_2800": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ispfw/ispfw",
        "files": {
            "//pkgs/drivers/ispfw/ispfw:ispfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/itwd",
        "files": {
            "//pkgs/drivers/itwd:itwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwi",
        "files": {
            "//pkgs/drivers/iwi:iwi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwifw/iwi_bss",
        "files": {
            "//pkgs/drivers/iwifw/iwi_bss:iwi_bss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwifw/iwi_ibss",
        "files": {
            "//pkgs/drivers/iwifw/iwi_ibss:iwi_ibss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwifw/iwi_monitor",
        "files": {
            "//pkgs/drivers/iwifw/iwi_monitor:iwi_monitor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwlwifi",
        "files": {
            "//pkgs/drivers/iwlwifi:iwlwifi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwm",
        "files": {
            "//pkgs/drivers/iwm:iwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwn",
        "files": {
            "//pkgs/drivers/iwn:iwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn100",
        "files": {
            "//pkgs/drivers/iwnfw/iwn100:iwn100": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn1000",
        "files": {
            "//pkgs/drivers/iwnfw/iwn1000:iwn1000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn105",
        "files": {
            "//pkgs/drivers/iwnfw/iwn105:iwn105": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn135",
        "files": {
            "//pkgs/drivers/iwnfw/iwn135:iwn135": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn2000",
        "files": {
            "//pkgs/drivers/iwnfw/iwn2000:iwn2000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn2030",
        "files": {
            "//pkgs/drivers/iwnfw/iwn2030:iwn2030": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn4965",
        "files": {
            "//pkgs/drivers/iwnfw/iwn4965:iwn4965": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn5000",
        "files": {
            "//pkgs/drivers/iwnfw/iwn5000:iwn5000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn5150",
        "files": {
            "//pkgs/drivers/iwnfw/iwn5150:iwn5150": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn6000",
        "files": {
            "//pkgs/drivers/iwnfw/iwn6000:iwn6000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn6000g2a",
        "files": {
            "//pkgs/drivers/iwnfw/iwn6000g2a:iwn6000g2a": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn6000g2b",
        "files": {
            "//pkgs/drivers/iwnfw/iwn6000g2b:iwn6000g2b": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwnfw/iwn6050",
        "files": {
            "//pkgs/drivers/iwnfw/iwn6050:iwn6050": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/iwx",
        "files": {
            "//pkgs/drivers/iwx:iwx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ix",
        "files": {
            "//pkgs/drivers/ix:ix": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ixl",
        "files": {
            "//pkgs/drivers/ixl:ixl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ixv",
        "files": {
            "//pkgs/drivers/ixv:ixv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/jme",
        "files": {
            "//pkgs/drivers/jme:jme": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/kbdmux",
        "files": {
            "//pkgs/drivers/kbdmux:kbdmux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/khelp/h_ertt",
        "files": {
            "//pkgs/drivers/khelp/h_ertt:h_ertt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/krpc",
        "files": {
            "//pkgs/drivers/krpc:krpc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ksyms",
        "files": {
            "//pkgs/drivers/ksyms:ksyms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ktest/ktest",
        "files": {
            "//pkgs/drivers/ktest/ktest:ktest": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ktest/ktest_example",
        "files": {
            "//pkgs/drivers/ktest/ktest_example:ktest_example": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ktest/ktest_netlink_message_writer",
        "files": {
            "//pkgs/drivers/ktest/ktest_netlink_message_writer:ktest_netlink_message_writer": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ktest/ktest_tcphpts",
        "files": {
            "//pkgs/drivers/ktest/ktest_tcphpts:ktest_tcphpts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/lge",
        "files": {
            "//pkgs/drivers/lge:lge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/libalias",
        "files": {
            "//pkgs/drivers/libalias/libalias:libalias": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/dummy",
        "files": {
            "//pkgs/drivers/libalias/modules/dummy:dummy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/ftp",
        "files": {
            "//pkgs/drivers/libalias/modules/ftp:ftp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/irc",
        "files": {
            "//pkgs/drivers/libalias/modules/irc:irc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/nbt",
        "files": {
            "//pkgs/drivers/libalias/modules/nbt:nbt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/pptp",
        "files": {
            "//pkgs/drivers/libalias/modules/pptp:pptp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/skinny",
        "files": {
            "//pkgs/drivers/libalias/modules/skinny:skinny": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libalias/modules/smedia",
        "files": {
            "//pkgs/drivers/libalias/modules/smedia:smedia": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libiconv",
        "files": {
            "//pkgs/drivers/libiconv:libiconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/libmchain",
        "files": {
            "//pkgs/drivers/libmchain:libmchain": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/lindebugfs",
        "files": {
            "//pkgs/drivers/lindebugfs:lindebugfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linprocfs",
        "files": {
            "//pkgs/drivers/linprocfs:linprocfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linsysfs",
        "files": {
            "//pkgs/drivers/linsysfs:linsysfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linux_common",
        "files": {
            "//pkgs/drivers/linux_common:linux_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linux_ntsync",
        "files": {
            "//pkgs/drivers/linux_ntsync:linux_ntsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linuxkpi",
        "files": {
            "//pkgs/drivers/linuxkpi:linuxkpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linuxkpi_hdmi",
        "files": {
            "//pkgs/drivers/linuxkpi_hdmi:linuxkpi_hdmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linuxkpi_video",
        "files": {
            "//pkgs/drivers/linuxkpi_video:linuxkpi_video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/linuxkpi_wlan",
        "files": {
            "//pkgs/drivers/linuxkpi_wlan:linuxkpi_wlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/lio",
        "files": {
            "//pkgs/drivers/lio:lio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/lpt",
        "files": {
            "//pkgs/drivers/lpt:lpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_biba",
        "files": {
            "//pkgs/drivers/mac_biba:mac_biba": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_bsdextended",
        "files": {
            "//pkgs/drivers/mac_bsdextended:mac_bsdextended": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_ddb",
        "files": {
            "//pkgs/drivers/mac_ddb:mac_ddb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_do",
        "files": {
            "//pkgs/drivers/mac_do:mac_do": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_ifoff",
        "files": {
            "//pkgs/drivers/mac_ifoff:mac_ifoff": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_ipacl",
        "files": {
            "//pkgs/drivers/mac_ipacl:mac_ipacl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_lomac",
        "files": {
            "//pkgs/drivers/mac_lomac:mac_lomac": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_mls",
        "files": {
            "//pkgs/drivers/mac_mls:mac_mls": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_none",
        "files": {
            "//pkgs/drivers/mac_none:mac_none": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_ntpd",
        "files": {
            "//pkgs/drivers/mac_ntpd:mac_ntpd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_partition",
        "files": {
            "//pkgs/drivers/mac_partition:mac_partition": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_pimd",
        "files": {
            "//pkgs/drivers/mac_pimd:mac_pimd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_portacl",
        "files": {
            "//pkgs/drivers/mac_portacl:mac_portacl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_priority",
        "files": {
            "//pkgs/drivers/mac_priority:mac_priority": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_seeotheruids",
        "files": {
            "//pkgs/drivers/mac_seeotheruids:mac_seeotheruids": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_stub",
        "files": {
            "//pkgs/drivers/mac_stub:mac_stub": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_test",
        "files": {
            "//pkgs/drivers/mac_test:mac_test": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_veriexec_sha256",
        "files": {
            "//pkgs/drivers/mac_veriexec_sha256:mac_veriexec_sha256": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_veriexec_sha384",
        "files": {
            "//pkgs/drivers/mac_veriexec_sha384:mac_veriexec_sha384": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mac_veriexec_sha512",
        "files": {
            "//pkgs/drivers/mac_veriexec_sha512:mac_veriexec_sha512": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/malo",
        "files": {
            "//pkgs/drivers/malo:malo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mana",
        "files": {
            "//pkgs/drivers/mana:mana": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/md",
        "files": {
            "//pkgs/drivers/md:md": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mdio",
        "files": {
            "//pkgs/drivers/mdio:mdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mem",
        "files": {
            "//pkgs/drivers/mem:mem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mfi",
        "files": {
            "//pkgs/drivers/mfi:mfi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mfi/mfi_linux",
        "files": {
            "//pkgs/drivers/mfi/mfi_linux:mfi_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mfi/mfip",
        "files": {
            "//pkgs/drivers/mfi/mfip:mfip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mgb",
        "files": {
            "//pkgs/drivers/mgb:mgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mii",
        "files": {
            "//pkgs/drivers/mii:mii": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/miiproxy",
        "files": {
            "//pkgs/drivers/miiproxy:miiproxy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx",
        "files": {
            "//pkgs/drivers/mlx:mlx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx4",
        "files": {
            "//pkgs/drivers/mlx4:mlx4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx4en",
        "files": {
            "//pkgs/drivers/mlx4en:mlx4en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx4ib",
        "files": {
            "//pkgs/drivers/mlx4ib:mlx4ib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx5",
        "files": {
            "//pkgs/drivers/mlx5:mlx5": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx5en",
        "files": {
            "//pkgs/drivers/mlx5en:mlx5en": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlx5ib",
        "files": {
            "//pkgs/drivers/mlx5ib:mlx5ib": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mlxfw",
        "files": {
            "//pkgs/drivers/mlxfw:mlxfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mmc",
        "files": {
            "//pkgs/drivers/mmc:mmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mmcsd",
        "files": {
            "//pkgs/drivers/mmcsd:mmcsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mpi3mr",
        "files": {
            "//pkgs/drivers/mpi3mr:mpi3mr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mpr",
        "files": {
            "//pkgs/drivers/mpr:mpr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mps",
        "files": {
            "//pkgs/drivers/mps:mps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mpt",
        "files": {
            "//pkgs/drivers/mpt:mpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mqueue",
        "files": {
            "//pkgs/drivers/mqueue:mqueue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mrsas",
        "files": {
            "//pkgs/drivers/mrsas:mrsas": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mrsas/mrsas_linux",
        "files": {
            "//pkgs/drivers/mrsas/mrsas_linux:mrsas_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/msdosfs",
        "files": {
            "//pkgs/drivers/msdosfs:msdosfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/msdosfs_iconv",
        "files": {
            "//pkgs/drivers/msdosfs_iconv:msdosfs_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/msk",
        "files": {
            "//pkgs/drivers/msk:msk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mthca",
        "files": {
            "//pkgs/drivers/mthca:mthca": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mvs",
        "files": {
            "//pkgs/drivers/mvs:mvs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mwl",
        "files": {
            "//pkgs/drivers/mwl:mwl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mwlfw",
        "files": {
            "//pkgs/drivers/mwlfw:mwlfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mxge/mxge",
        "files": {
            "//pkgs/drivers/mxge/mxge:mxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mxge/mxge_eth_z8e",
        "files": {
            "//pkgs/drivers/mxge/mxge_eth_z8e:mxge_eth_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mxge/mxge_ethp_z8e",
        "files": {
            "//pkgs/drivers/mxge/mxge_ethp_z8e:mxge_ethp_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mxge/mxge_rss_eth_z8e",
        "files": {
            "//pkgs/drivers/mxge/mxge_rss_eth_z8e:mxge_rss_eth_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/mxge/mxge_rss_ethp_z8e",
        "files": {
            "//pkgs/drivers/mxge/mxge_rss_ethp_z8e:mxge_rss_ethp_z8e": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/my",
        "files": {
            "//pkgs/drivers/my:my": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nctgpio",
        "files": {
            "//pkgs/drivers/nctgpio:nctgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ncthwm",
        "files": {
            "//pkgs/drivers/ncthwm:ncthwm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/neta",
        "files": {
            "//pkgs/drivers/neta:neta": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/UI",
        "files": {
            "//pkgs/drivers/netgraph/UI:UI": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/async",
        "files": {
            "//pkgs/drivers/netgraph/async:async": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/bluetooth",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/bluetooth:bluetooth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/hci",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/hci:hci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/l2cap",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/l2cap:l2cap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/socket",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/socket:socket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/ubt",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/ubt:ubt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bluetooth/ubtbcmfw",
        "files": {
            "//pkgs/drivers/netgraph/bluetooth/ubtbcmfw:ubtbcmfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bpf",
        "files": {
            "//pkgs/drivers/netgraph/bpf:bpf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/bridge",
        "files": {
            "//pkgs/drivers/netgraph/bridge:bridge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/car",
        "files": {
            "//pkgs/drivers/netgraph/car:car": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/checksum",
        "files": {
            "//pkgs/drivers/netgraph/checksum:checksum": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/cisco",
        "files": {
            "//pkgs/drivers/netgraph/cisco:cisco": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/deflate",
        "files": {
            "//pkgs/drivers/netgraph/deflate:deflate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/device",
        "files": {
            "//pkgs/drivers/netgraph/device:device": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/echo",
        "files": {
            "//pkgs/drivers/netgraph/echo:echo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/eiface",
        "files": {
            "//pkgs/drivers/netgraph/eiface:eiface": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/etf",
        "files": {
            "//pkgs/drivers/netgraph/etf:etf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ether",
        "files": {
            "//pkgs/drivers/netgraph/ether:ether": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ether_echo",
        "files": {
            "//pkgs/drivers/netgraph/ether_echo:ether_echo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/frame_relay",
        "files": {
            "//pkgs/drivers/netgraph/frame_relay:frame_relay": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/gif",
        "files": {
            "//pkgs/drivers/netgraph/gif:gif": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/gif_demux",
        "files": {
            "//pkgs/drivers/netgraph/gif_demux:gif_demux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/hole",
        "files": {
            "//pkgs/drivers/netgraph/hole:hole": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/hub",
        "files": {
            "//pkgs/drivers/netgraph/hub:hub": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/iface",
        "files": {
            "//pkgs/drivers/netgraph/iface:iface": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ip_input",
        "files": {
            "//pkgs/drivers/netgraph/ip_input:ip_input": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ipfw",
        "files": {
            "//pkgs/drivers/netgraph/ipfw:ipfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ksocket",
        "files": {
            "//pkgs/drivers/netgraph/ksocket:ksocket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/l2tp",
        "files": {
            "//pkgs/drivers/netgraph/l2tp:l2tp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/lmi",
        "files": {
            "//pkgs/drivers/netgraph/lmi:lmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/macfilter",
        "files": {
            "//pkgs/drivers/netgraph/macfilter:macfilter": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/mppc",
        "files": {
            "//pkgs/drivers/netgraph/mppc:mppc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/nat",
        "files": {
            "//pkgs/drivers/netgraph/nat:nat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/netflow",
        "files": {
            "//pkgs/drivers/netgraph/netflow:netflow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/netgraph",
        "files": {
            "//pkgs/drivers/netgraph/netgraph:netgraph": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/one2many",
        "files": {
            "//pkgs/drivers/netgraph/one2many:one2many": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/patch",
        "files": {
            "//pkgs/drivers/netgraph/patch:patch": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/pipe",
        "files": {
            "//pkgs/drivers/netgraph/pipe:pipe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/ppp",
        "files": {
            "//pkgs/drivers/netgraph/ppp:ppp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/pppoe",
        "files": {
            "//pkgs/drivers/netgraph/pppoe:pppoe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/pptpgre",
        "files": {
            "//pkgs/drivers/netgraph/pptpgre:pptpgre": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/pred1",
        "files": {
            "//pkgs/drivers/netgraph/pred1:pred1": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/rfc1490",
        "files": {
            "//pkgs/drivers/netgraph/rfc1490:rfc1490": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/sample",
        "files": {
            "//pkgs/drivers/netgraph/sample:sample": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/socket",
        "files": {
            "//pkgs/drivers/netgraph/socket:socket": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/source",
        "files": {
            "//pkgs/drivers/netgraph/source:source": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/split",
        "files": {
            "//pkgs/drivers/netgraph/split:split": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/tag",
        "files": {
            "//pkgs/drivers/netgraph/tag:tag": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/tcpmss",
        "files": {
            "//pkgs/drivers/netgraph/tcpmss:tcpmss": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/tee",
        "files": {
            "//pkgs/drivers/netgraph/tee:tee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/tty",
        "files": {
            "//pkgs/drivers/netgraph/tty:tty": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/vjc",
        "files": {
            "//pkgs/drivers/netgraph/vjc:vjc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/vlan",
        "files": {
            "//pkgs/drivers/netgraph/vlan:vlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netgraph/vlan_rotate",
        "files": {
            "//pkgs/drivers/netgraph/vlan_rotate:vlan_rotate": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/netlink",
        "files": {
            "//pkgs/drivers/netlink:netlink": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfe",
        "files": {
            "//pkgs/drivers/nfe:nfe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfscl",
        "files": {
            "//pkgs/drivers/nfscl:nfscl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfsclrdma",
        "files": {
            "//pkgs/drivers/nfsclrdma:nfsclrdma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfscommon",
        "files": {
            "//pkgs/drivers/nfscommon:nfscommon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfsd",
        "files": {
            "//pkgs/drivers/nfsd:nfsd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfslockd",
        "files": {
            "//pkgs/drivers/nfslockd:nfslockd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nfssvc",
        "files": {
            "//pkgs/drivers/nfssvc:nfssvc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nge",
        "files": {
            "//pkgs/drivers/nge:nge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nlsysevent",
        "files": {
            "//pkgs/drivers/nlsysevent:nlsysevent": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nmdm",
        "files": {
            "//pkgs/drivers/nmdm:nmdm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/if_ntb",
        "files": {
            "//pkgs/drivers/ntb/if_ntb:if_ntb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb",
        "files": {
            "//pkgs/drivers/ntb/ntb:ntb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb_hw_amd",
        "files": {
            "//pkgs/drivers/ntb/ntb_hw_amd:ntb_hw_amd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb_hw_intel",
        "files": {
            "//pkgs/drivers/ntb/ntb_hw_intel:ntb_hw_intel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb_hw_plx",
        "files": {
            "//pkgs/drivers/ntb/ntb_hw_plx:ntb_hw_plx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb_tool",
        "files": {
            "//pkgs/drivers/ntb/ntb_tool:ntb_tool": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntb/ntb_transport",
        "files": {
            "//pkgs/drivers/ntb/ntb_transport:ntb_transport": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ntsync",
        "files": {
            "//pkgs/drivers/ntsync:ntsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nullfs",
        "files": {
            "//pkgs/drivers/nullfs:nullfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvd",
        "files": {
            "//pkgs/drivers/nvd:nvd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvdimm",
        "files": {
            "//pkgs/drivers/nvdimm:nvdimm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvme",
        "files": {
            "//pkgs/drivers/nvme:nvme": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvmf/nvmf",
        "files": {
            "//pkgs/drivers/nvmf/nvmf:nvmf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvmf/nvmf_tcp",
        "files": {
            "//pkgs/drivers/nvmf/nvmf_tcp:nvmf_tcp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvmf/nvmf_transport",
        "files": {
            "//pkgs/drivers/nvmf/nvmf_transport:nvmf_transport": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvmf/nvmft",
        "files": {
            "//pkgs/drivers/nvmf/nvmft:nvmft": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/nvram",
        "files": {
            "//pkgs/drivers/nvram:nvram": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/oce",
        "files": {
            "//pkgs/drivers/oce:oce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ocs_fc",
        "files": {
            "//pkgs/drivers/ocs_fc:ocs_fc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/opensolaris",
        "files": {
            "//pkgs/drivers/opensolaris:opensolaris": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/otus",
        "files": {
            "//pkgs/drivers/otus:otus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/otusfw/otusfw_init",
        "files": {
            "//pkgs/drivers/otusfw/otusfw_init:otusfw_init": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/otusfw/otusfw_main",
        "files": {
            "//pkgs/drivers/otusfw/otusfw_main:otusfw_main": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ow/ow",
        "files": {
            "//pkgs/drivers/ow/ow:ow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ow/ow_temp",
        "files": {
            "//pkgs/drivers/ow/ow_temp:ow_temp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ow/owc",
        "files": {
            "//pkgs/drivers/ow/owc:owc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/p2sb",
        "files": {
            "//pkgs/drivers/p2sb:p2sb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/p9fs",
        "files": {
            "//pkgs/drivers/p9fs:p9fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/padlock",
        "files": {
            "//pkgs/drivers/padlock:padlock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/padlock_rng",
        "files": {
            "//pkgs/drivers/padlock_rng:padlock_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pcfclock",
        "files": {
            "//pkgs/drivers/pcfclock:pcfclock": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pchtherm",
        "files": {
            "//pkgs/drivers/pchtherm:pchtherm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pf",
        "files": {
            "//pkgs/drivers/pf:pf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pflog",
        "files": {
            "//pkgs/drivers/pflog:pflog": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pflow",
        "files": {
            "//pkgs/drivers/pflow:pflow": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pfsync",
        "files": {
            "//pkgs/drivers/pfsync:pfsync": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/plip",
        "files": {
            "//pkgs/drivers/plip:plip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pms",
        "files": {
            "//pkgs/drivers/pms:pms": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ppbus",
        "files": {
            "//pkgs/drivers/ppbus:ppbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ppc",
        "files": {
            "//pkgs/drivers/ppc:ppc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ppi",
        "files": {
            "//pkgs/drivers/ppi:ppi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pps",
        "files": {
            "//pkgs/drivers/pps:pps": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/procfs",
        "files": {
            "//pkgs/drivers/procfs:procfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/proto",
        "files": {
            "//pkgs/drivers/proto:proto": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pseudofs",
        "files": {
            "//pkgs/drivers/pseudofs:pseudofs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pt",
        "files": {
            "//pkgs/drivers/pt:pt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pty",
        "files": {
            "//pkgs/drivers/pty:pty": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/puc",
        "files": {
            "//pkgs/drivers/puc:puc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pwm/pwm_backlight",
        "files": {
            "//pkgs/drivers/pwm/pwm_backlight:pwm_backlight": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pwm/pwmbus",
        "files": {
            "//pkgs/drivers/pwm/pwmbus:pwmbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/pwm/pwmc",
        "files": {
            "//pkgs/drivers/pwm/pwmc:pwmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat/qat",
        "files": {
            "//pkgs/drivers/qat/qat:qat": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat/qat_api",
        "files": {
            "//pkgs/drivers/qat/qat_api:qat_api": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat/qat_common",
        "files": {
            "//pkgs/drivers/qat/qat_common:qat_common": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat/qat_hw",
        "files": {
            "//pkgs/drivers/qat/qat_hw:qat_hw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat_c2xxx",
        "files": {
            "//pkgs/drivers/qat_c2xxx:qat_c2xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qat_c2xxxfw",
        "files": {
            "//pkgs/drivers/qat_c2xxxfw:qat_c2xxxfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_200xx",
        "files": {
            "//pkgs/drivers/qatfw/qat_200xx:qat_200xx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_4xxx",
        "files": {
            "//pkgs/drivers/qatfw/qat_4xxx:qat_4xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_c3xxx",
        "files": {
            "//pkgs/drivers/qatfw/qat_c3xxx:qat_c3xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_c4xxx",
        "files": {
            "//pkgs/drivers/qatfw/qat_c4xxx:qat_c4xxx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_c62x",
        "files": {
            "//pkgs/drivers/qatfw/qat_c62x:qat_c62x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qatfw/qat_dh895xcc",
        "files": {
            "//pkgs/drivers/qatfw/qat_dh895xcc:qat_dh895xcc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlnx/qlnxe",
        "files": {
            "//pkgs/drivers/qlnx/qlnxe:qlnxe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlnx/qlnxev",
        "files": {
            "//pkgs/drivers/qlnx/qlnxev:qlnxev": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlnx/qlnxr",
        "files": {
            "//pkgs/drivers/qlnx/qlnxr:qlnxr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlxgb",
        "files": {
            "//pkgs/drivers/qlxgb:qlxgb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlxgbe",
        "files": {
            "//pkgs/drivers/qlxgbe:qlxgbe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/qlxge",
        "files": {
            "//pkgs/drivers/qlxge:qlxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ral",
        "files": {
            "//pkgs/drivers/ral:ral": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ralfw/rt2561",
        "files": {
            "//pkgs/drivers/ralfw/rt2561:rt2561": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ralfw/rt2561s",
        "files": {
            "//pkgs/drivers/ralfw/rt2561s:rt2561s": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ralfw/rt2661",
        "files": {
            "//pkgs/drivers/ralfw/rt2661:rt2661": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ralfw/rt2860",
        "files": {
            "//pkgs/drivers/ralfw/rt2860:rt2860": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/random_fortuna",
        "files": {
            "//pkgs/drivers/random_fortuna:random_fortuna": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/random_other",
        "files": {
            "//pkgs/drivers/random_other:random_other": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rc4",
        "files": {
            "//pkgs/drivers/rc4:rc4": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rccgpio",
        "files": {
            "//pkgs/drivers/rccgpio:rccgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rdma/krping",
        "files": {
            "//pkgs/drivers/rdma/krping:krping": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rdrand_rng",
        "files": {
            "//pkgs/drivers/rdrand_rng:rdrand_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rdseed_rng",
        "files": {
            "//pkgs/drivers/rdseed_rng:rdseed_rng": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/re",
        "files": {
            "//pkgs/drivers/re:re": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rge",
        "files": {
            "//pkgs/drivers/rge:rge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rl",
        "files": {
            "//pkgs/drivers/rl:rl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rndtest",
        "files": {
            "//pkgs/drivers/rndtest:rndtest": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rockchip/rk805",
        "files": {
            "//pkgs/drivers/rockchip/rk805:rk805": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rockchip/rk808",
        "files": {
            "//pkgs/drivers/rockchip/rk808:rk808": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rockchip/rk_dwmmc",
        "files": {
            "//pkgs/drivers/rockchip/rk_dwmmc:rk_dwmmc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rockchip/rk_i2c",
        "files": {
            "//pkgs/drivers/rockchip/rk_i2c:rk_i2c": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rockchip/rk_spi",
        "files": {
            "//pkgs/drivers/rockchip/rk_spi:rk_spi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtsx",
        "files": {
            "//pkgs/drivers/rtsx:rtsx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtw88",
        "files": {
            "//pkgs/drivers/rtw88:rtw88": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtw89",
        "files": {
            "//pkgs/drivers/rtw89:rtw89": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwn",
        "files": {
            "//pkgs/drivers/rtwn:rtwn": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwn_pci",
        "files": {
            "//pkgs/drivers/rtwn_pci:rtwn_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwn_usb",
        "files": {
            "//pkgs/drivers/rtwn_usb:rtwn_usb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8188ee",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8188ee:rtwnrtl8188ee": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8188eu",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8188eu:rtwnrtl8188eu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8188fu",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8188fu:rtwnrtl8188fu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8192cE",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8192cE:rtwnrtl8192cE": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8192cEB",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8192cEB:rtwnrtl8192cEB": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8192cT",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8192cT:rtwnrtl8192cT": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8192cU",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8192cU:rtwnrtl8192cU": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8192eu",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8192eu:rtwnrtl8192eu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8723bu",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8723bu:rtwnrtl8723bu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8812au",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8812au:rtwnrtl8812au": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/rtwnfw/rtwnrtl8821au",
        "files": {
            "//pkgs/drivers/rtwnfw/rtwnrtl8821au:rtwnrtl8821au": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/s3",
        "files": {
            "//pkgs/drivers/s3:s3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/safe",
        "files": {
            "//pkgs/drivers/safe:safe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/safexcel",
        "files": {
            "//pkgs/drivers/safexcel:safexcel": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sbni",
        "files": {
            "//pkgs/drivers/sbni:sbni": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/scc",
        "files": {
            "//pkgs/drivers/scc:scc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sctp",
        "files": {
            "//pkgs/drivers/sctp:sctp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sdhci",
        "files": {
            "//pkgs/drivers/sdhci:sdhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sdhci_acpi",
        "files": {
            "//pkgs/drivers/sdhci_acpi:sdhci_acpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sdhci_fdt",
        "files": {
            "//pkgs/drivers/sdhci_fdt:sdhci_fdt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sdhci_pci",
        "files": {
            "//pkgs/drivers/sdhci_pci:sdhci_pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sdio",
        "files": {
            "//pkgs/drivers/sdio:sdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sem",
        "files": {
            "//pkgs/drivers/sem:sem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/send",
        "files": {
            "//pkgs/drivers/send:send": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sff",
        "files": {
            "//pkgs/drivers/sff:sff": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sfxge",
        "files": {
            "//pkgs/drivers/sfxge:sfxge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sge",
        "files": {
            "//pkgs/drivers/sge:sge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sgx",
        "files": {
            "//pkgs/drivers/sgx:sgx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sgx_linux",
        "files": {
            "//pkgs/drivers/sgx_linux:sgx_linux": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/siftr",
        "files": {
            "//pkgs/drivers/siftr:siftr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/siis",
        "files": {
            "//pkgs/drivers/siis:siis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sis",
        "files": {
            "//pkgs/drivers/sis:sis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sk",
        "files": {
            "//pkgs/drivers/sk:sk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/smartpqi",
        "files": {
            "//pkgs/drivers/smartpqi:smartpqi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/smbfs",
        "files": {
            "//pkgs/drivers/smbfs:smbfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/snp",
        "files": {
            "//pkgs/drivers/snp:snp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/als4000",
        "files": {
            "//pkgs/drivers/sound/driver/als4000:als4000": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/atiixp",
        "files": {
            "//pkgs/drivers/sound/driver/atiixp:atiixp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/cmi",
        "files": {
            "//pkgs/drivers/sound/driver/cmi:cmi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/cs4281",
        "files": {
            "//pkgs/drivers/sound/driver/cs4281:cs4281": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/csa",
        "files": {
            "//pkgs/drivers/sound/driver/csa:csa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/driver",
        "files": {
            "//pkgs/drivers/sound/driver/driver:driver": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/dummy",
        "files": {
            "//pkgs/drivers/sound/driver/dummy:dummy": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/emu10k1",
        "files": {
            "//pkgs/drivers/sound/driver/emu10k1:emu10k1": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/emu10kx",
        "files": {
            "//pkgs/drivers/sound/driver/emu10kx:emu10kx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/envy24",
        "files": {
            "//pkgs/drivers/sound/driver/envy24:envy24": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/envy24ht",
        "files": {
            "//pkgs/drivers/sound/driver/envy24ht:envy24ht": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/es137x",
        "files": {
            "//pkgs/drivers/sound/driver/es137x:es137x": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/fm801",
        "files": {
            "//pkgs/drivers/sound/driver/fm801:fm801": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/hda",
        "files": {
            "//pkgs/drivers/sound/driver/hda:hda": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/hdsp",
        "files": {
            "//pkgs/drivers/sound/driver/hdsp:hdsp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/hdspe",
        "files": {
            "//pkgs/drivers/sound/driver/hdspe:hdspe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/ich",
        "files": {
            "//pkgs/drivers/sound/driver/ich:ich": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/maestro3",
        "files": {
            "//pkgs/drivers/sound/driver/maestro3:maestro3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/neomagic",
        "files": {
            "//pkgs/drivers/sound/driver/neomagic:neomagic": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/solo",
        "files": {
            "//pkgs/drivers/sound/driver/solo:solo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/spicds",
        "files": {
            "//pkgs/drivers/sound/driver/spicds:spicds": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/t4dwave",
        "files": {
            "//pkgs/drivers/sound/driver/t4dwave:t4dwave": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/uaudio",
        "files": {
            "//pkgs/drivers/sound/driver/uaudio:uaudio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/via8233",
        "files": {
            "//pkgs/drivers/sound/driver/via8233:via8233": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/via82c686",
        "files": {
            "//pkgs/drivers/sound/driver/via82c686:via82c686": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/driver/vibes",
        "files": {
            "//pkgs/drivers/sound/driver/vibes:vibes": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sound/sound",
        "files": {
            "//pkgs/drivers/sound/sound:sound": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spe",
        "files": {
            "//pkgs/drivers/spe:spe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/speaker",
        "files": {
            "//pkgs/drivers/speaker:speaker": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spi/at45d",
        "files": {
            "//pkgs/drivers/spi/at45d:at45d": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spi/atopcase",
        "files": {
            "//pkgs/drivers/spi/atopcase:atopcase": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spi/mx25l",
        "files": {
            "//pkgs/drivers/spi/mx25l:mx25l": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spi/spibus",
        "files": {
            "//pkgs/drivers/spi/spibus:spibus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/spigen",
        "files": {
            "//pkgs/drivers/spigen:spigen": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/splash/bmp",
        "files": {
            "//pkgs/drivers/splash/bmp:bmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/splash/pcx",
        "files": {
            "//pkgs/drivers/splash/pcx:pcx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/splash/txt",
        "files": {
            "//pkgs/drivers/splash/txt:txt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ste",
        "files": {
            "//pkgs/drivers/ste:ste": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/stge",
        "files": {
            "//pkgs/drivers/stge:stge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sume",
        "files": {
            "//pkgs/drivers/sume:sume": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/superio",
        "files": {
            "//pkgs/drivers/superio:superio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sym",
        "files": {
            "//pkgs/drivers/sym:sym": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/beastie",
        "files": {
            "//pkgs/drivers/syscons/beastie:beastie": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/blank",
        "files": {
            "//pkgs/drivers/syscons/blank:blank": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/daemon",
        "files": {
            "//pkgs/drivers/syscons/daemon:daemon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/dragon",
        "files": {
            "//pkgs/drivers/syscons/dragon:dragon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/fade",
        "files": {
            "//pkgs/drivers/syscons/fade:fade": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/fire",
        "files": {
            "//pkgs/drivers/syscons/fire:fire": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/green",
        "files": {
            "//pkgs/drivers/syscons/green:green": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/logo",
        "files": {
            "//pkgs/drivers/syscons/logo:logo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/plasma",
        "files": {
            "//pkgs/drivers/syscons/plasma:plasma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/rain",
        "files": {
            "//pkgs/drivers/syscons/rain:rain": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/snake",
        "files": {
            "//pkgs/drivers/syscons/snake:snake": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/star",
        "files": {
            "//pkgs/drivers/syscons/star:star": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/syscons/warp",
        "files": {
            "//pkgs/drivers/syscons/warp:warp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sysvipc/sysvmsg",
        "files": {
            "//pkgs/drivers/sysvipc/sysvmsg:sysvmsg": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sysvipc/sysvsem",
        "files": {
            "//pkgs/drivers/sysvipc/sysvsem:sysvsem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/sysvipc/sysvshm",
        "files": {
            "//pkgs/drivers/sysvipc/sysvshm:sysvshm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tarfs",
        "files": {
            "//pkgs/drivers/tarfs:tarfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tcp/bbr",
        "files": {
            "//pkgs/drivers/tcp/bbr:bbr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tcp/hpts",
        "files": {
            "//pkgs/drivers/tcp/hpts:hpts": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tcp/rack",
        "files": {
            "//pkgs/drivers/tcp/rack:rack": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tcp/tcpmd5",
        "files": {
            "//pkgs/drivers/tcp/tcpmd5:tcpmd5": "boot/modules:555",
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
        "dir": "pkgs/drivers/tglhgpio",
        "files": {
            "//pkgs/drivers/tglhgpio:tglhgpio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/thunderbolt",
        "files": {
            "//pkgs/drivers/thunderbolt:thunderbolt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ti",
        "files": {
            "//pkgs/drivers/ti:ti": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tmpfs",
        "files": {
            "//pkgs/drivers/tmpfs:tmpfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/toecore",
        "files": {
            "//pkgs/drivers/toecore:toecore": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tpm",
        "files": {
            "//pkgs/drivers/tpm:tpm": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/tws",
        "files": {
            "//pkgs/drivers/tws:tws": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/uart",
        "files": {
            "//pkgs/drivers/uart:uart": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ubser",
        "files": {
            "//pkgs/drivers/ubser:ubser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/uchcom",
        "files": {
            "//pkgs/drivers/uchcom:uchcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ucycom",
        "files": {
            "//pkgs/drivers/ucycom:ucycom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/udf",
        "files": {
            "//pkgs/drivers/udf:udf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/udf_iconv",
        "files": {
            "//pkgs/drivers/udf_iconv:udf_iconv": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ufintek",
        "files": {
            "//pkgs/drivers/ufintek:ufintek": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ufs",
        "files": {
            "//pkgs/drivers/ufs:ufs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/ufshci",
        "files": {
            "//pkgs/drivers/ufshci:ufshci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/uinput",
        "files": {
            "//pkgs/drivers/uinput:uinput": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/unionfs",
        "files": {
            "//pkgs/drivers/unionfs:unionfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/atp",
        "files": {
            "//pkgs/drivers/usb/atp:atp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/aue",
        "files": {
            "//pkgs/drivers/usb/aue:aue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/axe",
        "files": {
            "//pkgs/drivers/usb/axe:axe": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/axge",
        "files": {
            "//pkgs/drivers/usb/axge:axge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/bcm2838_xhci",
        "files": {
            "//pkgs/drivers/usb/bcm2838_xhci:bcm2838_xhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/cdce",
        "files": {
            "//pkgs/drivers/usb/cdce:cdce": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/cdceem",
        "files": {
            "//pkgs/drivers/usb/cdceem:cdceem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/cfumass",
        "files": {
            "//pkgs/drivers/usb/cfumass:cfumass": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/cp2112",
        "files": {
            "//pkgs/drivers/usb/cp2112:cp2112": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/cue",
        "files": {
            "//pkgs/drivers/usb/cue:cue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ehci",
        "files": {
            "//pkgs/drivers/usb/ehci:ehci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/g_audio",
        "files": {
            "//pkgs/drivers/usb/g_audio:g_audio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/g_keyboard",
        "files": {
            "//pkgs/drivers/usb/g_keyboard:g_keyboard": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/g_modem",
        "files": {
            "//pkgs/drivers/usb/g_modem:g_modem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/g_mouse",
        "files": {
            "//pkgs/drivers/usb/g_mouse:g_mouse": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/i2ctinyusb",
        "files": {
            "//pkgs/drivers/usb/i2ctinyusb:i2ctinyusb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ipheth",
        "files": {
            "//pkgs/drivers/usb/ipheth:ipheth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/kue",
        "files": {
            "//pkgs/drivers/usb/kue:kue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/mos",
        "files": {
            "//pkgs/drivers/usb/mos:mos": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/mtw",
        "files": {
            "//pkgs/drivers/usb/mtw:mtw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/muge",
        "files": {
            "//pkgs/drivers/usb/muge:muge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ohci",
        "files": {
            "//pkgs/drivers/usb/ohci:ohci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/quirk",
        "files": {
            "//pkgs/drivers/usb/quirk:quirk": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/rsu",
        "files": {
            "//pkgs/drivers/usb/rsu:rsu": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/rsufw/rsurtl8712fw",
        "files": {
            "//pkgs/drivers/usb/rsufw/rsurtl8712fw:rsurtl8712fw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/rue",
        "files": {
            "//pkgs/drivers/usb/rue:rue": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/rum",
        "files": {
            "//pkgs/drivers/usb/rum:rum": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/run",
        "files": {
            "//pkgs/drivers/usb/run:run": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/runfw",
        "files": {
            "//pkgs/drivers/usb/runfw:runfw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/smsc",
        "files": {
            "//pkgs/drivers/usb/smsc:smsc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/template",
        "files": {
            "//pkgs/drivers/usb/template:template": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/u3g",
        "files": {
            "//pkgs/drivers/usb/u3g:u3g": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uacpi",
        "files": {
            "//pkgs/drivers/usb/uacpi:uacpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uark",
        "files": {
            "//pkgs/drivers/usb/uark:uark": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uath",
        "files": {
            "//pkgs/drivers/usb/uath:uath": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ubsa",
        "files": {
            "//pkgs/drivers/usb/ubsa:ubsa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ubser",
        "files": {
            "//pkgs/drivers/usb/ubser:ubser": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uchcom",
        "files": {
            "//pkgs/drivers/usb/uchcom:uchcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ucom",
        "files": {
            "//pkgs/drivers/usb/ucom:ucom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ucycom",
        "files": {
            "//pkgs/drivers/usb/ucycom:ucycom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/udav",
        "files": {
            "//pkgs/drivers/usb/udav:udav": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/udbc",
        "files": {
            "//pkgs/drivers/usb/udbc:udbc": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/udbp",
        "files": {
            "//pkgs/drivers/usb/udbp:udbp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/udl",
        "files": {
            "//pkgs/drivers/usb/udl:udl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uep",
        "files": {
            "//pkgs/drivers/usb/uep:uep": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uether",
        "files": {
            "//pkgs/drivers/usb/uether:uether": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ufoma",
        "files": {
            "//pkgs/drivers/usb/ufoma:ufoma": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uftdi",
        "files": {
            "//pkgs/drivers/usb/uftdi:uftdi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ugensa",
        "files": {
            "//pkgs/drivers/usb/ugensa:ugensa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ugold",
        "files": {
            "//pkgs/drivers/usb/ugold:ugold": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uhci",
        "files": {
            "//pkgs/drivers/usb/uhci:uhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uhid",
        "files": {
            "//pkgs/drivers/usb/uhid:uhid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uhid_snes",
        "files": {
            "//pkgs/drivers/usb/uhid_snes:uhid_snes": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uhso",
        "files": {
            "//pkgs/drivers/usb/uhso:uhso": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uipaq",
        "files": {
            "//pkgs/drivers/usb/uipaq:uipaq": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ukbd",
        "files": {
            "//pkgs/drivers/usb/ukbd:ukbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uled",
        "files": {
            "//pkgs/drivers/usb/uled:uled": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ulpt",
        "files": {
            "//pkgs/drivers/usb/ulpt:ulpt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umass",
        "files": {
            "//pkgs/drivers/usb/umass:umass": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umb",
        "files": {
            "//pkgs/drivers/usb/umb:umb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umcs",
        "files": {
            "//pkgs/drivers/usb/umcs:umcs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umct",
        "files": {
            "//pkgs/drivers/usb/umct:umct": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umodem",
        "files": {
            "//pkgs/drivers/usb/umodem:umodem": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/umoscom",
        "files": {
            "//pkgs/drivers/usb/umoscom:umoscom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ums",
        "files": {
            "//pkgs/drivers/usb/ums:ums": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/upgt",
        "files": {
            "//pkgs/drivers/usb/upgt:upgt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uplcom",
        "files": {
            "//pkgs/drivers/usb/uplcom:uplcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ural",
        "files": {
            "//pkgs/drivers/usb/ural:ural": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/ure",
        "files": {
            "//pkgs/drivers/usb/ure:ure": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/urio",
        "files": {
            "//pkgs/drivers/usb/urio:urio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/urndis",
        "files": {
            "//pkgs/drivers/usb/urndis:urndis": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/urtw",
        "files": {
            "//pkgs/drivers/usb/urtw:urtw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/usb",
        "files": {
            "//pkgs/drivers/usb/usb:usb": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/usbhid",
        "files": {
            "//pkgs/drivers/usb/usbhid:usbhid": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/usfs",
        "files": {
            "//pkgs/drivers/usb/usfs:usfs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/usie",
        "files": {
            "//pkgs/drivers/usb/usie:usie": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uslcom",
        "files": {
            "//pkgs/drivers/usb/uslcom:uslcom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uvideo",
        "files": {
            "//pkgs/drivers/usb/uvideo:uvideo": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uvisor",
        "files": {
            "//pkgs/drivers/usb/uvisor:uvisor": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/uvscom",
        "files": {
            "//pkgs/drivers/usb/uvscom:uvscom": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/wmt",
        "files": {
            "//pkgs/drivers/usb/wmt:wmt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/wsp",
        "files": {
            "//pkgs/drivers/usb/wsp:wsp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/xhci",
        "files": {
            "//pkgs/drivers/usb/xhci:xhci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/usb/zyd",
        "files": {
            "//pkgs/drivers/usb/zyd:zyd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vesa",
        "files": {
            "//pkgs/drivers/vesa:vesa": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vf_i2c",
        "files": {
            "//pkgs/drivers/vf_i2c:vf_i2c": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vge",
        "files": {
            "//pkgs/drivers/vge:vge": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/viawd",
        "files": {
            "//pkgs/drivers/viawd:viawd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/video",
        "files": {
            "//pkgs/drivers/video:video": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/videomode",
        "files": {
            "//pkgs/drivers/videomode:videomode": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/balloon",
        "files": {
            "//pkgs/drivers/virtio/balloon:balloon": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/block",
        "files": {
            "//pkgs/drivers/virtio/block:block": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/console",
        "files": {
            "//pkgs/drivers/virtio/console:console": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/network",
        "files": {
            "//pkgs/drivers/virtio/network:network": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/p9fs",
        "files": {
            "//pkgs/drivers/virtio/p9fs:p9fs": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/pci",
        "files": {
            "//pkgs/drivers/virtio/pci:pci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/random",
        "files": {
            "//pkgs/drivers/virtio/random:random": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/scsi",
        "files": {
            "//pkgs/drivers/virtio/scsi:scsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/virtio/virtio",
        "files": {
            "//pkgs/drivers/virtio/virtio:virtio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vkbd",
        "files": {
            "//pkgs/drivers/vkbd:vkbd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vmd",
        "files": {
            "//pkgs/drivers/vmd:vmd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vmware/pvscsi",
        "files": {
            "//pkgs/drivers/vmware/pvscsi:pvscsi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vmware/vmci",
        "files": {
            "//pkgs/drivers/vmware/vmci:vmci": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vmware/vmxnet3",
        "files": {
            "//pkgs/drivers/vmware/vmxnet3:vmxnet3": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vnic/mrmlbus",
        "files": {
            "//pkgs/drivers/vnic/mrmlbus:mrmlbus": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vnic/thunder_bgx",
        "files": {
            "//pkgs/drivers/vnic/thunder_bgx:thunder_bgx": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vnic/thunder_mdio",
        "files": {
            "//pkgs/drivers/vnic/thunder_mdio:thunder_mdio": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vnic/vnicpf",
        "files": {
            "//pkgs/drivers/vnic/vnicpf:vnicpf": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vr",
        "files": {
            "//pkgs/drivers/vr:vr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/vte",
        "files": {
            "//pkgs/drivers/vte:vte": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wbwd",
        "files": {
            "//pkgs/drivers/wbwd:wbwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wdatwd",
        "files": {
            "//pkgs/drivers/wdatwd:wdatwd": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan",
        "files": {
            "//pkgs/drivers/wlan:wlan": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_acl",
        "files": {
            "//pkgs/drivers/wlan_acl:wlan_acl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_amrr",
        "files": {
            "//pkgs/drivers/wlan_amrr:wlan_amrr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_ccmp",
        "files": {
            "//pkgs/drivers/wlan_ccmp:wlan_ccmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_gcmp",
        "files": {
            "//pkgs/drivers/wlan_gcmp:wlan_gcmp": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_rssadapt",
        "files": {
            "//pkgs/drivers/wlan_rssadapt:wlan_rssadapt": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_tkip",
        "files": {
            "//pkgs/drivers/wlan_tkip:wlan_tkip": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_wep",
        "files": {
            "//pkgs/drivers/wlan_wep:wlan_wep": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wlan_xauth",
        "files": {
            "//pkgs/drivers/wlan_xauth:wlan_xauth": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wpi",
        "files": {
            "//pkgs/drivers/wpi:wpi": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wpifw",
        "files": {
            "//pkgs/drivers/wpifw:wpifw": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/wtap",
        "files": {
            "//pkgs/drivers/wtap:wtap": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/x86bios",
        "files": {
            "//pkgs/drivers/x86bios:x86bios": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/xdr",
        "files": {
            "//pkgs/drivers/xdr:xdr": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/xl",
        "files": {
            "//pkgs/drivers/xl:xl": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/xz",
        "files": {
            "//pkgs/drivers/xz:xz": "boot/modules:555",
        },
    },
    {
        "dir": "pkgs/drivers/zlib",
        "files": {
            "//pkgs/drivers/zlib:zlib": "boot/modules:555",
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
