# The rescue console and installation logs

The installed system has a recovery console, `daemonarchy-rescue`. Getty starts it on
the first text console and the serial console (the `daemonarchy.Rescue` gettytab entry;
`ttyv0` and `ttyu0` in `/etc/ttys`). The installer runs its `setup` during installation,
so the console is present before the large desktop package transaction.

## What the console does

`daemonarchy-rescue` has these commands:

| Command | What it does |
| --- | --- |
| `monitor` | The default, and what `login` runs. Checks the login path; if it passes and the force flag is off, it starts `/usr/bin/login`. Otherwise it records the reason and shows the menu. |
| `menu` | Shows the recovery menu at once. |
| `generations` | Lists the system generations on the EFI system partition. |
| `boot-generation FILE` | Makes `FILE` the default boot entry. It refuses anything that is not a usable entry. |
| `bootenvs` | Lists the ZFS boot environments. |
| `force on` / `force off` | Sets or clears the flag that shows the menu even when login works. |
| `setup --target T [--account NAME]...` | Installs the console into a target root, for the given accounts. Run by the installer. |

Console state is kept under `/var/db/daemonarchy/rescue/`: the force flag, and the
`accounts` file, which lists the accounts the console can reset.

Switching virtual consoles is optional. `vt(4)` binds it to Alt+F1 through Alt+F12 and
Print Screen, which laptops without function keys do not have. From a root shell,
`vidcontrol -s 2 </dev/ttyv0` switches without those keys.

## Installation logs

The installer, `daemonarchy-install`, writes its log to `/var/log/daemonarchy-install.log`
by default. An interrupted installation is not a completed one; read the log before
retrying the installation.

An authenticated root can run `daemonarchy-rescue menu` from any root shell.
