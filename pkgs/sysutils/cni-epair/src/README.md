# cni-epair

A CNI plugin that gives FreeBSD containers an address on a real LAN segment, by
creating an `epair` per container and attaching one end to a host bridge.

FreeBSD has no macvlan. The bridge + epair pair is the native equivalent, and
this plugin is what stands in for the upstream `macvlan` plugin on these hosts.

## Creating a network

Write the conflist directly. CNI resolves a network's `type` to a binary of
that name in `/usr/local/libexec/cni/`, and podman reads every conflist in
`/usr/local/etc/cni/net.d/`, so the file is the whole interface:

```sh
tee /usr/local/etc/cni/net.d/vlan4.conflist >/dev/null <<'EOF'
{
  "cniVersion": "0.4.0",
  "name": "vlan4",
  "plugins": [
    {
      "type": "epair",
      "master": "vlan4bridge",
      "ipam": {
        "type": "host-local",
        "routes": [{"dst": "0.0.0.0/0"}],
        "ranges": [[{"subnet": "192.168.4.0/24", "gateway": "192.168.4.1"}]]
      },
      "capabilities": {"ips": true}
    }
  ]
}
EOF
```

Change `name`, `master` and `subnet`/`gateway`; the filename matches `name`.
`master` is the **host bridge**, not the physical NIC. `podman network ls` then
reports the network with driver `epair`.

Copy-ready configs are in `examples/`:

| file | shows |
|---|---|
| `vlan.conflist` | the above -- a bridge, a subnet, a gateway |
| `lan.conflist` | an explicit MTU, a restricted address range, MAC assignment |
| `dual-stack.conflist` | IPv4 and IPv6 together: one range list per family, and a default route for each |
| `ipv6-only.conflist` | IPv6 with no IPv4 at all |
| `vlanfilter.conflist` | one VLAN of a trunk on a `vlanfilter` bridge (`vlan`, `taggedVlans`) |

A second family is a second entry in `ranges` and a second entry in `routes`.
Both are needed: the range gives the container an address, the route gives it
somewhere to send. `ranges` with no matching `::/0` leaves a container holding
a v6 address it cannot leave the segment with.

`rangeStart`/`rangeEnd` confine automatic allocation to part of the subnet,
which is what you want when the rest of the segment is handed out by a DHCP
server or used by static addresses.

**Do not use `podman network create`.** It validates `--driver` against its own
list -- bridge, macvlan, ipvlan -- and refuses anything else, so it cannot
create an epair network. Going through it means creating the network under a
driver name that is not what runs, then rewriting the file afterwards: an extra
step that, when forgotten, silently routes the network to whatever binary is
installed as `macvlan`.

## What it does

On `ADD` it creates an `epair`, attaches the `a` side to the configured bridge,
moves the `b` side into the container's jail, and applies the address IPAM
returned. On `DEL` it tears the epair down again. `CHECK` and `VERSION` are
implemented, so it satisfies the CNI contract podman expects.

When a gateway is supplied for IPv4 or IPv6, `epair` inspects the jail's
existing default routes (`netstat -j <jid> -rn`) and deletes any default route
that `epair` did not install itself before adding its own. FreeBSD enables
`net.route.multipath=1` by default, so adding without replacing a foreign
gateway would leave a container attached to both a LAN network and a private
bridge network with two multipath default routes. Because `epair` records its
own installed gateways and network names per container (`<id>.gw` in the state
dir), later `epair` networks keep a single `epair` default deterministically:

- Under `netavark` on Podman 6, plugins run in `--network` (or Compose
  `networks:`) order, so the first `epair` network attached keeps the default.
- Under `netavark` on Podman 5, network names run in alphabetical order, so the
  first `epair` network attached (also the alphabetically first) keeps the default.
- Under `CNI` on Podman 5, Podman iterates a Go map when calling plugins; `epair`
  records the winning network name with the gateway and replaces it only when a
  later `ADD` has an alphabetically earlier network name, so the alphabetically
  first `epair` network keeps the default across starts despite CNI's map order
  (note: if a CNI `bridge` network runs after the last `epair`, that CNI
  `bridge` plugin still appends its own default route).

It shells out to the IPAM plugin named in the network config (`host-local` on
these hosts) rather than allocating addresses itself, found on the runtime's
`CNI_PATH` and then in `/usr/local/libexec/cni/`. It parses JSON with `sed`
and `grep` to avoid a `jq` dependency.

With `"ipam": {"type": "dhcp"}` the plugin asks the LAN's DHCP server itself,
from the host, before the interface moves into the jail. The result carries the
lease's address and gateway, and its DNS server with `"leaseDns": true`.

Config keys, from the plugin's own header:

| key | required | meaning |
|---|---|---|
| `master` | yes | host bridge to attach the epair to (`bridge` is accepted too) |
| `mtu` | no | MTU for both ends of the epair (576-65535), default the bridge's |
| `vlan` | no | untagged VLAN ID (1-4094) for the epair on a `vlanfilter` bridge |
| `taggedVlans` | no | VLANs the epair may carry tagged, in `ifconfig`'s list syntax: `"3,4"`, `"10-20"`, `"all"` |
| `leaseDns` | no | `true` to return the DHCP lease's DNS server; off by default, because the runtime writes every network's servers into resolv.conf in no fixed order and this one can hide the names of a network with name resolution |

`vlan` and `taggedVlans` become `ifconfig <bridge> addm <epair> untagged <vlan>
tagged <list>`. They only filter on a bridge with `vlanfilter` set (FreeBSD
15), so the plugin refuses them on a bridge without it rather than hand the
container every VLAN. One network is one VLAN: to put containers on VLAN 2 and
others on VLAN 3, make two networks on the same bridge. The container's
interface sees the `vlan` traffic untagged; frames for `taggedVlans` arrive
still tagged, so the container needs its own `vlan` interfaces to use them.

### Example: two VLANs on one trunk

The host's uplink, `igb0` here, is a trunk carrying VLANs 2 and 3 tagged. The
bridge filters, and the uplink is a member allowed both tags, so frames leave
for the switch still tagged:

```sh
sysrc cloned_interfaces+="bridge0"
sysrc ifconfig_bridge0="vlanfilter addm igb0 tagged 2,3 up"
sysrc ifconfig_igb0="up"
service netif restart bridge0
```

Then one network per VLAN. VLAN 2, as in `examples/vlanfilter.conflist`:

```json
{
  "cniVersion": "0.4.0",
  "name": "vlan2",
  "plugins": [
    {
      "type": "epair",
      "master": "bridge0",
      "vlan": 2,
      "ipam": {
        "type": "host-local",
        "routes": [{"dst": "0.0.0.0/0"}],
        "ranges": [[{"subnet": "192.168.2.0/24", "gateway": "192.168.2.1"}]]
      },
      "capabilities": {"ips": true, "mac": true}
    }
  ]
}
```

VLAN 3 is the same file with `"name": "vlan3"`, `"vlan": 3` and its own
subnet and gateway. A container joins a VLAN by joining its network:

```sh
podman run -d --network vlan2 ghcr.io/daemonless/traefik:latest
podman run -d --network vlan3 ghcr.io/daemonless/redis:latest
```

Containers on `vlan2` reach each other and VLAN 2 on the switch, and nothing
on VLAN 3. This setup gives the host itself no address on either VLAN.

IPAM must supply `ips[].address` and `ips[].gateway`. Capabilities: `ips` lets
a container ask for a fixed address (compose's `ipv4_address` /
`ipv6_address`), `mac` for a fixed MAC.

IPv4 and IPv6 are both configured. Every `ips[]` entry is applied, one per
family, so a conflist with a v4 range and a v6 range gives the container both
addresses and both default routes; either family alone is enough. Addresses
are told apart by looking for a colon, not by configuration. On the v6 side
the interface has `-ifdisabled` cleared first, since FreeBSD leaves IPv6 off
on an interface until something asks for it and would otherwise refuse the
address silently.

## Runtime state

| path | purpose |
|---|---|
| `/var/run/cni/freebsd-epair` | `<container_id>` holds `<ifname> <epair_a>` per attached interface so `DEL`/`teardown` destroys every epair cleanly |
| `/var/log/cni-freebsd-epair.log` | all logging; stderr is redirected here so it cannot corrupt the JSON podman parses |

These keep their original `freebsd-epair` spelling even though the plugin is
now named `epair`: renaming them would orphan the state of every container
already running. Each can be overridden with `CNI_EPAIR_STATE`
and `CNI_EPAIR_LOG`, which is what makes the plugin testable off a real host.

## Tests

```sh
sh tests/run.sh
```

Runs the plugin against stub `ifconfig`, `jls`, `route`, `dhclient` and
`host-local` and checks every reply with `jq`. Nothing touches the host's
network. CI runs it on every push.

```sh
DHCP_BRIDGE=lanbridge sh tests/host.sh   # as root, on a test machine
```

The same plugin on a real FreeBSD host with podman (`BACKEND` auto-detects
`cni` or `netavark`, or set `BACKEND=cni|netavark`): MTU on both ends,
host-local and static addresses, multi-network default route and teardown,
errors as podman shows them, a DHCP lease and its DNS server, teardown. It
installs the plugin as `epair-test` on a bridge of its own (`ept0`), so an
installed `epair` and its networks are untouched, and removes everything on exit.
Without `DHCP_BRIDGE` the DHCP check is skipped.

## netavark

The same script is a network driver for podman's netavark backend. Installed
in one of netavark's plugin directories it answers `info`, `create`, `setup`
and `teardown`, and does for a container what it does under CNI: an epair on
your bridge, MAC, VLAN, MTU, and a DHCP lease when podman passes no address.

```sh
install -m 555 epair /usr/local/libexec/netavark/epair

# addresses from the LAN's DHCP server
podman network create -d epair --interface-name lanbridge --ipam-driver none lan

# one container on a fixed address instead
podman run --network lan --ip 192.168.4.9 ...
```

Options (`--opt`): `mtu`, `vlan`, `taggedVlans` as under CNI, and
`lease_dns=true` to give containers the DNS server from the DHCP lease.
That is off by default: podman writes the DNS servers of all of a
container's networks into resolv.conf in no fixed order, and on a container
that is also on a network with name resolution the LAN's server can come
first and answer "no such name" for the other containers.

When attached alongside a private `bridge` network under netavark, the LAN
gateway wins regardless of network order: `epair` replaces any default route
the private bridge added first, and netavark's `bridge` driver ignores `EEXIST`
when `epair` runs first. When attached to multiple `epair` networks under
netavark, the first `epair` network in setup order (CLI/Compose order on
Podman 6, alphabetical on Podman 5) keeps the default route.

## Install

```sh
pkg install cni-epair
```

Or by hand:

```sh
install -m 555 epair /usr/local/libexec/cni/epair
install -m 555 epair /usr/local/libexec/netavark/epair
install -m 444 cni-epair.8 /usr/local/share/man/man8/cni-epair.8
```

Verify what is installed:

```sh
head -3 /usr/local/libexec/cni/epair   # should be a shell script, not ELF
podman network ls                      # networks using it report driver: epair
```

## Fixes

Worth knowing about if you are reading the code or porting the idea. The first
two were fixed in 1.0.0, the third in 1.2.1.

**A failed ADD reported success.** None of the commands that build the network
checked their exit status, and each discarded stderr. If the epair could not be
moved into the jail, the following steps failed too and the plugin still printed
a well-formed result claiming the address was configured. The runtime believed
the container was on the network; the container had no interface at all — which
looks like an application fault, not a networking one, and is correspondingly
expensive to diagnose.

Every step that builds the network is now checked. A failure returns a CNI error
naming the step, and destroys the epair it had already created rather than
leaking it onto the bridge.

**The lock is gone.** It was a directory made with `mkdir` around
`ifconfig epair create`. A plugin killed while holding it left the directory
behind, and every later `ADD` failed with "Failed to acquire lock" until someone
removed it. It guarded nothing: the kernel hands out the epair unit itself and
the plugin uses the name it returns, so parallel creates never collide. (A lock
earns its keep around a shared bridge, which this plugin never creates.)

Both paths are covered by `tests/run.sh`: a forced failure returns a CNI error
and exit 1 with the epair cleaned up; the success path returns a valid result
and exit 0.

**Nothing runs inside the container.** The jail side used to be configured with
`jexec <jail> ifconfig ...`, which needs an `ifconfig` in the image. A
stripped-down FreeBSD image, or a Linux one, has none, and ADD failed at the
rename of the epair. `ifconfig -j` and `route -j` attach the host's own
binaries to the jail's vnet instead, which ifconfig(8) documents for exactly
this case. The image's contents no longer matter to its network. This is also
why the plugin needs FreeBSD 14.0 or newer: `route -j` is not in 13.

## Known limitations

- When a static IP arrives via `CNI_ARGS` rather than IPAM, the gateway is
  guessed as `.1` of that subnet and a missing prefix is assumed to be `/24`.
- `get_jail_id` falls back to progressively looser matches against `jls` output,
  the last of which greps the whole line — a container id prefix appearing in a
  path could in principle select the wrong jail.
- A DHCP lease is taken once, at `ADD`, and never renewed or released: the
  interface is in the jail by then, out of the host's reach, and a container
  has no `dhclient` of its own. Give DHCP containers a reservation, or the
  server may hand the address to something else once the lease runs out.
- JSON is parsed with `sed` and `grep` to avoid a `jq` dependency, so keys are
  matched anywhere in the document rather than at a known position. This holds
  because CNI configs are small and flat.
