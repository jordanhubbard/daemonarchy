/*-
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * FreeBSD <linux/videodev2.h> compatibility shim over base <sys/videoio.h>
 * for PipeWire's V4L2 SPA plugin (spa/plugins/v4l2).
 *
 * All core V4L2 ioctl numbers and struct layouts come directly from FreeBSD's
 * native <sys/videoio.h> (matching video(4) / uvideo(4)).  Optional newer V4L2
 * fourcc constants and extension ioctls not implemented by video(4) (which
 * returns ENOTTY, triggering PipeWire's built-in VIDIOC_QUERYCTRL and MMAP
 * fallbacks) are provided below so spa-v4l2 compiles unmodified.
 */

#ifndef _FREEBSD_LINUX_VIDEODEV2_H_
#define _FREEBSD_LINUX_VIDEODEV2_H_

#include <sys/types.h>
#include <sys/ioccom.h>
#include <sys/videoio.h>
#include <stdint.h>

typedef uint8_t		__u8;
typedef int8_t		__s8;
typedef uint16_t	__u16;
typedef int16_t		__s16;
typedef uint32_t	__u32;
typedef int32_t		__s32;
typedef uint64_t	__u64;
typedef int64_t		__s64;

/* Additional pixel format fourccs referenced in spa/plugins/v4l2/v4l2-utils.c */
#ifndef V4L2_PIX_FMT_RGB332
#define V4L2_PIX_FMT_RGB332		v4l2_fourcc('R', 'G', 'B', '1')
#endif
#ifndef V4L2_PIX_FMT_RGB444
#define V4L2_PIX_FMT_RGB444		v4l2_fourcc('R', '4', '4', '4')
#endif
#ifndef V4L2_PIX_FMT_ARGB555
#define V4L2_PIX_FMT_ARGB555		v4l2_fourcc('A', 'R', '1', '5')
#endif
#ifndef V4L2_PIX_FMT_XRGB555
#define V4L2_PIX_FMT_XRGB555		v4l2_fourcc('X', 'R', '1', '5')
#endif
#ifndef V4L2_PIX_FMT_ARGB555X
#define V4L2_PIX_FMT_ARGB555X		v4l2_fourcc_be('A', 'R', '1', '5')
#endif
#ifndef V4L2_PIX_FMT_XRGB555X
#define V4L2_PIX_FMT_XRGB555X		v4l2_fourcc_be('X', 'R', '1', '5')
#endif
#ifndef V4L2_PIX_FMT_BGR666
#define V4L2_PIX_FMT_BGR666		v4l2_fourcc('B', 'G', 'R', 'H')
#endif
#ifndef V4L2_PIX_FMT_Y4
#define V4L2_PIX_FMT_Y4			v4l2_fourcc('Y', '0', '4', ' ')
#endif
#ifndef V4L2_PIX_FMT_Y6
#define V4L2_PIX_FMT_Y6			v4l2_fourcc('Y', '0', '6', ' ')
#endif
#ifndef V4L2_PIX_FMT_Y16_BE
#define V4L2_PIX_FMT_Y16_BE		v4l2_fourcc_be('Y', '1', '6', ' ')
#endif
#ifndef V4L2_PIX_FMT_Y10BPACK
#define V4L2_PIX_FMT_Y10BPACK		v4l2_fourcc('Y', '1', '0', 'B')
#endif
#ifndef V4L2_PIX_FMT_PAL8
#define V4L2_PIX_FMT_PAL8		v4l2_fourcc('P', 'A', 'L', '8')
#endif
#ifndef V4L2_PIX_FMT_UV8
#define V4L2_PIX_FMT_UV8		v4l2_fourcc('U', 'V', '8', ' ')
#endif
#ifndef V4L2_PIX_FMT_YVU420M
#define V4L2_PIX_FMT_YVU420M		v4l2_fourcc('Y', 'M', '2', '1')
#endif
#ifndef V4L2_PIX_FMT_YYUV
#define V4L2_PIX_FMT_YYUV		v4l2_fourcc('Y', 'Y', 'U', 'V')
#endif
#ifndef V4L2_PIX_FMT_YUV555
#define V4L2_PIX_FMT_YUV555		v4l2_fourcc('Y', 'U', 'V', 'O')
#endif
#ifndef V4L2_PIX_FMT_YUV565
#define V4L2_PIX_FMT_YUV565		v4l2_fourcc('Y', 'U', 'V', 'P')
#endif
#ifndef V4L2_PIX_FMT_YUV32
#define V4L2_PIX_FMT_YUV32		v4l2_fourcc('Y', 'U', 'V', '4')
#endif
#ifndef V4L2_PIX_FMT_YUV420M
#define V4L2_PIX_FMT_YUV420M		v4l2_fourcc('Y', 'M', '1', '2')
#endif
#ifndef V4L2_PIX_FMT_HI240
#define V4L2_PIX_FMT_HI240		v4l2_fourcc('H', 'I', '2', '4')
#endif
#ifndef V4L2_PIX_FMT_HM12
#define V4L2_PIX_FMT_HM12		v4l2_fourcc('H', 'M', '1', '2')
#endif
#ifndef V4L2_PIX_FMT_NV12M
#define V4L2_PIX_FMT_NV12M		v4l2_fourcc('N', 'M', '1', '2')
#endif
#ifndef V4L2_PIX_FMT_NV21M
#define V4L2_PIX_FMT_NV21M		v4l2_fourcc('N', 'M', '2', '1')
#endif
#ifndef V4L2_PIX_FMT_NV16
#define V4L2_PIX_FMT_NV16		v4l2_fourcc('N', 'V', '1', '6')
#endif
#ifndef V4L2_PIX_FMT_NV61
#define V4L2_PIX_FMT_NV61		v4l2_fourcc('N', 'V', '6', '1')
#endif
#ifndef V4L2_PIX_FMT_NV16M
#define V4L2_PIX_FMT_NV16M		v4l2_fourcc('N', 'M', '1', '6')
#endif
#ifndef V4L2_PIX_FMT_NV61M
#define V4L2_PIX_FMT_NV61M		v4l2_fourcc('N', 'M', '6', '1')
#endif
#ifndef V4L2_PIX_FMT_NV12MT
#define V4L2_PIX_FMT_NV12MT		v4l2_fourcc('T', 'M', '1', '2')
#endif
#ifndef V4L2_PIX_FMT_NV12MT_16X16
#define V4L2_PIX_FMT_NV12MT_16X16	v4l2_fourcc('V', 'M', '1', '2')
#endif
#ifndef V4L2_PIX_FMT_NV24
#define V4L2_PIX_FMT_NV24		v4l2_fourcc('N', 'V', '2', '4')
#endif
#ifndef V4L2_PIX_FMT_NV42
#define V4L2_PIX_FMT_NV42		v4l2_fourcc('N', 'V', '4', '2')
#endif
#ifndef V4L2_PIX_FMT_DV
#define V4L2_PIX_FMT_DV			v4l2_fourcc('d', 'v', 's', 'd')
#endif
#ifndef V4L2_PIX_FMT_MPEG
#define V4L2_PIX_FMT_MPEG		v4l2_fourcc('M', 'P', 'E', 'G')
#endif
#ifndef V4L2_PIX_FMT_H264_NO_SC
#define V4L2_PIX_FMT_H264_NO_SC		v4l2_fourcc('A', 'V', 'C', '1')
#endif
#ifndef V4L2_PIX_FMT_H264_MVC
#define V4L2_PIX_FMT_H264_MVC		v4l2_fourcc('M', '2', '6', '4')
#endif
#ifndef V4L2_PIX_FMT_H263
#define V4L2_PIX_FMT_H263		v4l2_fourcc('H', '2', '6', '3')
#endif
#ifndef V4L2_PIX_FMT_MPEG1
#define V4L2_PIX_FMT_MPEG1		v4l2_fourcc('M', 'P', 'G', '1')
#endif
#ifndef V4L2_PIX_FMT_MPEG2
#define V4L2_PIX_FMT_MPEG2		v4l2_fourcc('M', 'P', 'G', '2')
#endif
#ifndef V4L2_PIX_FMT_XVID
#define V4L2_PIX_FMT_XVID		v4l2_fourcc('X', 'V', 'I', 'D')
#endif
#ifndef V4L2_PIX_FMT_VC1_ANNEX_G
#define V4L2_PIX_FMT_VC1_ANNEX_G	v4l2_fourcc('V', 'C', '1', 'G')
#endif
#ifndef V4L2_PIX_FMT_VC1_ANNEX_L
#define V4L2_PIX_FMT_VC1_ANNEX_L	v4l2_fourcc('V', 'C', '1', 'L')
#endif
#ifndef V4L2_PIX_FMT_VP8
#define V4L2_PIX_FMT_VP8		v4l2_fourcc('V', 'P', '8', '0')
#endif
#ifndef V4L2_PIX_FMT_WNVA
#define V4L2_PIX_FMT_WNVA		v4l2_fourcc('W', 'N', 'V', 'A')
#endif
#ifndef V4L2_PIX_FMT_PWC1
#define V4L2_PIX_FMT_PWC1		v4l2_fourcc('P', 'W', 'C', '1')
#endif
#ifndef V4L2_PIX_FMT_PWC2
#define V4L2_PIX_FMT_PWC2		v4l2_fourcc('P', 'W', 'C', '2')
#endif

#ifndef V4L2_CTRL_FLAG_NEXT_COMPOUND
#define V4L2_CTRL_FLAG_NEXT_COMPOUND	0x40000000
#endif

#ifndef V4L2_CTRL_MAX_DIMS
#define V4L2_CTRL_MAX_DIMS		4
#endif

#ifndef V4L2_SEL_TGT_CROP_BOUNDS
#define V4L2_SEL_TGT_CROP_BOUNDS	0x0002
#endif

#ifndef VIDIOC_EXPBUF
struct v4l2_exportbuffer {
	__u32		type;
	__u32		index;
	__u32		plane;
	__u32		flags;
	__s32		fd;
	__u32		reserved[11];
};
#define VIDIOC_EXPBUF		_IOWR('V', 16, struct v4l2_exportbuffer)
#endif

#ifndef VIDIOC_G_SELECTION
struct v4l2_selection {
	__u32			type;
	__u32			target;
	__u32			flags;
	struct v4l2_rect	r;
	__u32			reserved[9];
};
#define VIDIOC_G_SELECTION	_IOWR('V', 94, struct v4l2_selection)
#endif

#ifndef VIDIOC_QUERY_EXT_CTRL
struct v4l2_query_ext_ctrl {
	__u32		id;
	__u32		type;
	char		name[32];
	__s64		minimum;
	__s64		maximum;
	__u64		step;
	__s64		default_value;
	__u32		flags;
	__u32		elem_size;
	__u32		elems;
	__u32		nr_of_dims;
	__u32		dims[V4L2_CTRL_MAX_DIMS];
	__u32		reserved[32];
};
#define VIDIOC_QUERY_EXT_CTRL	_IOWR('V', 103, struct v4l2_query_ext_ctrl)
#endif

#endif /* _FREEBSD_LINUX_VIDEODEV2_H_ */
