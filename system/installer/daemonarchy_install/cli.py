"""Command line: ``python3 -m daemonarchy_install plan ...`` prints a dry run. It reads description files and
touches no disk and no network, so it can be run anywhere, including on a development host."""
import argparse
import dataclasses
import json
import os
import platform
import sys

from . import apply as applymod, catalog, config as cfg, frontend, inventory, manifests, model, plan as planner, render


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


def _disks(args):
    if args.disks:
        return [disk_from_json(d) for d in _load(args.disks)["disks"]], []
    return inventory.from_system()


def _common(p):
    p.add_argument("--catalog", help="a profile catalog file; default: profiles.json at the first source")
    p.add_argument("--manifest", help="the distribution manifest: its digest, a name on the medium, or a path or http(s) URL of the file; "
                   "default: the one the catalog names for the profile")
    p.add_argument("--disks", help='JSON {"disks": [...]} instead of asking the system')
    p.add_argument("--arch", choices=model.ARCHES, default=applymod.MACHINES.get(platform.machine()))
    p.add_argument("--ram-mib", type=int, help="default: this machine's physical memory")
    p.add_argument("--altroot", help="mount the target here (default /mnt)")
    p.add_argument("--events", default="-", help="where the progress lines go (default: standard output)")
    p.add_argument("--medium", default="/", help="root of the installer medium (for the interim loader)")
    p.add_argument("--state", default="/tmp/daemonarchy-install-state.json")
    p.add_argument("--keep-on-failure", action="store_true", help="do not undo a failed install; allow --resume")


def _run(config, args, profiles=None, prompter=None):
    """Plan and, unless --dry-run, run. Returns the exit status."""
    disks, unknown = _disks(args)
    ram = (args.ram_mib << 20) if args.ram_mib else frontend.machine_ram()
    plan = frontend.prepare(config, disks, args.arch, ram, args.catalog, altroot=args.altroot, profiles=profiles, medium=args.medium,
                             prompter=prompter)
    if args.dry_run:
        sys.stdout.write(render.plan_text(plan))
        return 0
    events = sys.stdout if args.events == "-" else open(args.events, "a", encoding="utf-8")
    kw = dict(medium_root=args.medium, state_path=args.state, keep_on_failure=args.keep_on_failure,
              log=lambda m: print(m, file=sys.stderr))
    try:
        frontend.run_plan(plan, config, kw, events) if not args.resume else applymod.Runner(
            applymod.Context(config, events=events, **kw)).run(plan, resume=True)
    except applymod.InstallFailed as e:
        print("install failed: %s" % e, file=sys.stderr)
        if e.undo_errors:
            print("the target could not be cleaned: %s" % "; ".join(e.undo_errors), file=sys.stderr)
        return 1
    finally:
        if events is not sys.stdout:
            events.close()
    print("installed %s on %s" % (plan.profile.id, plan.disk), file=sys.stderr)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="daemonarchy_install", description=__doc__)
    sub = ap.add_subparsers(dest="verb", required=True)
    u = sub.add_parser("install", help="unattended install from a configuration file")
    u.add_argument("--config", required=True)
    u.add_argument("--dry-run", action="store_true")
    u.add_argument("--resume", action="store_true")
    _common(u)
    i = sub.add_parser("interactive", help="ask the questions on the console, then install")
    i.add_argument("--source", action="append", default=[], dest="sources", help="a DIST-001 source; repeat; 'discover' asks local peers")
    i.add_argument("--trusted-key", action="append", default=[], dest="trusted_keys", help="name:base64 public key")
    i.add_argument("--bsddialog", action="store_true", help="use bsddialog instead of plain prompts")
    i.add_argument("--save-config", help="write the answers (with password hashes) to this file, mode 0600")
    i.add_argument("--dry-run", action="store_true")
    i.add_argument("--resume", action="store_true")
    _common(i)
    p = sub.add_parser("plan", help="print what an install would do; changes nothing")
    p.add_argument("--config", required=True)
    p.add_argument("--disks", required=True, help='JSON {"disks": [...]} as the installer environment reports them')
    p.add_argument("--catalog", required=True)
    p.add_argument("--set-info", required=True, help="JSON summary of the verified set")
    p.add_argument("--arch", required=True, choices=model.ARCHES)
    p.add_argument("--ram-mib", type=int, required=True)
    p.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)
    if args.verb in ("install", "interactive"):
        return _front(args)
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


def _front(args):
    from . import distlib
    profiles = prompter = None
    try:
        if args.verb == "install":
            config = cfg.load(args.config)
            if args.manifest:
                config = dataclasses.replace(config, manifest=args.manifest)
        else:
            disks, unknown = _disks(args)
            if unknown:
                print("warning: mounted devices that match no disk: %s" % ", ".join(unknown), file=sys.stderr)
            dist = distlib.load()
            prompter = frontend.DialogPrompter() if args.bsddialog else frontend.PlainPrompter()
            media = manifests.Media(args.medium, args.trusted_keys)
            if args.catalog or args.manifest:   # an explicit catalog file, or a named manifest, replaces the menu
                profiles = media.profiles if media.profiles and not args.catalog else frontend.load_catalog(args.sources, dist, args.catalog)
                chosen = None if not args.manifest else manifests.profile_for(
                    profiles, args.arch, manifests.manifest_from_spec(args.manifest, media, args.sources, dist, args.trusted_keys))
            else:
                chosen, profiles = manifests.choose_profile(prompter, media, args.arch, args.sources, dist, args.trusted_keys)
            if chosen is not None and chosen.manifest:      # show what the catalog says it is, from the manifest (not yet trusted)
                m = manifests.fetch_manifest(chosen.manifest, media, args.sources, dist, args.trusted_keys)
                prompter.say(m.summary())
            answers = frontend.interview(prompter, disks, profiles, args.arch, args.sources, args.trusted_keys, chosen)
            config = cfg.parse(answers)
            if args.save_config:
                fd = os.open(args.save_config, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
                with os.fdopen(fd, "w") as f:
                    json.dump(answers, f, indent=2, sort_keys=True)
        return _run(config, args, profiles, prompter)
    except frontend.Cancelled as e:
        print("install cancelled: %s" % e, file=sys.stderr)
        return 3
    except (cfg.ConfigError, catalog.CatalogError, planner.PlanError, KeyError, ValueError, OSError, ImportError) as e:
        print("install refused: %s" % e, file=sys.stderr)
        return 2
    except Exception as e:                      # distribution errors (dist.DistError) and the like: refuse, say why
        if type(e).__name__ == "DistError":
            print("install refused: %s" % e, file=sys.stderr)
            return 2
        raise


if __name__ == "__main__":
    sys.exit(main())
