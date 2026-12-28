# Native hook integration

The loadable implementation is on `feature/loadable-mod-dll`. The previous linked-hook build is preserved at `rollback/pre-loadable-dll-dae1aef` (`dae1aef`); the earlier direct-control build remains at `ca94fa7`.

## Runtime arrangement

The mod declares game boundaries in `src/xeno_hook_sites.def`. The shared build helper merges the selected target's 34 sites with the upstream list and asks nxrecomp to generate its standard callouts. It never inserts mod statements into generated game C++. Build IDs, native schemas, instruction signatures and individual hook words are checked before lifting. Generated output is cached with lifter/input/output hashes; unchanged game objects are reused.

The game executable contains `src/xeno_loader.cpp`. Its standard inline/entry/mid callouts invoke the original runtime DLL first. Handled stock entry/mid hooks stop the chain. Otherwise the loader forwards to the mod's versioned C API. The supplied runtime DLLs remain unchanged. A filtered import library preserves runtime DATA imports while binding the three callouts inside the executable.

The mod DLL contains the implementation, callbacks and the pinned upstream registry under `src/third_party/nxrt`. `src/xeno_hooks.h` registers named callbacks with `hook_add_inline/entry`. This uses the existing callout ABI and registry implementation; it does not expose the runtime DLL's private C++ registry or add a general loader for arbitrary third-party plugins.

The host/API handshake validates target, context layout and the exact hook contract. Hook IDs depend on instruction locations and kinds, not callback implementation names. The loader verifies the installer-written SHA-256 checksum before loading the DLL, holds the file stable during loading, validates API table/function mappings, and retains the module for process lifetime. This catches accidental corruption and incompatibility; it is not a sandbox or proof of publisher identity. See [DLL updates, migration and trust](dll-mod.md).

Both installers include the loader, payload, interface, site manifest, instruction words, build helper and upstream source/licence notice. The normal bundled Python, nxrecomp and Zig tools are sufficient. First installation needs a loader relink. Compatible payload changes rebuild only the DLL; changes to hook locations, the loader or its interface require another relink. The host boot stub starts the loader through normal host integration.

Recomp observes finalized damage immediately before native dispatch (`main+0x4FE47C` / `0x4FC8C4`). Monado retains `0x4FE470` / `0x4FC8A4`, after the stock inline handlers, preserving built-in cheat ordering.

## Verification

`tools/check_controls.py --install <recomp-folder>` runs assertion-enabled input, contextual prompt, layout, damage and actual glyph checks, plus bridge tests for both target modes and build-contract checks. Test-only DLL fixtures exercise real DLL binding, forwarding, and handled-return behavior without loading the game. The build checks reject duplicate or missing callouts, legacy substitutions and conflicting native instructions, and verify runtime DATA imports.

The final executables should not import the three `nx_site_*`/`nx_hook_entry` dispatch functions through their DLL import tables: those references resolve inside the executable. The bridge binds the stock DLL dispatchers explicitly at startup. Loader state is recorded in `xeno-loader-status.tsv`; the active payload also records `hook-system: native-sites; stock-first`.

Gameplay acceptance remains necessary: both trigger orders, Talent/Monado center navigation, all eight direct Arts, engage from outside attack range, timing circles, visible ally B interactions, quest-result prompts, F1 Quick Arts off/on in Monado, and meter values with built-in cheats enabled. Automated fixture tests do not establish full gameplay compatibility.
