# U02.8.4.4 Blood, Steel and Sorcery validation

Verified source `3e92bb470b0e03e1ca4cfddb8d8e1cdb2addc108` directly follows integrated Clash `642cbd57db1f7efa833e745b5d4e5e02879ac517`. Champions protocol is 4. Both peers need Four Armies, Optimized, Art of War and Champions for the pilot. Legendary Warrior elevation remains disabled.

## Rules and implementation

Reviewed Volume I TT-4-1 and TT-4-1-1, and Volume III KIN-10, KIN-11, FAC-IRN-001, IRN-08, IRN-10 and IRN-11. Mend is a normal action using one D6, capped at maximum HP. Inspire can select up to two distinct allies and tracks receipt separately from consumption. Sanctuary, Blood Covenant, Courage and Rhythm depend on the source's own unlock. Blood Fury spends an earned bonus attack during the same activation. Savage Pursuit has a separate earned move and expires at activation end.

The new order picker now blocks forwarded board clicks while open. Escape dismisses it before opening the game menu. The Champions framework fixture exercises all eight support profiles using the real fighter, battle manager and order path. It submits invalid recipient and stale stamp requests, checks the cost of a valid order, verifies a two-recipient Inspire and checks Blood Covenant payment and independent recipient caps.

## Baseline

- UE 5.5.4 ran Unreal Header Tool and built both Win64 Development targets.
- Default automation passed 97 tests. Measured Battlefield and Champions each passed four. Logs are in `NetworkMatch-3g6wa0mq`, `NetworkMatch-ot29llcx` and `NetworkMatch-ffbrfh4k`.
- All 22 portable executables, 18 Python tests and three catalog verification commands passed.
- The Blueprint commandlet checked 19 assets in memory with zero errors and three commandlet warnings. It saved no packages. The log is `Saved/Diagnostics/U02844/Blueprints.log`.

## Boundaries

Mend uses numeric D6 and a result notice. Physical support animation, Wardstone, Lifewind and the remaining Runebound and Omenwood unique enhancements are future work. Personal kill triggers currently cover full attacks. Charge, splash, siege tags and multi-target Frenzy still require their respective systems. A controlled same-map route comparison and separate production tactical AI trace are independent of the natural campaign replay.

## Rendered multiplayer

The 1600x900 Kingsworn/Ironfist run `NetworkMatch-dcq5mkk1` and the 2560x1080 reversed Runebound/Omenwood retry `NetworkMatch-hkxjg3rs` passed at 35 ms latency, 1% loss and 5 ms jitter. Both seats' friendly and opposing fighter sheets were inspected. They showed visible tactical geometry, readable values and differentiated locked and preview-only text. Ultrawide loopback exceeded the shared GPU memory budget in a few frames. The first reversed attempt `NetworkMatch-gc4ogfqh` stalled before army placement completed. The retry completed, so the intermittent opening stall remains unresolved. Neither rendered fixture fields a support fighter. The Mend, Inspire, Blood Fury and Savage Pursuit controls need a separate rendered exercise.

The renders and original logs remain under `Saved/Diagnostics`. The baseline Blueprint warnings came from Zen storage startup.

## Campaign replay and cold restoration

Reversed replay `NetworkMatch-ubwzz314` passed after 3,356 seconds with 35 ms latency, 1% loss and 5 ms jitter. It resolved the natural capital revolt at site 18, conquered populated neutral site 3, and captured site 1 after both sides withdrew a fighter. The final report reconciled seven occupying fighters, two permanent attacker casualties, and a wounded attacker returned to site 3 at 16/17 HP. The defending fighter reached refuge site 2. The peers matched the required dice, ownership, fighter identity, faction restoration and artifact checkpoints.

Cold restore and same-process fresh deployment passed from both disposable snapshots (`FourArmies-kfvtwcgf` and `FourArmies-adb6lw1h`). The first withdrawal cold process had a Windows sharing violation loading the Editor DLL during the final link. A copy of the disposable snapshot in a fresh test slot passed after linking completed. The retry restored nine fighters, ten warband reports and artifact custody, then reset to fresh manual deployment. Neither fixture had populated Legend records to compare.

## Approach comparison

First nonempty attack pools occurred in rounds 6, 5 and 8 at sites 18, 3 and 1. Prior Clash contact was in rounds 6, 5 and 13 at sites 11, 6 and 34. The older round-21 battle did take place at site 3, but it was a different battle type and used different forces and deployment. The current runs cannot isolate a route improvement from those differences. The driver recorded 41 host and 113 guest route proposals during this milestone's third engagement, with no repeated directed steps in its tracked routes. There were no production tactical AI route samples. `Saved/Diagnostics/U02844/RouteComparison.json` records the comparison.

## Final build and rules runs

After the picker change, both Win64 Development targets linked successfully. Default (`NetworkMatch-8f3sqp8p`), Measured Battlefield (`NetworkMatch-cymwtzjm`) and Champions (`NetworkMatch-4nqzufeq`) passed 97, four and four tests respectively, with zero failures and zero skips. The final Champions fixture exercised all eight profiles, including independent source and recipient limits, two-target Inspire, Blood Covenant payment and starting a Blood Fury attack after both normal actions were spent. It rejected a stale stamp, opposing recipient, repeated recipient and repeated requests. The fixture sets up the earned bonus directly and validates its command path. Live kill-to-bonus chaining, unauthorized-controller RPC injection, all replicated round resets and production AI usage still require controlled tests.

The last Editor rebuild and Champions rerun (`NetworkMatch-ypzihjzl`) also passed all four tests. The added Savage Pursuit authority fixture rejects an engaged move and a route over three inches, accepts a legal move without spending an action, preserves the independently earned Blood Fury, and rejects a second Pursuit. This fixture starts from earned flags. It does not exercise a networked kill grant sequence.
