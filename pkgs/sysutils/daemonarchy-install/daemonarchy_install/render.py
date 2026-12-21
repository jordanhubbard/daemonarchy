"""Dry-run output: what an install would do, as text for a person and as JSON for tools. Never prints a secret:
a plan holds none, and the configuration is shown only through ``InstallConfig.redacted``."""
import json
import shlex

DESTRUCTIVE = "!"


def plan_dict(plan):
    return {"arch": plan.arch, "profile": plan.profile.id, "disk": plan.disk, "warnings": list(plan.warnings),
            "summary": plan.summary,
            "steps": [{"id": s.id, "title": s.title, "phase": s.phase, "stage": s.stage, "kind": s.kind,
                       "argv": s.argv, "name": s.name, "params": s.params, "destructive": s.destructive, "undo": s.undo}
                      for s in plan.steps]}


def plan_json(plan):
    return json.dumps(plan_dict(plan), indent=2, sort_keys=True) + "\n"


def plan_text(plan):
    out = ["Install plan (dry run: nothing has been changed)", "",
           "  profile      %s (%s)" % (plan.profile.title, plan.profile.id),
           "  architecture %s" % plan.arch, "  disk         %s (will be erased)" % plan.disk,
           "  set          %s (%s)" % (plan.summary["set"][:16], plan.summary["set_signature"]),
           "  packages     %d, %.1f GiB unpacked" % (plan.summary["packages"], plan.summary["unpacked_bytes"] / (1 << 30)),
           "  boot         %s" % plan.summary["boot"], ""]
    for w in plan.warnings:
        out.append("WARNING: " + w)
    if plan.warnings:
        out.append("")
    phase = None
    for n, s in enumerate(plan.steps, 1):
        if s.phase != phase:
            phase = s.phase
            out.append("[%s]" % phase)
        what = shlex.join(s.argv) if s.kind == "exec" else "%s %s" % (s.name, ", ".join(
            "%s=%s" % (k, v) for k, v in sorted(s.params.items()) if k not in ("entry",) and not isinstance(v, (list, dict))))
        out.append("  %s %2d. %s" % (DESTRUCTIVE if s.destructive else " ", n, s.title))
        out.append("         %s" % what)
    out += ["", "%s marks a step that erases or changes something that exists now." % DESTRUCTIVE]
    return "\n".join(out) + "\n"
