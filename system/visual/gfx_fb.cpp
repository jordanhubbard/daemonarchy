// SPDX-License-Identifier: BSD-2-Clause
// The FreeBSD vt(4) framebuffer backend of the pixel layer (the path Xorg's scfb uses): FBIOGTYPE, FBIO_GETLINEWIDTH and
// FBIO_GETRGBOFFS on the console tty, KDSETMODE KD_GRAPHICS so vt stops drawing text, mmap of the frame buffer.
#include "gfx.hpp"

#include <algorithm>
#include <cstring>

#if defined(__FreeBSD__)
#include <sys/consio.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace davisual::gfx {

#if defined(__FreeBSD__)
std::unique_ptr<Framebuffer> Framebuffer::open(int tty_fd, std::string* why) {
  auto fail = [&](const std::string& m) { if (why) *why = m; return std::unique_ptr<Framebuffer>(); };
  struct fbtype fb;
  if (ioctl(tty_fd, FBIOGTYPE, &fb) != 0) return fail("not a frame buffer console");
  if (fb.fb_depth != 32 || fb.fb_width <= 0 || fb.fb_height <= 0) return fail("frame buffer is not 32 bits per pixel");
  u_int stride = 0;
  if (ioctl(tty_fd, FBIO_GETLINEWIDTH, &stride) != 0 || stride < static_cast<u_int>(fb.fb_width) * 4) return fail("no line width");
  std::unique_ptr<Framebuffer> f(new Framebuffer());
  f->w_ = fb.fb_width;
  f->h_ = fb.fb_height;
  f->stride_ = static_cast<int>(stride);
  struct fb_rgboffs offs;
  if (ioctl(tty_fd, FBIO_GETRGBOFFS, &offs) == 0 && (offs.red || offs.green || offs.blue)) {
    f->rshift_ = static_cast<int>(offs.red);
    f->gshift_ = static_cast<int>(offs.green);
    f->bshift_ = static_cast<int>(offs.blue);
  }
  f->size_ = static_cast<size_t>(stride) * fb.fb_height;
  void* m = mmap(nullptr, f->size_, PROT_READ | PROT_WRITE, MAP_SHARED, tty_fd, 0);
  if (m == MAP_FAILED) return fail("mmap of the frame buffer failed");
  f->mem_ = static_cast<uint8_t*>(m);
  f->fd_ = tty_fd;
  if (ioctl(tty_fd, KDSETMODE, KD_GRAPHICS) != 0) { munmap(m, f->size_); f->mem_ = nullptr; return fail("cannot enter graphics mode"); }
  f->graphics_ = true;
  return f;
}
void Framebuffer::restore() {
  if (graphics_ && fd_ >= 0) ioctl(fd_, KDSETMODE, KD_TEXT);
  graphics_ = false;
}
Framebuffer::~Framebuffer() {
  restore();
  if (mem_) munmap(mem_, size_);
}
void Framebuffer::present(const Surface& s) {
  if (!mem_) return;
  if (!cleared_) { std::memset(mem_, 0, size_); cleared_ = true; }
  int ox = (w_ - s.w) / 2, oy = (h_ - s.h) / 2;
  for (int y = 0; y < s.h; ++y) {
    int dy = oy + y;
    if (dy < 0 || dy >= h_) continue;
    uint32_t* row = reinterpret_cast<uint32_t*>(mem_ + static_cast<size_t>(dy) * stride_);
    for (int x = 0; x < s.w; ++x) {
      int dx = ox + x;
      if (dx < 0 || dx >= w_) continue;
      const Px& p = s.px[static_cast<size_t>(y) * s.w + x];
      row[dx] = (static_cast<uint32_t>(p.r) << rshift_) | (static_cast<uint32_t>(p.g) << gshift_) | (static_cast<uint32_t>(p.b) << bshift_);
    }
  }
}
#else
std::unique_ptr<Framebuffer> Framebuffer::open(int, std::string* why) {
  if (why) *why = "the frame buffer backend exists only on FreeBSD";
  return nullptr;
}
void Framebuffer::restore() {}
Framebuffer::~Framebuffer() {}
void Framebuffer::present(const Surface&) {}
#endif

}  // namespace davisual::gfx
