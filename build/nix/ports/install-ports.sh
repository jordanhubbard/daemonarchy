#!/bin/sh
# install-ports.sh BAZEL-BIN/nix/ports.nix SCRATCH-PREFIX
# Builds every package of ports.nix (or ports_verified.nix) with Nix, checks that each one holds exactly the files of its plist
# (nix-support/plist, which port_install matched against the staged tree), and lays them out in SCRATCH-PREFIX the way
# `make install DESTDIR=` lays them out: files with the real modes of nix-support/install-manifest, links as the manifest says.
# Prints, to stdout, the layout list (path, type, mode, size or link target, SHA-256), sorted by path, so layouts of two hosts
# can be compared with diff; the check goes to stderr and the exit status is 1 if any package differs from its plist.
# The Nix store is the host's; on FreeBSD it is /nix/store and the build runs as root without build users (`sudo`, build-users-group
# empty, no sandbox). Without root: SUDO= (empty) and a store the user owns, as in the header of install-world.sh of the src
# module: NIX_STORE_DIR=$HOME/nix/store NIX_STATE_DIR=$HOME/nix/var NIX_LOG_DIR=$HOME/nix/log NIX_CONF_DIR=$HOME/nix/etc with
# `sandbox = false` and `build-users-group =` in $NIX_CONF_DIR/nix.conf (this is how it ran on aarch64).
set -e
W=$1; D=$2
SUDO=${SUDO-sudo -n}
mkdir -p "$D"
outs=$($SUDO sh -c "nix-build --no-out-link --keep-going --option sandbox false --option build-users-group '' -E 'builtins.attrValues (import $W {})'")
bad=0; n=0
for o in $outs; do
  n=$((n + 1))
  m=$o/nix-support/install-manifest
  # the package holds the plist and nothing else (links included)
  (cd "$o" && find usr/local \( -type f -o -type l \) 2>/dev/null | sed 's|^usr/local/||' | sort) > "$D/.have.$$"
  sort "$o/nix-support/plist" > "$D/.want.$$"
  if ! cmp -s "$D/.have.$$" "$D/.want.$$"; then
    bad=$((bad + 1)); echo "DIFFERS from its plist: $o ($(cat "$o/nix-support/origin"))" >&2
    diff "$D/.want.$$" "$D/.have.$$" | head -5 >&2 || true
  fi
  while read -r k a b c; do
    case $k in
    f) mkdir -p "$D/${c%/*}"; rm -f "$D/$c"; cp "$o/$c" "$D/$c"; chmod "$b" "$D/$c" ;;
    s) mkdir -p "$D/${a%/*}"; rm -f "$D/$a"; ln -s "$b" "$D/$a" ;;
    esac
  done < "$m"
done
rm -f "$D/.have.$$" "$D/.want.$$"
echo "$n packages, $bad differ from their plist" >&2
(cd "$D" && find . -mindepth 1 | sort | while read -r p; do
  if [ -L "$p" ]; then printf '%s\tl\t-\t%s\n' "$p" "$(readlink "$p")"
  elif [ -d "$p" ]; then printf '%s\td\t-\t-\n' "$p"
  else printf '%s\tf\t%s\t%s\t%s\n' "$p" "$(stat -f '%Lp' "$p" 2>/dev/null || stat -c '%a' "$p")" "$(wc -c < "$p" | tr -d ' ')" "$(sha256 -q "$p" 2>/dev/null || sha256sum "$p" | cut -d' ' -f1)"; fi
done)
[ "$bad" = 0 ]
