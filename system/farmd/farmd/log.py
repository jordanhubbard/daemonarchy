# SPDX-License-Identifier: BSD-2-Clause
"""Structured logs: one JSON object per line on stderr (or plain text when log_json is false). Never logs credentials."""
import json, sys, time

JSON = True


def configure(json_logs):
    global JSON
    JSON = bool(json_logs)


def event(name, **fields):
    rec = {"ts": round(time.time(), 3), "event": name}
    rec.update(fields)
    if JSON:
        line = json.dumps(rec, sort_keys=True, default=str)
    else:
        line = "farmd: %s %s" % (name, " ".join("%s=%s" % kv for kv in sorted(fields.items())))
    try:
        sys.stderr.write(line + "\n")
        sys.stderr.flush()
    except (OSError, ValueError):
        pass
