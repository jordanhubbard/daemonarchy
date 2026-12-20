#!/bin/sh
# nix-set-export.sh EXPR OUTDIR ROOT-ATTR... : write the Nix package set that the installer's nix backend reads
# (overlay/usr/local/libexec/daemonarchy-installer/nix-install, docs/nix-installer.md).
#
# EXPR is a Nix file whose value is an attribute set of packages (the daemonarchy-src //nix:world output, world.nix).
# Each ROOT-ATTR is an attribute to install; the set holds its whole closure (nix-support/requires and the store
# references). NIX_ATTR names the attribute that provides Nix itself (default: nix); it is added as a root when present.
# Run on a builder, where Nix is. It never signs anything: signing is a later release step over the finished digests.
# NIXOPTS and SUDO adapt it to the builder (on FreeBSD: no sandbox, no build users, root through sudo).
set -eu
expr_file=$1 out=$2; shift 2
[ $# -gt 0 ] || { echo "usage: $0 EXPR OUTDIR ROOT-ATTR..." >&2; exit 2; }
NIX_ATTR=${NIX_ATTR-nix}
NIXOPTS=${NIXOPTS-"--option sandbox false --option build-users-group ''"}
SUDO=${SUDO-}
# NIX_CACHE=1 substitutes from the shared build cache (daemonarchy-src build/cache/nix-pull; NIX_CACHE_PULL names the
# script, default nix-pull on PATH). The development cache is unsigned: nix-pull sets require-sigs=false for that one
# file:// substituter only, and requires signatures when NIX_CACHE_PUBLIC_KEY is set.
[ -z "${NIX_CACHE:-}" ] || NIXOPTS="$NIXOPTS $(${NIX_CACHE_PULL:-nix-pull} -o)"
mkdir -p "$out/store"
roots= nixroot=
for a in "$@" ${NIX_ATTR:+"$NIX_ATTR"}; do
  p=$($SUDO sh -c "nix-build --no-out-link $NIXOPTS -E 'let w = import $expr_file {}; in w.\"$a\"'" 2>/dev/null) || {
    [ "$a" = "$NIX_ATTR" ] && continue
    echo "cannot build $a" >&2; exit 1; }
  if [ "$a" = "$NIX_ATTR" ]; then nixroot=$p; fi
  case " $roots " in *" $p "*) ;; *) roots="$roots $p" ;; esac
done
all=$($SUDO nix-store -qR $roots)
: >"$out/set.conf"
for p in $roots; do [ "$p" = "$nixroot" ] || echo "root $p" >>"$out/set.conf"; done
[ -z "$nixroot" ] || { echo "root $nixroot" >>"$out/set.conf"; echo "nix $nixroot" >>"$out/set.conf"; }
echo "system $($SUDO nix-instantiate --eval -E builtins.currentSystem | tr -d '"')" >>"$out/set.conf"
for p in $all; do
  b=${p##*/}
  if [ ! -d "$out/store/$b" ]; then
    rm -rf "$out/store/.tmp.$b"
    cp -Rp "$p" "$out/store/.tmp.$b"
    mv "$out/store/.tmp.$b" "$out/store/$b"
  fi
done
# hashes and references of the closure, loaded with `nix-store --load-db` on first boot
$SUDO nix-store --dump-db $all >"$out/registration"
echo "wrote $(echo $all | wc -w | tr -d ' ') store paths to $out"
