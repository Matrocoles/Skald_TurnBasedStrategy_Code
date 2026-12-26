# U02.8.4.2 Lion and Iron Fist validation

Integrated verified source `42e1602276eda6c5f1a62d80a965b85854d63fe9` directly on the prior integrated checkpoint `4ad7ff0a5868ec405f735a8a056aeaa1c749a853`. Use `-SkaldFourArmies -SkaldFourArmiesOptimized -SkaldArtOfWar -SkaldChampions` on both seats and use disposable pilot saves. Live Legendary Warrior elevation remains disabled.

## Rules and integration corrections

Reviewed the nine governing Volume III entries and matched all 22 Kingsworn and Ironfist ability descriptions against the supplied Volume III text. The portable `LionIron` suite and Unreal `ChampionFramework` fixture cover the ability evaluator and the attack snapshot. The existing `PrintedCombat`, measured movement, dice and artifact suites also passed. Fixed-face checks exercise numeric results and artifact ordering independently of authentic multiplayer physical rolls.

| Ability | Verified rule and current scope |
| --- | --- |
| Shield Wall | An unlocked recipient gets one Armour bonus from a qualifying locked or unlocked supporter. Spells bypass it. Runtime support is limited to living same-side Kingsworn Sword & Shield fighters in measured contact. |
| Break Line | Two final successful enemy melee hits apply one Armour penalty to a surviving target. Round reset clears it. |
| Valiant Breakthrough | Three inches of qualifying voluntary movement enable one extra wound on the first normal hit. Critical damage is unchanged. |
| Raking Dive | Four inches of qualifying horizontal travel add one melee die. Travel readiness now expires when the activation ends. |
| Bellowing Challenge | The first eligible incoming melee declaration spends the round use, including a failed Cover Check. The modified Power floors at one. |
| Savage Strikes | Final natural fives are critical without becoming sixes for feat evaluation. Already successful dice remain outside the miss reroll. |
| Gutter Shot | Bow Power increases through six inches. The runtime remeasures a redirected target, with no sidearm bonus. |
| Skull Splitter | The melee critical wound goes from seven to eight before mitigation. The normal wound remains three. |
| Regeneration | Activation-start eligibility requires an alive, unlocked, wounded Troll and an unused round allowance. The heal is one HP up to 50. |

The integration also applies the minimum Armour after Break Line and accounts for Valiant Breakthrough in the raw damage maximum shown by the preview. The candidate changed only the Champions protocol GUID. The integration advances the version number from one to two so the checksum actually changes. Unflagged play and measured play without Champions retain their prior rules.

## Builds, fallback and packaging

UE 5.5.4 UHT and both Win64 Development targets passed. XGE used standalone mode. The Unreal suites passed 97 default tests, four measured tests and four flagged Champions tests with zero failures or skips. All 20 portable C++ suites passed under MSVC C++17 with `/W4 /WX`, along with 18 Python tests and three catalog generation checks. The Blueprint commandlet checked 19 assets in memory with no saves and no commandlet errors. Some per-asset compile statuses were unavailable through Python.

The first post-polish Editor link overlapped the cold-restore run and failed to open the loaded module. The retry after relaunch completed succeeded. All four Champions fixtures passed on that build (`NetworkMatch-erny07s4`).

The installed PNG matched SHA-256 `6baf13a956b9310debab5a956fbb3016b6f4a8babf281b68526adce12450dc21`. The 1536×1024 contact sheet showed six columns and four rows. The 22 card indices exclude faction emblems at slots 0 and 12. The PNG dependency is optional and added to UFS when installed. The text fallback was verified by inspecting the absent-file and invalid-dimensions paths. Staging used existing cooked assets with the new executable. UnrealPak listed the expected asset and a separate extraction of the PAK entry matched the supplied SHA-256. Both staged DX12 lobby startup and quit cycles exited with code zero on the final executable (`NetworkMatch-jesehfkq`, PIDs 16880 and 4920).

## Live validation and open scope

The natural and rendered scenario evidence is retained under `Saved/Diagnostics`. The launcher checks synchronized authoritatively resolved dice and final feat masks by faction, profile, side and slot. The nine individual ability rules have controlled coverage. Separate live force-and-observe traces for all nine effects and their replicated spent or readiness flags remain a distinct validation requirement.

The previous U02.8.4.1 packaged client was rejected with `OutdatedClient` in a headless connection test. Its checksum was `3003239050`, compared with the new host's `4206305161`. The startup log for the first rendered mismatch attempt ended before the handshake. The successful retry is recorded in `Saved/Diagnostics/U02842/MismatchRetryGuest.log`.

Runebound/Omenwood passed normally at 1600×900 (`NetworkMatch-dank2z2d`) and reversed at 2560×1080 (`NetworkMatch-mgef_pig`) with 35 ms lag, 1% loss and 5 ms jitter. Early Kingsworn/Ironfist attempts timed out during two listen-server startups (`NetworkMatch-jto_ckt4`, `NetworkMatch-myy6zwi3`) and before the attack checkpoint (`NetworkMatch-ddwl19_n`). The third attempt reached both rendered sheets and selected a fighter. The offscreen guest log then stopped advancing while the host continued. An underlying gameplay deadlock was not established.

Kingsworn/Ironfist passed serial retries at 1600×900 (`NetworkMatch-61wfgzc6`) and 2560×1080 (`NetworkMatch-t7p_24wx`), with the reversed case using 35 ms lag, 1% loss and 5 ms jitter. Both pairs agreed on dice and observed feats and returned to the campaign.

The widescreen and ultrawide capture paths showed the expected Shield Wall and Bellowing Challenge tiles on both sheets. Bellowing Challenge's long header was clipped beside its icon in the initial ultrawide shots. Ability names now have their own heading, and the explicit lock state and earned feats appear in the scrollable body. Placeholder portraits during early streamed frames have been observed in other pilot runs as well.

Final HUD checks passed at 1600×900 (`NetworkMatch-_o4guz8f`) and 2560×1080 (`NetworkMatch-ald7qdai`). The full names, expected icons, lock text and visible scrollbars rendered on both peers. The attack display showed the same hit threshold on both peers. One capture showed the unlock banner over the lingering dice animation after the authoritative award, so there is still a presentation timing discrepancy. The cropped sheet and combat evidence is local in `Saved/Diagnostics/U02842`.

The emulated natural replay `NetworkMatch-qrayfcte` passed in 77 minutes. It finished the capital revolt and populated neutral conquest. Both sides made a legal one-point withdrawal in the next engagement. The third battle reached contact in round 21 and ended naturally in round 53 with a defender victory. Both peers agreed on 163 dice outcomes, eight permanent attacking losses, no occupying army, and two points at the source. The withdrawn attacker retained its identity and 5 HP at territory 7. The defender withdrew to territory 4. Cold save, relaunch, matching custody data and same-process fresh deployment passed for both the neutral-conquest fixture (`FourArmies-2snwvl6t`) and the withdrawal fixture (`FourArmies-4bv3ro91`).

This pilot leaves structural and secondary attacks, mixed-faction or knocked-down Shield Wall supporters, and the Gryphon's tabletop flying and landing interactions outside the current path. The 13 remaining Kingsworn and Ironfist cards, faction-wide Steadfast Discipline and Blood Fury, Hold the Line, and Fate unlocks retain their previously documented limitations.
