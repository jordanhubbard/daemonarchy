// daemonarchy-net screens: the network page of the live session and of first boot, over a Ui (bsddialog, plain, or scripted for tests).
#pragma once
#include "bringup.h"
#include "ui.h"

namespace dnet {

class Screens {
 public:
  Screens(Bringup &b, Ui &ui) : b_(b), ui_(ui) {}
  // Detect, bring up what comes up by itself, then let the person choose: DHCP again, a static address, a Wi-Fi network, a DNS server. Returns 0 when a
  // network is ready, 1 when the person leaves without one; throws Cancelled only from the Ui, which is caught and treated as leaving.
  int run(const Answers &initial);
  // The summary text: one line per adapter, the default route, DNS and the clock.
  std::string summary();
  bool join_wifi(const std::string &radio);
  bool set_static(const std::string &ifc);
 private:
  Bringup &b_;
  Ui &ui_;
  bool ask_country();
  void checks_with_prompts();
};

}  // namespace dnet
