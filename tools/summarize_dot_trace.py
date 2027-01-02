# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarize bounded live-DoT diagnostics; this is not a battle-history report."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path

LIMIT = 4 * 1024 * 1024
FORBIDDEN = {'actor', 'source_handle', 'target_handle', 'payload', 'frame', 'native_world', 'native_thread'}
ISSUES = ('read_or_layout', 'frame', 'capacity', 'pair', 'copy', 'missing', 'pointer', 'lifetime',
          'reuse', 'duplicate', 'stale_capture', 'gap')
STAGES = {'producer', 'producer_end', 'enqueue', 'delivery', 'delivery_end',
          'receiver', 'retire', 'application', 'clear', 'fault'}
RESULTS = {'observation', 'counted', 'unvalidated', 'unresolved', 'rejected',
           'no_damage', 'fight_changed', 'actor_limit'}
STATUS_COUNTERS = ('records', 'dropped', 'counted', 'unvalidated', 'unresolved', 'rejected',
                   'reported_dot', 'measured_hp_loss', 'pending_tasks', 'pending_applications')


def summarize(raw):
    if not raw or len(raw) > LIMIT:
        raise ValueError('Empty or oversized DoT diagnostic file')
    rows = [json.loads(line) for line in raw.splitlines()]
    if not rows or not isinstance(rows[0], dict):
        raise ValueError('Invalid DoT trace header')
    header = rows[0]
    if (FORBIDDEN.intersection(header) or header.get('type') != 'header' or
            type(header.get('xeno_dot_trace')) is not int or header['xeno_dot_trace'] != 1 or
            header.get('all_sources_verified') is not False or
            type(header.get('target')) is not int or header['target'] not in (1, 2) or
            type(header.get('maximum_bytes')) is not int or header['maximum_bytes'] != LIMIT or
            header.get('damage_basis') != 'reported' or
            not isinstance(header.get('payload_build'), str) or not header['payload_build']):
        raise ValueError('Unknown DoT trace or unsupported verification claim')
    stages, results, issues = Counter(), Counter(), Counter()
    groups = defaultdict(lambda: dict(ticks=0, reported=0, hp_loss=0))
    ordinal, status = 0, None
    for r in rows[1:]:
        if not isinstance(r, dict) or FORBIDDEN.intersection(r):
            raise ValueError('Invalid record or native identity in trace')
        if r.get('type') == 'status':
            for k in STATUS_COUNTERS:
                if type(r.get(k)) is not int or not 0 <= r[k] <= (1 << 64) - 1:
                    raise ValueError(f'Invalid status counter: {k}')
            if (type(r.get('limited')) is not bool or type(r.get('error')) is not int or
                    not 0 <= r['error'] <= 0xffffffff):
                raise ValueError('Invalid status limit/error flags')
            status = r
            continue
        if r.get('type') != 'dot':
            raise ValueError('Unknown DoT record')
        if type(r.get('stage')) is not str or r['stage'] not in STAGES:
            raise ValueError('Unknown or missing DoT stage')
        if type(r.get('result')) is not str or r['result'] not in RESULTS:
            raise ValueError('Unknown or missing DoT result')
        if r['result'] == 'counted' and r['stage'] != 'application':
            raise ValueError('Counted damage outside an HP application')
        for k in ('record', 'time_ms', 'fight', 'task', 'target_id', 'effect_id', 'producer_route',
                  'candidate_character', 'source_resolution', 'issues', 'discarded_tasks'):
            if type(r.get(k)) is not int or not 0 <= r[k] <= (1 << 64) - 1:
                raise ValueError(f'Invalid scalar: {k}')
        if r['record'] <= ordinal:
            raise ValueError('Unordered records')
        ordinal = r['record']
        if type(r.get('exact')) is not bool or r['issues'] >> len(ISSUES):
            raise ValueError('Invalid exact/issue flags')
        amount, before, after = r.get('reported_damage'), r.get('hp_before'), r.get('hp_after')
        if type(amount) is not int or not -(1 << 31) <= amount < (1 << 31):
            raise ValueError('Invalid signed emitted amount')
        for k in ('hp_before', 'hp_after', 'hp_loss'):
            if k not in r:
                raise ValueError(f'Missing HP field: {k}')
            hp = r[k]
            if hp is not None and (type(hp) is not int or not 0 <= hp <= 0xffffffff):
                raise ValueError(f'Invalid HP field: {k}')
        loss = before - after if before is not None and after is not None and before >= after else None
        if r['hp_loss'] != loss:
            raise ValueError('HP loss disagrees with samples')
        if r['result'] == 'counted':
            allowed = 0 < r['candidate_character'] <= 0xffff and (
                (r['producer_route'] == 2 and r['effect_id'] in (102, 103, 104, 105)) or
                (r['producer_route'] == 1 and r['effect_id'] == 106))
            if not allowed or not r['exact'] or r['issues'] or r['source_resolution'] != 4 or not r['task'] or not r['fight']:
                raise ValueError('Unvalidated or unmatched damage was counted')
            if amount <= 0 or not loss or loss != min(amount, before):
                raise ValueError('Counted application lacks a valid HP decrease')
        stages[r['stage']] += 1
        for bit, name in enumerate(ISSUES):
            if r['issues'] & (1 << bit):
                issues[name] += 1
        if r['stage'] == 'application':
            results[r['result']] += 1
            g = groups[(r['candidate_character'], r['effect_id'], r['producer_route'], r['result'])]
            g['ticks'] += 1
            g['reported'] += amount
            g['hp_loss'] += loss or 0
    return dict(all_sources_verified=False, target=rows[0].get('target'), payload_build=rows[0].get('payload_build'),
                stages=dict(stages), applications=dict(results), issues=dict(issues),
                combinations=[dict(character=k[0], effect=k[1], route=k[2], result=k[3], **v) for k, v in sorted(groups.items())],
                last_status=status)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    args = parser.parse_args()
    with args.trace.open('rb') as stream:
        report = summarize(stream.read(LIMIT + 1))
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
