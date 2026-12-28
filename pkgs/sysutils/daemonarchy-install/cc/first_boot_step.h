// The installer's side of daemonarchy-first-boot: the step that leaves the answers a running system has to apply (keyboard, locale, ssh).
#pragma once
#include <string>

#include "apply.h"
#include "config.h"

namespace dinst {

Json first_boot_params(const InstallConfig &config, const std::string &target);   // the plan step's parameters
void h_first_boot(Context &ctx, const Json &params);                              // the "write-first-boot" action

// The live session's Wi-Fi, for the installed system. By default the profile `daemonarchy-net wifi save` kept with the debug grant
// (/var/db/daemonarchy/remote-debug/wifi.conf and wifi-parent) is copied to /etc/wpa_supplicant.conf and `daemonarchy-net wifi rcconf RADIO` gives the
// rc.conf lines; with no saved profile nothing is written. With network mode wifi (the answers file) daemonarchy-net prints the configuration for the
// named network instead (the psk goes in on standard input).
Json wifi_params(const InstallConfig &config, const std::string &target);
void h_wifi(Context &ctx, const Json &params);                                    // the "write-wifi" action
// daemonarchy-debug export: the retained remote-debug grant and host key survive on the installed system. Nothing retained, or no tool, is not a failure.
void h_debug_export(Context &ctx, const Json &params);                            // the "export-debug-grant" action

}  // namespace dinst
