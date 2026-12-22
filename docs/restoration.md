# Restoration notes

The recovered source is the original `HideAndSeek` game module. The asset archive contains 104 `.uasset` files and two `.umap` files, including pawn/controller/game-mode Blueprints, Enhanced Input actions and mapping context, and a world-partition test map. Selected package headers contain `++UE5+Release-5.7`; this indicates the engine release family, not an exact patch or verified compiler configuration.

The recovery did not include a `.uproject`, game/editor target files or project-level `Config/`. The binary assets are deliberately excluded from the public source portfolio because their dependencies, package contents and redistribution rights have not been fully verified.

## Local recovery approach (not yet tested)

1. Keep a separate backup of the original source and asset archives.
2. Restore the original `HideAndSeek` project descriptor, build targets and configuration if available. Otherwise create a fresh C++ project named `HideAndSeek` with a compatible UE 5.7 installation and Enhanced Input enabled.
3. In the recovery copy only, place the recovered module under `Source/HideAndSeek/` and the original assets under `Content/`. Preserve the module name and paths to avoid breaking serialized class references. Regenerate project files and compile.
4. Inspect the recovered pawn, controller and game-mode Blueprints; verify parent classes, assigned input actions, mapping context, game mode and component replication settings. Check map dependencies and missing assets before running.
5. Perform the runtime checks in [engineering-notes.md](engineering-notes.md). If map dependencies are missing, a minimal test level can be used instead of reconstructing the original world.

The recovered source includes conventional Epic Games copyright headers on generated module files. They are preserved. No Unreal Engine source distribution, binary assets or new open-source license is included in this portfolio. Publication and any future redistribution should be reviewed against the applicable rights and terms.
