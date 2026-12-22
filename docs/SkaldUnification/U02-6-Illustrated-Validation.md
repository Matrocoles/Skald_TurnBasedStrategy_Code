# U02.6 | Illustrated Fate integration

## Installation and provenance

Validated baseline `30148e9dd2d5d7f8376b3e41d79895ce659bc1e7` on `codex/skald-u026-fates-integrated`. Found the supplied `FateAtlas.png` in Downloads. Its original and installed SHA-256 match `f9e85b1bfe8a682538e72fccb4df3640159428d0569f83fb97495f86bf4ae51c`. Installed at `Content/SkaldHUD/FateAtlas.png` (3,657,162 bytes; 1145 × 1374 RGB). No prior file existed at that destination. Source art is unaltered and excluded locally through Git's `info/exclude`; the original Downloads file is preserved. No binary or screenshot is published.

## Canonical image mapping

All 30 names match the canonical Volume II §4.1 dataset in ID order. Visually examined every tile and the diagnostic labelled contact sheet at `Saved/Diagnostics/U026-IllustratedFates-Mapping.jpg`. Five columns and six rows of 229 × 229 pixels, top-left origin, row-major traversal. The subject in each cell matches its printed card. The eight reference-only rules retain their existing label and effect limitations.

| Row | Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
|---|---|---|---|---|---|
| 1 | 01 Long Winter – snow | 02 White Mist – foggy castle | 03 Great Tempest – storm ship | 04 Great Harvest – crops | 05 Great Famine – drought |
| 2 | 06 Endless Rain – wet crossbow | 07 Seeds of Rebellion – red banner | 08 Age of Loyalty – clasped gauntlets | 09 People's Defiance – torches | 10 Royal Amnesty – sealed proclamation |
| 3 | 11 Mercenary Guilds – helmet and coin | 12 Uprising – burning town | 13 Age of Invention – gears | 14 Forced March – marching boots | 15 Call to Arms – horn |
| 4 | 16 Field Physicians – potion | 17 Warrior's Resolve – wounded warrior | 18 Age of Steel – ladders | 19 Blood Moon – red moon | 20 Ancestral Awakening – ancestors |
| 5 | 21 Curse of Kings – broken crown | 22 Age of Discovery – underground explorer | 23 Arcane Eclipse – eclipse | 24 Whispers of the Fallen – skull | 25 Fortune Favours the Bold – lucky coin |
| 6 | 26 Hidden Hoard – treasure | 27 King's Ransom – jeweled chalice | 28 Safe Passage – ship in calm waters | 29 Age of Prosperity – city | 30 Silent Age – empty throne |

`FateCatalogue.h::ArtworkUV` centralizes the measured cell geometry. Two source pixels of inset per edge remove dividers and produce a 225 × 225 inner crop without sampling adjacent cards. `Skald.Campaign.Fate.Orders` now checks all four pixel bounds for all 30 IDs (120 comparisons). Actual runtime captures prove the selected atlas regions display the expected illustration on both peers, including row 1, row 5 and the final row/column; the other cells were checked by the coordinate fixture and visual contact sheet rather than 30 individual live matches.

## Presentation changes

`USkaldMainHUDWidget::BuildOverviewLayout` checks the decoded texture dimensions before accepting it. Missing, failed or wrong-sized imports use the existing compact text presentation. `TickFate` now displays the square artwork at 220 rather than 190 logical pixels with a two-pixel muted gold mount and vertical spacing. The existing gold frame, typography, reference notice, earlier/later navigation and passive 4.5-second fade/slide reveal remain in use. No campaign or tactical rule changes.

The final 1600 × 900 session deliberately used reference-only FATE-25 with its long rule text. The whole rule, reference label, art and history buttons remained readable and within the viewport on both seats. The 2560 × 1080 session used FATE-05 and the following FATE-30, with matching correctly cropped illustrations and historical labels. Reviewed the reveal, chronicle, earlier and later screenshots for both participants and both resolutions (16 final illustrated captures). Temporary reinforcement announcements can appear behind the central card; the card remains independently legible. The reveal/history sequence was exercised through native widget handlers in both games; continuous animation smoothness and physical pointer behavior remain manual checks.

## Executed results

| Check | Result |
|---|---|
| Initial UE 5.5.4 Editor Development build and regression | Passed, `NetworkMatch-4wcmcgfu`, 89 passed/0 failed/0 skipped. |
| Initial illustrated host/client 1600 × 900 Harvest | Passed, `NetworkMatch-zpxw8szz`. |
| Initial illustrated host/client 2560 × 1080 Famine, reversed/emulated | Passed, `NetworkMatch-k881szpb`. |
| Final editor build and 30-cell bounds coverage | Passed, `NetworkMatch-le_zaaiv`, 89 passed/0 failed/0 skipped (61 clean, 28 with warnings). |
| Final 1600 × 900 Fortune Favours the Bold and Silent Age | Passed, `NetworkMatch-7f1lgj0a`, both peers, 28 opening batches, two campaign rounds, reveal/open/history/close and council workflow. |
| Final 2560 × 1080 Great Famine and Silent Age | Passed, `NetworkMatch-cfsfzv86`, reversed initiative, 35 ms lag, 1% packet loss, 5 ms jitter, both peers and campaign state. |
| Genuine missing PNG fallback, 1600 × 900 Harvest | Passed, `NetworkMatch-xoer0otq`. File temporarily held locally and restored in finally, with exact hash rechecked. Both peers completed reveal/history and two campaign rounds with compact text-only cards. |
| Win64 Development game target | Passed UHT and native build, `U026-IllustratedFates-GameBuild.log`, 22 actions. |
| Actual packaging stage | Passed UAT stage using current binaries and existing cooked content, `U026-IllustratedFates-Stage.log`, exit 0. |

## Packaging validation

Both current `SkaldEditor.target` and `Skald.target` include `$(ProjectDir)/Content/SkaldHUD/FateAtlas.png` as `UFS`. The existing conditional `RuntimeDependencies` declaration in `Skald.Build.cs` is effective. A separate UAT `BuildCookRun -skipbuild -skipcook -stage -pak -iostore` stage completed without overwriting the existing staged application. Its UFS manifest includes `Skald/Content/SkaldHUD/FateAtlas.png`. The generated `Skald-Windows.pak` lists that path with Oodle compression (3,634,577 compressed bytes). Actual UnrealPak extraction with `-Filter=*FateAtlas.png` returned the exact original SHA-256. This proves the asset is packaged byte-for-byte; this staging-only verification reused existing cooked data and does not certify a fresh cooked build or packaged in-game render.

## Local evidence

- `Saved/Diagnostics/U026-IllustratedFates-Mapping.jpg` – full mapping survey.
- `Saved/Diagnostics/NetworkMatch-7f1lgj0a/` – final standard host/client reveal and history.
- `Saved/Diagnostics/NetworkMatch-cfsfzv86/` – final ultrawide host/client reveal and history.
- `Saved/Diagnostics/NetworkMatch-xoer0otq/` – genuine missing-art fallback.
- `Saved/Diagnostics/U026-IllustratedFates-Stage/` and `U026-IllustratedFates-Extract/` – local package and extracted verified asset.
- [Text presentation evidence](Diagnostics/U026-Illustrated-PresentationEvidence.txt) and [automation results](Diagnostics/U026-Illustrated-AutomationTests.json).

The eight reference-only Fate effects, existing grid-to-tabletop discrepancies, manual physical mouse and subjective animation/audio quality, fresh cook/packaged runtime and separate-machine validation remain outstanding as described in [U02.6 validation](U02-6-Validation.md). The previously missing artwork is now installed, verified and staged.
