# Direct diamond Arts prototype

Branch: `feature/xc3-diamond-direct-arts`, based on `23aba3b` from `feature/bumper-art-shortcuts`.

Completion criteria for this prototype: eight immediate regular-Art shortcuts; persistent mapped prompts on both diamonds; native selection/confirm processing; no repeated casts from held buttons; menu, modifier and palette-transition guards; passing existing and new synthetic tests. Gameplay acceptance remains a separate check.

## What the XC3 installation reveals

Inspected the local `xc3-ns2-recomp-2` player package, its extracted `exefs/main`, generated `build/lift/main` shards, and `xc3_boot.names`. Main's build ID is `d93b70bcb9347c11c815f29b6f18bda0c4acbef1000000000000000000000000000`. Its name table lacks useful named battle/Arts functions, so these are string-reference observations rather than recovered source-level classes.

- Main+`0x8a6940` references `mc_ClassAll/mc_ArtsAll`. Related code references `mc_MasterAnm%02d/mc_Master` and `mc_TalentMainAnm/mc_TalentMain`, establishing separate class, master and Talent display groups.
- Main+`0x8a5784` and `0x8a5894` reference `%s/mc_ArtsUnderOn/mc_ButtonOn`. Main+`0x8a5998` and `0x8a5a90` reference off/on icon paths; neighboring code also references an active-Art path. Button and availability visuals are distinct parts of the UI hierarchy.
- Other button display references occur around main+`0x7fb334` and `0x7fe280`. Their presence alone does not prove these are battle-input dispatchers.
- This local package's `romfs` contains only `dummy.bin`. The authored HUD layout assets are unavailable here, so exact XC3 coordinates, spacing, transforms and animations were not recovered or visually verified.

The useful adaptation is a persistent spatial relationship between an Art and its button prompt, while retaining distinct native cooldown, chance and cursor visuals. This branch uses XC1's own relocated clips and existing confirmation hook. It does not transplant XC3 code or assets, or claim to have identified XC3's execution functions.

## Implementation

`DirectArts=1` selects the immediate input path and defaults the diamond layout on, unless explicitly overridden. The left diamond uses Left/Up/Down/Right; the right uses the corresponding four face-button positions. The native visual-to-slot table remains authoritative, so hotkeys follow equipment changes rather than hard-coded Art IDs.

The existing hook selects the visual slot, refreshes the native cursor and sets the palette's confirm flag. Native palette processing still decides whether the selected Art can execute. No cooldown, damage, target, AI or animation rules are modified by this change.

The controller path rejects ambiguous button chords, prevents held-button repeats, and cancels pending input when the palette changes or native trigger/stick modifiers take priority. Captured buttons remain suppressed until release. Buttons held across entry or modifier release cannot become delayed casts. Request expiry uses the press timestamp rather than the latest controller poll, so polling cannot keep an old request alive indefinitely.

The legacy D-pad hold mode remains available. Direct mode shows both sets of prompts continuously while the regular palette accepts shortcuts. D-pad prompt labels use the same inverse controller mapping as face labels, with a text fallback. There are no new Art-state graphics; the relocated native layers continue displaying those states.

## Gameplay acceptance still needed

- All seven permanent characters: eight equipped Arts, partial/empty palettes, equipment changes, cooldown rejection, invalid targets, queues, incapacitation, and character changes.
- Engage/Disengage, Talent Arts and Shulk's Monado bank: verify the documented modifier fallback and release behavior. A dedicated Talent shortcut and secondary Monado layer are future work.
- Burst Affinity and Soul Challenge: verify native prompts receive priority. The prototype inherits the existing palette guards; independent prompt-state detection has not been added.
- Menus, pause, focus loss, loading, cutscenes and controller reconnects: verify no held input casts on return.
- Chain Attacks, visions, warning an ally and Future Connected: verify native controls remain usable. Direct shortcuts continue to exclude the Chain Attack sequence and special palette banks.
- Switch, Xbox, PlayStation and remapped controls; 16:9, ultrawide, resizing and aspect preservation: check prompt alignment, visibility and legibility.

## Verification and handoff

- Expanded `tests/dps-check.cpp` compiled and passed: all eight direct mappings, legacy hold shortcuts, repeated samples, held buttons, modifier and palette transitions, ambiguous chords, mapped directional labels, stale request expiry, focus-loss cancellation, empty/system slots, existing diamond transforms, visibility, damage statistics and companion cooldown snapshots.
- `tests/xc1de-payload-check.cpp` compiled and passed for finalized direct/linked damage and native critical flags.
- Guest signatures and runtime compatibility passed. The XC1 adapter matched all hook replacements exactly once across nine lifted shards. Fresh hook objects were compiled and a separate 126,391,296-byte candidate linked successfully at `stage/xc1de_boot.direct-arts.exe` in this worktree. The normal setup's high-entropy-VA adjustment was applied.
- The installed `xc1de_boot.exe` hash was checked before and after linking and remained unchanged. The game was not launched, and live settings and rebuild integration were not updated.
- The source package built successfully and passed the ZIP integrity check; it includes these notes. `git diff --check` passed.

The local candidate build driver is `work/build-direct-arts-candidate.py` relative to the game installation, outside the source repository. Generated guest code and binaries remain local ignored build outputs. For an installed test build, use this branch's normal installer with the game closed, then configure `DirectArts=1` and `DiamondArts=1` as described in the README. A staged executable alone does not update the setup integration for future rebuilds.

Next milestone: perform the gameplay acceptance checks above before enabling this by default or extending shortcuts to Talent/Monado and special battle states. Synthetic tests and a successful link cannot establish those checks.
