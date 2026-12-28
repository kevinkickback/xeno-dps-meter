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


## Selective native B guard backport

The user confirmed the layered branch's improved guard works much better, with further gameplay testing still needed, and requested the same guard on the direct branch. This branch copies the native action-owner/visible Down/B predicate from layered commit ec76afa. It requires active input flags, a callback target, the B input slot, and a matching visible HUD command. Generic notification timers and proximity alone do not reserve B. Timing-circle lifecycle and view-setter hooks preserve the full action-button handoff. Both installer adapters include the new hooks and verified guest signatures.

Direct mapping is preserved: logical B corresponds only to request 7, while request 2 is D-pad Down and remains available during an ally B prompt. Other direct Arts remain available, pending B requests are canceled/rejected, and the face B glyph hides while reserved. Timing circles cancel every pending request and hide all shortcut prompts. Held buttons cannot cast when the prompt closes. The existing legacy hold layout also yields its B shortcut appropriately. Layered triggers, Talent/Monado selection, trigger party-command interception, focus glow, and layered diagnostics were not introduced.

Validation: both direct-branch regression programs passed with assertions explicitly enabled through `tools/check_controls.py --install <game-root>`. The native prompt fixtures cover hidden/empty/mismatched B prompts, other input slots, missing callback/owner, and teardown. Direct integration covers B passthrough, continued Art submissions including D-pad Down, hidden-prompt B capture, and full timing-circle handoff. Tests now reject NDEBUG; earlier optimized test reports in this historical document predate that correction.

An isolated native build uses game-root `work/build-direct-guard-candidate.py`, with evidence at `work/direct-guard-build.log`. Source lives in `work/xeno-combat-direct-arts` on feature/xc3-diamond-direct-arts. The installed layered executable/settings/integration are intentionally left in place. Further direct-mode gameplay testing remains necessary before considering this accepted.

Completed: the XC1DE adapter verified guest signatures/runtime and matched every hook uniquely across 11 shards. Fresh objects compiled and the isolated 126,348,800-byte executable linked successfully at `stage/xc1de_boot.direct-arts.exe`; its high-entropy-VA adjustment was applied. The build driver verified the installed executable hash was unchanged. Source ZIP integrity, installer/runner syntax, and whitespace checks passed. No installation or game launch was performed; the layered branch remains clean at ec76afa.


## Engage, center focus, and quest-result playtest fixes

User reports: controls appear after the first attack rather than Engage; requests LT+RT to focus Talent and temporarily use native center Up/Down/A; a quest completed by a kill can trap confirm buttons behind direct shortcuts.

Static diagnosis: OrdinaryArtPalette rejected nonzero palette+1CC, a secondary center selection. Native 2CF520 permits ordinary Arts in that state. 2D1D2C resets the center selection on the phase-2 to phase-1 transition, explaining a possible apparent first-attack unlock. No explicit damage/range check exists in our predicate. The center-selection restriction was removed while keeping phase, visibility, input lock, native follow-up, and native execution validation. Synthetic coverage exercises phase 2 with a selected center command and no damage requirement; live out-of-range acceptance remains to be tested.

LT+RT now queues a focus-only request 9, selects native visual slot 4, resets center sub-selection, closes the stock party bank via its existing setter, and updates the native cursor without writing a confirm. While the chord is held, both triggers are masked and all action buttons pass to stock input. Bypass persists while either trigger remains held to avoid RT commands leaking during staggered release. Focus is requested once per chord, not every frame, so Up/Down selection is not reset. A separate center-routing palette recognizes the native party bank so RT-first then LT still works. Ordinary shortcuts retain their original mappings. Center focus remains limited to the regular combat palette, with native Monado follow-up controls unchanged.

Quest result: native 293950 populates the quest result view consumed by 3775B0 (A/B dismissal). The opening/visible flags at view+19/+1B own input through closing; a constructed hidden view is insufficient. Observe the result view at 293950 and clear it at both 294020 and 2940A0 teardown variants. ReadHudState treats it as a modal menu even with event hiding off. SDK hooks immediately release even already-captured buttons, cancel pending shortcuts, and suppress overlay movement interception. Submission and hint gates also yield; held buttons cannot cast when the popup closes. This does not broaden the existing ally B guard.

Both assertion-enabled control suites passed, including new focus chord orders/release cases, party-bank recovery, pre-hit phase-2 availability, quest popup appearance over captured A, closing visibility, and return without delayed casts. Python adapter/signature syntax and whitespace checks passed. Gameplay acceptance is still required for actual Engage/approach, Talent/Monado/flee center choices, and killing the final quest target. Deployment evidence: game-root work/direct-playtest-fixes-install.log.

Installed successfully using the XC1DE adapter: native signatures and unique hook matches passed, rebuilt native objects linked, source/signature/adapter hashes and executable marker matched, and runtime remained unchanged. DirectArts=1, DiamondArts=1, TriggerArts=0, overlay X=194/Y=1114, and ArtNavigation=0 were verified/preserved. The previous build/settings/integration backup is recorded in work/direct-playtest-fixes-install.log. Source ZIP integrity also passed. No game instance was launched or terminated. Await the user’s next playtest before further changes.


## Modifier ownership and native glyph playtest correction

User reports LT+RT still opens the stock jet-bike menu, following the individual LT camera and RT party menus. They request native game button glyphs, closer to/slightly overlapping Art icon edges, using an attached mockup. Work stays on feature/xc3-diamond-direct-arts.

The previous chord required a freshly sampled executable palette. Native LT's unique 161F08 -> 2D1A70 path sets palette input-lock bit 2, so our ordinary/center predicates and 120ms snapshot gate could reject ownership before the second trigger arrived. Separate ownership from execution: DirectCapturePalette validates the live visible combat palette/view/vtable while recognizing camera locks and the party bank. Two-trigger capture no longer expires with a render snapshot; ordinary request expiry remains 120ms. Add entry hooks at both 2D1A70 (camera lock) and 2D19F0 (party bank). They publish routing on the first modifier frame, leave individual modifiers native, and force the native setter argument off while a recent two-trigger gesture/held center bypass owns input. A fresh focus request is retained through a camera lock, using 750ms navigation-only expiry to accommodate closing animation; execution still waits for an unlocked native palette and modal guards. This request only focuses center, never confirms an Art.

Native artwork inspection confirmed the face cells already existed in the prepared 768x384 HUD atlas, but D-pad prompts were hardcoded custom text and the loader only decoded row 0. Extend the block-linear BC7 decoder to all 32 cells, use native direction cells 24/27/26/25, and trim transparent tile padding while preserving premultiplied alpha/aspect. Existing face glyphs remain native and PS face glyphs use the recomp runtime's own prepared symbols. Recomp's nxrt.ini [prompts] style=xbox was not being read by the old Monado-oriented auto-style path; read it when controls.ini has no explicit prompt override, resolving the filename to the installation path. Preserve Monado Next's face atlas override behavior. In diamond mode move badge centers down from design Y=568 to 584 and size from 19 to 22 (1280x720 coordinates) to bring them against the Art icons. Palette spacing and ordinary Art assignments remain unchanged.

Validation: three assertion-enabled checks pass, including actual installed native glyph decode/trim/transparency/distinctness for Switch/Xbox/PS, native INI style selection, both modifier orders, camera lock and party bank, a 5-second-old render snapshot, 300ms focus close latency, first-frame setter ownership, and staggered release. Existing ally B, timing-circle, quest-modal, native Art validation and damage/cooldown checks also pass. Installer/runner syntax and whitespace checks pass. Native atlas contact sheets remain local game-root work/native-button-atlas.bmp and work/native-button-standard.bmp; no game artwork is committed or packaged. The mockup is reference only. Actual menu suppression and badge alignment still require user playtest. Deployment evidence: work/direct-modifier-glyph-install.log in the game root.

Installed successfully through the XC1DE adapter. New native setter hooks matched and compiled; native relink completed; installed source/signature/adapter hashes and executable marker matched; runtime unchanged. DirectArts=1, DiamondArts=1, TriggerArts=0 and overlay X=194/Y=1114, ArtNavigation=0 were verified/preserved. The source package passed integrity checks. No game was launched or terminated. The actual game now needs both trigger orders tested (LT then RT and RT then LT), center Up/Down/A, and glyph size/overlap compared to the mockup. Layered source remains separate and unchanged.
