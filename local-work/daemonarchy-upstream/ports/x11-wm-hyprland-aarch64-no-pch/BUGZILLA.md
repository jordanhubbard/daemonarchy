# Bugzilla submission (Product: Ports & Packages, Component: Individual Port(s))

Title: x11-wm/hyprland: Build without precompiled headers on aarch64 (fixes main-arm64 build)

Attach: 0001-x11-wm-hyprland-Build-without-precompiled-headers-on.patch
Maintainer: tagattie@FreeBSD.org (set maintainer-feedback? to tagattie@)

Body:

hyprland fails to build on the main-arm64 package builder: every
translation unit that uses the CMake precompiled header fails under
devel/llvm19 with

  reference to '__builtin_va_list' is ambiguous

raised from libinput.h through clang's __stdarg_va_list.h.  The port
switches to devel/llvm19 on -CURRENT because base clang there has
assertions enabled.  pkg-fallout reported hyprland-0.56.2_2 failing in
the build phase on 2026-10-23 (log:
https://pkg-status.freebsd.org/ampere2/data/main-arm64-default/p3a3ea9a0eb1f_s1ca7f661853/logs/hyprland-0.56.2_2.log);
0.54.2 failed the same way in March.  The 15.1 aarch64 builder, using
base clang 19.1.7, builds the same version with PCH.

The attached patch sets CMAKE_DISABLE_PRECOMPILE_HEADERS on aarch64
only.  Other architectures are unchanged, so PORTREVISION is not bumped.

Testing: poudriere testport on FreeBSD 16.0-CURRENT aarch64 at ports
3e782916 (no later change to this port): builds with
/usr/local/llvm19/bin/clang++ 19.1.7, CMake reports "Not using
precompiled headers", stage-qa and check-plist pass, install/deinstall
clean.  Record:
https://github.com/jordanhubbard/daemonarchy/blob/main/docs/aarch64.md

The patch was prepared with AI assistance (Claude Code) for the
Daemonarchy project, which needs hyprland on aarch64.
