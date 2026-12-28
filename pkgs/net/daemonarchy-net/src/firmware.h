// daemonarchy-net firmware: find out which firmware blobs the kernel asked for and could not get, say plainly what is missing and where it belongs,
// and, once the blob exists, make the driver try again. The kernel loads a blob on demand from /boot/firmware/<image> (firmware(9), subr_firmware.c), so
// "firmware loading" is having the file there and re-attaching the device; nothing is fetched here (the installer's package set carries the blobs).
#pragma once
#include <string>
#include <vector>

#include "host.h"
#include "util.h"

namespace dnet {

struct FirmwareRequest {
  std::string device;  // rtw880
  std::string image;   // rtw88/rtw8821c_fw.bin, the name the driver asked for
  bool loaded = false; // a later line says it was loaded
};
// Kernel messages: "DEV: could not load firmware image 'NAME'" (linuxkpi drivers), "DEV: could not read|load|get firmware NAME" (native drivers),
// and "DEV: successfully loaded firmware image 'NAME'".
std::vector<FirmwareRequest> parse_firmware_requests(const std::string &dmesg);
// Which package of the tree carries this blob: wifi-firmware-rtw88-kmod-rtw8821c for rtw88/rtw8821c_fw.bin (pkgs/net/wifi-firmware-kmod).
std::string firmware_package(const std::string &image);

struct FirmwareFinding {
  FirmwareRequest request;
  std::string description;   // the chip as the kernel names it
  enum State { Present, Missing, FoundElsewhere, Installed } state = Missing;
  std::string where;         // the file, or the media copy
  std::string message;       // plain words for the person
};

class Firmware {
 public:
  Firmware(Host &h, const Paths &p, const Log &log) : h_(h), p_(p), log_(log) {}
  std::vector<FirmwareFinding> check();                 // blobs the kernel asked for and did not get (or that are now there to retry)
  bool retry(const FirmwareFinding &f);                 // detach and attach the device again so it asks for the blob a second time
  // check(), put media copies in place when the root allows, retry where the blob is now present. Returns the messages for the person.
  std::vector<std::string> load(bool *all_ok);
 private:
  Host &h_;
  const Paths &p_;
  const Log &log_;
};

}  // namespace dnet
