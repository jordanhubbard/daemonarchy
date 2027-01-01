# Enterprise Wi-Fi

The installer and the desktop support profiles for **PEAP/MSCHAPv2** and **EAP-TLS**. Both require a trusted CA
certificate and the DNS domain of the authentication server. Obtain those values from the network administrator.
There is no option to disable server verification.

In the installer, select a wireless network and choose **Enterprise (802.1X)**. On the desktop, select an
unfamiliar enterprise network in the Wi-Fi panel; its setup form opens in a floating terminal. You can also run
`daemonarchy wifi enterprise 'Network name'`. Existing saved profiles connect directly from the panel.

Provide the identity, the CA certificate's PEM path and the authentication-server domain. PEAP additionally asks for
a password and an optional anonymous identity. EAP-TLS asks for the client certificate, the matching private key and
an optional key password. Paths can contain spaces; do not add shell quotes in the form. The desktop form accepts `~`
in paths. TLS 1.0 and 1.1 are disabled.

Passwords pass to the privileged backend through standard input and the local supplicant control socket. They are
not included in process arguments. Imported certificate material is copied into private directories; the key, profile
and supplicant configuration files use mode 0600. A failed profile operation restores the previous saved
configuration. The installer validates the profile before it changes the disk and copies its certificate material into
the installed system, so the source USB stick or files are not needed on the next boot.

The installer stages its active profile under `/tmp`, readable by root only. The installed system keeps its
certificate material under `/etc/wpa_supplicant/enterprise/` and its networks in `/etc/wpa_supplicant.conf`.
Forgetting a network removes it from the active supplicant configuration; retained certificate files stay root-only.

The wireless network's settings, including an enterprise profile, are carried over to the installed system, so the
machine joins the network at its first boot. The `wpa_supplicant` service (`pkgs/sysutils/rc/rc.d/wpa_supplicant`)
runs the supplicant.
