# UE 5.4 repository audit

Audited `recovery/ue54` against `d6e394e089ba58d248569b522f30bfe600589cdb`.
The initial working tree contained 225 pending files: three modified and 222
untracked. The [inventory](RepositoryAudit-2026-12-30.tsv) records every initial
pending file, its disposition, size and SHA-256. No assets were deleted or reverted.

## Disposition

| Files | Decision |
| --- | --- |
| Controller, input configuration, Archer skeleton (3) | Preserve and commit existing work. |
| Archer `Dodge_B/L/R` sequences and matching montages (6) | Commit as authoring assets; the active player uses the existing in-place variants. |
| Mannequin_UE4 (21), Mannequins (124), LevelPrototyping (13), ThirdPerson (10), ThirdPerson external actors (41) and external objects (6) | Retain all 215 files locally; exclude these exact paths in this checkout's `.git/info/exclude`. They are not included in clones. |
| `UpgradeLog.htm` (1) | Generated Visual Studio migration report; preserve locally and ignore in `.gitignore`. |

The excluded template assets total 422,941,348 bytes. They are real content, not
generated caches. Their map, 41 external actors and six external objects remain
together. They may be useful for future retargeting or template work, but are not
dependencies of the committed arena or the six retained Archer authoring assets.
No broad template-directory ignore was added: future files remain visible to Git.
To inspect excluded files, use `git status --short --ignored --untracked-files=all`;
remove the marked audit block from `.git/info/exclude` to make them untracked again.
Do not treat a clean normal Git status as a backup of this local-only material.

## Preservation and changes

- The pre-existing controller edit tests movement input against camera yaw, with
  a 0.65 threshold and fallback to last input. It replaces the prior velocity/facing
  test. Existing input mappings remain; ten template aliases were added by the
  original edit. These changes were preserved as supplied.
- Elemental arrows, homing volleys, HUD, active directional dodge montages and
  movement implementation were not rewritten. Hash comparisons confirmed no
  validation-induced changes to any original gameplay source or content.
- The modified Archer skeleton loaded successfully. Its binary semantic changes
  were not exhaustively reconstructed; the user's version was retained verbatim.
- Added `WITH_EDITOR` around `BlueprintElementalSetup.cpp`. The standalone game
  target previously failed at `Editor.h`; both targets now build. The editor-only
  Blueprint installer and existing gameplay assets retain their behavior.

## Validation

Using installed UE 5.4.4, MSVC 14.38 and Windows SDK 10.0.26100.0:

- `MajorProjectEditor Win64 Development` and `MajorProject Win64 Development`
  builds passed after the editor-only compilation fix.
- Unreal's synchronous Asset Registry scan covered 1,449 local `/Game` packages.
  Hard/soft package, searchable-name and management dependency closure from all
  tracked packages found no untracked dependencies. A separate closure from the
  six selected Archer assets also found no excluded template dependencies.
- Serialized ASCII/UTF-16 `/Game` paths in tracked files were cross-checked against
  untracked package names; no additional references were found. Dynamically
  constructed paths cannot be ruled out by this check.
- Loaded 210 assets, including pending non-external assets and project Blueprints;
  compiled 45 Blueprints in memory with no reported errors. Separately loaded all
  47 pending external actor/object packages successfully.
- Loaded `/Game/Maps/MajorArenaLevel` and `/Game/ThirdPerson/Maps/ThirdPersonMap`
  successfully. These checks used headless commandlets and did not save content.
- All 357 entries in `Tools/LocalAssets.sha256` matched local files. The private
  restore archive is present locally but must be supplied separately on another
  machine. Git alone does not recreate the arena pack.
- `git diff --check` passed. The prescribed complexity tool skips C++; the diff
  tool misclassifies real C++ statements as formatting noise. The user explicitly
  approved manual C++/diff review and Unreal validation as substitutes.

Local validation scripts, registry exports, snapshots and logs are under
`Saved/RepositoryAudit/` and are intentionally not versioned.

## Remaining dependencies and limits

- Animations use the UE 5.4 Animation Compression Library (`ACLPlugin`), enabled
  by default in the installed engine. Keep the matching engine plugin available.
- Two unresolved soft references in the excluded template pose assets point to
  `/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny` and `SKM_Quinn`.
- The separately restored private pack contains a hard reference from
  `/Game/Arena/Meshes/SkeletalMeshes/SK_PhysicsRope` to missing
  `/Game/FantasyDungeon/Materials/M_Wood01RGBMask`, and a soft reference from
  `PA_FabricFlag02` to missing `/Game/FantasyDungeon/Meshes/SM_FabricFlagStatic02`.
  Neither is reachable from the configured arena map/game mode in the registry
  closure. These assets were not repaired or removed; obtain their dependencies
  from the authorized source pack if they are used later.
- No fresh-machine restore, full cook/package or interactive gameplay regression
  was performed. Map loading does not exercise every World Partition runtime cell.
  In PIE, verify elemental effects/cooldowns and HUD, all four dodges, sprint start
  and release, strafing/backward input, and camera turns. In particular, verify
  the last-input fallback and that both legacy axis naming sets are not consumed
  simultaneously by the same movement behavior.
