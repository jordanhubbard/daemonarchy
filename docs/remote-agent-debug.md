# Installer remote agent debug mode

Remote debug hands a machine from its owner to an agent running on another computer. The owner boots the Daemonarchy live image, starts a listener at the console, and approves the agent's temporary SSH key. Nothing starts on its own, and remote debug never selects or formats a target disk. It is the `daemonarchy-debug` program (`pkgs/sysutils/daemonarchy-debug`), which is installed on the live image and on installed systems.

When a machine resets during kernel startup before any network or console evidence survives, use the [hardware trace stick](boottrace.md) instead. It records each startup step in UEFI NVRAM and needs only a boot-order change.

## At the machine

1. Write the release image to a USB stick and boot it from the firmware's boot menu. Follow the release's [Secure Boot instructions](secure-boot.md). Use Ethernet where possible.
2. Open a shell on the live system. From the failed-install menu, choose **Remote debugging**. From the rescue menu, choose **Remote debugging (daemonarchy-debug listen)**. Or run `daemonarchy-debug listen` from a shell. A live shell prints this command in its greeting.
3. Inspect interfaces with `ifconfig -a`, `pciconf -lv` and `sysctl net.wlan.devices`. Request DHCP on the interface (`dhclient IFACE`). Normal shell commands are available.
4. Run `daemonarchy-debug listen` once a usable IPv4 address exists. The default port is 2222. Give a different port as an argument, for example `daemonarchy-debug listen 2207`. The console shows the addresses, the port and the server's host-key fingerprint. Internet access is not required.
5. Give the agent the address, the port and the server fingerprint. When an agent's key arrives, the console asks `An agent presents the key ... Let it in with a root shell? [y/N]`. Compare the fingerprint with the agent's, and answer `y` only if they match. Any other answer rejects the key.

The approved agent has a root shell. It can inspect hardware, retrieve logs, transfer files and operate the installer. Agree on the intended disk or partition before the agent installs anything. For Windows-preservation work, name the replaceable partition or free space explicitly.

Console keys at the listener:

- **Enter** stops the listener and forgets every approval.
- **b** then Enter keeps the listener running in the background. The console view can attach to it later.
- **Ctrl-C** suspends the listener. The grant is kept, and it resumes at the next boot.

`daemonarchy-debug stop` (or `unpair`), from any root shell on the machine, ends the listener and forgets the grant and every approval. The server key is kept, so its fingerprint does not change between sessions. Approvals can be decided from any root shell too: `daemonarchy-debug pending` lists the keys waiting for a decision, and `daemonarchy-debug approve FINGERPRINT` or `deny FINGERPRINT` answers one.

## Listener states

`daemonarchy-debug status` reports one state, derived from what is running, and `status --details` adds the grant, the approved agent, a usable IPv4 address and the listener. `publish-status` writes the same state to `/var/run/daemonarchy-debug.status`.

| state | meaning | what clears it |
| --- | --- | --- |
| `unpaired` | no grant, no listener | `listen` |
| `orphaned` | no grant, but a listener from a removed session still holds the port | `daemonarchy-debug reconcile` |
| `stopped` | grant held, listener not running | `resume`, or the watchdog |
| `degraded` | listener running but it does not answer SSH | the watchdog restarts it with the retained approval |
| `listening` | listener answers SSH, no agent attached | |
| `attached` | an agent holds a live lease | |

An attached agent renews its lease while its connection lives. A lease not renewed for 45 seconds ends the attachment. The listener drops silent peers after 15 seconds, with three misses allowed. `daemonarchy-debug reconcile` makes one watchdog pass: it ends an orphaned listener, restarts a degraded one, resumes a stopped one, and republishes the status. A removed grant ends every listener of that session.

## For the agent

Use a temporary key for the session, and tell the user its SHA-256 fingerprint:

```sh
pair_dir=$(mktemp -d)
ssh-keygen -q -t ed25519 -N '' -f "$pair_dir/key"
ssh-keygen -l -f "$pair_dir/key.pub"
ssh -i "$pair_dir/key" -o IdentitiesOnly=yes \
    -o UserKnownHostsFile="$pair_dir/known_hosts" \
    -p 2222 root@MACHINE_IP
```

Replace the address and port with the displayed values. Check the server's host-key fingerprint against the console when SSH first asks to trust it. Reuse the same temporary key for later commands and for `scp` during the session. A rejected key stays rejected until the listener is restarted.

Start with read-only inventory, such as `pciconf -lv`, `camcontrol devlist`, `gpart show -lp` and `ifconfig`. Run installer forms over an interactive SSH terminal (`ssh -t`). Debug pairing does not enable the normal SSH service, and it does not copy approved keys into the installed system.

From an approved shell the agent uses these commands:

- `daemonarchy-debug activity 'Checking Wi-Fi connectivity'` describes the current task on the owner's console. Keep it brief, and leave out credentials and private command output.
- `daemonarchy-debug snapshot` prints one bounded, read-only state report.
- `daemonarchy-debug observe` streams the initial state and then the followed diagnostic logs.
- `daemonarchy-debug bundle --stdout > bundle.tar` returns the failed-install log, trace and inventory. Other `bundle` options write them to a file (`--out DIR`).
- `daemonarchy-debug done` reports that the task is finished. The console then says it is safe to stop. Access stays enabled until the owner presses Enter or Ctrl-C. Closing one SSH connection does not mark completion.

Before any operation that could reset the target, keep a copy of `observe` on the controlling computer. Run `ssh` with the approved key, `BatchMode=yes`, `StrictHostKeyChecking=yes` and the verified `known_hosts` file, for example `ssh ... root@MACHINE_IP daemonarchy-debug observe > PRIVATE/observe.log`. Inspect the capture and the last durable repair checkpoint after a reset, before the next package transaction.

## Continuous diagnostics

The first approved SSH connection starts a read-only collector for that session. It writes to `/var/log/daemonarchy-debug/observer.log`, with a `SESSION START` line for each session. Each sample is capped at 1 MiB and marked when truncated. Where the devd broadcast socket is available, passive device and ACPI events go to `events.log`. Otherwise `events.log` says that they are unavailable. The log is kept to 4 MiB. Process command arguments, environment variables, key material and password databases are not collected.

The collector captures kernel-message snapshots and differences, recent system messages, process tables, memory and storage state, loaded modules, and sensors. Individual probes have a three-second timeout. This is periodic observation, not an instruction-level trace.

Console output in the message buffer is available regardless of verbose boot. The stream cannot capture firmware output, a hard reset, or panic messages emitted after the kernel or network stops responding. An empty crash record does not prove that no kernel fault occurred. Serial or BMC capture is needed for that boundary.

## On an installed system

Installed systems include `daemonarchy-debug`. The owner runs `daemonarchy-debug listen` as root to start the same temporary-key pairing. The listener needs a usable network address and an unlocked root account. It uses its own SSH configuration, which does not enable the normal SSH service or change password authentication in `/etc/ssh/sshd_config`. The listener configuration sets `ClientAliveInterval 15`, `ClientAliveCountMax 3`, and turns off agent, TCP and X11 forwarding.

A grant that the owner has approved is kept in `/var/db/daemonarchy/remote-debug`, which holds the server host key, the approved keys and the selected port. At boot, the `daemonarchy_debug` rc service resumes the listener when networking is available. It keeps the same server fingerprint and the previously approved keys, and it creates no new grant. A new key still needs the owner's approval at the console. `daemonarchy-debug resume` restarts a stopped listener by hand. `daemonarchy-debug export TARGET` copies the retained grant and host key to an installed target. The installer uses it when the owner keeps the grant.

The Wi-Fi profile is kept with the grant, so an installed system can rejoin its network before the listener resumes: `daemonarchy-debug wifi-save` saves the active profile, and `wifi-resume` restores it. Both need `daemonarchy-net`. Enterprise certificates must reside on persistent storage. On the live image, `/var` is memory-backed, so a grant does not survive a reboot.

## Implementation

The SSH server is the base-system OpenSSH. The listener accepts public-key authentication only, and it consults the console approval before it accepts a new key. There is no shared password, no anonymous root login and no permanently running agent service. The state directory `/var/db/daemonarchy/remote-debug` and the status file are root-only, apart from the status file's public fields. Revocation removes the grant and ends the listener's owned SSH connections. Each process is checked against its identity before any signal is sent, so a reused PID cannot end an unrelated process.
