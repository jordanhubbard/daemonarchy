// daemonarchy-net command line. The interface other programs rely on:
//   daemonarchy-net up [--interactive] [--bsddialog|--plain] [--mode dhcp|static|wifi] [--if IF] [--addr A/N] [--gw G] [--dns S,S] [--ssid NAME]
//                      [--psk-file FILE] [--hidden] [--bssid MAC] [--country CC] [--answers FILE] [--record FILE]
//   daemonarchy-net addresses            one "ADDRESS INTERFACE" line per IPv4 endpoint that is up (what `daemonarchy-debug listen` shows); exit 1 if none
//   daemonarchy-net wifi save|restore    keep the active personal/open Wi-Fi profile with the debug grant, or bring it back
//   daemonarchy-net wifi scan|join SSID  scan, or join without screens (password from --psk-file or DAEMONARCHY_WIFI_PSK)
//   daemonarchy-net wifi config SSID     print the installed system's wpa_supplicant.conf; `wifi rcconf RADIO [--country CC]` prints its rc.conf lines
//   daemonarchy-net discover             list the adapters (wired, USB, Wi-Fi radios, devices with no driver); changes nothing but the T2 link
//   daemonarchy-net status | report      what bring-up found; the plain-language report
//   daemonarchy-net firmware             what firmware the kernel asked for and could not get; put media copies in place and retry
//   daemonarchy-net netselect lease IF REASON STATUS ADDR GATEWAY "DNS..." "SEARCH..." | link-down IF | elect | status | unpin    (dhclient hooks, devd)
//   daemonarchy-net t2link is IF | list | rc-vars | attach cdceN | configure IF | status                                          (devd, rc.conf.d)
#pragma once
#include <iosfwd>
#include <string>
#include <vector>

#include "host.h"
#include "ui.h"

namespace dnet {

enum Exit { kOk = 0, kFailed = 1, kUsage = 2, kLeft = 3 };
// ui_override: tests; when null the Ui is chosen from the flags (bsddialog when it is on PATH and a terminal is attached, otherwise plain).
int cli_main(const std::vector<std::string> &args, Host &host, const Paths &paths, std::ostream &out, std::ostream &err, Ui *ui_override = nullptr);

// install.conf style answers: key=value lines, values optionally quoted. Keys: net_mode, net_if, net_addr, net_gw, net_dns, wifi_ssid, wifi_psk, wifi_hidden,
// wifi_country.
struct Answers;
bool parse_answers(const std::string &text, struct Answers *a);

}  // namespace dnet
