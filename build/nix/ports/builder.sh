# Builder of a nix_port package, run by the host static /rescue/sh with only /rescue as PATH.
set -e
PATH=$rescue
mkdir -p $out/nix-support
cp $manifest $out/nix-support/install-manifest
cp $plist $out/nix-support/plist
echo $origin > $out/nix-support/origin
echo $requires > $out/nix-support/requires
tar -xf $files -C $out
while read -r k a b c; do
  case $k in
  s) mkdir -p $out/${a%/*}; ln -sf $b $out/$a ;;
  esac
done < $manifest
