"""Command line: ``python3 -m daemonarchy_install plan ...`` prints a dry run. It reads description files and
touches no disk and no network, so it can be run anywhere, including on a development host."""
import argparse
import json
import sys

from . import catalog, config as cfg, model, plan as planner, render


def _load(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def disk_from_json(d):
    parts = tuple(model.Partition(p["name"], int(p["size"]), p.get("kind", ""), p.get("mountpoint", ""))
                  for p in d.get("partitions", []))
    return model.Disk(d["name"], int(d["size"]), d.get("model", ""), bool(d.get("removable", False)),
                      bool(d.get("is_install_medium", False)), parts)


def set_info_from_json(d):
    return model.SetInfo(d["digest"], d["name"], d["version"], int(d["paths"]), int(d["nar_bytes"]), d["arch"],
                         d.get("abi", ""), d.get("signature", "unverified"))


def main(argv=None):
    ap = argparse.ArgumentParser(prog="daemonarchy_install", description=__doc__)
    sub = ap.add_subparsers(dest="verb", required=True)
    p = sub.add_parser("plan", help="print what an install would do; changes nothing")
    p.add_argument("--config", required=True)
    p.add_argument("--disks", required=True, help='JSON {"disks": [...]} as the installer environment reports them')
    p.add_argument("--catalog", required=True)
    p.add_argument("--set-info", required=True, help="JSON summary of the verified set")
    p.add_argument("--arch", required=True, choices=model.ARCHES)
    p.add_argument("--ram-mib", type=int, required=True)
    p.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)
    try:
        config = cfg.load(args.config)
        disks = {d["name"]: disk_from_json(d) for d in _load(args.disks)["disks"]}
        if config.disk not in disks:
            raise planner.PlanError("no disk %s; found: %s" % (config.disk, ", ".join(sorted(disks)) or "none"))
        profiles = catalog.parse_catalog(_load(args.catalog))
        plan = planner.build_plan(config, disks[config.disk], profiles, set_info_from_json(_load(args.set_info)),
                                  args.arch, args.ram_mib << 20)
    except (cfg.ConfigError, catalog.CatalogError, planner.PlanError, KeyError, ValueError, OSError) as e:
        print("install refused: %s" % e, file=sys.stderr)
        return 2
    sys.stdout.write(render.plan_json(plan) if args.json else render.plan_text(plan))
    return 0


if __name__ == "__main__":
    sys.exit(main())
