/*
 * PWCBSD - Philips USB webcam driver for FreeBSD 5.4 and higher
 *
 *  Copyright (C) 2006 Raaf 
 *
 * Based on the Linux pwc driver.
 *  
 *  Copyright (C) 1999-2003 Nemosoft Unv.
 *  Copyright (C) 2004-2006 Luc Saillard
 *  
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA  02110-1301  USA
 */

#include "pwc.h"
#include "pwc-dec1.h"
#include "pwc-dec23.h"

static void pwc_isoc_rx_callback(struct usb_xfer *xfer, usb_error_t err);
static void pwc_isoc_handler(struct usb_xfer *xfer, void *addr);
static void pwc_reset_buffers(struct pwc_softc *sc);
static void pwc_free_buffers(struct pwc_softc *sc, int detach);

#ifdef USB_DEBUG
int     pwcdebug = 0;
SYSCTL_NODE(_hw_usb, OID_AUTO, pwc, CTLFLAG_RW, 0, "USB pwc");
SYSCTL_INT(_hw_usb_pwc, OID_AUTO, debug, CTLFLAG_RW,&pwcdebug, 0, "pwc debug level");
#endif
#define MAX_ISOC_ERRORS	20

d_open_t  pwc_open;
d_close_t pwc_close;
d_read_t  pwc_read;
d_ioctl_t pwc_ioctl;
d_mmap_t  pwc_mmap;
d_poll_t  pwc_poll;

struct cdevsw pwc_cdevsw = {
	.d_version	= D_VERSION,
	.d_flags	= D_NEEDGIANT,
	.d_open		= pwc_open,
	.d_close	= pwc_close,
	.d_read		= pwc_read,
	.d_ioctl	= pwc_ioctl,
	.d_poll		= pwc_poll,
	.d_mmap		= pwc_mmap,
	.d_name		= "pwc",
};

static const struct usb_config pwc_config[MAX_ISO_BUFS] = {
	[0] = {
		.type = UE_ISOCHRONOUS,
		.endpoint = UE_ADDR_ANY,
		.direction = UE_DIR_IN,
		.bufsize = 0,	/* use "wMaxPacketSize * frames" */
		.frames = ISO_FRAMES_PER_DESC,
		.flags = {.short_xfer_ok = 1,},
		.callback = &pwc_isoc_rx_callback,
	},

	[1] = {
		.type = UE_ISOCHRONOUS,
		.endpoint = UE_ADDR_ANY,
		.direction = UE_DIR_IN,
		.bufsize = 0,	/* use "wMaxPacketSize * frames" */
		.frames = ISO_FRAMES_PER_DESC,
		.flags = {.short_xfer_ok = 1,},
		.callback = &pwc_isoc_rx_callback,
	},
};

static const struct usb_device_id pwc_devs[] = {
  {USB_VPI(0x0471, 0x0302, 645)}, /* Philips PCA645VC */
  {USB_VPI(0x0471, 0x0303, 646)}, /* Philips PCA646VC */
  {USB_VPI(0x0471, 0x0304, 646)}, /* Askey VC010 type 2 */
  {USB_VPI(0x0471, 0x0307, 675)}, /* Philips PCVC675K (Vesta) */
  {USB_VPI(0x0471, 0x0308, 680)}, /* Philips PCVC680K (Vesta Pro) */
  {USB_VPI(0x0471, 0x030C, 690)}, /* Philips PCVC690K (Vesta Pro Scan) */
  {USB_VPI(0x0471, 0x0310, 730)}, /* Philips PCVC730K (ToUCam Fun)/PCVC830 (ToUCam II) */
  {USB_VPI(0x0471, 0x0311, 740)}, /* Philips PCVC740K (ToUCam Pro)/PCVC840 (ToUCam II) */
  {USB_VPI(0x0471, 0x0312, 750)}, /* Philips PCVC750K (ToUCam Pro Scan) */
  {USB_VPI(0x0471, 0x0313, 720)}, /* Philips PCVC720K/40 (ToUCam XS) */
  {USB_VPI(0x0471, 0x0329, 740)}, /* Philips SPC900NC */
  {USB_VPI(0x069A, 0x0001, 645)}, /* Askey VC010 type 1 */
  {USB_VPI(0x046D, 0x08B0, 740)}, /* Logitech QuickCam Pro 3000 */
  {USB_VPI(0x046D, 0x08B1, 740)}, /* Logitech QuickCam Notebook Pro */
  {USB_VPI(0x046D, 0x08B2, 740)}, /* Logitech QuickCam Pro 4000 */
  {USB_VPI(0x046D, 0x08B3, 740)}, /* Logitech QuickCam Zoom */
  {USB_VPI(0x046D, 0x08B4, 740)}, /* Logitech QuickCam Zoom (new model) */
  {USB_VPI(0x046D, 0x08B5, 740)}, /* Logitech QuickCam Orbit/Sphere */
  {USB_VPI(0x046D, 0x08B6, 730)}, /* Logitech QuickCam (reserved ID) */
  {USB_VPI(0x046D, 0x08B7, 730)}, /* Logitech QuickCam (reserved ID) */
  {USB_VPI(0x046D, 0x08B8, 730)}, /* Logitech QuickCam (reserved ID) */
  {USB_VPI(0x055D, 0x9000, 675)}, /* Samsung MPC-C10 */
  {USB_VPI(0x055D, 0x9001, 675)}, /* Samsung MPC-C30 */
  {USB_VPI(0x055D, 0x9002, 740)}, /* Samsung SNC-35E */
  {USB_VPI(0x041E, 0x400C, 730)}, /* Creative Labs Webcam 5 */
  {USB_VPI(0x041E, 0x4011, 740)}, /* Creative Labs Webcam Pro Ex */
  {USB_VPI(0x04CC, 0x8116, 730)}, /* Sotec Afina Eye  */
  {USB_VPI(0x06BE, 0x8116, 750)}, /* AME Co. Afina Eye */
  {USB_VPI(0x0d81, 0x1910, 740)}, /* Visionite VCS-UC300 */
  {USB_VPI(0x0d81, 0x1900, 730)}, /* Visionite VCS-UM100 */
};

static device_probe_t pwc_probe;
static device_attach_t pwc_attach;
static device_detach_t pwc_detach;

static device_method_t pwc_methods[] = {
	DEVMETHOD(device_probe, pwc_probe),
	DEVMETHOD(device_attach, pwc_attach),
	DEVMETHOD(device_detach, pwc_detach),
	{0,0},
};

static driver_t pwc_driver = {
	"pwc",
	pwc_methods,
	sizeof(struct pwc_softc)
};

MODULE_DEPEND(pwc, usb, 1, 1, 1);

static int
pwc_probe(device_t self)
{
	struct usb_attach_arg *uaa = device_get_ivars(self);

	Trace(TRACE_PROBE,"pwc_probe:\n");

	if (uaa->usb_mode != USB_MODE_HOST)
		return (ENXIO);

	/* Interface 0 is the video interface
	 * Interface 1 is supposed to be audiocontrol
	 * Interface 2 is supposed to be audio
	 */
	if (uaa->info.bIfaceIndex != 0)
		return (ENXIO);

	return (usbd_lookup_id_by_uaa(pwc_devs, sizeof(pwc_devs), uaa));

	return (0); /* success */
}

static int
pwc_attach(device_t self)
{
	struct pwc_softc *sc = device_get_softc(self);
	struct usb_attach_arg *uaa = device_get_ivars(self);
	char *sizenames[PSZ_MAX] = { "sqcif", "qsif", "qcif", "sif", "cif", "vga" };
	const char *tmpstr;
	int i;

	device_set_usb_desc(self);

	sc->sc_dev = self;

	sc->udev = uaa->device;
	sc->type = USB_GET_DRIVER_INFO(uaa);
	sc->release = uaa->info.bcdDevice;
	sc->power_save = 0;

	strcpy(sc->serial,"000-000-000-000");
	
	if(uaa->info.idVendor == 0x046D) {
		if(uaa->info.idProduct == 0x08B4) {
			sc->power_save = 1;
		}
		else if(uaa->info.idProduct == 0x08B5) {
		
			/* Logitech QuickCam Orbit */
			sc->features |= FEATURE_MOTOR_PANTILT;
			sc->angle_range.pan_min  = -7000;
			sc->angle_range.pan_max  =  7000;
			sc->angle_range.tilt_min = -3000;
			sc->angle_range.tilt_max =  2500;
		}
	}

	mtx_init(&sc->ptrlock,device_get_nameunit(sc->sc_dev),NULL,MTX_DEF);

	tmpstr = "video";
	resource_string_value("pwc",device_get_unit(self),"devname",&tmpstr);
	sc->sc_dev_t = make_dev(&pwc_cdevsw, device_get_unit(self),UID_ROOT, GID_OPERATOR,
				0666, "%s%d",tmpstr,device_get_unit(self));
	if (sc->sc_dev_t != NULL)
		sc->sc_dev_t->si_drv1 = sc;
	
	resource_int_value("pwc",device_get_unit(self),"power_save",&sc->power_save);

	sc->stats = 0;
	resource_int_value("pwc",device_get_unit(self),"stats",&sc->stats);

	sc->led_on = 100;
	resource_int_value("pwc",device_get_unit(self),"led_on",&sc->led_on);
	if(sc->led_on < 0)
		sc->led_on = 0;
	
	sc->led_off = 0;
	resource_int_value("pwc",device_get_unit(self),"led_off",&sc->led_off);
	if(sc->led_off < 0)
		sc->led_off = 0;
	
	sc->vframes = 5;
	resource_int_value("pwc",device_get_unit(self),"fps",&sc->vframes);
	if(sc->vframes < 4 || sc->vframes > 30)
		sc->vframes = 5;

#ifdef USE_MMAP
	sc->pwc_mbufs = 2;	/* Default number of mmap() buffers */
#else
	sc->pwc_mbufs = 1;
#endif
	resource_int_value("pwc",device_get_unit(self),"mbufs",&sc->pwc_mbufs);
	if(sc->pwc_mbufs < 1 || sc->pwc_mbufs > MAX_IMAGES)
		sc->pwc_mbufs = 1;
	
	sc->pwc_fbufs = 3;	/* Default number of frame buffers */
	resource_int_value("pwc",device_get_unit(self),"fbufs",&sc->pwc_fbufs);
	if(sc->pwc_fbufs < 2 || sc->pwc_fbufs > MAX_FRAMES)
		sc->pwc_fbufs = 2;
	
	sc->vcompression = 2;	/* 0..3 = uncompressed..high */
	resource_int_value("pwc",device_get_unit(self),"compression",&sc->vcompression);
	if(sc->vcompression > 3)
		sc->vcompression = 3;
			
	sc->vsize = PSZ_SIF;
	tmpstr = NULL;
	resource_string_value("pwc",device_get_unit(self),"size",&tmpstr);
	if(tmpstr != NULL) {
		for (i = 0; i < PSZ_MAX; i++) {
			if (!strcmp(sizenames[i],tmpstr)) { /* Found! */
				sc->vsize = i;
				break;
			}
		}
	}
	if(sc->vsize == PSZ_VGA && sc->vframes > 15)
		sc->vframes = 15;
		
	sc->pwc_pad = 1;
	resource_int_value("pwc",device_get_unit(self),"pad",&sc->pwc_pad);

	pwc_construct(sc);

	if(pwc_get_cmos_sensor(sc, &i) >= 0) {
	
		switch(i) {
		case 0x00:  tmpstr = "Hyundai CMOS sensor"; break;
		case 0x20:  tmpstr = "Sony CCD sensor + TDA8787"; break;
		case 0x2E:  tmpstr = "Sony CCD sensor + Exas 98L59"; break;
		case 0x2F:  tmpstr = "Sony CCD sensor + ADI 9804"; break;
		case 0x30:  tmpstr = "Sharp CCD sensor + TDA8787"; break;
		case 0x3E:  tmpstr = "Sharp CCD sensor + Exas 98L59"; break;
		case 0x3F:  tmpstr = "Sharp CCD sensor + ADI 9804"; break;
		case 0x40:  tmpstr = "UPA 1021 sensor"; break;
		case 0x100: tmpstr = "VGA sensor"; break;
		case 0x101: tmpstr = "PAL MR sensor"; break;
		default:    tmpstr = "unknown type of sensor"; break;
		}
		
		printf("%s: This camera is equipped with a %s (%d)\n",device_get_nameunit(sc->sc_dev),tmpstr, i);
	}
	
	pwc_set_leds(sc, 0, 0);

	if(sc->power_save)
		pwc_camera_power(sc, 0);

	return 0;
}

static int
pwc_detach(device_t self)
{
	struct pwc_softc *sc = device_get_softc(self);

	Trace(TRACE_PROBE,"pwc_detach: sc=%p\n",sc);

	usbd_transfer_unsetup(sc->sc_xfer, MAX_ISO_BUFS);

	sc->error_status = EPIPE;

	if(sc->vopen) {
		if(sc->state & PWC_ASLEEP) {
			wakeup(sc);
		}
		if(sc->state & PWC_POLL) {
			sc->state &= ~PWC_POLL;
			selwakeuppri(&sc->rsel,PZERO);
		}
		printf("%s: Disconnected while webcam is in use!\n",device_get_nameunit(sc->sc_dev));
	}
	
	if(sc->sc_dev_t != NULL)
		destroy_dev(sc->sc_dev_t);
	
	mtx_destroy(&sc->ptrlock);
	pwc_free_buffers(sc,1);
	return 0;
}

int
pwc_open(struct cdev *dev, int flag, int mode, struct thread *p)
{
	struct pwc_softc *sc = dev->si_drv1;
	int i,err;
#ifdef USB_DEBUG
	int unit = device_get_unit(sc->sc_dev);
#endif
	Trace(TRACE_OPEN,"pwc_open: flag=%d, mode=%d, unit=%d\n",flag, mode, unit);

	if(sc->error_status == EPIPE)
		return sc->error_status;

	mtx_lock(&sc->ptrlock);
	if (sc->vopen) {
		mtx_unlock(&sc->ptrlock);
		return EBUSY;
	}
	sc->vopen = 1;
	mtx_unlock(&sc->ptrlock);

	/* Turn on camera */
	if (sc->power_save) {
		err = pwc_camera_power(sc, 1);
		if (err < 0)
			printf("%s: Failed to restore power to the camera! (%d)\n", device_get_nameunit(sc->sc_dev),-err);
	}

	pwc_set_leds(sc, sc->led_on, sc->led_off);
	err = ENOMEM;

	/* Allocate frame buffer structure */
	sc->fbuf = malloc(sc->pwc_fbufs * sizeof(struct pwc_frame_buf), M_USBDEV, M_WAITOK);
	if (sc->fbuf == NULL) {
		printf("%s: Failed to allocate frame buffer structure.\n",device_get_nameunit(sc->sc_dev));
		goto bad;
	}
	memset(sc->fbuf, 0, sc->pwc_fbufs * sizeof(struct pwc_frame_buf));
	
	/* create frame buffers, and make circular ring */
	for (i = 0; i < sc->pwc_fbufs; i++) {
			
		sc->fbuf[i].data = malloc(PWC_FRAME_SIZE,M_USBDEV,M_WAITOK);
		if (sc->fbuf[i].data == NULL) {
			printf("%s: Failed to allocate frame buffer\n", device_get_nameunit(sc->sc_dev));
			goto bad;
		}
		memset(sc->fbuf[i].data, 128, PWC_FRAME_SIZE);
	}
	/* Allocate decompressor table space */
	if(sc->type == 645 || sc->type == 646) 
		sc->decompress_data = malloc(sizeof(struct pwc_dec23_private), M_USBDEV, M_WAITOK);/* TODO & FIXME */
	else
		sc->decompress_data = malloc(sizeof(struct pwc_dec23_private), M_USBDEV, M_WAITOK);/* Timon & Kiara */

	if(sc->decompress_data == NULL) {
		printf("%s: Failed to allocate decompress table.\n",device_get_nameunit(sc->sc_dev));
		goto bad;
	}
	
	/* Allocate image buffer */
	if(sc->image_data == NULL) {
		sc->image_data = malloc(sc->pwc_mbufs * round_page(sc->len_per_image), M_USBDEV, M_WAITOK);
		if(sc->image_data == NULL) {
			printf("%s: Failed to allocate image buffers\n",device_get_nameunit(sc->sc_dev));
			goto bad;
		}
	}
	for(i = 0; i < sc->pwc_mbufs; i++)	{
		sc->images[i].bufmem = ((char*)sc->image_data) + i * round_page(sc->len_per_image);
		sc->images[i].vma_use_count = 0;
	}
	for (; i < MAX_IMAGES; i++)
		sc->images[i].bufmem = NULL;
			
	for (i = 0; i < sc->pwc_mbufs; i++)
		sc->image_used[i] = 0;

	sc->state = 0;
	sc->vframe_count = 0;
	sc->vframes_dumped = 0;
	sc->vframes_error = 0;
	sc->visoc_errors = 0;
	sc->error_status = 0;
	sc->vsnapshot = 0;
	
	/* set fallback videomode */
	i = sc->vframes;
	sc->vframes = 10;
	
	if(sc->type > 730) {
		sc->view.x = 160;
		sc->view.y = 120;
	}
	else {
		sc->view.x = 176;
		sc->view.y = 144;
	}
		
	/* Try the last used video */
	sc->state |= PWC_INIT;	
	err = -pwc_try_video_mode(sc,pwc_image_sizes[sc->vsize].x,pwc_image_sizes[sc->vsize].y,i,sc->vcompression,0);
	sc->state &= ~PWC_INIT;
	
	if(err == 0)
		return 0;

bad:
	pwc_free_buffers(sc,0);
	sc->vopen = 0;
	return err;
}

/* Important: close doesn't get called after a detach */

int
pwc_close(struct cdev *dev, int flag, int mode, struct thread *p)
{
	struct pwc_softc *sc = dev->si_drv1;
#ifdef USB_DEBUG
	int unit = device_get_unit(sc->sc_dev);
#endif
	Trace(TRACE_OPEN,"pwc_close: flag=%d, mode=%d, unit=%d\n", flag, mode, unit);

	/* Dump statistics, but only if a reasonable amount of frames were
	   processed (to prevent endless log-entries in case of snap-shot
	   programs)
	 */
	if(sc->vframe_count > 20 && sc->stats) {
		printf("%s: %d frames received, dumped %d frames, %d frames with errors.\n"
			,device_get_nameunit(sc->sc_dev),sc->vframe_count, sc->vframes_dumped, sc->vframes_error);
	}

	if(sc->type == 645 || sc->type == 646)
		pwc_dec1_exit();
	else
		pwc_dec23_exit();	/* Timon & Kiara */

	pwc_free_buffers(sc,0);
	
	/* Turn off LEDS and power down camera, but only when not unplugged */
	if(sc->error_status != EPIPE) {

		usbd_set_alt_interface_index(sc->udev, sc->sc_iface_index, 0);

		pwc_set_leds(sc,0,0);
		
		if(sc->power_save) {
			if(pwc_camera_power(sc, 0) < 0)
				printf("%s: Failed to power down the camera\n", device_get_nameunit(sc->sc_dev));
		}
	}
	
        sc->vopen = 0;
        return 0;
}

int
pwc_read(struct cdev *dev, struct uio *uio, int flag)
{
	struct pwc_softc *sc = dev->si_drv1;
#ifdef USB_DEBUG
	int unit = device_get_unit(sc->sc_dev);
#endif
        int bytes_to_read;
	int count = uio->uio_resid;
	int err;

	Trace(TRACE_READ,"pwc_read: flag=%d, unit=%d\n", flag, unit);

	if (sc->error_status)
		return sc->error_status;

	/* In case we're doing partial reads, we don't have to wait for a frame */
	if(sc->image_read_pos == 0) {
		
		while ((err = pwc_handle_frame(sc)) == -EBUSY) {
		
			if(flag & O_NONBLOCK)
				return EWOULDBLOCK;
			
			sc->state |= PWC_ASLEEP;	
			err = tsleep(sc, PZERO | PCATCH, "pwcrd", 0);
			sc->state &= ~PWC_ASLEEP;
			
			if(sc->error_status)
				return sc->error_status;
			else if(err)
				return err;
		}
		if(err < 0)
			return -err;
	}

	if(sc->vpalette == VIDEO_PALETTE_RAW)
		bytes_to_read = sc->frame_size;
	else
 		bytes_to_read = sc->view.size;

	/* copy bytes to user space; we allow for partial reads */
	if(count + sc->image_read_pos > bytes_to_read)
		count = bytes_to_read - sc->image_read_pos;
	
	Trace(TRACE_READ_VERBOSE, "pwc_read: wants: %d bytes, reading: %d bytes\n",(int)uio->uio_resid,count);

	err = uiomove(sc->images[sc->fill_image].bufmem + sc->image_read_pos,count,uio);
	if(err)
		return err;
	
	sc->image_read_pos += count;
	if(sc->image_read_pos >= bytes_to_read) { /* All data has been read */
		sc->image_read_pos = 0;
		pwc_next_image(sc);
	}
	
	return 0;
}

int
pwc_ioctl(struct cdev *dev, u_long cmd, caddr_t addr, int flag, struct thread *p)
{
	struct pwc_softc *sc = dev->si_drv1;
	int unit = device_get_unit(sc->sc_dev);

	if (sc->error_status)
		return sc->error_status;
	
	return -pwc_video_do_ioctl(sc,cmd,addr,unit);
}

int
pwc_poll(struct cdev *dev, int events, struct thread *p)
{
	struct pwc_softc *sc = dev->si_drv1;
	int revents = 0;
	
	if(sc->error_status)
		return sc->error_status;

	if (events & (POLLIN | POLLRDNORM)) {
		mtx_lock(&sc->ptrlock);
		if(sc->full_frames == NULL) {
			sc->state |= PWC_POLL;
			selrecord(p,&sc->rsel);
			Trace(TRACE_READ,"pwc_poll: will block\n");
		}
		else {
			revents |= events & (POLLIN | POLLRDNORM);
			Trace(TRACE_READ,"pwc_poll: not blocking\n");
		}
		mtx_unlock(&sc->ptrlock);
	}
	if (events & (POLLOUT | POLLWRNORM)) {
		/* write is not allowed, so no point blocking on it */
		revents |= events & (POLLOUT | POLLWRNORM);
	}
	return revents;
}

int
#ifdef D_VERSION_03
pwc_mmap(struct cdev *dev, vm_ooffset_t offset, vm_paddr_t *paddr, int nprot,
	 __unused vm_memattr_t *memattr)
#else
pwc_mmap(struct cdev *dev, vm_offset_t offset, vm_paddr_t *paddr, int nprot)
#endif
{
#ifdef USE_MMAP
	struct pwc_softc *sc = dev->si_drv1;
	/* int unit = device_get_unit(sc->sc_dev); */

	if (sc->error_status)
		return sc->error_status;

	if(nprot & PROT_EXEC || sc->image_data == NULL || offset < 0 || offset >= sc->pwc_mbufs * round_page(sc->len_per_image))
		return -1;

	*paddr = vtophys(((char*)sc->image_data) + offset);
	Trace(TRACE_MEMORY,"pwc_mmap: phys: 0x%08x offset: 0x%08x\n",*paddr,offset);
	return 0;
#else
	return ENXIO;
#endif
}

int
pwc_try_video_mode(struct pwc_softc *sc, int width, int height, int new_fps, int new_compression, int new_snapshot)
{
	int i, err, ret;

	usbd_transfer_unsetup(sc->sc_xfer, MAX_ISO_BUFS);

	pwc_reset_buffers(sc);
	
	/* Try to set video mode... if that fails fallback to previous mode  */
	ret = pwc_set_video_mode(sc, width, height, new_fps, new_compression, new_snapshot);
	if(ret < 0) {
		Trace(TRACE_FLOW, "pwc_set_video_mode attempt 1 failed.\n");
		err = pwc_set_video_mode(sc,sc->view.x,sc->view.y,sc->vframes,sc->vcompression,sc->vsnapshot);
		if(err < 0) {
		        Trace(TRACE_FLOW, "pwc_set_video_mode attempt 2 failed.\n");
			return err;
		}
	}
	
	sc->drop_frames++; /* try to avoid garbage during switch */
	sc->vsync = 0;

	err = usbd_set_alt_interface_index(sc->udev, sc->sc_iface_index, sc->valternate);
	if(err != USB_ERR_NORMAL_COMPLETION) {
		printf("%s: Failed to set alternate interface to: %d (%d)\n",device_get_nameunit(sc->sc_dev),sc->valternate,err);
		return -err;
	}

	/* Allocate iso transfers */
	if (usbd_transfer_setup(sc->udev, &sc->sc_iface_index, sc->sc_xfer,
	    pwc_config, MAX_ISO_BUFS, sc, &Giant)) {
		printf("%s: Failed to setup USB transfers\n", device_get_nameunit(sc->sc_dev));
		return -err;
	}

	for (i = 0; i < MAX_ISO_BUFS; i++) {
		usbd_transfer_start(sc->sc_xfer[i]);
	}
	
	if(sc->state & PWC_INIT)
		return 0;
	
	return ret;
}

static int
pwc_next_fill_frame(struct pwc_softc *sc)
{
	int ret = 0;
	
	mtx_lock(&sc->ptrlock);

	if(sc->fill_frame != NULL) {
		/* append to 'full' list */
		if (sc->full_frames == NULL) {
			sc->full_frames = sc->fill_frame;
			sc->full_frames_tail = sc->full_frames;
		}
		else {
			sc->full_frames_tail->next = sc->fill_frame;
			sc->full_frames_tail = sc->fill_frame;
		}
	}
	if (sc->empty_frames != NULL) {
		/* We have empty frames available. That's easy */
		sc->fill_frame = sc->empty_frames;
		sc->empty_frames = sc->empty_frames->next;
	}
	else {
		/* Hmm. Take it from the full list */
		sc->fill_frame = sc->full_frames;
		sc->full_frames = sc->full_frames->next;
		ret = 1;
	}
	sc->fill_frame->next = NULL;
	mtx_unlock(&sc->ptrlock);
	return ret;
}

static void
pwc_isoc_rx_callback(struct usb_xfer *xfer, usb_error_t err)
{
	uint8_t i;

	switch(USB_GET_STATE(xfer)) {
	case USB_ST_TRANSFERRED:
		pwc_isoc_handler(xfer, xfer->priv_sc);

		/* FALLTHROUGH */

	case USB_ST_SETUP:
	tr_setup:
		for (i = 0; i != xfer->max_frame_count; i++)
			xfer->frlengths[i] = xfer->max_frame_size;

		xfer->nframes = xfer->max_frame_count;
		usbd_transfer_submit(xfer);
		break;
	default:
		if (xfer->error != USB_ERR_CANCELLED)
			goto tr_setup;
		break;
	}
}

static void
pwc_isoc_handler(struct usb_xfer *xfer, void *addr)
{
	struct pwc_softc *sc = addr;
	struct pwc_frame_buf *fbuf;
	unsigned char *fillptr = NULL;
	int awake = 0;
	int i;

	Trace(TRACE_ISOC_VERBOSE, "pwc_isoc_handler: count=%u\n", xfer->actlen);

	/* Reset ISOC error counter. We did get here, after all. */
	sc->visoc_errors = 0;

	fbuf = sc->fill_frame;
	fillptr = fbuf->data + fbuf->filled;

	/* vsync stuff */
#define NOCOPY 0 
#define SYNCHUNT 1
#define SYNCHED 2

	/* Compact data */
	for (i = 0; i < ISO_FRAMES_PER_DESC; i++) {

		/* XXX there is no individual framestatus in FreeBSD usbstack
		 * so just assume all frames are good
		 */
		u_int16_t flen = xfer->frlengths[i];
		u_int32_t iso_buf = xfer->max_frame_size * i;

		if (flen > 0) { /* if valid data... */
			if(sc->vsync > NOCOPY) { /* ...and we are not sync-hunting... */
				sc->vsync = SYNCHED;
				/* ...copy data to frame buffer, if possible */
				if (flen + fbuf->filled > sc->frame_total_size) {
					Trace(TRACE_ISOC, "Frame buffer overflow (flen = %d,frame_total_size = %d).\n",flen, sc->frame_total_size);
							
					sc->vsync = NOCOPY; /* Hmm, let's wait for an EOF (end-of-frame) */
					sc->vframes_error++;
				}
				else {
					usbd_copy_out(xfer->frbuffers, iso_buf, fillptr, flen);
					fillptr += flen;
				}
			}
			fbuf->filled += flen;
		}

		if(flen >= sc->vlast_packet_size)
			goto eof_done;
		
		/* Shorter packet... We probably have the end of an image-frame; 
		   wake up read() process and let select()/poll() do something.
		   Decompression is done in user time over there.
		 */
		
		if (sc->vsync != SYNCHED)
			goto start_new_frame;
		
		/* The ToUCam Fun CMOS sensor causes the firmware to send 2 or 3 bogus 
		   frames on the USB wire after an exposure change. This conditition is 
		   however detected  in the cam and a bit is set in the header.
		 */
		if (sc->type == 730) {
			unsigned char *ptr = (unsigned char *)fbuf->data;
				
			if (ptr[1] == 1 && ptr[0] & 0x10) {
				sc->drop_frames += 2;
				sc->vframes_error++;
			}
			if ((ptr[0] ^ sc->vmirror) & 0x01) {
				if (ptr[0] & 0x01) {
					sc->snapshot_button_status = 1;
					Debug("pwc: Snapshot button pressed.\n");
				}
				else {
					Debug("pwc: Snapshot button released.\n");
				}
			}
			if ((ptr[0] ^ sc->vmirror) & 0x02) {
				if (ptr[0] & 0x02) {
					Debug("pwc: Image is mirrored.\n");
				}
				else {
					Debug("pwc: Image is normal.\n");
				}
			}
			sc->vmirror = ptr[0] & 0x03;
			/* Sometimes the trailer of the 730 is still sent as a 4 byte packet 
			   after a short frame; this condition is filtered out specifically. A 4 byte
			   frame doesn't make sense anyway.
			   So we get either this sequence: 
			   	drop_bit set -> 4 byte frame -> short frame -> good frame
			   Or this one:
			   	drop_bit set -> short frame -> good frame
			   So we drop either 3 or 2 frames in all!
			 */
			if (fbuf->filled == 4)
				sc->drop_frames++;
		}
		else if (sc->type == 740 || sc->type == 720) {
			unsigned char *ptr = (unsigned char *)fbuf->data;
			if ((ptr[0] ^ sc->vmirror) & 0x01) {
				if (ptr[0] & 0x01) {
					sc->snapshot_button_status = 1;
					Debug("pwc: Snapshot button pressed.\n");
				}
				else {
					Debug("pwc: Snapshot button released.\n");
				}
			}
			sc->vmirror = ptr[0] & 0x03;
		}

		/* In case we were instructed to drop the frame, do so silently.
		   The buffer pointers are not updated either (but the counters are reset below).
		 */
		if(sc->drop_frames > 0) {
			sc->drop_frames--;
		}
		/* Check for underflow first */
		else if(fbuf->filled < sc->frame_total_size) {
			Trace(TRACE_ISOC,"Frame buffer underflow (%d bytes); discarded.\n", fbuf->filled);
			sc->vframes_error++;
		}
		else {
			/* Send only once per EOF */
			awake = 1; /* delay wake_ups */
			/* Find our next frame to fill. This will always succeed, since we
			 * nick a frame from either empty or full list, but if we had to
			 * take it from the full list, it means a frame got dropped.
			 */
			if (pwc_next_fill_frame(sc)) {
				sc->vframes_dumped++;
				if ((sc->vframe_count > FRAME_LOWMARK)) {
					if (sc->vframes_dumped < 20) {
						Trace(TRACE_ISOC,"Dumping frame %d.\n",sc->vframe_count);
					}
					if (sc->vframes_dumped == 20) {
						Trace(TRACE_ISOC,"Dumping frame %d (last message).\n", sc->vframe_count);
					}
				}
			}
			fbuf = sc->fill_frame;
		}
		sc->vframe_count++;
start_new_frame:
		fbuf->filled = 0;
		fillptr = fbuf->data;
		sc->vsync = SYNCHUNT;
eof_done:
		sc->vlast_packet_size = flen;

	}
	if(awake) {
		if(sc->state & PWC_ASLEEP) {
			wakeup(sc);
		}
		if(sc->state & PWC_POLL) {
			sc->state &= ~PWC_POLL;
			selwakeuppri(&sc->rsel, PZERO);
		}
	}
}

int
pwc_handle_frame(struct pwc_softc *sc)
{
	int ret = 0;

	mtx_lock(&sc->ptrlock);
	
	/* First grab our read_frame; this is removed from all lists, so
	   we can release the lock after this without problems */

	if (sc->full_frames == NULL) {
		mtx_unlock(&sc->ptrlock);
		return -EBUSY;
	}
	
	sc->read_frame = sc->full_frames;
	sc->full_frames = sc->full_frames->next;
	sc->read_frame->next = NULL;
	
	/* Decompression is a lenghty process, so it's outside of the lock.
	 * This gives the isoc_handler the opportunity to fill more frames
	 * in the mean time.
	*/

	mtx_unlock(&sc->ptrlock);
	mtx_unlock(&Giant);
	ret = pwc_decompress(sc);
	mtx_lock(&Giant);
	mtx_lock(&sc->ptrlock);

	/* We're done with read_buffer, tack it to the end of the empty buffer list */
	if(sc->empty_frames == NULL) {
		sc->empty_frames = sc->read_frame;
		sc->empty_frames_tail = sc->empty_frames;
	}
	else {
		sc->empty_frames_tail->next = sc->read_frame;
		sc->empty_frames_tail = sc->read_frame;
	}
	
	sc->read_frame = NULL;
	mtx_unlock(&sc->ptrlock);
	return ret;
}

void
pwc_next_image(struct pwc_softc *sc)
{
	sc->image_used[sc->fill_image] = 0;
	sc->fill_image = (sc->fill_image + 1) % sc->pwc_mbufs;
}

static void 
pwc_reset_buffers(struct pwc_softc *sc)
{
	int i;

	mtx_lock(&sc->ptrlock);
	
	sc->full_frames = NULL;
	sc->full_frames_tail = NULL;
	for (i = 0; i < sc->pwc_fbufs; i++) {
		sc->fbuf[i].filled = 0;
		if (i > 0)
			sc->fbuf[i].next = &sc->fbuf[i - 1];
		else
			sc->fbuf->next = NULL;
	}
	sc->empty_frames = &sc->fbuf[sc->pwc_fbufs - 1];
	sc->empty_frames_tail = sc->fbuf;
	sc->read_frame = NULL;
	sc->fill_frame = sc->empty_frames;
	sc->empty_frames = sc->empty_frames->next;

	sc->image_read_pos = 0;
	sc->fill_image = 0;

	mtx_unlock(&sc->ptrlock);
}

static void
pwc_free_buffers(struct pwc_softc *sc, int detach)
{
	int i;
	Trace(TRACE_MEMORY, "Entering free_buffers(%p).\n", sc);

	usbd_transfer_unsetup(sc->sc_xfer, MAX_ISO_BUFS);

	if (sc->fbuf != NULL) {
		for (i = 0; i < sc->pwc_fbufs; i++) {
			if (sc->fbuf[i].data != NULL) {
				free(sc->fbuf[i].data,M_USBDEV);
				sc->fbuf[i].data = NULL;
			}
		}
		free(sc->fbuf,M_USBDEV);
		sc->fbuf = NULL;
	}

	if (sc->decompress_data != NULL) {
		free(sc->decompress_data,M_USBDEV);
		sc->decompress_data = NULL;
	}
#ifdef USE_MMAP
	if(sc->image_data != NULL && detach == 1)
#else
	if(sc->image_data != NULL)
#endif
	{
		free(sc->image_data,M_USBDEV);
		sc->image_data = NULL;
	}
}

#if __FreeBSD_version >= 1400058
DRIVER_MODULE(pwc, uhub, pwc_driver, NULL, NULL);
#else
static devclass_t pwc_devclass;

DRIVER_MODULE(pwc, uhub, pwc_driver, pwc_devclass, NULL, 0);
#endif
