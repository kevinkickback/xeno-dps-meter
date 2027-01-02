# SPDX-License-Identifier: GPL-3.0-or-later
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from summarize_dot_trace import summarize

for path in sys.argv[1:]:
    raw = Path(path).read_bytes()
    report = summarize(raw)
    assert report['applications'] == {'counted': 139, 'unvalidated': 1}
    assert report['last_status']['counted'] == 139 and report['last_status']['unvalidated'] == 1
    assert report['last_status']['reported_dot'] == report['last_status']['measured_hp_loss'] == 13580
    assert not report['last_status']['dropped'] and not report['last_status']['pending_tasks']
    rows = [json.loads(line) for line in raw.splitlines()]
    for change in ({'candidate_character': 0}, {'candidate_character': 65536}, {'source_resolution': 3},
                   {'effect_id': 107}, {'exact': False}, {'producer_route': 1}, {'hp_loss': 21}, {'task': 0}):
        modified = [dict(r) for r in rows]
        next(r for r in modified if r.get('result') == 'counted').update(change)
        try:
            summarize(b''.join(json.dumps(r).encode() + b'\n' for r in modified))
        except ValueError:
            continue
        raise AssertionError(f'Invalid counted trace accepted: {change}')
    for change in ({'candidate_character': 0}, {'candidate_character': 65536}, {'source_resolution': 3},
                   {'effect_id': 107}, {'producer_route': 2}, {'exact': False}, {'issues': 1}):
        modified = [dict(r) for r in rows]
        next(r for r in modified if r.get('result') == 'counted' and r.get('effect_id') == 106).update(change)
        try:
            summarize(b''.join(json.dumps(r).encode() + b'\n' for r in modified))
        except ValueError:
            continue
        raise AssertionError(f'Invalid counted Electric trace accepted: {change}')
print('PASS: actual DoT serializers for both targets; unvalidated exclusions and malformed counted records rejected')
