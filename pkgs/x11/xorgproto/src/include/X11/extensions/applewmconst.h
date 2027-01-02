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

#ifndef _APPLEWMCONST_H_
#define _APPLEWMCONST_H_

/* Events. The server sends each event only to clients that select its mask with XAppleWMSelectInput(). */
#define AppleWMControllerNotify		0	/* Xquartz asks the window manager to act */
#define AppleWMActivationNotify		1	/* Xquartz became active or inactive, or its preferences changed */
#define AppleWMPasteboardNotify		2	/* Xquartz asks the pasteboard proxy to act */
#define AppleWMNumberEvents		3

#define AppleWMControllerNotifyMask	(1L << 0)
#define AppleWMActivationNotifyMask	(1L << 1)
#define AppleWMPasteboardNotifyMask	(1L << 2)

/* "Kinds" of ControllerNotify events. Xquartz sends most of them when the user chooses an item in its menus. A kind
   that acts on "the active window" acts on the window that has the X input focus. Kinds 7 and 8 are not used. */
#define AppleWMMinimizeWindow		0	/* Minimize the active window */
#define AppleWMZoomWindow		1	/* Zoom the active window */
#define AppleWMCloseWindow		2	/* Close the active window */
#define AppleWMBringAllToFront		3	/* Show and raise all windows */
#define AppleWMHideWindow		4	/* Hide the active window */
#define AppleWMHideAll			5	/* The user hid the application. Hide all windows. */
#define AppleWMShowAll			6	/* The user unhid the application. Show the hidden windows. */
#define AppleWMWindowMenuItem		9	/* Activate a window. arg is its index in XAppleWMSetWindowMenu(). */
#define AppleWMWindowMenuNotify		10	/* Xquartz rebuilt the Window menu after XAppleWMSetWindowMenu() */
#define AppleWMNextWindow		11	/* Activate the next window */
#define AppleWMPreviousWindow		12	/* Activate the previous window */
/* The user reopened the application, for example with a click on its Dock icon. A server that sends it leaves the
   reopen to the client that selects ControllerNotify events. Older servers do not send it. */
#define AppleWMReopenApplication	13
/* The user answered the alert of X_AppleWMOfferForceQuit. arg is the window of the offer. Accepted means the user
   chose to force the application to quit. Declined means the alert ended without that choice: the user chose to wait,
   the alert timed out, or Xquartz showed another alert already. */
#define AppleWMForceQuitAccepted	14
#define AppleWMForceQuitDeclined	15

/* "Kinds" of ActivationNotify events */
#define AppleWMIsActive			0	/* Xquartz became the active application */
#define AppleWMIsInactive		1	/* Xquartz is no longer the active application */
#define AppleWMReloadPreferences	2	/* The user changed the Xquartz preferences. Read them again. */

/* "Kinds" of PasteboardNotify events */
#define AppleWMCopyToPasteboard		0	/* The user chose Copy. Copy the X selection to the pasteboard. */

/* Errors, relative to the extension's first error code */
#define AppleWMClientNotLocal		0	/* The request came from a client that is not on the local host */
#define AppleWMOperationNotSupported	1	/* The server cannot do the requested operation */
#define AppleWMNumberErrors		(AppleWMOperationNotSupported + 1)

/* Window level ids for XAppleWMSetWindowLevel(). Each id maps to a macOS window level. A higher id is not always
   higher on screen: the desktop level is below the normal level. */
#define AppleWMWindowLevelNormal	0	/* Ordinary windows */
#define AppleWMWindowLevelFloating	1	/* Above normal windows, for example utility windows */
#define AppleWMWindowLevelTornOff	2	/* Above floating windows, for example torn-off menus */
#define AppleWMWindowLevelDock		3	/* Above torn-off windows, for example docks and panels */
#define AppleWMWindowLevelDesktop	4	/* Below all other windows, for example a desktop window */
#define AppleWMNumWindowLevels		5	/* Not a valid request value. The server uses it for the root window. */

/* Possible value for frame_rect argument to XAppleWMFrameGetRect() */
/* Use xp_frame_rect_enum from <Xplugin.h> */

/* Window frame classes */
/* Use xp_frame_class_enum from <Xplugin.h> */

/* Window frame attributes */
/* Use xp_frame_attr_enum from <Xplugin.h> */

/* Limits for X_AppleWMFrameDrawWithIcon, so that the request fits the core
 * 16-bit length field. The server returns BadValue above them.
 */
#define AppleWMFrameIconMaxSize		64	/* icon width and height */
#define AppleWMFrameTitleMaxLength	4096	/* title_length in bytes */

/* Levels for X_AppleWMSetUserAttention. A client that tracks several windows sends the highest level of all windows. It
 * sends a level above 0 for a new request or a rise of the level. When the level falls and no new request happened,
 * it sends AppleWMAttentionNone.
 */
#define AppleWMAttentionNone		0	/* End the open Dock request */
#define AppleWMAttentionInformational	1	/* The Dock icon bounces once */
#define AppleWMAttentionCritical	2	/* The Dock icon bounces until the user activates Xquartz */

/* Flags for X_AppleWMOfferForceQuit */
#define AppleWMForceQuitLocal		(1L << 0)	/* The client stops the process itself after the user accepts */

/* Seconds that the client waits for the process to quit after SIGTERM, before it sends SIGKILL. The alert shows
   them. */
#define AppleWMForceQuitTermGrace	5

/* The longest title of an offer, in bytes. */
#define AppleWMForceQuitTitleMaxLength	1024

#endif /* _APPLEWMCONST_H_ */
