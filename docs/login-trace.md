# Login trace

Installed systems record how long the path from the login screen to a usable desktop takes, so a slow first login can be
measured rather than guessed at. The installer copies the recorder in during the configuration phase, so every installed
system records its very first login, which is the one that is slowest.

- **What:** the `login-trace` program (`pkgs/sysutils/login-trace`) runs from boot until the first desktop is up (or for
  15 minutes), then exits. It polls ten times a second, so times have about 100 ms resolution.
  `DAEMONARCHY_LOGIN_TRACE_POLL` and `DAEMONARCHY_LOGIN_TRACE_TIMEOUT` (seconds) change the poll interval and the limit.
- **Where:** one JSON line per boot is appended to `/var/log/daemonarchy-login-trace.jsonl` (`DAEMONARCHY_LOGIN_TRACE`
  overrides the path). The file keeps the last 200 lines. Each line has the schema `daemonarchy/login-trace@1`.
- **Privacy:** it holds milestone names and times only: no command lines, paths, user names or credentials.
- **Milestones:** `boot`, `sddm`, `greeter_compositor`, `greeter_ready`, `login` (the display manager starts the user's
  session), `ck_launch_session`, `dbus_run_session`, `user_compositor`, `wayland_socket`, `monitor_ready` (the compositor
  reports its first monitor, the first usable output), `quickshell` and `xwayland`.
- **Reading it:** `since_login_ms` gives each milestone's offset from the login, in order. The long step is the largest
  difference between neighbouring milestones.
- **Off switch:** `daemonarchy_login_trace_enable="NO"` in `/etc/rc.conf` turns the recorder off.
