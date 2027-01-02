# SPDX-License-Identifier: GPL-3.0-or-later
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from summarize_dot_trace import summarize


def encode(rows):
    return b''.join(json.dumps(r).encode() + b'\n' for r in rows)


def reject(rows, label):
    try:
        summarize(encode(rows))
    except ValueError:
        return
    raise AssertionError(f'Invalid trace accepted: {label}')


for path in sys.argv[1:]:
    raw = Path(path).read_bytes()
    report = summarize(raw)
    assert report['applications'] == {'counted': 139, 'unvalidated': 1}
    assert report['last_status']['counted'] == 139 and report['last_status']['unvalidated'] == 1
    assert report['last_status']['reported_dot'] == report['last_status']['measured_hp_loss'] == 13580
    assert not report['last_status']['dropped'] and not report['last_status']['pending_tasks']
    rows = [json.loads(line) for line in raw.splitlines()]
    # Schema boundaries use the actual C++ serializer output as the valid
    # producer. Check each distinct failure at the smallest affected record.
    for field in ('stage', 'result'):
        for value in ('invented', None, []):
            modified = [dict(r) for r in rows]
            next(r for r in modified if r.get('stage') == 'application')[field] = value
            reject(modified, (field, value))
        modified = [dict(r) for r in rows]
        del next(r for r in modified if r.get('stage') == 'application')[field]
        reject(modified, ('missing', field))
    modified = [dict(r) for r in rows]
    next(r for r in modified if r.get('result') == 'counted')['stage'] = 'producer'
    reject(modified, 'counted result outside HP application')
    for header in (None, [], {'xeno_dot_trace': 1, 'all_sources_verified': False}):
        reject([header, *rows[1:]], 'malformed header')
    for change in ({'target': True}, {'maximum_bytes': 0}, {'maximum_bytes': float(4 * 1024 * 1024)}, {'payload_build': []},
                   {'damage_basis': 'estimated'}, {'native_world': 1}):
        reject([{**rows[0], **change}, *rows[1:]], ('header', change))
    for change in ({'counted': -1}, {'counted': True}, {'counted': 1 << 64},
                   {'limited': 1}, {'error': 1 << 32}):
        modified = [dict(r) for r in rows]
        next(r for r in modified if r.get('type') == 'status').update(change)
        reject(modified, ('status', change))
    modified = [dict(r) for r in rows]
    del next(r for r in modified if r.get('type') == 'status')['pending_tasks']
    reject(modified, 'missing status counter')
    counted = dict(next(r for r in rows if r.get('result') == 'counted'))
    counted.update(reported_damage=1, hp_before=1, hp_after=0, hp_loss=1)
    assert summarize(encode([rows[0], counted]))['applications'] == {'counted': 1}
    for value in (True, 1.0):
        reject([rows[0], {**counted, 'hp_loss': value}], ('one HP loss type', value))
    observation = dict(next(r for r in rows if r.get('result') == 'observation'))
    assert observation['hp_before'] is observation['hp_after'] is observation['hp_loss'] is None
    assert not summarize(encode([rows[0], observation]))['applications']
    zero = {**observation, 'hp_before': 0, 'hp_after': 0, 'hp_loss': 0}
    assert not summarize(encode([rows[0], zero]))['applications']
    for value in (False, 0.0, -1, 1 << 32):
        reject([rows[0], {**zero, 'hp_loss': value}], ('zero HP loss type/range', value))
    for field in ('hp_before', 'hp_after', 'hp_loss'):
        missing = dict(observation)
        del missing[field]
        reject([rows[0], missing], ('missing HP field', field))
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
print('PASS: actual DoT serializers; header/status/enums, unvalidated exclusions and malformed counted records rejected')
