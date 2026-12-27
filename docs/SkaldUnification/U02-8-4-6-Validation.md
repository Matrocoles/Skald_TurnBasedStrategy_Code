# U02.8.4.6 Omenwood validation

Integrated published commit `9101a33145e932134e941b26f586cc530d55f77d` over verified parent `b797df6ed92b621a27e47a889354eeb36d61f143` on `codex/skald-u02846-omenwood-integrated`. The working tree retained its existing assets, configuration, Runebound documentation and stash. Runtime testing used the four opt-in pilot flags.

## Build and regression

| Check | Result |
| --- | --- |
| UE 5.5.4 UHT, SkaldEditor and Skald Win64 Development | UHT passed on integration. Both targets rebuilt after the Momentum correction. XGE ran standalone due to its license status. |
| Default Unreal | 97 passed, zero failed or skipped, on integration and after the Momentum correction. Final report `NetworkMatch-zga_3n35`. |
| Measured Battlefield Unreal | Four passed, zero failed or skipped on both runs. Final report `NetworkMatch-19vk2v6x`. |
| Champions Unreal | Four passed, zero failed or skipped on both runs. Final report `NetworkMatch-80ieevk5`. |
| Portable C++ | All 25 suites passed with MSVC C++17 and warnings as errors. |
| Python and catalog | 35 tests passed across discovery and the three catalog test modules. All three generator `--check` commands passed. |
| Blueprint commandlet | Checked 19 Blueprints in memory with zero errors and warnings using the absolute project path. |

## Artwork and packaging

Installed the local `SkaldOmenwood.png` from `Downloads/SkaldOmenwood.zip`. The PNG matched SHA-256 `a403011ea3aa5b3cfb5879eddf1e093ab920313c18580d3f0f37cc0a81df63ae`. All eleven cropped tiles matched the order in `ChampionCards.inl` and the Volume III profiles. Tested the actual HUD crop bounds from `CompactBattleHUD.cpp`. No neighboring tile bleed or cut-off symbols were visible. The mapping is Flowing Guard, Dancing Blades, Patient Aim, Counterthrust, Swift Cut, Reaping Arc, Veil of Stars, Spear Dance, Grasping Roots, Lifewind and Song of the Hunt.

`Source/Skald/Skald.Build.cs` now stages the PNG as optional UFS data, following the existing Runebound rule. The Win64 Development iterative cook, Pak and IoStore stage succeeded. Both the staging manifest and UnrealPak listing contained `Skald/Content/SkaldHUD/SkaldOmenwood.png`.

The host's opposing fighter sheet and guest's friendly fighter sheet showed the same Flowing Guard icon and readable labels in the 1600×900 and 2560×1080 illustrated runs (`NetworkMatch-ixnmkw91` and `NetworkMatch-zuhiftm1`). The first host capture showed a temporary checkerboard in the separate fighter portrait area. Both portraits rendered in the ultrawide run and the missing-artwork run. The other ten ability icons were visually checked as UV crops. The 1600×900 missing-atlas run (`NetworkMatch-1b0ufovz`) retained readable text on both peers and hid the absent icon. The PNG was restored and its SHA-256 rechecked.

## Support and rules

- Rendered Mend at 1600×900 with normal opening choices passed in `NetworkMatch-cpmuuyb_`. Both peers observed the two legal Mend orders, with the Omenwood recipient receiving Lifewind. The server rolled a 3 and a 6 for the orders. Both recipients were at full health, so each recovered zero HP.
- Rendered Inspire at 2560×1080 with reversed choices passed in `NetworkMatch-tym7gs6j`. Both peers observed the legal recipient counts and Song on the selected Omenwood recipient. The guest capture showed the enhancement control and its explanatory label. Both scenarios used 35 ms latency, 1% packet loss and 5 ms jitter and invoked the actual HUD handlers from the test driver.
- The portable and authority-world fixtures cover movement and expiry, declaration, damage, follow-ups and support effects. Volume III FAC-OME-001 and FAC-OME-002 govern Precision and Agility. In particular, a failed hit die may be rerolled only once, and Ent remains on the ordinary Disengage threshold. The fixture and live support results do not certify every combination of abilities and reactions.
- Both illustrated runs passed physical dice agreement, overworld return, battle report dismissal and public state synchronization. The protocol 7 host accepted matching participants and rejected both a version-override probe and the actual staged Runebound protocol 6 client with `OutdatedClient`.

## Corrections

- Mounted Momentum was rearmable after an eligible attack consumed it. Volume I §5.1.3 and amendment #99 limit the bonus to once per battle round. `Omenwood.h` now records expenditure separately from readiness. `FighterPawn.cpp` spends the bonus on a full melee declaration. The spent bit survives activation cleanup and expires on the existing round reset. `Tests/Omenwood.cpp` covers consumption, failed rearming and next-round availability.

## Natural campaign and persistence

The reversed emulated campaign (`NetworkMatch-i6jytlfv`) completed the capital revolt at site 11 and the populated neutral conquest from site 1 to site 3. The next march from site 3 to site 4 matched seven expected fighter IDs, including a survivor at 6 HP, and retained a separate fighter at the origin. The run used the pre-Momentum-correction Editor build.

The neutral-conquest snapshot passed standalone save, cold restoration and same-process fresh deployment (`FourArmies-_g9gjivy`). Checks covered artifact custody, warband and Fate restoration, cleared session state and fresh manual placement. The fixture had zero populated Legend records.

The chained withdrawal battle remained incomplete. The server accepted one fighter's withdrawal per side within capacity, with the attacker returning to site 3 and the defender assigned refuge site 6. The test driver later stopped at tactical round 39 with three surviving fighters at opposite edges, no pending roll, and no legal approach or attack according to its route selection. The last observed combat was in round 35. The run stopped after 3,126 seconds on the tactical watchdog, within its 4,800-second overall budget. No withdrawal result snapshot was generated, so withdrawal restoration and final campaign reconciliation were unverified. This requires reproducing the battlefield route failure and comparing the driver with production navigation before changing movement rules.

## Open parity and validation gates

- Charge, flight, full Frenzy split allocations, siege-phase transfer, direct and structural artillery paths, and simultaneous interrupt ordering remain outside this pilot. Keep Champions opt-in and Legendary Warrior elevation disabled.
- The live support probes use a seeded unlock. Natural feat acquisition, every Omenwood optional-response branch under latency, and per-ability AI decision quality still need dedicated live evidence. Authority-world and portable tests supply controlled roll inputs. Physical dice agreement and support D6 outcomes were observed during network play.
- Supplemental rendered Clash decline and timeout scenarios (`NetworkMatch-0gbmjw7m`, `NetworkMatch-vukqlu0x`) exhausted their execution budgets before battle return. In the decline run, the first fighter completed two attacks and handed off to the guest, whose invalid self-attack probe preserved actions, rolls and equipment. The intended prompt was not reached. The camera smoke setup only guarantees opening attack range for the first fighter. This reproduces the older guest fixture symptom in `U02-8-4-3-Validation.md` and cannot isolate a reaction defect. The natural run separately recorded a wrong-side reaction request being rejected and a legal reaction accepted.
- The Win64 iterative cook completed with Interchange pipeline mount warnings. The packaged inclusion check verifies the PNG in the PAK. The package reached the lobby and exited 0 in a DX12 offscreen smoke cycle before the Momentum correction (`NetworkMatch-ql7k3q31`, PID 14932) and again after staging the corrected executable (`NetworkMatch-5p9htigv`, PID 21364). The multiplayer fighter sheets were inspected in Development Editor offscreen runs.

Local diagnostics and screenshots are in `Saved/Diagnostics/U02846` and the referenced run directories.
