# Native hook integration

Migration branch: `feature/native-hook-integration`. The pre-migration source is preserved at `rollback/pre-native-hook-migration-ca94fa7` and `feature/xc3-diamond-direct-arts` (`ca94fa7`).

## Runtime arrangement

The mod now declares its game boundaries in `src/xeno_hook_sites.def`. The shared build helper merges the selected target's 34 sites with the upstream site's list and asks the bundled nxrecomp lifter to generate the callouts. It never inserts mod statements into generated game C++. The existing build ID, native Art schema, instruction signatures and individual hook words are verified before lifting.

`src/xeno_hooks.h` registers named callbacks through `nxrt::hook_add_inline` and `nxrt::hook_add_entry`. It compiles the pinned, unmodified upstream registry implementation under `src/third_party/nxrt`. Its private dispatch definitions are renamed by preprocessor aliases; the upstream files themselves remain unchanged.

The supplied DLLs do not export hook registration. The linked adapter therefore owns the mod's registry, while the stock runtime keeps its own registry. The standard `nx_site_inline`, `nx_site_midhook` and `nx_hook_entry` callouts in the executable call the stock DLL first, then the linked registry. A handled stock entry/mid hook prevents the mod chain from running. The DLL functions are resolved explicitly from that DLL with `GetProcAddress`, avoiding recursion into the executable wrappers. Missing exports stop startup with a clear error.

This uses the existing lifter callout ABI and upstream registry implementation. It does not expose the DLL's private registration functions or create a general external plugin loader. A future upstream public registration bridge could replace the linked adapter without changing the declared sites.

The installer generates a runtime import library from the installed DLL's PE export table, excluding only the three dispatch functions implemented by the adapter. DATA exports retain their DATA attributes. This prevents duplicate symbols and ensures that lifted calls enter the adapter; other runtime imports continue using the original DLL. No DLL bytes or original import libraries are modified.

## Build and installation

Both installers include the bridge, site manifest, per-site instruction words, build helper and upstream source/licence notice. The normal bundled Python, nxrecomp and Zig tools are sufficient. No separate Visual Studio setup or runtime rebuild is required.

The helper generates an isolated lift under its build cache. Cache identity includes the main NSO, target profile, merged sites and lifter/profile Python sources. Generated C++/header hashes are recorded and checked before reuse. Native callouts must occur exactly once, and legacy `MonadoDps` substitutions in generated output are rejected. Header changes force all affected module objects to recompile; otherwise byte-identical generated sources reuse stock objects. Existing stock lift/object files remain available for uninstall.

- Monado Next's source installer uses payload revision 7, upgrades the existing profile package, retains selections and the previous executable, and installs only after a successful link. The normal launcher still enables Quick Arts through its single F1 toggle. A normal upstream game rebuild can replace this linked integration; reinstall the mod afterward.
- Recomp's installer updates its setup/link adapter, copies all native-hook support files, generates the bridge import library during setup and includes all support files in the rebuild fingerprint. It recognizes the previous direct-controls integration, saves that setup script and rejects unrelated local setup edits. Normal setup rebuilds retain the adapter until the app payload is replaced.
- The host boot stub starts the mod as before. That small host integration is separate from generated game code; no mod callback statements are injected into the lifted functions.
- Both supplied runtime DLLs remain unchanged. Uninstall uses stock objects/import libraries and removes the installed mod support files after restoring a stock executable.

The recomp meter still observes finalized damage immediately before the native dispatch call (`main+0x4FE47C` / `0x4FC8C4`). Monado retains its existing damage boundaries (`0x4FE470` / `0x4FC8A4`) after the stock runtime's inline handlers. This preserves built-in cheat ordering and native damage bookkeeping.

## Verification

`tools/check_controls.py --install <recomp-folder>` runs assertion-enabled input, contextual prompt, layout, damage and actual glyph checks, plus bridge tests for both target modes and build-contract checks. Test-only DLL fixtures exercise real DLL binding, forwarding, and handled-return behavior without loading the game. The build checks reject duplicate or missing callouts, legacy substitutions and conflicting native instructions, and verify runtime DATA imports.

The final executables should not import the three `nx_site_*`/`nx_hook_entry` dispatch functions through their DLL import tables: those references resolve inside the executable. The bridge binds the stock DLL dispatchers explicitly at startup. Its startup status includes `hook-system: native-sites; stock-first`.

Gameplay acceptance remains necessary: both trigger orders, Talent/Monado center navigation, all eight direct Arts, engage from outside attack range, timing circles, visible ally B interactions, quest-result prompts, F1 Quick Arts off/on in Monado, and meter values with built-in cheats enabled. Automated fixture tests do not establish full gameplay compatibility.
