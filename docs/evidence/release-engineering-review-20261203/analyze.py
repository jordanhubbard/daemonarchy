#!/usr/bin/env python3
"""Reproduce descriptive statistics from the sanitized review observations."""
import argparse
import collections
import datetime
import hashlib
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observations', nargs='?', type=Path,
                        default=Path(__file__).with_name('observations.json'))
    parser.add_argument('--cross-host', action='store_true',
                        help='apply the hash-bound cross-host observation delta')
    args = parser.parse_args()
    data = json.loads(args.observations.read_text())
    spans = data['performance_spans']
    limits = list(data['coverage']['limits'])
    related = []
    if args.cross_host:
        extra = json.loads(args.observations.with_name('cross-host-observations.json').read_text())
        assert extra['base_snapshot'] == args.observations.name
        assert extra['base_snapshot_sha256'] == hashlib.sha256(args.observations.read_bytes()).hexdigest()
        assert extra['cutoff_UTC'] == data['cutoff_UTC']
        spans += extra['additional_performance_spans']
        related = extra.get('related_qualification_spans', [])
        limits += extra['limits']
    assert len({s['span_identity'] for s in spans}) == len(spans)
    cycle = [s for s in spans if s['started_at'] >= '2026-11-07']
    related_cycle = [s for s in related if s['started_at'] >= '2026-11-07']
    groups = []
    for stage in sorted({s['stage'] for s in spans}):
        rows = [s for s in spans if s['stage'] == stage]
        groups.append(dict(stage=stage, count=len(rows),
                           failed=sum(not s['ok'] for s in rows),
                           summed_duration_ms=sum(s['duration_ms'] for s in rows)))
    releases = sorted(data['provider_releases'], key=lambda r: r['published_at'])
    stable = [r for r in releases if not r['draft'] and not r['prerelease']]
    intervals = []
    for previous, current in zip(stable, stable[1:]):
        start = datetime.datetime.fromisoformat(previous['published_at'].replace('Z', '+00:00'))
        end = datetime.datetime.fromisoformat(current['published_at'].replace('Z', '+00:00'))
        intervals.append(dict(previous=previous['tag'], current=current['tag'],
                              seconds=(end-start).total_seconds()))
    print(json.dumps(dict(
        schema='daemonarchy/release-engineering-descriptive-summary@1',
        cutoff_UTC=data['cutoff_UTC'], span_count=len(spans),
        cycle_span_count=len(cycle), cycle_failed=sum(not s['ok'] for s in cycle),
        cycle_summed_duration_ms=sum(s['duration_ms'] for s in cycle),
        related_qualification=dict(
            span_count=len(related), cycle_span_count=len(related_cycle),
            cycle_summed_duration_ms=sum(s['duration_ms'] for s in related_cycle),
            cycle_failed=sum(not s['ok'] for s in related_cycle)),
        errors=dict(collections.Counter(s['error_code'] for s in spans if not s['ok'])),
        stages=groups, publication_intervals=intervals,
        limits=limits), indent=2))


if __name__ == '__main__':
    main()
