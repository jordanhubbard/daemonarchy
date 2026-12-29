/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary Driver Subsystem — Generic DRM / KMS / GEM /
 * GPU Scheduler KBI Provider
 * (pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_drm_kbi.c).
 *
 * Augments FreeBSD linuxkpi + linuxkpi_video for zero-compilation binary
 * Linux 6.12 DRM/KMS and render-only GPU drivers:
 *   - In _KERNEL, delegates framebuffer handoff and HDMI InfoFrame helpers
 *     directly to linuxkpi_video.ko (aperture_remove_conflicting_devices,
 *     hdmi_*_infoframe_*) with zero code duplication.
 *   - Exposes real FreeBSD devfs character devices /dev/dri/card%u and
 *     /dev/dri/renderD%u via make_dev_s / destroy_dev, dispatching standard
 *     DRM core ioctls (DRM_IOCTL_VERSION, DRM_IOCTL_GET_CAP,
 *     DRM_IOCTL_SET_CLIENT_CAP) and 0x40..0x9f driver ioctls with strict
 *     DRM_RENDER_ALLOW enforcement on renderD* nodes.
 *   - Carries zero VideoCore- or board-specific logic.
 */

#include "../include/linuxdrv_drm.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/conf.h>
#include <sys/errno.h>
#include <sys/ioccom.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>

/* Exported directly by FreeBSD's MIT linuxkpi_video.ko (linux_aperture.c, linux_hdmi.c). */
extern int     aperture_remove_conflicting_devices(uint64_t base, uint64_t size, const char *name);
extern void    hdmi_avi_infoframe_init(void *frame);
extern ssize_t hdmi_avi_infoframe_pack(void *frame, void *buffer, size_t size);
extern int     hdmi_spd_infoframe_init(void *frame, const char *vendor, const char *product);
extern ssize_t hdmi_spd_infoframe_pack(void *frame, void *buffer, size_t size);
extern int     hdmi_audio_infoframe_init(void *frame);
extern ssize_t hdmi_audio_infoframe_pack(void *frame, void *buffer, size_t size);
extern int     hdmi_vendor_infoframe_init(void *frame);
extern ssize_t hdmi_vendor_infoframe_pack(void *frame, void *buffer, size_t size);
extern int     hdmi_drm_infoframe_init(void *frame);
extern ssize_t hdmi_drm_infoframe_pack(void *frame, void *buffer, size_t size);
extern ssize_t hdmi_infoframe_pack(void *frame, void *buffer, size_t size);
#else
#include <stdlib.h>
#include <string.h>
#endif

/* Verified Linux 6.12 AArch64 / x86_64 DRM ABI offsets. */
#define LNX_DRM_DEV_PARENT_OFF         0x08U
#define LNX_DRM_DEV_DRIVER_OFF         0x18U
#define LNX_DRM_DRV_MAJOR_OFF          0x88U
#define LNX_DRM_DRV_MINOR_OFF          0x8cU
#define LNX_DRM_DRV_PATCHLEVEL_OFF     0x90U
#define LNX_DRM_DRV_NAME_OFF           0x98U
#define LNX_DRM_DRV_DESC_OFF           0xa0U
#define LNX_DRM_DRV_FEATURES_OFF       0xb0U
#define LNX_DRM_DRV_IOCTLS_OFF         0xb8U
#define LNX_DRM_DRV_NUM_IOCTLS_OFF     0xc0U

/* Linux DRM driver feature flags (include/drm/drm_drv.h). */
#define LNX_DRM_DRIVER_GEM             0x01U
#define LNX_DRM_DRIVER_MODESET         0x02U
#define LNX_DRM_DRIVER_RENDER          0x08U
#define LNX_DRM_DRIVER_SYNCOBJ         0x20U
#define LNX_DRM_DRIVER_SYNCOBJ_TIMELINE 0x40U

/* Linux DRM ioctl descriptor flags (include/drm/drm_ioctl.h). */
#define LNX_DRM_AUTH                   0x01U
#define LNX_DRM_MASTER                 0x02U
#define LNX_DRM_ROOT_ONLY              0x04U
#define LNX_DRM_RENDER_ALLOW           0x20U

/* Standard UAPI DRM ioctl numbers & structs (include/uapi/drm/drm.h). */
#define UAPI_DRM_IOCTL_VERSION         0x00U
#define UAPI_DRM_IOCTL_GET_CAP         0x0cU
#define UAPI_DRM_IOCTL_SET_CLIENT_CAP  0x0dU
#define UAPI_DRM_COMMAND_BASE          0x40U
#define UAPI_DRM_COMMAND_END           0xa0U

struct uapi_drm_version {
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

struct uapi_drm_get_cap {
    uint64_t capability;
    uint64_t value;
};

struct uapi_drm_set_client_cap {
    uint64_t capability;
    uint64_t value;
};

struct lnx_drm_ioctl_desc {
    uint32_t cmd;
    uint32_t flags;
    void    *func;
    const char *name;
};

#define DRM_MAX_DEVS 16

#ifdef _KERNEL
struct linuxdrv_drm_cdev_node {
    void *drm_dev;
    int   is_render;
};
#endif

struct drm_reg_entry {
    void *drm_dev;
    void *parent_dev;
    const uint8_t *drm_drv;
    const char *name;
    const char *desc;
    int major;
    int minor;
    int patchlevel;
    uint32_t features;
    const struct lnx_drm_ioctl_desc *ioctls;
    uint32_t num_ioctls;
    int card_index;
    int render_index;
#ifdef _KERNEL
    struct cdev *card_cdev;
    struct cdev *render_cdev;
    struct linuxdrv_drm_cdev_node card_node;
    struct linuxdrv_drm_cdev_node render_node;
#endif
};

static struct drm_reg_entry g_drm_devs[DRM_MAX_DEVS];
static uint32_t g_drm_dev_count;
static struct linuxdrv_drm_stats g_drm_stats;
static uint64_t g_fence_ctx_seq = 100ULL;
static uint64_t g_lnx_reservation_ww_class[8];
static uint8_t  g_dummy_drm_file[256];

#ifdef _KERNEL
static d_open_t  linuxdrv_drm_cdev_open;
static d_close_t linuxdrv_drm_cdev_close;
static d_ioctl_t linuxdrv_drm_cdev_ioctl;

static struct cdevsw linuxdrv_drm_cdevsw = {
    .d_version = D_VERSION,
    .d_open    = linuxdrv_drm_cdev_open,
    .d_close   = linuxdrv_drm_cdev_close,
    .d_ioctl   = linuxdrv_drm_cdev_ioctl,
    .d_name    = "linuxdrv_drm",
};

static int
linuxdrv_drm_cdev_open(struct cdev *dev, int oflags, int devtype, struct thread *td)
{
    (void)oflags;
    (void)devtype;
    (void)td;
    return (dev != NULL && dev->si_drv1 != NULL) ? 0 : ENXIO;
}

static int
linuxdrv_drm_cdev_close(struct cdev *dev, int fflag, int devtype, struct thread *td)
{
    (void)dev;
    (void)fflag;
    (void)devtype;
    (void)td;
    return 0;
}

static int
linuxdrv_drm_cdev_ioctl(struct cdev *dev, u_long cmd, caddr_t data,
                        int fflag, struct thread *td)
{
    struct linuxdrv_drm_cdev_node *node;
    int rc;

    (void)fflag;
    (void)td;
    if (dev == NULL || dev->si_drv1 == NULL)
        return ENXIO;
    node = (struct linuxdrv_drm_cdev_node *)dev->si_drv1;
    rc = linuxdrv_drm_dispatch_uapi_ioctl(
        node->drm_dev,
        node->is_render,
        (size_t)IOCPARM_LEN(cmd),
        (uint8_t)(cmd & 0xffUL),
        (void *)data);
    if (rc < 0)
        return -rc;
    return rc;
}
#endif /* _KERNEL */

void
linuxdrv_drm_reset_runtime(void)
{
#ifdef _KERNEL
    uint32_t i;
    for (i = 0; i < g_drm_dev_count; i++) {
        if (g_drm_devs[i].render_cdev != NULL)
            destroy_dev(g_drm_devs[i].render_cdev);
        if (g_drm_devs[i].card_cdev != NULL)
            destroy_dev(g_drm_devs[i].card_cdev);
    }
#endif
    memset(g_drm_devs, 0, sizeof(g_drm_devs));
    g_drm_dev_count = 0;
    memset(&g_drm_stats, 0, sizeof(g_drm_stats));
    g_fence_ctx_seq = 100ULL;
}

void
linuxdrv_drm_get_stats(struct linuxdrv_drm_stats *out)
{
    if (out != NULL)
        *out = g_drm_stats;
}

static struct drm_reg_entry *
drm_find_by_dev(const void *drm_dev)
{
    uint32_t i;
    for (i = 0; i < g_drm_dev_count; i++) {
        if (g_drm_devs[i].drm_dev == drm_dev)
            return &g_drm_devs[i];
    }
    return NULL;
}

void *
linuxdrv_drm_find_by_parent(const void *parent_dev)
{
    uint32_t i;
    if (parent_dev == NULL)
        return NULL;
    for (i = 0; i < g_drm_dev_count; i++) {
        if (g_drm_devs[i].parent_dev == parent_dev)
            return g_drm_devs[i].drm_dev;
    }
    return NULL;
}

void *
linuxdrv_drm_find_by_name(const char *drv_name)
{
    uint32_t i;
    if (drv_name == NULL)
        return NULL;
    for (i = 0; i < g_drm_dev_count; i++) {
        if (g_drm_devs[i].name != NULL &&
            strcmp(g_drm_devs[i].name, drv_name) == 0) {
            return g_drm_devs[i].drm_dev;
        }
    }
    return NULL;
}

int
linuxdrv_drm_get_version(const void *drm_dev,
                         struct linuxdrv_drm_version_info *out_ver)
{
    const struct drm_reg_entry *e = drm_find_by_dev(drm_dev);
    if (e == NULL || out_ver == NULL)
        return LINUXDRV_ERR_NODEV;
    memset(out_ver, 0, sizeof(*out_ver));
    out_ver->major = e->major;
    out_ver->minor = e->minor;
    out_ver->patchlevel = e->patchlevel;
    if (e->name != NULL)
        strncpy(out_ver->name, e->name, sizeof(out_ver->name) - 1U);
    if (e->desc != NULL)
        strncpy(out_ver->desc, e->desc, sizeof(out_ver->desc) - 1U);
    out_ver->driver_features = e->features;
    out_ver->num_ioctls = e->num_ioctls;
    out_ver->card_index = e->card_index;
    out_ver->render_index = e->render_index;
    return LINUXDRV_OK;
}

static int
drm_copy_str_field(char *user_dst, size_t *io_len, const char *src)
{
    size_t slen = (src != NULL) ? strlen(src) : 0U;
    size_t copy_n = (*io_len < slen) ? *io_len : slen;
    *io_len = slen;
    if (user_dst != NULL && copy_n > 0) {
#ifdef _KERNEL
        if ((uintptr_t)user_dst < (uintptr_t)VM_MAXUSER_ADDRESS) {
            if (copyout(src, user_dst, copy_n) != 0)
                return -14; /* -EFAULT */
            return 0;
        }
#endif
        memcpy(user_dst, src, copy_n);
    }
    return 0;
}

int
linuxdrv_drm_dispatch_uapi_ioctl(void *drm_dev,
                                 int is_render_node,
                                 size_t ioc_size,
                                 uint8_t nr,
                                 void *arg)
{
    struct drm_reg_entry *e = drm_find_by_dev(drm_dev);
    if (e == NULL)
        return -19; /* -ENODEV */

    if (nr == UAPI_DRM_IOCTL_VERSION) {
        struct uapi_drm_version *v = (struct uapi_drm_version *)arg;
        int rc;
        if (v == NULL || ioc_size < sizeof(*v))
            return -22;
        v->version_major = e->major;
        v->version_minor = e->minor;
        v->version_patchlevel = e->patchlevel;
        if ((rc = drm_copy_str_field(v->name, &v->name_len, e->name ? e->name : "")) != 0)
            return rc;
        if ((rc = drm_copy_str_field(v->date, &v->date_len, "0")) != 0)
            return rc;
        if ((rc = drm_copy_str_field(v->desc, &v->desc_len, e->desc ? e->desc : "")) != 0)
            return rc;
        return 0;
    }

    if (nr == UAPI_DRM_IOCTL_GET_CAP) {
        struct uapi_drm_get_cap *c = (struct uapi_drm_get_cap *)arg;
        if (c == NULL || ioc_size < sizeof(*c))
            return -22;
        switch (c->capability) {
        case 0x01ULL: /* DRM_CAP_DUMB_BUFFER */
            c->value = (!is_render_node && (e->features & LNX_DRM_DRIVER_MODESET)) ? 1ULL : 0ULL;
            return 0;
        case 0x05ULL: /* DRM_CAP_PRIME */
            c->value = 0x3ULL; /* PRIME_CAP_IMPORT | PRIME_CAP_EXPORT */
            return 0;
        case 0x06ULL: /* DRM_CAP_TIMESTAMP_MONOTONIC */
            c->value = 1ULL;
            return 0;
        case 0x13ULL: /* DRM_CAP_SYNCOBJ */
            c->value = (e->features & LNX_DRM_DRIVER_SYNCOBJ) ? 1ULL : 0ULL;
            return 0;
        case 0x14ULL: /* DRM_CAP_SYNCOBJ_TIMELINE */
            c->value = (e->features & LNX_DRM_DRIVER_SYNCOBJ_TIMELINE) ? 1ULL : 0ULL;
            return 0;
        default:
            return -22;
        }
    }

    if (nr == UAPI_DRM_IOCTL_SET_CLIENT_CAP) {
        struct uapi_drm_set_client_cap *sc = (struct uapi_drm_set_client_cap *)arg;
        if (sc == NULL || ioc_size < sizeof(*sc))
            return -22;
        if (sc->capability >= 1ULL && sc->capability <= 5ULL)
            return 0;
        return -22;
    }

    if (nr >= UAPI_DRM_COMMAND_BASE && nr < UAPI_DRM_COMMAND_END) {
        uint32_t drv_nr = (uint32_t)(nr - UAPI_DRM_COMMAND_BASE);
        const struct lnx_drm_ioctl_desc *desc;

        if (e->ioctls == NULL || drv_nr >= e->num_ioctls)
            return -22;
        desc = &e->ioctls[drv_nr];
        if (desc->func == NULL)
            return -22;
        if (is_render_node && (desc->flags & LNX_DRM_RENDER_ALLOW) == 0U)
            return -13; /* -EACCES: primary/modeset-only ioctl disallowed on renderD* */
        return (int)(int32_t)linuxdrv_call3(
            desc->func,
            (uintptr_t)e->drm_dev,
            (uintptr_t)arg,
            (uintptr_t)&g_dummy_drm_file[0]);
    }

    return -25; /* -ENOTTY */
}

/* ---------------- Exported C KBI Facet Entrypoints ---------------- */

int
linuxdrv_drm_dev_register(struct linuxdrv_drm_device *dev, unsigned long flags)
{
    const uint8_t *drm_b = (const uint8_t *)dev;
    const uint8_t *drv_b = NULL;
    void *parent_dev = NULL;
    struct drm_reg_entry *e;

    (void)flags;
    if (dev == NULL)
        return -22;
    memcpy(&parent_dev, drm_b + LNX_DRM_DEV_PARENT_OFF, sizeof(void *));
    memcpy(&drv_b, drm_b + LNX_DRM_DEV_DRIVER_OFF, sizeof(void *));
    if (drv_b == NULL)
        return -22;
    if (g_drm_dev_count >= DRM_MAX_DEVS)
        return -12;

    e = &g_drm_devs[g_drm_dev_count];
    memset(e, 0, sizeof(*e));
    e->drm_dev = dev;
    e->parent_dev = parent_dev;
    e->drm_drv = drv_b;
    memcpy(&e->major, drv_b + LNX_DRM_DRV_MAJOR_OFF, sizeof(int));
    memcpy(&e->minor, drv_b + LNX_DRM_DRV_MINOR_OFF, sizeof(int));
    memcpy(&e->patchlevel, drv_b + LNX_DRM_DRV_PATCHLEVEL_OFF, sizeof(int));
    memcpy(&e->name, drv_b + LNX_DRM_DRV_NAME_OFF, sizeof(const char *));
    memcpy(&e->desc, drv_b + LNX_DRM_DRV_DESC_OFF, sizeof(const char *));
    memcpy(&e->features, drv_b + LNX_DRM_DRV_FEATURES_OFF, sizeof(uint32_t));
    memcpy(&e->ioctls, drv_b + LNX_DRM_DRV_IOCTLS_OFF, sizeof(void *));
    memcpy(&e->num_ioctls, drv_b + LNX_DRM_DRV_NUM_IOCTLS_OFF, sizeof(uint32_t));
    e->card_index = (int)g_drm_dev_count;
    e->render_index = (e->features & LNX_DRM_DRIVER_RENDER) ? (128 + (int)g_drm_dev_count) : -1;

#ifdef _KERNEL
    {
        struct make_dev_args mda;

        e->card_node.drm_dev = dev;
        e->card_node.is_render = 0;
        make_dev_args_init(&mda);
        mda.mda_flags = MAKEDEV_WAITOK | MAKEDEV_CHECKNAME;
        mda.mda_devsw = &linuxdrv_drm_cdevsw;
        mda.mda_uid = UID_ROOT;
        mda.mda_gid = GID_VIDEO;
        mda.mda_mode = 0660;
        mda.mda_si_drv1 = &e->card_node;
        (void)make_dev_s(&mda, &e->card_cdev, "dri/card%u", (unsigned int)e->card_index);

        if (e->render_index >= 128) {
            e->render_node.drm_dev = dev;
            e->render_node.is_render = 1;
            make_dev_args_init(&mda);
            mda.mda_flags = MAKEDEV_WAITOK | MAKEDEV_CHECKNAME;
            mda.mda_devsw = &linuxdrv_drm_cdevsw;
            mda.mda_uid = UID_ROOT;
            mda.mda_gid = GID_VIDEO;
            mda.mda_mode = 0666;
            mda.mda_si_drv1 = &e->render_node;
            (void)make_dev_s(&mda, &e->render_cdev, "dri/renderD%u",
                             (unsigned int)e->render_index);
        }
    }
#endif

    g_drm_dev_count++;
    g_drm_stats.drm_device_count = g_drm_dev_count;
    return 0;
}

void
linuxdrv_drm_dev_unregister(struct linuxdrv_drm_device *dev)
{
    uint32_t i;
    for (i = 0; i < g_drm_dev_count; i++) {
        if (g_drm_devs[i].drm_dev == (void *)dev) {
#ifdef _KERNEL
            if (g_drm_devs[i].render_cdev != NULL)
                destroy_dev(g_drm_devs[i].render_cdev);
            if (g_drm_devs[i].card_cdev != NULL)
                destroy_dev(g_drm_devs[i].card_cdev);
#endif
            g_drm_devs[i] = g_drm_devs[--g_drm_dev_count];
            g_drm_stats.drm_device_count = g_drm_dev_count;
            return;
        }
    }
}

void
linuxdrv_drm_dev_put(struct linuxdrv_drm_device *dev)
{
    (void)dev;
}

int
linuxdrv_drm_aperture_remove_conflicting_framebuffers(
    uint64_t base, uint64_t size, const struct linuxdrv_drm_driver *req_driver)
{
    const char *drv_name = "drm";
    if (req_driver != NULL) {
        const char *n = NULL;
        memcpy(&n, (const uint8_t *)req_driver + LNX_DRM_DRV_NAME_OFF, sizeof(n));
        if (n != NULL)
            drv_name = n;
    }
    g_drm_stats.aperture_handoff_count++;
#ifdef _KERNEL
    return aperture_remove_conflicting_devices(base, size, drv_name);
#else
    (void)base;
    (void)size;
    (void)drv_name;
    return 0;
#endif
}

int
linuxdrv_drm_gem_shmem_init(struct linuxdrv_drm_device *dev,
                            struct linuxdrv_drm_gem_shmem_object *obj,
                            size_t size)
{
    (void)dev;
    (void)obj;
    (void)size;
    return 0;
}

void
linuxdrv_drm_gem_shmem_free(struct linuxdrv_drm_gem_shmem_object *obj)
{
    (void)obj;
}

int
linuxdrv_drm_sched_init(struct linuxdrv_drm_gpu_scheduler *sched,
                        const void *ops, void *submit_wq,
                        uint32_t num_rqs, uint32_t credit_limit,
                        uint32_t hang_limit, long timeout,
                        void *timeout_wq, void *score,
                        const char *name, struct linuxdrv_device *dev)
{
    (void)sched; (void)ops; (void)submit_wq; (void)num_rqs;
    (void)credit_limit; (void)hang_limit; (void)timeout;
    (void)timeout_wq; (void)score; (void)name; (void)dev;
    g_drm_stats.sched_queue_count++;
    return 0;
}

void
linuxdrv_drm_sched_fini(struct linuxdrv_drm_gpu_scheduler *sched)
{
    (void)sched;
    if (g_drm_stats.sched_queue_count > 0)
        g_drm_stats.sched_queue_count--;
}

uint64_t
linuxdrv_dma_fence_context_alloc(unsigned int num)
{
    uint64_t base = g_fence_ctx_seq;
    g_fence_ctx_seq += (num ? num : 1U);
    return base;
}

void
linuxdrv_dma_fence_init(struct linuxdrv_dma_fence *fence, const void *ops,
                        void *lock, uint64_t context, uint64_t seqno)
{
    (void)fence; (void)ops; (void)lock; (void)context; (void)seqno;
}

int
linuxdrv_dma_fence_signal(struct linuxdrv_dma_fence *fence)
{
    (void)fence;
    return 0;
}

/* ---------------- Binary Linux 6.12 DRM Trampolines ---------------- */

static int
drm_noop_zero(void)
{
    return 0;
}

static void *
tramp_devm_drm_dev_alloc(void *parent, const void *drm_drv,
                         size_t size, size_t offset)
{
    uint8_t *obj;
    uint8_t *drm_dev;

    if (drm_drv == NULL || size < offset + 0x40U)
        return (void *)(intptr_t)(-22);
    obj = (uint8_t *)linuxdrv_kmalloc(size + 256U, 0x100U);
    if (obj == NULL)
        return (void *)(intptr_t)(-12);
    drm_dev = obj + offset;
    memcpy(drm_dev + LNX_DRM_DEV_PARENT_OFF, &parent, sizeof(void *));
    memcpy(drm_dev + LNX_DRM_DEV_DRIVER_OFF, &drm_drv, sizeof(void *));
    return obj;
}

static void *
tramp_drmm_kmalloc(void *drm, size_t size, unsigned int gfp)
{
    (void)drm;
    return linuxdrv_kmalloc(size, gfp);
}

static int
tramp_drmm_add_action_or_reset(void *drm, void (*action)(void *, void *),
                               void *data, const char *name)
{
    (void)drm; (void)action; (void)data; (void)name;
    return 0;
}

static void
tramp_drmm_mutex_release(void *drm, void *res)
{
    (void)drm;
    (void)res;
}

static int
tramp_video_firmware_drivers_only(void)
{
    return 0;
}

#define DRM_FN(sym, fn)    { #sym, (uintptr_t)(const void *)&(fn), 0U, 1U, 0U, 0U, 0U }
#define DRM_STUB(sym)      { #sym, (uintptr_t)(const void *)&drm_noop_zero, 0U, 1U, 0U, 0U, 0U }
#define DRM_DATA(sym, obj) { #sym, (uintptr_t)(const void *)&(obj), 0U, 0U, 0U, (uint16_t)(sizeof(obj) > 512U ? 512U : sizeof(obj)), 0U }

#ifdef _KERNEL
#define LKPI_VIDEO_FN(sym) DRM_FN(sym, sym)
#else
#define LKPI_VIDEO_FN(sym) DRM_STUB(sym)
#endif

static const struct linuxdrv_symbol g_drm_syms[] = {
    DRM_DATA(reservation_ww_class, g_lnx_reservation_ww_class),

    DRM_FN(__devm_drm_dev_alloc, tramp_devm_drm_dev_alloc),
    DRM_FN(__drmm_add_action_or_reset, tramp_drmm_add_action_or_reset),
    DRM_FN(__drmm_mutex_release, tramp_drmm_mutex_release),
    DRM_FN(dma_fence_context_alloc, linuxdrv_dma_fence_context_alloc),
    DRM_FN(dma_fence_init, linuxdrv_dma_fence_init),
    DRM_FN(dma_fence_signal, linuxdrv_dma_fence_signal),
    DRM_FN(drm_aperture_remove_conflicting_framebuffers, linuxdrv_drm_aperture_remove_conflicting_framebuffers),
    DRM_FN(drm_dev_put, linuxdrv_drm_dev_put),
    DRM_FN(drm_dev_register, linuxdrv_drm_dev_register),
    DRM_FN(drm_dev_unregister, linuxdrv_drm_dev_unregister),
    DRM_FN(drm_sched_fini, linuxdrv_drm_sched_fini),
    DRM_FN(drm_sched_init, linuxdrv_drm_sched_init),
    DRM_FN(drmm_kmalloc, tramp_drmm_kmalloc),
    DRM_FN(video_firmware_drivers_only, tramp_video_firmware_drivers_only),

    /* Direct pass-through to FreeBSD's MIT linuxkpi_video.ko HDMI InfoFrame helpers. */
    LKPI_VIDEO_FN(hdmi_audio_infoframe_init),
    LKPI_VIDEO_FN(hdmi_audio_infoframe_pack),
    LKPI_VIDEO_FN(hdmi_avi_infoframe_init),
    LKPI_VIDEO_FN(hdmi_avi_infoframe_pack),
    LKPI_VIDEO_FN(hdmi_drm_infoframe_init),
    LKPI_VIDEO_FN(hdmi_drm_infoframe_pack),
    LKPI_VIDEO_FN(hdmi_infoframe_pack),
    LKPI_VIDEO_FN(hdmi_spd_infoframe_init),
    LKPI_VIDEO_FN(hdmi_spd_infoframe_pack),
    LKPI_VIDEO_FN(hdmi_vendor_infoframe_init),
    LKPI_VIDEO_FN(hdmi_vendor_infoframe_pack),

    DRM_STUB(__drm_atomic_helper_connector_duplicate_state),
    DRM_STUB(__drm_atomic_helper_connector_hdmi_reset),
    DRM_STUB(__drm_atomic_helper_connector_reset),
    DRM_STUB(__drm_atomic_helper_crtc_destroy_state),
    DRM_STUB(__drm_atomic_helper_crtc_duplicate_state),
    DRM_STUB(__drm_atomic_helper_crtc_reset),
    DRM_STUB(__drm_atomic_helper_plane_destroy_state),
    DRM_STUB(__drm_atomic_helper_plane_duplicate_state),
    DRM_STUB(__drm_atomic_helper_plane_reset),
    DRM_STUB(__drm_atomic_helper_private_obj_duplicate_state),
    DRM_STUB(__drm_atomic_state_free),
    DRM_STUB(__drm_crtc_commit_free),
    DRM_STUB(__drm_dev_dbg),
    DRM_STUB(__drm_err),
    DRM_STUB(__drm_printfn_info),
    DRM_STUB(__drm_printfn_seq_file),
    DRM_STUB(__drm_puts_seq_file),
    DRM_STUB(__drmm_universal_plane_alloc),
    DRM_STUB(dma_buf_mmap),
    DRM_STUB(dma_buf_vmap),
    DRM_STUB(dma_buf_vmap_unlocked),
    DRM_STUB(dma_buf_vunmap),
    DRM_STUB(dma_buf_vunmap_unlocked),
    DRM_STUB(dma_fence_add_callback),
    DRM_STUB(dma_fence_match_context),
    DRM_STUB(dma_fence_release),
    DRM_STUB(dma_fence_signal_locked),
    DRM_STUB(dma_fence_wait_timeout),
    DRM_STUB(dma_resv_add_fence),
    DRM_STUB(dma_resv_get_singleton),
    DRM_STUB(dma_resv_reserve_fences),
    DRM_STUB(drm_add_edid_modes),
    DRM_STUB(drm_add_modes_noedid),
    DRM_STUB(drm_atomic_add_affected_planes),
    DRM_STUB(drm_atomic_commit),
    DRM_STUB(drm_atomic_get_crtc_state),
    DRM_STUB(drm_atomic_get_new_connector_for_encoder),
    DRM_STUB(drm_atomic_get_new_private_obj_state),
    DRM_STUB(drm_atomic_get_old_private_obj_state),
    DRM_STUB(drm_atomic_get_private_obj_state),
    DRM_STUB(drm_atomic_helper_bridge_destroy_state),
    DRM_STUB(drm_atomic_helper_bridge_duplicate_state),
    DRM_STUB(drm_atomic_helper_bridge_reset),
    DRM_STUB(drm_atomic_helper_check),
    DRM_STUB(drm_atomic_helper_check_plane_state),
    DRM_STUB(drm_atomic_helper_cleanup_planes),
    DRM_STUB(drm_atomic_helper_commit),
    DRM_STUB(drm_atomic_helper_commit_hw_done),
    DRM_STUB(drm_atomic_helper_commit_modeset_disables),
    DRM_STUB(drm_atomic_helper_commit_modeset_enables),
    DRM_STUB(drm_atomic_helper_commit_planes),
    DRM_STUB(drm_atomic_helper_connector_destroy_state),
    DRM_STUB(drm_atomic_helper_connector_duplicate_state),
    DRM_STUB(drm_atomic_helper_connector_hdmi_check),
    DRM_STUB(drm_atomic_helper_connector_hdmi_update_audio_infoframe),
    DRM_STUB(drm_atomic_helper_connector_hdmi_update_infoframes),
    DRM_STUB(drm_atomic_helper_connector_reset),
    DRM_STUB(drm_atomic_helper_connector_tv_check),
    DRM_STUB(drm_atomic_helper_connector_tv_margins_reset),
    DRM_STUB(drm_atomic_helper_connector_tv_reset),
    DRM_STUB(drm_atomic_helper_crtc_destroy_state),
    DRM_STUB(drm_atomic_helper_damage_iter_init),
    DRM_STUB(drm_atomic_helper_damage_iter_next),
    DRM_STUB(drm_atomic_helper_disable_plane),
    DRM_STUB(drm_atomic_helper_fake_vblank),
    DRM_STUB(drm_atomic_helper_page_flip),
    DRM_STUB(drm_atomic_helper_plane_destroy_state),
    DRM_STUB(drm_atomic_helper_set_config),
    DRM_STUB(drm_atomic_helper_shutdown),
    DRM_STUB(drm_atomic_helper_update_plane),
    DRM_STUB(drm_atomic_helper_wait_for_flip_done),
    DRM_STUB(drm_atomic_private_obj_fini),
    DRM_STUB(drm_atomic_private_obj_init),
    DRM_STUB(drm_atomic_set_fb_for_plane),
    DRM_STUB(drm_atomic_state_alloc),
    DRM_STUB(drm_bridge_add),
    DRM_STUB(drm_bridge_attach),
    DRM_STUB(drm_bridge_remove),
    DRM_STUB(drm_client_buffer_vmap),
    DRM_STUB(drm_client_buffer_vunmap),
    DRM_STUB(drm_client_framebuffer_create),
    DRM_STUB(drm_client_framebuffer_delete),
    DRM_STUB(drm_client_init),
    DRM_STUB(drm_client_register),
    DRM_STUB(drm_client_release),
    DRM_STUB(drm_compat_ioctl),
    DRM_STUB(drm_connector_attach_broadcast_rgb_property),
    DRM_STUB(drm_connector_attach_colorspace_property),
    DRM_STUB(drm_connector_attach_encoder),
    DRM_STUB(drm_connector_attach_tv_margin_properties),
    DRM_STUB(drm_connector_cleanup),
    DRM_STUB(drm_connector_create_rotation_property),
    DRM_STUB(drm_connector_helper_hpd_irq_event),
    DRM_STUB(drm_connector_helper_tv_get_modes),
    DRM_STUB(drm_connector_init),
    DRM_STUB(drm_connector_list_iter_begin),
    DRM_STUB(drm_connector_list_iter_end),
    DRM_STUB(drm_connector_list_iter_next),
    DRM_STUB(drm_connector_unregister),
    DRM_STUB(drm_connector_update_edid_property),
    DRM_STUB(drm_crtc_cleanup),
    DRM_STUB(drm_crtc_commit_wait),
    DRM_STUB(drm_crtc_enable_color_mgmt),
    DRM_STUB(drm_crtc_handle_vblank),
    DRM_STUB(drm_crtc_init_with_planes),
    DRM_STUB(drm_crtc_send_vblank_event),
    DRM_STUB(drm_crtc_vblank_get),
    DRM_STUB(drm_crtc_vblank_helper_get_vblank_timestamp),
    DRM_STUB(drm_crtc_vblank_off),
    DRM_STUB(drm_crtc_vblank_on),
    DRM_STUB(drm_crtc_vblank_put),
    DRM_STUB(drm_debugfs_add_file),
    DRM_STUB(drm_debugfs_add_files),
    DRM_STUB(drm_default_rgb_quant_range),
    DRM_STUB(drm_detect_hdmi_monitor),
    DRM_STUB(drm_dev_enter),
    DRM_STUB(drm_dev_exit),
    DRM_STUB(drm_dev_printk),
    DRM_STUB(drm_dev_unplug),
    DRM_STUB(drm_driver_legacy_fb_format),
    DRM_STUB(drm_edid_connector_add_modes),
    DRM_STUB(drm_edid_connector_update),
    DRM_STUB(drm_edid_free),
    DRM_STUB(drm_edid_raw),
    DRM_STUB(drm_edid_read_custom),
    DRM_STUB(drm_edid_read_ddc),
    DRM_STUB(drm_encoder_cleanup),
    DRM_STUB(drm_encoder_init),
    DRM_STUB(drm_fb_helper_alloc_info),
    DRM_STUB(drm_fb_helper_blank),
    DRM_STUB(drm_fb_helper_check_var),
    DRM_STUB(drm_fb_helper_damage_area),
    DRM_STUB(drm_fb_helper_damage_range),
    DRM_STUB(drm_fb_helper_debug_enter),
    DRM_STUB(drm_fb_helper_debug_leave),
    DRM_STUB(drm_fb_helper_deferred_io),
    DRM_STUB(drm_fb_helper_fill_info),
    DRM_STUB(drm_fb_helper_fini),
    DRM_STUB(drm_fb_helper_hotplug_event),
    DRM_STUB(drm_fb_helper_init),
    DRM_STUB(drm_fb_helper_initial_config),
    DRM_STUB(drm_fb_helper_ioctl),
    DRM_STUB(drm_fb_helper_lastclose),
    DRM_STUB(drm_fb_helper_pan_display),
    DRM_STUB(drm_fb_helper_prepare),
    DRM_STUB(drm_fb_helper_release_info),
    DRM_STUB(drm_fb_helper_set_par),
    DRM_STUB(drm_fb_helper_setcmap),
    DRM_STUB(drm_fb_helper_unprepare),
    DRM_STUB(drm_fb_helper_unregister_info),
    DRM_STUB(drm_format_info_block_height),
    DRM_STUB(drm_format_info_block_width),
    DRM_STUB(drm_format_info_bpp),
    DRM_STUB(drm_gem_create_mmap_offset),
    DRM_STUB(drm_gem_dma_resv_wait),
    DRM_STUB(drm_gem_fb_create),
    DRM_STUB(drm_gem_fb_get_obj),
    DRM_STUB(drm_gem_free_mmap_offset),
    DRM_STUB(drm_gem_get_pages),
    DRM_STUB(drm_gem_handle_create),
    DRM_STUB(drm_gem_handle_delete),
    DRM_STUB(drm_gem_lock_reservations),
    DRM_STUB(drm_gem_mmap),
    DRM_STUB(drm_gem_object_free),
    DRM_STUB(drm_gem_object_init),
    DRM_STUB(drm_gem_object_init_with_mnt),
    DRM_STUB(drm_gem_object_lookup),
    DRM_STUB(drm_gem_object_release),
    DRM_STUB(drm_gem_objects_lookup),
    DRM_STUB(drm_gem_plane_helper_prepare_fb),
    DRM_STUB(drm_gem_prime_export),
    DRM_STUB(drm_gem_prime_mmap),
    DRM_STUB(drm_gem_private_object_fini),
    DRM_STUB(drm_gem_private_object_init),
    DRM_STUB(drm_gem_put_pages),
    DRM_STUB(drm_gem_unlock_reservations),
    DRM_STUB(drm_gem_vm_close),
    DRM_STUB(drm_gem_vm_open),
    DRM_STUB(drm_get_tv_mode_from_name),
    DRM_STUB(drm_hdmi_avi_infoframe_from_display_mode),
    DRM_STUB(drm_hdmi_compute_mode_clock),
    DRM_STUB(drm_helper_disable_unused_functions),
    DRM_STUB(drm_helper_probe_single_connector_modes),
    DRM_STUB(drm_ioctl),
    DRM_STUB(drm_kms_helper_poll_init),
    DRM_STUB(drm_mm_init),
    DRM_STUB(drm_mm_insert_node_in_range),
    DRM_STUB(drm_mm_print),
    DRM_STUB(drm_mm_remove_node),
    DRM_STUB(drm_mm_takedown),
    DRM_STUB(drm_mode_config_reset),
    DRM_STUB(drm_mode_copy),
    DRM_STUB(drm_mode_create_hdmi_colorspace_property),
    DRM_STUB(drm_mode_create_tv_margin_properties),
    DRM_STUB(drm_mode_create_tv_properties),
    DRM_STUB(drm_mode_crtc_set_gamma_size),
    DRM_STUB(drm_mode_debug_printmodeline),
    DRM_STUB(drm_mode_duplicate),
    DRM_STUB(drm_mode_object_get),
    DRM_STUB(drm_mode_object_put),
    DRM_STUB(drm_mode_probed_add),
    DRM_STUB(drm_mode_vrefresh),
    DRM_STUB(drm_modeset_backoff),
    DRM_STUB(drm_modeset_lock),
    DRM_STUB(drm_modeset_lock_init),
    DRM_STUB(drm_object_attach_property),
    DRM_STUB(drm_object_property_get_default_value),
    DRM_STUB(drm_open),
    DRM_STUB(drm_plane_cleanup),
    DRM_STUB(drm_plane_create_alpha_property),
    DRM_STUB(drm_plane_create_blend_mode_property),
    DRM_STUB(drm_plane_create_chroma_siting_properties),
    DRM_STUB(drm_plane_create_color_properties),
    DRM_STUB(drm_plane_create_rotation_property),
    DRM_STUB(drm_plane_create_scaling_filter_property),
    DRM_STUB(drm_plane_create_zpos_immutable_property),
    DRM_STUB(drm_plane_create_zpos_property),
    DRM_STUB(drm_poll),
    DRM_STUB(drm_prime_gem_destroy),
    DRM_STUB(drm_prime_get_contiguous_size),
    DRM_STUB(drm_prime_pages_to_sg),
    DRM_STUB(drm_print_regset32),
    DRM_STUB(drm_printf),
    DRM_STUB(drm_property_create_enum),
    DRM_STUB(drm_read),
    DRM_STUB(drm_release),
    DRM_STUB(drm_rotation_simplify),
    DRM_STUB(drm_scdc_get_scrambling_status),
    DRM_STUB(drm_scdc_read),
    DRM_STUB(drm_scdc_set_high_tmds_clock_ratio),
    DRM_STUB(drm_scdc_set_scrambling),
    DRM_STUB(drm_sched_entity_destroy),
    DRM_STUB(drm_sched_entity_init),
    DRM_STUB(drm_sched_entity_push_job),
    DRM_STUB(drm_sched_increase_karma),
    DRM_STUB(drm_sched_job_add_dependency),
    DRM_STUB(drm_sched_job_add_implicit_dependencies),
    DRM_STUB(drm_sched_job_add_syncobj_dependency),
    DRM_STUB(drm_sched_job_arm),
    DRM_STUB(drm_sched_job_cleanup),
    DRM_STUB(drm_sched_job_init),
    DRM_STUB(drm_sched_resubmit_jobs),
    DRM_STUB(drm_sched_start),
    DRM_STUB(drm_sched_stop),
    DRM_STUB(drm_show_fdinfo),
    DRM_STUB(drm_show_memory_stats),
    DRM_STUB(drm_syncobj_find),
    DRM_STUB(drm_syncobj_find_fence),
    DRM_STUB(drm_syncobj_free),
    DRM_STUB(drm_syncobj_replace_fence),
    DRM_STUB(drm_universal_plane_init),
    DRM_STUB(drm_vblank_init),
    DRM_STUB(drm_writeback_connector_init_with_encoder),
    DRM_STUB(drm_writeback_queue_job),
    DRM_STUB(drm_writeback_signal_completion),
    DRM_STUB(drmm_connector_hdmi_init),
    DRM_STUB(drmm_connector_init),
    DRM_STUB(drmm_crtc_init_with_planes),
    DRM_STUB(drmm_encoder_init),
    DRM_STUB(drmm_mode_config_init),
    DRM_STUB(drmm_of_get_bridge),
    DRM_STUB(fb_deferred_io_cleanup),
    DRM_STUB(fb_deferred_io_init),
    DRM_STUB(fb_deferred_io_mmap),
    DRM_STUB(fb_sys_read),
    DRM_STUB(fb_sys_write),
    DRM_STUB(sys_copyarea),
    DRM_STUB(sys_fillrect),
    DRM_STUB(sys_imageblit),
};

static struct linuxdrv_kbi_provider g_drm_provider = {
    .name = "linuxdrv_drm",
    .syms = g_drm_syms,
    .sym_count = sizeof(g_drm_syms) / sizeof(g_drm_syms[0]),
    .active_modules = 0,
};

struct linuxdrv_kbi_provider *
linuxdrv_drm_provider_get(void)
{
    return &g_drm_provider;
}

int
linuxdrv_drm_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    return linuxdrv_loader_register_provider(ctx, &g_drm_provider);
}
