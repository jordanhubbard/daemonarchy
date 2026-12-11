#!/usr/bin/env python3
"""Refuse publication until every capability of the previous release is accounted for.

  feature-parity.py check release/parity-1.5.1.json [--repo DIR]
  feature-parity.py status release/parity-1.5.1.json

Each capability needs `result` (a repository path to committed evidence for the
exact candidate images, which must exist) or `waiver` (an operator decision
with a reason). An empty waiver, a waiver that only says "untested", or a
hardware capability waived without naming an operator decision is refused:
hardware that worked in the previous release cannot be waived as untested.
"""
import argparse, json, sys
from pathlib import Path


def problems(doc: dict, repo: Path) -> list:
    out = []
    seen = set()
    for cap in doc.get('capabilities', []):
        cid = cap.get('id')
        if not cid or cid in seen:
            out.append(f'{cid}: missing or duplicate id')
            continue
        seen.add(cid)
        result, waiver = cap.get('result'), cap.get('waiver')
        if result and waiver:
            out.append(f'{cid}: has both a result and a waiver')
        elif result:
            if not (repo / result).is_file():
                out.append(f'{cid}: result {result} does not exist')
        elif waiver:
            text = waiver.strip().lower()
            if not text or text.startswith('untested') or 'not tested' in text:
                out.append(f'{cid}: "untested" is not a waiver')
            elif cap.get('area') == 'hardware' and 'operator decision' not in text:
                out.append(f'{cid}: a hardware waiver must cite an operator decision')
        else:
            out.append(f'{cid}: no result and no waiver')
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=['check', 'status'])
    parser.add_argument('parity', type=Path)
    parser.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    doc = json.loads(args.parity.read_text())
    found = problems(doc, args.repo)
    if args.command == 'status':
        caps = doc.get('capabilities', [])
        done = sum(1 for c in caps if c.get('result'))
        waived = sum(1 for c in caps if c.get('waiver'))
        print(f'{done} with results, {waived} waived, {len(found)} open of {len(caps)}')
        for line in found:
            print('  ' + line)
        return 0
    for line in found:
        print('PARITY ' + line)
    if found:
        print(f'{len(found)} capabilities of {doc.get("baseline")} are not accounted for')
        return 1
    print(f'Every capability of {doc.get("baseline")} is accounted for.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
