# Named-Art Recomp and Monado review

This is historical named-Art validation. Its earlier character exclusions were
subsequently replaced by [generic attribution](generic-dot-attribution.md).

The user tested the normal Recomp launcher on the Lv38 Eryth Sea save, then
Monado Next's Modded profile. Frozen traces and summaries are under
`obj/named-art-review`. No installed files were modified during Monado's run.

Recomp: `dot-134433221979319621-39788.jsonl`, SHA-256
`1effcbe86486a35bcca4f4bb99a2fb1fb1575f9485f05a62922918d09684ec48`.
All 36 applications have exact, consistent source/effect metadata, one complete
enqueue/delivery/receiver/application/delivery-end/retirement sequence per task,
and measured HP loss equal to the emitted amount. No rejected/unresolved
applications, diagnostic loss, storage errors or pending tasks remain. Two
`clear` events have the expected capture-boundary marker; they are not failures.

| Source / identified effect | Applications | HP loss | Old build result |
|---|---:|---:|---|
| Dunban Gale Slash / Bleed, ID 102 | 5 | 3,084 | Counted |
| Riki Lurgy / Poison, ID 105 | 11 | 4,686 | Unvalidated, deliberately excluded |
| Riki Freezinate / Chill, ID 104 | 10 | 5,020 | Unvalidated, deliberately excluded |
| Melia AI Blaze, ID 103; exact Art not reported | 10 | 3,688 | Counted |

The missing Riki totals were a coverage restriction, not a failed source lookup.
Enable route-2 effects 104 and 105 for character row 6, adding 9,706 damage across
these observed ticks. Regression tests cover all observed Poison/Chill series
(11×426, 4×625, 4×419, 2×422) and actual callback-based credit to Riki while
preserving ordinary hit/critical/highest-hit counters. Other source combinations
are still excluded. Both target tests and staged production DLL queries pass.

Chill's magnitude changes from 625 to 419 to 422 without duplicate tasks or stale
625 observations after the 419 series begins. The gaps between series do not
prove whether a refresh landed before expiry. The trace contains no Art-impact
or effect-instance start/end records. Overlapping Melia Blaze and Riki Chill at
identical timestamps remain distinct source/task associations. No recorded DoT
application reduces HP to zero in this run; dying while affected is not proof
of a DoT killing blow.

Monado: `dot-134433225206296437-38772.jsonl`, SHA-256
`399d5ea417b34cca8e012df34946545475c35ad303fee41b85d6e45a74c8c87c`.
All 35 applications are counted with exact attribution and matching HP loss:
30 Dunban Bleed ticks (12,139 damage), five Melia Blaze ticks (3,485 damage).
There are no rejected/unresolved applications, dropped records or pending tasks.
Five 697-damage Blaze ticks explain the reported UI TOTAL change from 1,742 to
5,227 exactly. The last Blaze leaves 525 HP; the following Bleed leaves 100 HP.
No killing DoT tick is present, and this stream does not identify the subsequent
ordinary finishing hit. Summon-only attempts do not establish a new DoT source.

The user confirmed both games closed before authorizing installation. The change
keeps the same 53-site contracts and needs only a compatible DLL update. Prioritize
one short Riki Lurgy/Freezinate retest after updating; unavailable Burninate and
Melia Earth/Ice need no further testing on this save.

## Monado retest after the Riki update

`dot-134433235302529932-39288.jsonl`, 136,879 bytes, SHA-256
`f0609f6e6bff6611688651ae30046227186b41f85d23fa88f59504f8b6cf4e25`.
Frozen evidence and scalar summaries are under `obj/named-art-retest`.
All 35 applications are counted with exact, consistent source/effect metadata
and one complete task sequence each. No applications are excluded, duplicated,
unresolved or rejected. No records were dropped and no tasks/applications remain
pending. The two startup clear markers are expected.

Riki Chill: four ticks of 422 and four of 419, total 3,364. Riki Poison: fifteen
ticks of 435, total 6,525. Melia's separate AI Blaze: twelve ticks, total 13,822.
Every reported amount equals its measured HP loss. Total logged DoT credit is
23,711, of which 9,889 belongs to Riki.

The observed earlier sequence is exactly `704 + 4×422 = 2,392`. The initial mixed
sequence is `698 + 4×419 + 435 initial Lurgy damage + 2×435 Poison = 3,679`.
The ordinary initial impacts and CRIT/HIGHEST observations come from the user's
notes; this focused trace records periodic applications rather than those fields.
Callback regression tests independently check that DoT does not edit hit/critical
counts or highest hit.

No recorded DoT application reaches zero HP. This confirms the newly enabled
Riki combinations on Monado without adding a killing-tick case. No code or
installation changes are needed from this retest.
