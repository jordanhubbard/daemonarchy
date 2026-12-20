{ system ? "@SYSTEM@"
, builderShell ? builtins.path { path = /rescue; name = "rescue"; }
, deps ? []
}:
derivation {
  name = "@PNAME@-@VERSION@";
  pname = "@PNAME@";
  version = "@VERSION@";
  origin = "@ORIGIN@";
  owner = "@OWNER@";
  stratum = "@STRATUM@";
  inherit system builderShell deps;
  builder = "${builderShell}/sh";
  args = [ ./builder.sh ];
  filesTar = ./files.tar;
  installManifest = ./install.list;
  pkgMeta = ./meta.json;
}
