# U02.8.4.4.1 Reactions and Arcane Warfare validation

Verified incoming `6886882e8f65a05794bed8d0a554903e3b504b2f` directly follows `3abc4d45c4fce25ef0f7f17c2291b7be48f45e27`. Champions protocol 5 remains opt-in alongside Four Armies, optimized meshes and Art of War. Live Legendary Warrior elevation remains disabled.

## Rules and corrections

Reviewed Volume I TT-10-3, the interrupt and feat timing rules, and Volume III KIN-05, KIN-06, IRN-06 and IRN-07. The source handles exactly one secondary Sweeping Cut die with separate cover, once-per-round Brace and Skwer entry strikes, and per-recipient Wild Magic damage from the final spell-critical count. The existing stream supplies authoritative numeric follow-up results. The HUD pulse represents display timing only.

Secondary and splash recipients now retain staged feats until the primary attack and its follow-ups have completed. Entry reactions complete their own interaction and release movement before another activation action. The tests use ordinary entry movement for the two spears and seeded final effects for the other checks. The initial fixture chose an overlapping destination for both spears. The corrected fixture moves into contact without overlap.

| Check | Observed result |
| --- | --- |
| Brace and Skwer | Normal movement entered contact. AI accepted both. Critical results applied the printed 4 and 5 wounds, respectively. Skwer killed the mover without earning Fury. |
| Sweeping Cut and Wild Magic | Controlled primary outcomes reached the actual follow-up path. Sweep hit a second enemy with the primary already dead. Two spell criticals killed a nearby secondary enemy and earned Fury. |
| Shared decision and Ward | Controlled pass retained the spear use. Ward reduced a Skwer critical by one and credited the reaction critical to the spear. The continuation was released. |
| Prior support and bonus checks | The same authority fixture reran all eight support profiles, two-recipient Inspire, Blood Fury at zero actions and Savage Pursuit. |

## Builds and automation

- UE 5.5.4 UHT and Win64 Development builds for SkaldEditor and Skald passed. The Editor was rebuilt and Champions reran after the fixture placement was corrected.
- Default `NetworkMatch-73dop38i` passed 97 tests. Measured Battlefield `NetworkMatch-porxla7c` and Champions `NetworkMatch-al4qcxcg` passed four each. Zero failures or skips in these runs.
- All 23 MSVC portable suites passed with warnings as errors. All 18 Python tests and three catalog checks passed.
- Blueprint commandlet checked 19 assets in memory with zero errors and zero warnings, without resaving packages.
- Protocol 5 host rejected a deliberately mismatched client with `OutdatedClient` in `Saved/Diagnostics/U028441/ProtocolGuest.log`. The probe changed the engine NetCL for the current binary. It did not use a compiled protocol 4 client.

## Coverage limits

The current entry path observes committed destination contact for Move, successful Disengage and Savage Pursuit. Intermediate path and flight landing interrupts, Charge impact sequencing, destination-trap precedence and the full tabletop chronology require further work. Numeric-only full combat, voluntary simultaneous order selection, a complete artifact and reaction interaction matrix and rendered live commands for every eligible profile are separate checks from these authority fixtures.

## Multiplayer, campaign and restoration

Normal 1600x900 (`NetworkMatch-fzceeibh`) and reversed 2560x1080 (`NetworkMatch-l__egy9v`) DX12 loopback reached combat and returned to campaign with 35 ms latency, 1% loss and 5 ms jitter. Both host and guest renders showed tactical geometry and readable fighter sheets. These smoke rosters did not expose the new reaction or support controls. The shared choice disconnect run `NetworkMatch-1m96jjor` rejected the wrong controller and returned the surviving host to the menu after abandonment. The dedicated decline and timeout camera probes `NetworkMatch-u6_zx7md` and `NetworkMatch-8p2vzcvp` did not reach a tactical attack within their budgets.

The emulated natural run `NetworkMatch-cubnw2ed` passed a capital revolt at site 40, conquest of populated neutral site 3, and occupation of site 4 following one withdrawal on each side. Ten fighters occupied the site. One wounded attacker returned to site 3 at 10/15 HP, and the defender reached refuge site 6. The public campaign, dice, casualty and custody checkpoints agreed. The checkpoint reached first nonempty hit rolls in rounds 7, 5 and 5. Both this and the prior milestone reached first contact at round 5 at the neutral destination site 3 under different campaign starts. This is observational evidence, rather than a controlled route or AI comparison.

The disposable postbattle and post-withdrawal cold relaunches matched artifact custody and both completed same-process fresh manual deployment (`FourArmies-0ztybw_8`, `FourArmies-6ta_0e6j`). During streaming the fresh-match runs printed transient missing-WorldMap errors before completing. The Editor link initially collided with a relaunch process. The retry linked successfully after the process exited.

The explicit authority-world timer fixture (`NetworkMatch-4aabm28b`) passed using the real 45-second deadline on the Skwer choice. It rejected an unrelated controller and a stale token, held the continuation until expiry, preserved the round use and rejected the expired token again. Its choice was staged directly. This evidence is separate from the camera probes and shared disconnect test.

The publication Editor build and Champions rerun (NetworkMatch-1i0g0m4c) passed all four tests. The runnable world fixture also confirmed that the next round clears Brace's spent flag and lethal Skwer releases the active fighter.
