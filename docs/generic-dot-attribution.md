# Generic party attribution for the four DoT effects

Bleed (102), Blaze (103), Chill (104) and Poison (105) on native producer route 2
now credit any resolved party character. The former per-character allowlist is
removed. Electric (106/route 1) remains supported. Other effects/routes, Spike
and Reflection are not enabled by this change.

## Source semantics

The native effect descriptor carries an actor handle at offset 0; effect
registration copies it into the stored effect record. This was established by
the registration/refresh audit and then observed through exact queue/application
traces for all four effects. The route-2 producer is common across characters.
Its source data format does not require a character-specific Art lookup.

Before queue publication, capture re-reads the **effective stored source** and
resolves it through the checked party registry. Both actor class and registry
key must match, and the character must be a nonzero 16-bit row. Some native
refresh paths preserve the existing stored source; credit follows that effective
source, not a guess about who most recently attacked or reapplied a status.
This update does not change native effects, ownership or refresh behavior.

Exact original/copied message and delivery matching, target lifetime/reset
revision, stable HP cap, positive matching HP loss and once-per-task credit
remain required. Zero, unresolved and non-party sources do not receive credit.
Only DPS/TOTAL accumulate supplemental damage; ordinary-hit counts, CRIT and
HIGHEST remain unchanged. Initial Art impacts retain ordinary-hit accounting.

This closes character-gate exclusions such as Shulk's Monado Eater and early
Fiora's Lacerate. Gem statuses using the same four effect IDs and route also
qualify. It does not establish that every gem producer uses this route, nor
claim that every Art/character has been independently tested in game.

## Offline checks

The actual mapped-memory capture and production callbacks exercise all five
supported effect/route combinations across the HUD's 27 recognized character
rows (135 combinations) for both target builds. Each credits exactly 100 once
on top of a 749 baseline, retaining the correct character and ordinary-hit
statistics. Duplicate applications are suppressed. Existing killing/overkill,
reset, expiry of associations and world/feature-clear checks remain in place.

For each DoT effect, equal amounts from two different characters are queued and
delivered in reverse order; each retains its own source. Invalid source
resolution and character bounds are excluded. The checked registry adapter also
rejects a non-party actor and a mismatched stored key.

Both actual trace serializers include all 135 combinations plus regression
cases: 139 counted applications totalling 13,580 and one excluded effect.
The fixture drains between groups to respect the existing bounded ring; no
records are dropped. The Python validator accepts the broadened coverage and
rejects malformed ownership, route, effect, HP and exact-match records.

## Compatibility and validation

Both public targets retain the 53-site loader contract. This source-attribution
generalization requires no additional native hooks. Both target callback and
serializer tests, control/glyph/layout/timing checks, production DLL ABI queries,
and installer upgrade/uninstall/rollback fixtures passed. The broader character
coverage is offline-tested, not individually live-tested. See
[testing](testing.md) for repeatable commands and local-versus-CI coverage.
