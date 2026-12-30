# MajorArena

Unreal Engine 5.4.4 C++ project. Open `MajorProject.uproject` and use
`/Game/Maps/MajorArenaLevel` for the arena.

## Restore a new checkout

The arena requires a separately supplied asset pack. Git tracks the level,
World Partition actors, gameplay Blueprints, source, settings and Starter Content.
Keep the arena source assets and the local ZIP private.

1. Install UE 5.4.4 and Visual Studio 2022 with the C++ game and desktop workloads,
   MSVC v143 14.38 and a Windows SDK. See `.vsconfig` for the component list.
2. With the editor closed, supply your own authorized copy of the arena assets.
   For a recovery checkout, run the following from the repository root in PowerShell,
   replacing the example path with the location of your private backup.

   ```powershell
   .\Tools\Restore-LocalAssets.ps1 -Archive 'D:\Backups\MajorArena-Assets.zip'
   ```

   The script checks SHA-256 hashes, restores missing assets and stops on a
   changed file. It also covers three Starter Content example lighting packages.
   The default archive location is `LocalBackups/MajorArena-Assets.zip`.
   Keep a separate copy when moving machines. Git alone cannot recreate this pack.
3. Generate Visual Studio project files from the project descriptor. Build
   `MajorProjectEditor` in Development Editor / Win64, then open the project.
4. In the arena, press P to check navigation across the floor. In Play, verify
   that the character starts inside the arena and the enemies approach and attack.

## Version control

Keep both `Content/__ExternalActors__` and `Content/__ExternalObjects__` with
their maps. Review actor deletions alongside the corresponding level changes.
Build output and editor caches are ignored. Review any new third-party content
before publishing. Edits under `Content/Arena` require a separate private backup.

See the [UE 5.4 repository audit](Docs/RepositoryAudit-2026-12-30.md) for asset
disposition, verified builds, local-only template content and remaining validation
limits. The accompanying inventory records all 225 files reviewed in that audit.
