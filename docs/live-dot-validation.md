# Clean live meter: scaling and validated DoT

Development began from `v0.4.2` (`6195f88`). The validation history below
distinguishes initial restricted coverage from the current generic gate.
Only the completed phase-1 changes were carried forward: adaptive scaling,
clearer supersampled text, saved viewport-relative placement, keyboard/controller
resize controls and the elapsed-time correction explicitly requested by the user.
The later combat-model rewrite, history/session/export features, full HP pilot
and item-picker work are absent from this branch. Their original worktree remains
untouched.

## Live behavior

Supplemental damage now contributes to current DPS and TOTAL for these supported
stored-source combinations:

| Native producer | Numeric effect | Party character row |
|---|---|---|
| `4D2EF0` (route 2) | 102 (`66` hex): Bleed | Any checked party character |
| `4D2EF0` (route 2) | 103 (`67` hex): Blaze | Any checked party character |
| `4D2EF0` (route 2) | 104 (`68` hex): Chill | Any checked party character |
| `4D2EF0` (route 2) | 105 (`69` hex): Poison | Any checked party character |
| `4D2820` (route 1) | 106 (`6A` hex): Electric proc | Any checked party character |

The two Riki additions were validated by the named-Art follow-up described in
[the live review](named-dot-review.md). The original three combinations remain
supported. Riki Burninate and discharged Melia Summon Ice/Earth are additionally
supported through the shared effect path with offline callback tests; those
individual Arts have not been tested live. Other combinations remain diagnostic-only.

The four DoT effects now use generic checked-party attribution rather than
character/Art restrictions. This also permits Shulk's Monado Eater, early Fiora's
Lacerate and gem-applied statuses when they reach this supported effect path.
The [generic attribution notes](generic-dot-attribution.md) explain source
semantics, offline coverage and the limits of the runtime evidence.

Electric proc support follows the separate 100-damage applications captured in
the user's Lightning Attack III test. It is supplemental auto-attack damage,
not a claim of periodic damage. The source is resolved generically through the
party registry; no gem-rank, amount or character-specific lookup is used.
See [the Electric implementation and validation](electric-gem-support.md).

The original Recomp trace established 37 exact task/application/HP-write links,
including overlapping sources and a killing tick. Later named-Art traces assigned
the gameplay names and confirmed Riki Chill/Poison and Melia Blaze in both targets.
See [the live review](named-dot-review.md) for the individual evidence and limits.
See [the coverage extension and gem investigation](dot-coverage-extension.md) for
the additional offline-supported combinations and excluded gem candidates.

DoT changes only accumulated damage and the associated live DPS numerator. It
does not increment ordinary hit counts, critical counts or highest hit. A row
created solely by DoT shows a dash for CRIT and HIGHEST until an ordinary hit is
observed. Applying an Art can still have an ordinary initial hit, which retains
the release's usual hit/crit/max behavior.

Damage uses the same **reported amount** basis as ordinary hits, including a
killing tick's full reported amount. For example, a reported 991 against 373 HP
adds 991 to TOTAL, while diagnostics retain the measured 373 HP loss separately.
This branch does not introduce an effective-HP-damage or overkill statistic.

## Exact handoff and guards

The producer retains the effect pointer only for its active thread/frame. Before
queue publication, its stored source is re-read and checked against the party
registry. The copied message ID, target and signed amount must agree. Delivery
and receiver callbacks require exact task/payload identity, rather than timing
or nearest-attacker matching.

Both sides of the actual target/amount HP application are observed. Live credit
requires the same supported target generation/reset revision, stable cap, checked
positive HP loss and expected clamped amount. Each task can receive credit once,
even across repeated delivery callbacks. Unresolved sources, different effects,
other character/effect combinations, non-damaging amounts, stale captures and
unexpected HP changes do not contribute.

Target construction/destruction/reset callbacks remain active while the meter
feature is disabled. Feature/world changes clear pending associations. Reads use
per-target revisions so unrelated enemies can initialize in parallel. Native
callbacks perform no guest writes or file I/O. Tables and diagnostic queues are
bounded; missing evidence fails closed.

A fight generation is bound before HP application can trigger death/result
notifications. A finishing callback can update that same ended fight without
restarting it, and cannot add damage to a newer fight. The old report/history
machinery is not needed for this protection.

## Focused diagnostics

`[Diagnostics] DoTVerification=1` enables the new `xeno/diagnostics/dot-*.jsonl`
stream. Live counting works with this setting disabled too. The old
`HPVerification` setting has no effect in this clean build; there is no HP pilot
status row. Existing HP traces/history files are preserved as user data.

The existing HUD worker drains scalar observations and writes the diagnostic
stream outside native callbacks. Each launch gets a new bounded 4 MiB file.
Native addresses and source/target handles are not exported. Logging saturation
does not change the synchronous live accounting state. A periodic status records
counted, unvalidated, unresolved and rejected observations, dropped diagnostics,
raw damage, measured HP loss and pending work.

Use the bundled Python with `tools/summarize_dot_trace.py <trace>` to summarize
the new stream. `unvalidated` means an exact captured source/effect combination
outside the live allowlist; it is not silently counted. This diagnostic stream
does not create a battle report, history UI or CSV/JSON fight export feature.

## Local validation milestone

- Full control/overlay suite passes, including viewport/zoom migration, TrueType
  supersampling previews, elapsed time, native glyphs and both hook registries.
- Both target variants pass fake-guest-memory tests of the actual callbacks:
  exact source → copied queue → receiver → HP application, confirmed DoT credit,
  later ordinary-hit merging, unchanged CRIT/highest-hit, and a battle result
  occurring inside a killing tick.
- Initial model checks covered the three then-allowed pairs and their
  exclusions. Current checks cover the five supported route/effect combinations
  with generic party attribution, plus signed/zero-loss events, pointer mismatch,
  reset/capture invalidation, task retirement, repeat delivery, fight changes
  and diagnostic saturation.
- Actual diagnostic serializers pass the Python reader, which rejects forged
  counted combinations, missing exact links and inconsistent HP samples.
- Both production DLLs pass the query ABI/contract checks. The focused final
  DoT tests also pass after tightening retirement-before-delivery-end reporting.
- Both native manifests have 53 sites (34 release sites plus 19 DoT/lifecycle
  sites). Both original images and Recomp's supported patched image pass the
  function/instruction guards; both lifters report zero untranslated instructions
  and compile 13 changed shards.
- Installer regression tests cover older/incompatible loader rebuilds, DLL-only
  compatibility, rollback, uninstall recovery and preservation of unrelated data.

## In-game acceptance

The [named-Art review](named-dot-review.md) records the completed Bleed, Blaze,
Poison and Chill live samples and their limits. Installation receipts and
rollback paths are retained locally. Offline installation checks do not launch
either game or establish gameplay acceptance.

First repeat one previously tested DoT sequence and watch TOTAL/DPS between
ordinary attacks. CRIT and HIGHEST should remain unchanged during ticks alone.
They may change on the initial Art impact or auto-attacks.

Then test one Art at a time on an enemy that survives several ticks, noting the
Art and character. Lurgy, Freezinate and discharged Summon Flare are useful
regressions; Burninate and discharged Summon Earth/Ice still lack individual
live samples. Use whichever are unlocked; no grinding is required. Observe the
trace rather than assuming an Art's numeric path. The Arts/DoT choices are documented in the
[Riki](https://www.gamerguides.com/xenoblade-chronicles-definitive-edition/guide/characters/riki/overview)
and [Melia](https://www.gamerguides.com/xenoblade-chronicles-definitive-edition/guide/characters/melia/arts/)
references; their correspondence to native IDs must come from the trace.

After isolated cases, overlap one effect from Riki and Melia, reapply before
expiry, and finish the target while ticks remain. If convenient, also test source
KO/removal. Note the order of actions. This tests refresh/source-lifetime rules
without inferring an owner from the most recent attack. Leave the game running
for a few seconds after the last tick so the diagnostic worker can drain.

Repeat a known-path smoke test on both supported targets when changing capture
or attribution behavior. Review traces before extending effect/route coverage.
No universal source ownership or HP completeness claim is made.
