# Generic Electric gem damage

Lightning Attack's separate damage now contributes to the resolved party
character's live DPS/TOTAL. This extends the existing exact supplemental-damage
handoff to effect 106 on producer route 1. It is not classified as a periodic
DoT. Only that route/effect combination is added; other route-1 effects and
Spike are not implicitly enabled.

The source must resolve to a party-class actor with a nonzero 16-bit character
row. The native final positive damage amount is used, independent of gem rank
or its displayed value. Exact original/copied message matching, checked target
lifetime/reset revision, matching HP loss and once-per-task credit remain
required. Failed or non-party source resolution receives no credit. CRIT,
ordinary hit count and HIGHEST HIT remain unchanged.

## Runtime evidence motivating the change

The Recomp test equipped Lightning Attack III
(100) on Riki. The latest trace was
`dot-134433268639854729-22764.jsonl`, SHA-256
`834ce8f0d71583f90d55f518f8c09dbe6da7ef7dcaa574b431153221aa939ac7`.
It contained 24 distinct effect-106/route-1 applications, each with checked Riki
source, exact receiver/application matching, zero issues and 100 measured HP
loss. Each task enqueued, delivered, applied and retired once. All 2,400 damage
was excluded by the former coverage gate. None was a killing application.
The trace does not log ordinary hits or meter snapshots, so it cannot reconstruct
the user's specific 749-plus-100 visual sample or prove absence of another
counting path. This supports the specific Electric route, not every gem.

## Offline validation

`tests/dot-check.cpp` exercises actual route-1 producer/enqueue frame layouts,
checked guest-memory source lookup, native callbacks and duplicate suppression
for all 27 character rows named by the HUD, including Future Connected rows.
Each simulated 749 baseline receives exactly 100 damage once, preserving
ordinary-hit crit/max counters. The source character is not guessed from the
latest ordinary hit. Existing DoT, lifecycle, kill and overkill tests remain.

Actual trace serialization and validation includes all 27 Electric rows; forged
zero/out-of-range characters, non-party resolution, wrong routes/effects and
inexact/failed applications are rejected. The historical `dot` file prefix and
`reported_dot` schema key are retained for compatibility; they now also include
supported Electric supplemental damage.

The public 53-site loader contracts are unchanged by this extension, so an
existing matching public loader supports a DLL-only update. Release control,
scaling, glyph, timing, damage, ABI, installer and serializer checks passed.
Offline generalization does not claim that all characters or Monado Electric
damage have individually been tested live. See [testing](testing.md) for
repeatable public checks; private deployment records are not release inputs.
