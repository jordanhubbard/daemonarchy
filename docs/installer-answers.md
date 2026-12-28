# The unattended install: daemonarchy-install.conf (planned 1.7)

Status: planned 1.7 installer (`daemonarchy-install interactive --answers ...`, unreleased). The 1.6.x text in `installer-reference.md` describes the old installer.

The installer asks nothing when it is given its answers. Put `daemonarchy-install.conf` on a drive labelled `CIDATA` (an MS-DOS, ISO 9660 or UFS volume), or give the installer the path or the URL of the file:

```
daemonarchy-install interactive --answers cidata       # the CIDATA drive; it is an error when there is none
daemonarchy-install interactive --answers auto         # the CIDATA drive when there is one, else the screens
daemonarchy-install interactive --answers https://example.org/box1.conf
daemonarchy-install interactive --answers /path/to/daemonarchy-install.conf
```

A drive that is there but cannot be mounted, or has no such file, stops the install: an unattended install that cannot read its answers does not fall back to asking.

## The file

Plain `key=value` lines, as in 1.6.x. The file is read as data: nothing is expanded or run, so `$(...)` in a value is just text. Values may be `'single'` or `"double"` quoted; a backslash takes the next character as it is. `#` starts a comment line. A JSON object in the installer's configuration format (`daemonarchy-install-config/1`) is accepted instead.

```
disk=auto                  # a device name (nda0), or auto: the one disk that is free; the install medium and mounted or pooled disks are never chosen
profile=base-amd64         # optional: the medium's default profile
keyboard=de                # a layout code or name (de-latin1, German, ...); the console uses it from the first boot
locale=de_DE.UTF-8
timezone=Europe/Berlin
hostname=box1
username=tester
password=...                # hashed here; or password_hash=$6$...
full_name="Daemonarchy User"
ssh_key=ssh-ed25519 AAAA... tester@laptop   # may be repeated
ssh_enable=true            # sshd on at the first boot
root_password=...          # or root_password_hash=; the default is the account's password
swap_mib=4096              # 0 for none
net_mode=static            # dhcp is the default
net_if=em0
net_addr=192.168.1.50/24
net_gw=192.168.1.1
net_dns="192.168.1.53 1.1.1.1"
install_src=true           # the monorepo in /opt/daemonarchy (install_ports=true means the same)
crash_install_failures=false
crash_platform_success=false
```

Naming the disk is the authority to erase it: nothing is asked. `disk=auto` is refused when more than one disk is free.

Read and ignored, with a line saying so: `email_address`, `wifi_*`, `net_dns_source`, `install_cuda`, `sound` and the other 1.6.x keys whose steps are other programs' now. Refused, with the reason: `encrypt_installation=true`, `install_mode` other than `whole_disk`, `net_mode=wifi`, and any key not listed here.
