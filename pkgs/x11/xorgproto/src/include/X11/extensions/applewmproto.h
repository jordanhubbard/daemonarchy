/**************************************************************************

Copyright (c) 2002 Apple Computer, Inc.
All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sub license, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice (including the
next paragraph) shall be included in all copies or substantial portions
of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT.
IN NO EVENT SHALL PRECISION INSIGHT AND/OR ITS SUPPLIERS BE LIABLE FOR
ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

**************************************************************************/

#ifndef _APPLEWMPROTO_H_
#define _APPLEWMPROTO_H_

#include <X11/extensions/applewmconst.h>
#include <X11/X.h>
#include <X11/Xmd.h>

#define APPLEWMNAME "Apple-WM"

#define APPLE_WM_MAJOR_VERSION	1	/* current version numbers */
#define APPLE_WM_MINOR_VERSION	5
#define APPLE_WM_PATCH_VERSION	0

/* Requests. The server accepts every request except QueryVersion only from local clients. A request from another
 * client fails with the AppleWMClientNotLocal error.
 */
#define X_AppleWMQueryVersion		0
#define X_AppleWMFrameGetRect		1
#define X_AppleWMFrameHitTest		2
#define X_AppleWMFrameDraw		3
#define X_AppleWMDisableUpdate		4
#define X_AppleWMReenableUpdate		5
#define X_AppleWMSelectInput		6
#define X_AppleWMSetWindowMenuCheck	7
#define X_AppleWMSetFrontProcess	8
#define X_AppleWMSetWindowLevel		9
#define X_AppleWMSetCanQuit		10
#define X_AppleWMSetWindowMenu		11
#define X_AppleWMSendPSN		12
#define X_AppleWMAttachTransient	13
#define X_AppleWMFrameDrawWithIcon	14
#define X_AppleWMSetUserAttention	15
#define X_AppleWMOfferForceQuit		16
#define X_AppleWMCancelForceQuit	17

/* For the purpose of the structure definitions in this file,
we must redefine the following types in terms of Xmd.h's types, which may
include bit fields.  All of these are #undef'd at the end of this file,
restoring the definitions in X.h.  */

#define Window CARD32
#define Drawable CARD32
#define Font CARD32
#define Pixmap CARD32
#define Cursor CARD32
#define Colormap CARD32
#define GContext CARD32
#define Atom CARD32
#define VisualID CARD32
#define Time CARD32
#define KeyCode CARD8
#define KeySym CARD32

/* Returns the protocol version of the server. */
typedef struct _AppleWMQueryVersion {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMQueryVersion */
    CARD16	length;
} xAppleWMQueryVersionReq;
#define sz_xAppleWMQueryVersionReq	4

typedef struct {
    BYTE	type;			/* X_Reply */
    BOOL	pad1;
    CARD16	sequenceNumber;
    CARD32	length;
    CARD16	majorVersion;		/* major version of WM protocol */
    CARD16	minorVersion;		/* minor version of WM protocol */
    CARD32	patchVersion;		/* patch version of WM protocol */
    CARD32	pad3;
    CARD32	pad4;
    CARD32	pad5;
    CARD32	pad6;
} xAppleWMQueryVersionReply;
#define sz_xAppleWMQueryVersionReply	32

/* DisableUpdate queues display updates until ReenableUpdate, so that several changes appear on screen together.
 * The calls nest. Xquartz ignores screen.
 */
typedef struct _AppleWMDisableUpdate {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMDisableUpdate */
    CARD16	length;
    CARD32	screen;
} xAppleWMDisableUpdateReq;
#define sz_xAppleWMDisableUpdateReq	8

typedef struct _AppleWMReenableUpdate {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMReenableUpdate */
    CARD16	length;
    CARD32	screen;
} xAppleWMReenableUpdateReq;
#define sz_xAppleWMReenableUpdateReq	8

/* Selects which AppleWM events the server sends to this client. */
typedef struct _AppleWMSelectInput {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSelectInput */
    CARD16	length;
    CARD32	mask;			/* AppleWM*NotifyMask bits, or 0 to stop */
} xAppleWMSelectInputReq;
#define sz_xAppleWMSelectInputReq	8

/* The event for AppleWMControllerNotify, AppleWMActivationNotify and AppleWMPasteboardNotify. */
typedef struct _AppleWMNotify {
	BYTE	type;		/* always eventBase + event type */
	BYTE	kind;		/* one of the "kinds" in applewmconst.h for this event type */
	CARD16	sequenceNumber;
	Time	time;		/* time of change */
	CARD16	pad1;
	CARD32	arg;		/* the menu index for AppleWMWindowMenuItem, otherwise 0 */
	CARD32	pad3;
	CARD32  pad4;
	CARD32  pad5;
	CARD32  pad6;
} xAppleWMNotifyEvent;
#define sz_xAppleWMNotifyEvent	32

/* Replaces the window items in the Xquartz Window menu and Dock menu. Followed by nitems entries, padded to a multiple
 * of 4 bytes. Each entry is one shortcut byte, then the UTF-8 item title terminated by a NUL byte. A shortcut byte of 0
 * gives no shortcut. Any other value n gives the key equivalent with the decimal digits of n.
 */
typedef struct _AppleWMSetWindowMenu {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetWindowMenu */
    CARD16	length;
    CARD16	nitems;
    CARD16	pad1;
} xAppleWMSetWindowMenuReq;
#define sz_xAppleWMSetWindowMenuReq	8

/* Puts the check mark on the window menu item at index, to show the active window. */
typedef struct _AppleWMSetWindowMenuCheck {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetWindowMenuCheck */
    CARD16	length;
    CARD32	index;			/* an index out of range, such as -1, removes the check mark */
} xAppleWMSetWindowMenuCheckReq;
#define sz_xAppleWMSetWindowMenuCheckReq 8

/* Makes Xquartz the active application. */
typedef struct _AppleWMSetFrontProcess {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetFrontProcess */
    CARD16	length;
} xAppleWMSetFrontProcessReq;
#define sz_xAppleWMSetFrontProcessReq 4

/* Moves the native window that holds window to a window level. A bad window or level gives BadValue. */
typedef struct _AppleWMSetWindowLevel {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetWindowLevel */
    CARD16	length;
    CARD32	window;
    CARD32	level;			/* an AppleWMWindowLevel* id below AppleWMNumWindowLevels */
} xAppleWMSetWindowLevelReq;
#define sz_xAppleWMSetWindowLevelReq 12

/* Sends the process serial number of the window manager. The Dock then sends the events for X11 windows, such as a
 * click on a minimized window, to that process.
 */
typedef struct _AppleWMSendPSN {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSendPSN */
    CARD16	length;
    CARD32	psn_hi;
    CARD32	psn_lo;
} xAppleWMSendPSNReq;
#define sz_xAppleWMSendPSNReq 12

/* Attaches the native window of child to the native window of parent, so that macOS moves them together. */
typedef struct _AppleWMAttachTransient {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMAttachTransient */
    CARD16	length;
    CARD32	child;
    CARD32	parent;			/* None detaches child */
} xAppleWMAttachTransientReq;
#define sz_xAppleWMAttachTransientReq 12

/* Tells Xquartz whether the user can quit it without a confirmation alert, for example when no window is open. */
typedef struct _AppleWMSetCanQuit {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetCanQuit */
    CARD16	length;
    CARD32	state;			/* nonzero: Xquartz quits without a confirmation alert */
} xAppleWMSetCanQuitReq;
#define sz_xAppleWMSetCanQuitReq 8

/* Asks Xquartz to bounce its Dock icon, or withdraws the request. A level above 0 starts a new Dock request and ends
 * the open one. Level 0 ends the open request. The server returns BadValue for a level above
 * AppleWMAttentionCritical. A request has no effect while Xquartz is the active application. Xquartz ends the request
 * when the user activates it, and when the client that sent the last level above 0 closes its connection.
 */
typedef struct _AppleWMSetUserAttention {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMSetUserAttention */
    CARD16	length;
    CARD32	level;			/* AppleWMAttentionNone, AppleWMAttentionInformational or AppleWMAttentionCritical */
} xAppleWMSetUserAttentionReq;
#define sz_xAppleWMSetUserAttentionReq 8

/* Asks Xquartz to show an alert that offers to force the application that owns window to quit. Followed by
 * title_length bytes of UTF-8 title padded to a multiple of 4. The server returns BadValue for a title longer than
 * AppleWMForceQuitTitleMaxLength or for flags it does not know. The alert shows the title. flags has
 * AppleWMForceQuitLocal when the client stops the process after the user accepts, and the alert then says so.
 *
 * Xquartz shows one alert at a time. Every offer ends with one AppleWMForceQuitAccepted or AppleWMForceQuitDeclined
 * ControllerNotify event, unless the client cancels it. The server sends the event to every client that selects
 * AppleWMControllerNotifyMask. Xquartz closes the alert when the client that sent the offer closes its connection.
 */
typedef struct _AppleWMOfferForceQuit {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMOfferForceQuit */
    CARD16	length;
    CARD32	window;
    CARD32	flags;			/* AppleWMForceQuit* bits */
    CARD32	title_length;
} xAppleWMOfferForceQuitReq;
#define sz_xAppleWMOfferForceQuitReq	16

/* Closes the alert of this client for window, if it shows one. A window of 0 closes the alert of this client for any
 * window. A closed offer gets no event. The request has no effect on the alert of another client.
 */
typedef struct _AppleWMCancelForceQuit {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMCancelForceQuit */
    CARD16	length;
    CARD32	window;
} xAppleWMCancelForceQuitReq;
#define sz_xAppleWMCancelForceQuitReq	8

/* In the frame requests, ix, iy, iw and ih give the inner (client) rectangle and ox, oy, ow and oh give the outer
 * (frame) rectangle, in root window coordinates. frame_class, frame_rect and frame_attr take the xp_frame_class_enum,
 * xp_frame_rect_enum and xp_frame_attr_enum values from <Xplugin.h>.
 *
 * FrameGetRect returns the part of the frame that frame_rect selects, such as the title bar.
 */
typedef struct _AppleWMFrameGetRect {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMFrameGetRect */
    CARD16	length;
    CARD16	frame_class;
    CARD16	frame_rect;
    CARD16	ix;
    CARD16	iy;
    CARD16	iw;
    CARD16	ih;
    CARD16	ox;
    CARD16	oy;
    CARD16	ow;
    CARD16	oh;
} xAppleWMFrameGetRectReq;
#define sz_xAppleWMFrameGetRectReq	24

typedef struct {
    BYTE	type;			/* X_Reply */
    BOOL	pad1;
    CARD16	sequenceNumber;
    CARD32	length;
    CARD16	x;
    CARD16	y;
    CARD16	w;
    CARD16	h;
    CARD32	pad3;
    CARD32	pad4;
    CARD32	pad5;
    CARD32	pad6;
} xAppleWMFrameGetRectReply;
#define sz_xAppleWMFrameGetRectReply	32

/* Returns the frame part, such as the close box, under the point px, py. */
typedef struct _AppleWMFrameHitTest {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMFrameHitTest */
    CARD16	length;
    CARD16	frame_class;
    CARD16	pad1;
    CARD16	px;
    CARD16	py;
    CARD16	ix;
    CARD16	iy;
    CARD16	iw;
    CARD16	ih;
    CARD16	ox;
    CARD16	oy;
    CARD16	ow;
    CARD16	oh;
} xAppleWMFrameHitTestReq;
#define sz_xAppleWMFrameHitTestReq	28

typedef struct {
    BYTE	type;			/* X_Reply */
    BOOL	pad1;
    CARD16	sequenceNumber;
    CARD32	length;
    CARD32	ret;			/* the xp_frame_attr_enum bit of the part under the point, or 0 */
    CARD32	pad2;
    CARD32	pad3;
    CARD32	pad4;
    CARD32	pad5;
    CARD32	pad6;
} xAppleWMFrameHitTestReply;
#define sz_xAppleWMFrameHitTestReply	32

/* Draws the frame of window with the X11 logo as the title bar icon. Followed by title_length bytes of UTF-8 title,
 * padded to a multiple of 4.
 */
typedef struct _AppleWMFrameDraw {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMFrameDraw */
    CARD16	length;
    CARD32	screen;
    CARD32	window;
    CARD16	frame_class;
    CARD16	frame_attr;
    CARD16	ix;
    CARD16	iy;
    CARD16	iw;
    CARD16	ih;
    CARD16	ox;
    CARD16	oy;
    CARD16	ow;
    CARD16	oh;
    CARD32	title_length;
} xAppleWMFrameDrawReq;
#define sz_xAppleWMFrameDrawReq	36

/* Followed by icon_width * icon_height CARD32 premultiplied sRGB pixels
 * (0xAARRGGBB, host byte order, rows top first), then title_length bytes of
 * UTF-8 title padded to a multiple of 4. The request length must match exactly.
 * Width and height 0 draw no icon; FrameDraw draws the X11 logo. A server that
 * has this request reports minor version 5. It draws the X11 logo when it
 * cannot draw the icon.
 */
typedef struct _AppleWMFrameDrawWithIcon {
    CARD8	reqType;		/* always WMReqCode */
    CARD8	wmReqType;		/* always X_AppleWMFrameDrawWithIcon */
    CARD16	length;
    CARD32	screen;
    CARD32	window;
    CARD16	frame_class;
    CARD16	frame_attr;
    CARD16	ix;
    CARD16	iy;
    CARD16	iw;
    CARD16	ih;
    CARD16	ox;
    CARD16	oy;
    CARD16	ow;
    CARD16	oh;
    CARD32	title_length;
    CARD16	icon_width;
    CARD16	icon_height;
} xAppleWMFrameDrawWithIconReq;
#define sz_xAppleWMFrameDrawWithIconReq	40

/* restore these definitions back to the typedefs in X.h */
#undef Window
#undef Drawable
#undef Font
#undef Pixmap
#undef Cursor
#undef Colormap
#undef GContext
#undef Atom
#undef VisualID
#undef Time
#undef KeyCode
#undef KeySym

#endif /* _APPLEWMPROTO_H_ */
