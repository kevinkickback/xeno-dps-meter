# Additional Art coverage and gem investigation

This records the intermediate Art-specific extension. Current coverage uses
[generic checked-party attribution](generic-dot-attribution.md) for all four
DoT effects and [Electric support](electric-gem-support.md) on route 1; the
character/route exclusions below describe the earlier investigation.

The clean `codex/live-meter-scaling-dot` branch additionally permits Riki/103
(Burninate/Blaze), Melia/104 (discharged Summon Ice/Chill), and Melia/105
(discharged Summon Earth/Poison). These are shared-path extensions, not claims
that each Art has been tested live. Summoning alone supplies no invented damage.

The producer, checked effective stored source, exact queue association, target
revision, HP decrease and once-per-task guards remain required. No native hooks
or loader contract changed. Only DPS/TOTAL accumulate ticks; ordinary-hit CRIT
and HIGHEST remain unchanged. Offline tests exercise each new pair through the
production callbacks with mapped guest memory, mixed Riki/Melia ownership and
the actual diagnostic serializers for both targets. Unsupported characters,
effects 106–109 and route 1 remain excluded.

## Gem findings

These were the initial findings before the user's Lightning Attack test.
The [Electric follow-up](electric-gem-support.md) now establishes effect 106 on
route 1 and adds generic checked-party attribution for that combination. The
other route-1 effects and gem DoT mappings below remain unconfirmed.

[The gem guide](https://gamefaqs.gamespot.com/switch/272738-xenoblade-chronicles-definitive-edition/faqs/65405)
and [Attack gem reference](https://www.gamerguides.com/xenoblade-chronicles-definitive-edition/guide/appendix/gems/attack)
identify Bleed Attack, Blaze Attack, Chill Attack and Poison Attack as auto-attack
status sources. The corresponding Plus gems increase existing DoT damage; this
meter uses the native final tick amount, so it does not need to calculate those
bonuses itself. Attack gem damage must not be inferred from the ordinary attack
or added a second time from gem descriptions.

Existing native inspection establishes two different tick producers. Effect IDs
102–105 dispatch to `4D2EF0` (route 2), while 106–109 dispatch to `4D2820`
(route 1). Both queue message 0x11, but route 1 performs additional modifier and
absorption calculations and contains a leave-one-HP branch. The distinct path is
a candidate for further gem investigation, not proof that those IDs are gems.
The checked signatures include both producer regions for both installations.

No reviewed named-Art trace identifies a gem application, and the inspected code
does not establish the link from each Attack gem's data row to a stored effect ID
or its source-handle semantics. Consequently this change does not enable route 1
or all characters for route 2, and does not promise gem coverage. A gem using an
already supported character/effect/route can pass the existing guards, but the
current trace schema cannot distinguish that origin from an Art.

Next research should follow gem application data through native registration to
the stored effect ID and source handle, then exercise that exact route offline.
A short auto-attack-only gem test would provide runtime confirmation if a gem is
available; unlocking late-game Arts is unnecessary for the three additions here.

## Validation of this intermediate extension

Implementation commit: `327f1eb`. Both native callback executables pass, including
the five Riki/Melia additions, 18 allowed/excluded route/effect/character cases,
the prior 21-tick replay, lifecycle, duplicate, kill, overkill and ordinary-hit
metric checks. Actual serialized traces from both targets pass the Python
validator, including malformed-record rejection. The extended trace fixture
drains all of its records and retires the excluded task. UI, scaling, glyph,
elapsed-time and native-hook checks passed; both production DLL builds/ABI
queries, installer upgrade/uninstall/rollback fixtures, Ruff and diff checks pass.

The three additions have offline callback coverage without individual live
acceptance claims. No native hook change was required. Public repeatable checks
are listed in [testing](testing.md); deployment receipts remain local.
