#!/bin/sh
# Unified Nix derivation builder for Daemonarchy 1.7 packages (MONO-001).
# Runs inside the Nix sandbox using the store-provided builderShell (no host PATH required).
set -eu
export PATH="$builderShell:$builderShell/bin"
mkdir -p "$out/nix-support"
tar -xf "$filesTar" -C "$out"
cp "$installManifest" "$out/nix-support/install-manifest"
cp "$pkgMeta" "$out/nix-support/meta.json"
: > "$out/nix-support/requires"
for d in $deps; do
    printf '%s\n' "$d" >> "$out/nix-support/requires"
done
