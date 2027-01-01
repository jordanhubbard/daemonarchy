# The unattended install: daemonarchy-install.conf

`daemonarchy-install` runs without asking anything when it is given its answers. The answers are either a
`daemonarchy-install.conf` file on a drive labelled `CIDATA`, or a file named by its path or URL:

```
daemonarchy-install interactive --answers cidata       # the CIDATA drive; an error when there is none
daemonarchy-install interactive --answers auto         # the CIDATA drive when there is one, else the screens
daemonarchy-install interactive --answers https://example.org/box1.conf
daemonarchy-install interactive --answers /path/to/daemonarchy-install.conf
```

A CIDATA drive that is present but cannot be mounted, or that has no `daemonarchy-install.conf`, stops the
install. An unattended install that cannot read its answers does not fall back to asking. The CIDATA drive may be
MS-DOS, ISO 9660 or UFS.

The installer's screens and the answers are two ways to the same configuration. The interview's
[sources dialog](install-sources.md) and the `install_src` key both select the monorepo checkout.

## The file

Plain `key=value` lines. The file is read as data: nothing is expanded or run, so `$(...)` in a value is just text.
Values may be `'single'` or `"double"` quoted; a backslash takes the next character literally. `#` starts a comment
line. A JSON object in the installer's configuration format (`daemonarchy-install-config/1`) is accepted instead.

```
disk=auto                  # a device name (nda0), or auto: the one disk that is free
profile=base               # base, desktop or everything (profiles/)
keyboard=de                # a layout code known to the installer, such as de or us
locale=de_DE.UTF-8
timezone=Europe/Berlin
hostname=box1
username=tester
password=...               # hashed here; or password_hash=$6$...
full_name="Daemonarchy User"
ssh_key=ssh-ed25519 AAAA... tester@laptop   # may be repeated; needs username
ssh_enable=true            # sshd on at the first boot
root_password=...          # or root_password_hash=; without either, root takes the account's password
swap_mib=4096              # 0 for none
net_mode=static            # dhcp (the default), static or wifi
net_if=em0                 # the wired port; for wifi, the radio, for example iwlwifi0
net_addr=192.0.2.50/24     # static only
net_gw=192.0.2.1           # static only
net_dns="192.0.2.53 192.0.2.54"
wifi_ssid="Home"           # net_mode=wifi only
wifi_psk=...               # net_mode=wifi only
wifi_country=US            # net_mode=wifi only
wifi_hidden=false          # net_mode=wifi only
install_src=true           # the monorepo in /opt/daemonarchy with the /usr/src and /usr/ports views
install_cuda=true          # the CUDA offer on an NVIDIA GPU; true is the default, false skips it
sound=quiet                # on, quiet or off: the installer's sound cues (see installer-progress.md)
crash_install_failures=false
crash_platform_success=false
```

Naming the disk in the answers is the authority to erase it: nothing is asked. `disk=auto` takes the one disk that is
free; it is refused when more than one is free. The install medium, mounted disks and disks in a pool are never chosen.

`static` needs `net_if`, `net_addr` and `net_gw`. `net_dns` is a space-separated list. The Wi-Fi keys are used only
with `net_mode=wifi`; the wireless network is joined with its pre-shared key. Enterprise Wi-Fi is not given in the
answers file; see [enterprise Wi-Fi](enterprise-wifi.md).

`install_src=true` and `install_ports=true` both select the monorepo source checkout, as the sources dialog does.

Read and ignored, with a note in the log: `email_address`, `wifi_enterprise_profile`, `net_dns_source`,
`apple_firmware_stage`, `disk_snapshot`, `efi_index`, `free_start`, `install_size_mib`, `partition_index` and
`password_confirmation`. These are older keys whose steps are other programs' now.

Refused, with the reason: `encrypt_installation=true` (the installer does not encrypt the disk), `install_mode` other
than `whole_disk`, `net_mode` other than `dhcp`, `static` or `wifi`, a key given twice, and any key not listed here.
