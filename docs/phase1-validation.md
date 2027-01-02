# Adaptive meter layout and elapsed timing

Branch: `codex/ui-scaling-positioning-elapsed` (based on `6195f88`).

The meter now uses the displayed game viewport and saved 60–160% zoom. One transform scales GDI text, bars, icons, corners and the panel. At 1080p/100% its width remains 499 pixels. Letterboxing uses the existing Art-prompt viewport convention. The overlay thread matches the game window's DPI coordinate context without changing process DPI policy.

Small-resolution text was investigated with same-size direct/supersampled renders. Font diagnostics confirmed that GDI selected Segoe UI TrueType in both cases; this was not a bitmap-font substitution. Direct rasterization at small device sizes produced coarse, inconsistent strokes. The paint path now renders at up to 4x and reduces once with GDI HALFTONE filtering, including the required brush-origin reset. At 720p/100% the factor is 3, at 1080p/100% it is 2, and at 2160p/100% it is 1. Panel dimensions, input coordinates and saved zoom are unaffected. The preview tool writes both `overlay-preview-N.bmp` and `overlay-smooth-N.bmp` for visual comparison and reports the selected font. High-resolution character markers also needed their previous 16-pixel raster cap increased; a rendering assertion checks that they remain visible at 4K.

Legacy positions migrate through the old position calculation on the first visible valid viewport. Fractional travel anchors are saved in versioned settings; legacy X/Y and unrelated preferences remain intact. Keyboard +/- and controller shoulders adjust size; arrows/D-pad adjust position. Mouse input always passes through, including while unlocked. Focus loss exits editing. Quick Arts prompts retain their own sizing.

Gameplay feedback confirmed that the game retains mouse camera/action input during overlay editing. Window mouse capture does not provide cooperative input ownership, and the current mod API has no host mouse-suppression interface. Mouse drag, corner resizing, wheel zoom, cursor changes and the resize grip were therefore removed. The layout test checks transparent, nonactivating hit behavior in both locked and unlocked states.

Live elapsed time now advances between hits. Native result/disengagement closes at its observed timestamp, while damage-only timeout closes at the last hit. Finalization is idempotent, and the display uses actual subsecond elapsed duration with an unavailable rate at zero duration. Pause-aware timing remains a later phase.

Run from the repository root using the installation's Python:

```powershell
python tools/check_controls.py --install <recomp-folder>
python tools/check_dll.py --install <recomp-folder>
```

`overlay-layout-check` covers 720p/1080p/1440p/2160p geometry, letterbox/pillarbox, zero/tiny viewports, fit caps, zoom limits, custom anchors, collapsed axes, legacy migration/reload, invalid settings, preservation of unrelated settings, subsecond/zero/finished timing and controller zoom. Existing control, glyph, encounter and hook tests remain in the suite. `dps-preview` retains rendering assertions and `overlay-preview` produces six offscreen renderings under `obj/control-checks/fixture/`. Both production DLL targets must pass the existing loader/query checks before deployment.

The user reported that the in-game visuals look good. Manual gameplay checks still required: move/resize/lock with keyboard and controller; change resolution/window mode; move between monitors at 100/150/200% Windows scaling; observe live DPS during a no-hit gap and a completed battle. Offscreen geometry/rendering and ABI checks cannot establish those host interactions. No new native hooks or executable relink are needed for the UI changes.

GDI reference: [CreateFont font mapping](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-createfontw), [HALFTONE reduction and brush-origin requirements](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-setstretchbltmode).

Local results: the control/glyph/hook suite, offscreen renderer assertions, installer ownership/rollback fixtures, and both production DLL target queries passed. At 720p the supersampled renderer averaged about 3.35 ms per paint across 30 offscreen frames on this machine; this is a local microbenchmark, not an in-game frame-time measurement. The overlay repaints independently at approximately 10–31 Hz. Python Ruff was unavailable in the bundled interpreter; modified Python files were exercised by the build/test scripts and checked for syntax separately.

The local update also exposed an existing upgrade-allowlist omission for previously owned `third_party/monado/NOTICE.md` and `prompts.py`. Both files matched the repository and ownership hashes. The installer now recognizes those two exact legacy paths, retains hash verification, and has a migration fixture proving their cleanup and preservation of unrelated files.

The compatible DLL-only update was verified to preserve the game executable and existing preferences. Installation receipts and rollback locations remain local. No game was launched during these automated checks.
