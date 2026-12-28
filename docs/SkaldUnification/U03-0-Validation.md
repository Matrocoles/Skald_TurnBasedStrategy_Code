# U03.0 — The Living Battlefield validation

## Integration

- Base: `6c4949ce1fcfed1cc9cf06915112bc504c68c55d`
- Branch: `codex/skald-u030-living-battlefield-integrated`
- Input: `Skald-U03-0-LivingBattlefield.patch` from Downloads. `git apply --check` passed before applying. The patch changed 16 source, test and text files.
- Integration correction: `AFighterPawn::GetMoveRestriction` rejects moves while moving or resolving an attack. `CollectMeasuredStops`, preview and command execution use that restriction. This prevents highlights for actions already blocked by activation, available actions, engagement or motion.

The integrated patch adds weighted route search, swept elliptical clearance, an advisory compact HUD path, authoritative path interpolation and a flag-free Development game mode. The Art of War protocol version is 3. Simulated proxies still use the pre-existing location replication. Legendary Warrior elevation remains disabled.

## Builds and tests

- UE 5.5.4 `SkaldEditor Win64 Development` and `Skald Win64 Development` succeeded. Both ran UHT with warnings as errors.
- The installed `Build.bat` is empty. The successful build used the bundled .NET 8.0.300 and `UnrealBuildTool.dll` directly. The first Editor link reported LNK1104 because two prior U02.8.5.2 automation peers held the DLL. Only those identified test peers were stopped. The retry linked and wrote the target metadata. No Unreal Engine source was edited.
- 28 portable C++ suites passed under MSVC with C++17, optimization and warnings as errors, including LivingRoute and BattlefieldRegions. LivingRoute covers weighted detours, bounded cost, terminal contact, corner and tangency cases, movement timing and preset policy.
- 51 Python tests passed. The three catalog generators passed their check commands.
- Default Unreal: 98 passed, 0 failed, 0 skipped (`NetworkMatch-xaigwd_u`).
- Measured Battlefield Unreal: 4 passed, 0 failed, 0 skipped (`NetworkMatch-30osvej6`).

## Local runtime evidence

Diagnostics are under `Saved/Diagnostics/U030` and the referenced peer folders. Binaries, captures, generated output and saves are local.

Flag-free Selected Viewport PIE reached the real lobby game mode via the native editor API. Its startup log reported `EditorDefault=1 FourArmies=1 ArtOfWar=1 Champions=1`. The probe used NullRHI and did not exercise rendered input. To reproduce interactively, open `Skald.uproject` normally, open `/Game/Blueprints/Maps/Skald_Lobby`, and choose Selected Viewport or New Editor Window (PIE). Use Run Under One Process for multiplayer PIE. Restart with `-SkaldLegacy` to opt out.

The 1600×900 offscreen DX12 campaign (`NetworkMatch-y3_adi31`) passed lobby, identity, territory replication and deployment checkpoints. That is an intermediate result. Reversed 2560×1080 uses 35 ms latency, 1% packet loss and 5 ms jitter after the widescreen run. The runs retain the prior watchdog and use ordinary combat commands. The previous checkpoint's widescreen run had reached two returns and a chain order before timing out. Those logs are separate from U03.0.

Use the commands in the [Deadlock validation](U02-8-5-2-Validation.md) to repeat both continuity runs. For the read-only terrain survey, enter `Skald.ValidateBattlefield` in a measured tactical session. Confirm the movement ribbon separately using ordinary input: hover while in Move mode, orbit and zoom, then commit the displayed route. Repeat using mixed bases, a difficult tile, a friendly passage, an enemy contact, Pendant and Iron Hedge. Check repeated commands and compare final transforms against authoritative anchors on both peers. Static tests and AI-driver route logs do not prove those input paths.

### Supplemental local checks

- Patch SHA-256: `198db978913f20378793291d10f86287d5d024dc24f6046edc4d0d725dc662c9`.
- Strict optimized Champions: 4 passed, 0 failed, 0 skipped (`NetworkMatch-9871g3e3`).
- Affected Blueprints: 19 compiled in memory. Commandlet exit 0, 0 errors and 0 warnings.
- The native legacy PIE run reached the lobby and logged all four mode indicators as zero.
- `Skald.ValidateBattlefield` generated ten Forest Camp CSVs for all 44 profiles under `Battlefields/03937A434C050D4BCBB471A6744DC055`. The count of preferred stops per group was unchanged from U02.8.5.2 (1792–1911). (47,24) remained clear in preferred region 0. (46,25) remained clear in region 6 or 18. This is the static direct-map survey without live occupancy.
- The widescreen battle reached live tactical movement. A host sample of route-planner calls for a populated 15-fighter engagement took about 44–69 ms per decision while the cook was also active. These timings are for the full approach query and include terrain, occupancy and target checks. They do not measure hover latency, movement animation or GPU frame time. Whole-board approach queries are the first place to profile if activation or AI turns hitch.
