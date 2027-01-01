# Networking

Open the network panel with **Super + Ctrl + W**, or click the network icon in the bar.

## Choose: How do you connect?

### With a cable

Plug it in. You are online as soon as the connection gets an address.

### With Wi-Fi

1. Turn **Wi-Fi** on in the panel. The first time, this sets up your Wi-Fi card.
2. Pick your network and type its password. It is remembered.
3. To remove one, highlight it and choose **Forget**.

### It does not work

See which connection is in use:

```sh
daemonarchy-netselect status
```

Each connection's result since startup is recorded in `/var/log/daemonarchy-net.log`.

- No Wi-Fi switch in the panel, although the machine has a wireless card: the system has no driver for that card. Use a cable.
- A connection that has an address but does not reach the network: the system prefers a connection whose router answers, so plug in a cable or join
  another network and it takes over.
