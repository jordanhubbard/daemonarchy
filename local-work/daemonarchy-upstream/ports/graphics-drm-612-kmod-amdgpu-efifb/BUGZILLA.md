# Bugzilla submission (Product: Ports & Packages, Component: Individual Port(s))

Status: PREPARED, not submitted.  The code itself belongs in
freebsd/drm-kmod (amdgpu_gmc.c); this is the port-patch form for
graphics/drm-612-kmod (maintainer x11@FreeBSD.org).  Choose one channel:
a Bugzilla PR against the port with this patch, or a GitHub PR to
freebsd/drm-kmod with the hunk from files/patch-amdgpu-efifb-reservation.

Title: graphics/drm-612-kmod: amdgpu places GART inside the live EFI framebuffer (fix attached)

Attach: 0001-graphics-drm-612-kmod-Reserve-the-whole-EFI-framebuf.patch
        test-efifb-reservation.py (optional helper test)

Body:

vt(efifb) keeps drawing on the firmware framebuffer until drmfb takes
over.  amdgpu reserves the stolen VGA/vbios area from the start of the
VRAM BAR, but the EFI framebuffer need not start there.  On a
MacBookPro16,1 (AMD Navi14) the BAR is at 0xb0000000 and the EFI
framebuffer at 0xb0600000, length 0x1ea0000, so it ends at VRAM offset
0x24a0000 while the reservation ends at 0x1ea0000.  The GART table is
then placed at 0x1f00000, inside the live console framebuffer.
Write-back PTEs that were valid after binding later read zero, and the
graphics ring times out at attach.

The patch extends the reservation through the end of the EFI
framebuffer when the loader's MODINFOMD_EFI_FB metadata describes a
range wholly inside this GPU's BAR.  Missing metadata, another GPU's
framebuffer, overflowing ranges and a larger existing reservation are
left alone.  FreeBSD-only code (#ifdef __FreeBSD__); nothing imported
from Linux.  PORTREVISION bumped.

Testing: on the MacBookPro16,1 a module built with this patch attached
drmn0 and replaced efifb with drmfb on three consecutive clean boots;
the Wayland desktop ran on the internal panel (radeonsi Navi14, Mesa
26.2.2).  test-efifb-reservation.py compiles the patched helper and
covers the captured overlap, missing metadata, another GPU, exact BAR
bounds, overflowing ranges and a larger existing reservation.  Record:
https://github.com/jordanhubbard/daemonarchy/blob/main/docs/testing-macbookpro16-1-installer-20261022.md#efi-framebuffer-overlap-and-focused-driver-correction

Prepared with AI assistance (Claude Code) for the Daemonarchy project.
