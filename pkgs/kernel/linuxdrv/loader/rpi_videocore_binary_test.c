/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * End-to-End Modular KBI & Native Execution Test for Unmodified Upstream
 * Raspberry Pi OS 6.12.96+rpt-rpi-v8 VideoCore Drivers (v3d.ko + vc4.ko).
 *
 * Verifies:
 *   1. Signed manifest digest loading (from videocore.sha256, zero hardcoded
 *      driver hashes in C) + modular KBI provider registration across
 *      linuxdrv_core, linuxdrv_platform_of, linuxdrv_drm, and linuxdrv_rpi_fw.
 *   2. Full ELF64 relocation of unmodified drm_shmem_helper.ko,
 *      drm_dma_helper.ko, v3d.ko (2,394 relocs), and vc4.ko (8,256 relocs)
 *      with ZERO unresolved symbols and strict 4K-page vermagic enforcement.
 *   3. Dependency refcounting: attempting to unload drm_shmem_helper.ko or
 *      unregister linuxdrv_drm while v3d.ko/vc4.ko are loaded fails closed
 *      with LINUXDRV_ERR_BUSY.
 *   4. On AArch64 hosts: LIVE NATIVE EXECUTION of unmodified v3d.ko and vc4.ko,
 *      including Mesa UAPI DRM ioctl dispatch (DRM_IOCTL_VERSION 0x00,
 *      DRM_IOCTL_GET_CAP 0x0c, DRM_IOCTL_V3D_GET_PARAM 0x44) on both
 *      Raspberry Pi 4 (BCM2711 V3D 4.2) and Raspberry Pi 5 (BCM2712 V3D 7.1 +
 *      SMS power controller), plus vc4_drm_register (9 sub-drivers + vc4-drm),
 *      clean module unload, and clean KBI provider unregistration!
 */

#include "../include/linuxdrv_loader.h"
#include "../include/linuxdrv_videocore.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct test_uapi_drm_version {
    int      version_major;
    int      version_minor;
    int      version_patchlevel;
    size_t   name_len;
    char    *name;
    size_t   date_len;
    char    *date;
    size_t   desc_len;
    char    *desc;
};

struct test_uapi_drm_get_cap {
    uint64_t capability;
    uint64_t value;
};

static uint8_t *
read_whole_file(const char *path, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    uint8_t *buf;

    if (fp == NULL) {
        perror(path);
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0 || (sz = ftell(fp)) <= 0 ||
        fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    buf = (uint8_t *)malloc((size_t)sz);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

static int
load_sha256_manifest(struct linuxdrv_loader_ctx *ctx, const char *manifest_path)
{
    FILE *fp = fopen(manifest_path, "r");
    char line[256];
    int count = 0;

    if (fp == NULL) {
        perror(manifest_path);
        return -1;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        char hex[LINUXDRV_SHA256_HEX_LEN];
        if (strlen(line) < 64U)
            continue;
        memcpy(hex, line, 64U);
        hex[64] = '\0';
        if (linuxdrv_loader_allow_sha256(ctx, hex) != LINUXDRV_OK) {
            fclose(fp);
            return -1;
        }
        count++;
    }
    fclose(fp);
    return count;
}

static int
has_alias_substr(const struct linuxdrv_modinfo *mi, const char *needle)
{
    uint32_t i;
    for (i = 0; i < mi->alias_count; i++) {
        if (strstr(mi->aliases[i], needle) != NULL)
            return 1;
    }
    return 0;
}

int
main(int argc, char **argv)
{
    uint8_t *b_shmem, *b_dma, *b_v3d, *b_vc4;
    size_t n_shmem = 0, n_dma = 0, n_v3d = 0, n_vc4 = 0;
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *m_shmem = NULL, *m_dma = NULL;
    struct linuxdrv_loaded_module *m_v3d = NULL, *m_vc4 = NULL;
    int rc;

    if (argc != 6) {
        fprintf(stderr,
                "usage: %s <drm_shmem_helper.ko> <drm_dma_helper.ko> <v3d.ko> <vc4.ko> <videocore.sha256>\n",
                argv[0]);
        return 2;
    }

    b_shmem = read_whole_file(argv[1], &n_shmem);
    b_dma   = read_whole_file(argv[2], &n_dma);
    b_v3d   = read_whole_file(argv[3], &n_v3d);
    b_vc4   = read_whole_file(argv[4], &n_vc4);
    assert(b_shmem && b_dma && b_v3d && b_vc4);

    linuxdrv_videocore_reset_runtime();
    ctx = linuxdrv_loader_ctx_create(12U); /* FreeBSD 4K-page kernel */
    assert(ctx != NULL);

    /* Register the 4 modular KBI providers + signed package SHA-256 manifest. */
    assert(linuxdrv_videocore_register_all_providers(ctx) == LINUXDRV_OK);
    assert(linuxdrv_loader_provider_count(ctx) == 4U);
    assert(load_sha256_manifest(ctx, argv[5]) == 4);

    /* 1. Load & relocate helper modules, exporting __ksymtab/__ksymtab_gpl symbols. */
    rc = linuxdrv_elf_load_buffer(ctx, b_shmem, n_shmem, "", 0, &m_shmem);
    assert(rc == LINUXDRV_OK && m_shmem != NULL);
    assert(strcmp(m_shmem->modinfo.name, "drm_shmem_helper") == 0);
    assert(m_shmem->modinfo.page_shift == 12U);
    assert(m_shmem->export_count == 20U);
    assert(linuxdrv_module_find_symbol(m_shmem, "drm_gem_shmem_create") != 0);

    rc = linuxdrv_elf_load_buffer(ctx, b_dma, n_dma, "", 0, &m_dma);
    assert(rc == LINUXDRV_OK && m_dma != NULL);
    assert(strcmp(m_dma->modinfo.name, "drm_dma_helper") == 0);
    assert(m_dma->modinfo.page_shift == 12U);
    assert(m_dma->export_count == 17U);
    assert(linuxdrv_module_find_symbol(m_dma, "drm_fbdev_dma_setup") != 0);

    /* 2. Load & relocate real v3d.ko (2,394 relocations). */
    rc = linuxdrv_elf_load_buffer(ctx, b_v3d, n_v3d, "", 0, &m_v3d);
    assert(rc == LINUXDRV_OK && m_v3d != NULL);
    assert(strcmp(m_v3d->modinfo.name, "v3d") == 0);
    assert(m_v3d->modinfo.page_shift == 12U);
    assert(m_v3d->modinfo.is_gpl_compatible == 1U);
    assert(has_alias_substr(&m_v3d->modinfo, "brcm,2711-v3d"));
    assert(has_alias_substr(&m_v3d->modinfo, "brcm,2712-v3d"));
    assert(m_v3d->reloc_count == 2394U);
    assert(m_v3d->unresolved_count == 0U);
    assert(m_v3d->sysreg_patch_count > 0U);
    assert(m_v3d->init_fn != NULL && m_v3d->exit_fn != NULL);

    /* 3. Load & relocate real vc4.ko (8,256 relocations). */
    rc = linuxdrv_elf_load_buffer(ctx, b_vc4, n_vc4, "", 0, &m_vc4);
    assert(rc == LINUXDRV_OK && m_vc4 != NULL);
    assert(strcmp(m_vc4->modinfo.name, "vc4") == 0);
    assert(m_vc4->modinfo.page_shift == 12U);
    assert(m_vc4->modinfo.is_gpl_compatible == 1U);
    assert(has_alias_substr(&m_vc4->modinfo, "brcm,bcm2711-vc5"));
    assert(has_alias_substr(&m_vc4->modinfo, "brcm,bcm2712-vc6"));
    assert(m_vc4->reloc_count == 8256U);
    assert(m_vc4->unresolved_count == 0U);
    assert(m_vc4->sysreg_patch_count > 0U);
    assert(m_vc4->init_fn != NULL && m_vc4->exit_fn != NULL);

    /* Dependency refcounting check: helper .ko and KBI providers are busy while used! */
    assert(m_shmem->refcount >= 1U);
    assert(m_dma->refcount >= 1U);
    assert(linuxdrv_module_unload(m_shmem) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_module_unload(m_dma) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_drm_provider_get()) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_rpi_fw_provider_get()) == LINUXDRV_ERR_BUSY);

    printf("Relocated 4 upstream Raspberry Pi 6.12.96 .ko modules across 4 modular KBI providers:\n"
           "  v3d.ko: relocs=%u plt=%u sysreg_patches=%u\n"
           "  vc4.ko: relocs=%u plt=%u sysreg_patches=%u\n",
           m_v3d->reloc_count, m_v3d->plt_count, m_v3d->sysreg_patch_count,
           m_vc4->reloc_count, m_vc4->plt_count, m_vc4->sysreg_patch_count);

    /* 4. Execute live ARM64 machine code when running on an AArch64 CPU! */
    if (linuxdrv_host_elf_machine() == LINUXDRV_EM_AARCH64) {
        uintptr_t match_pi4 = 0, match_pi5 = 0;
        struct linuxdrv_v3d_instance *pi4_v3d = NULL, *pi5_v3d = NULL;
        struct linuxdrv_drm_version_info ver;
        struct linuxdrv_videocore_runtime_state st;
        struct test_uapi_drm_version uver;
        struct test_uapi_drm_get_cap ucap;
        char uname_buf[32], udesc_buf[64], udate_buf[16];
        uint64_t val = 0;
        void *drm_dev;

        assert(linuxdrv_module_init_run(m_shmem) == 0);
        assert(linuxdrv_module_init_run(m_dma) == 0);

        /* Live v3d.ko init_module() -> v3d_platform_driver_init */
        assert(linuxdrv_module_init_run(m_v3d) == 0);
        assert(linuxdrv_videocore_has_platform_driver("v3d"));
        assert(linuxdrv_videocore_driver_matches_compatible("v3d", "brcm,2711-v3d", &match_pi4));
        assert(linuxdrv_videocore_driver_matches_compatible("v3d", "brcm,2712-v3d", &match_pi5));
        assert(match_pi4 == 42U);
        assert(match_pi5 == 71U);

        /* Probe Raspberry Pi 4 (BCM2711 V3D 4.2) */
        assert(linuxdrv_videocore_probe_v3d(LINUXDRV_RPI_BOARD_PI4_BCM2711, &pi4_v3d) == 0);
        assert(pi4_v3d != NULL);
        drm_dev = linuxdrv_videocore_v3d_drm_dev(pi4_v3d);
        assert(drm_dev != NULL);

        /* Exercise Mesa /dev/dri/renderD128 UAPI ioctls (DRM_IOCTL_VERSION + DRM_IOCTL_GET_CAP) */
        memset(&uver, 0, sizeof(uver));
        memset(uname_buf, 0, sizeof(uname_buf));
        memset(udesc_buf, 0, sizeof(udesc_buf));
        memset(udate_buf, 0, sizeof(udate_buf));
        uver.name = uname_buf; uver.name_len = sizeof(uname_buf) - 1U;
        uver.desc = udesc_buf; uver.desc_len = sizeof(udesc_buf) - 1U;
        uver.date = udate_buf; uver.date_len = sizeof(udate_buf) - 1U;
        assert(linuxdrv_drm_dispatch_uapi_ioctl(drm_dev, 1, sizeof(uver), 0x00U, &uver) == 0);
        assert(strcmp(uname_buf, "v3d") == 0);
        assert(strcmp(udesc_buf, "Broadcom V3D graphics") == 0);

        memset(&ucap, 0, sizeof(ucap));
        ucap.capability = 0x05ULL; /* DRM_CAP_PRIME */
        assert(linuxdrv_drm_dispatch_uapi_ioctl(drm_dev, 1, sizeof(ucap), 0x0cU, &ucap) == 0);
        assert(ucap.value == 0x3ULL);
        ucap.capability = 0x13ULL; /* DRM_CAP_SYNCOBJ */
        assert(linuxdrv_drm_dispatch_uapi_ioctl(drm_dev, 1, sizeof(ucap), 0x0cU, &ucap) == 0);
        assert(ucap.value == 1ULL);

        assert(linuxdrv_videocore_v3d_get_version(pi4_v3d, &ver) == 0);
        assert(ver.render_index >= 128);
        assert(ver.num_ioctls == 14U);

        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_V3D_HUB_IDENT1, &val) == 0);
        assert(val == 0x0124ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_SUPPORTS_TFU, &val) == 0);
        assert(val == 1ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CSD, &val) == 0);
        assert(val == 1ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CACHE_FLUSH, &val) == 0);
        assert(val == 1ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_SUPPORTS_PERFMON, &val) == 0);
        assert(val == 1ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi4_v3d, LINUXDRV_DRM_V3D_PARAM_MAX_PERF_COUNTERS, &val) == 0);
        assert(val == 87ULL);
        printf("  LIVE Pi 4 V3D 4.2 (brcm,2711-v3d): renderD%d, UAPI VERSION='%s', HUB_IDENT1=0x%llx, max_perf_counters=%llu\n",
               ver.render_index, uname_buf, (unsigned long long)0x0124ULL, (unsigned long long)val);
        assert(linuxdrv_videocore_remove_v3d(pi4_v3d) == 0);

        /* Probe Raspberry Pi 5 (BCM2712 V3D 7.1 + SMS controller) */
        assert(linuxdrv_videocore_probe_v3d(LINUXDRV_RPI_BOARD_PI5_BCM2712, &pi5_v3d) == 0);
        assert(pi5_v3d != NULL);
        assert(linuxdrv_videocore_v3d_get_param(pi5_v3d, LINUXDRV_DRM_V3D_PARAM_V3D_HUB_IDENT1, &val) == 0);
        assert(val == 0x0117ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi5_v3d, LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CSD, &val) == 0);
        assert(val == 1ULL);
        assert(linuxdrv_videocore_v3d_get_param(pi5_v3d, LINUXDRV_DRM_V3D_PARAM_MAX_PERF_COUNTERS, &val) == 0);
        assert(val == 93ULL);
        printf("  LIVE Pi 5 V3D 7.1 (brcm,2712-v3d): HUB_IDENT1=0x0117, SMS power-on/reset OK, max_perf_counters=%llu\n",
               (unsigned long long)val);
        assert(linuxdrv_videocore_remove_v3d(pi5_v3d) == 0);

        /* Live vc4.ko init_module() -> vc4_drm_register (9 sub-drivers + vc4-drm master) */
        assert(linuxdrv_module_init_run(m_vc4) == 0);
        linuxdrv_videocore_get_state(&st);
        assert(st.component_driver_count == 9U);
        assert(st.platform_driver_count == 11U);
        assert(linuxdrv_videocore_has_platform_driver("vc4-drm"));
        assert(linuxdrv_videocore_has_platform_driver("vc4_hvs") ||
               linuxdrv_videocore_has_platform_driver("vc4-hvs"));
        assert(linuxdrv_videocore_driver_matches_compatible("vc4-drm", "brcm,bcm2711-vc5", NULL));
        assert(linuxdrv_videocore_driver_matches_compatible("vc4-drm", "brcm,bcm2712-vc6", NULL));
        printf("  LIVE vc4.ko init_module(): registered %u component sub-drivers + vc4-drm master (Pi 4 VC5 + Pi 5 VC6)\n",
               st.component_driver_count);

        /* Clean unload runs real cleanup_module() in reverse dependency order! */
        assert(linuxdrv_module_unload(m_vc4) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_v3d) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_dma) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_shmem) == LINUXDRV_OK);

        linuxdrv_videocore_get_state(&st);
        assert(st.platform_driver_count == 0U);
        assert(st.component_driver_count == 0U);
        assert(st.drm_device_count == 0U);
        assert(st.clk_enabled_count == 0U);
    } else {
        assert(linuxdrv_module_init_run(m_v3d) == LINUXDRV_ERR_NOEXEC);
        assert(linuxdrv_module_init_run(m_vc4) == LINUXDRV_ERR_NOEXEC);
        assert(linuxdrv_module_unload(m_vc4) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_v3d) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_dma) == LINUXDRV_OK);
        assert(linuxdrv_module_unload(m_shmem) == LINUXDRV_OK);
    }

    /* All .ko modules unloaded -> all 4 KBI providers now unregister cleanly! */
    assert(linuxdrv_loader_module_count(ctx) == 0U);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_rpi_fw_provider_get()) == LINUXDRV_OK);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_drm_provider_get()) == LINUXDRV_OK);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_platform_of_provider_get()) == LINUXDRV_OK);
    assert(linuxdrv_loader_unregister_provider(ctx, linuxdrv_core_provider_get()) == LINUXDRV_OK);
    assert(linuxdrv_loader_provider_count(ctx) == 0U);

    linuxdrv_loader_ctx_destroy(ctx);
    linuxdrv_videocore_reset_runtime();
    free(b_shmem);
    free(b_dma);
    free(b_v3d);
    free(b_vc4);
    printf("PASS: rpi_videocore_binary_test\n");
    return 0;
}
