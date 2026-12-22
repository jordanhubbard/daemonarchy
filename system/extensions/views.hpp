// SPDX-License-Identifier: BSD-2-Clause
// What a tmux pane or window shows during the installation. C++ port of install-views.
//
//   install-views chooser       pick log, diagnostics, remote debug or shell
//   install-views log           follow the install log (C-b [ scrolls, q leaves)
//   install-views diagnostics   a read-only system snapshot, refreshed every 5 s
//   install-views remote        console-approved remote debugging (remote-debug listen)
//   install-views shell         a root shell; exit closes the pane
//   install-views window-menu   a window list that cannot close window 0
//
// None of these views starts, stops or changes the installation.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace daeext {

// Control sequences removed, non-printable characters blanked, at most `limit` characters; with
// DAEMONARCHY_DIAGNOSTICS_REDACT=1, MAC, IPv4 and IPv6 addresses are hidden (for recordings and screenshots).
std::string clean_text(const std::string& text, size_t limit = 300, bool redact = false);

struct Diagnostic { std::string label; std::vector<std::string> argv; int limit; };
const std::vector<Diagnostic>& diagnostics_list();
// The diagnostics snapshot rows (first line is the header).
std::vector<std::string> snapshot(const std::string& header);

// The tmux display-menu arguments for the window list (excluding the leading "tmux"), from `tmux list-windows` output.
std::vector<std::string> window_menu_args(const std::string& list_windows_output);

int views_main(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& self_dir);

}  // namespace daeext
