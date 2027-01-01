# First login and the desktop

At the login screen, type your password and press Enter. The first login takes a few seconds longer while your desktop is set up.

## Keys to know

Everything starts from the keyboard. The key with the Windows or Command logo is **Super**.

| Keys | What it does |
|---|---|
| Super + Space | The Daemonarchy menu: apps, settings, setup, updates |
| Super + K | Every keyboard shortcut, searchable |
| Super + Return | Terminal |
| Super + Shift + B | Web browser |
| Super + Shift + F | Files |
| Super + W | Close the window |
| Super + T | Float or tile the window |
| Super + F | Full screen |
| Print Screen | Screenshot |
| Super + Ctrl + L | Lock the screen |
| Super + Escape | Log out, restart, shut down |

## Choose: What do you want to do first?

### Get online

See [networking](networking.md).

### Hear sound

Open the sound panel with **Super + Ctrl + A**, or click the speaker icon in the bar. Pick the output and the microphone there.

### Pair a keyboard or mouse

1. Open the Bluetooth panel with **Super + Ctrl + B** and turn Bluetooth on.
2. Put the device into pairing mode.
3. Pick it from the list. It reconnects by itself afterwards.

### Install an application

Open **Install > Packages** in the menu, or use a terminal:

```sh
daemonarchy-pkg search editor
doas daemonarchy-pkg install NAME
```

### Use the system tools

In the menu, **System > Daemonarchy Tools** has boot environments, restoring files from snapshots, jails, virtual machines and tracing.
