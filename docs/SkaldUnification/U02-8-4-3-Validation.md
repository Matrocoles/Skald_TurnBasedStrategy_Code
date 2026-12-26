# U02.8.4.3 Clash of Champions validation

Verified incoming `1e38119bfb0deb6541c89d5abfb302dada085dc4` directly descends from integrated Lion and Iron Fist checkpoint `bfbf331aeacba1a087357d0be7d1f80bc37b32a1`. Use the four opt-in Four Armies, Optimized, Art of War and Champions flags on both peers. Champions protocol version is 3. Legendary Warrior elevation stays disabled.

## Corrected optional decisions

Reviewed Volume III rules for Volley Shot, Brutal Momentum, Steadfast Discipline, Battle Flow and Arcane Ward. The first pass consumed subsequent opportunities in the same pool. Declining now advances the relevant cursor and leaves later eligible dice available. Steadfast Discipline still skips a die the Gauntlets already rerolled. Battle Flow still caps actual added dice at two across the pool. Cleanup now invalidates open offers and clears the timer when the source fighter leaves play. The default attack path keeps its previous artifact and incoming attack notification order.

The development launcher can submit a pass and then an opposing duplicate reply, leave the token unanswered for the real timeout, or capture the visible prompt and invoke its acceptance handler. A wrong-side probe calls the normal authority guard with a different controller and records rejection. Capture exercises the widget path and RPC. Manual mouse input is a separate check. The production AI trace flag enables `[ClashHunt]` alongside the existing `[ClashRoute]` diagnostics.

## Validation scope

The shared fixtures cover declaration eligibility, recursive bonus dice, final faces, preventing damage, and declined or already-rerolled dice. Live human prompts, state changes and route timings have separate network evidence. Reactions and Ward triggers outside the candidate's basic personal Attack path remain open. Cold restores use disposable test slots.

| Effect | Checked behaviour |
| --- | --- |
| Volley Shot | Declaration filter requires an unlocked archer, a bow and no prior actual move. Accept adds one die before cover. |
| Brutal Momentum | Declaration filter requires a prior normal move while unlocked. The damage path adds one to the first normal hit. |
| Steadfast Discipline | A personal melee miss can be offered before unique unlock. Accepted rerolls use final replacement faces and mark the round expenditure. Passed and previously rerolled dice are skipped. |
| Battle Flow | Each final critical can offer a bonus die. A passed offer leaves later criticals eligible and at most two dice can be added. |
| Arcane Ward | The pool reduces remaining positive damage by one after artifact mitigation and before playback. It can prevent the last point. |

| Check | Result |
| --- | --- |
| UE 5.5.4 UHT and both Win64 Development targets | Passed for the corrected decision runtime. XGE ran in standalone mode. |
| Unreal default | 97 passed, zero failed or skipped (`NetworkMatch-f4oc4c_3`). |
| Unreal measured | Four passed, zero failed or skipped (`NetworkMatch-d497sc6g`). |
| Unreal Champions | Four passed, zero failed or skipped (`NetworkMatch-wglxztgs`). |
| Portable and catalog | 21 MSVC C++17 suites with `/W4 /WX`, 18 Python tests and all three catalog generation checks passed. |
| Blueprint commandlet | 19 assets checked in memory without saving packages (`Saved/Diagnostics/U02843/Blueprints.log`). Some asset statuses are unavailable through Python. |
| Compatibility | Prior U02.8.4.2 packaged client received `OutdatedClient` when connecting to the version 3 host. |

## Initial multiplayer evidence

The host ultrawide capture (`NetworkMatch-t5_3wjpn`) showed a visible Steadfast Discipline prompt after the physical dice view had closed. The actual widget acceptance path submitted a reroll, the opposite controller's reply was rejected, and both peers agreed on dice and feats through campaign return with 35 ms latency, 1% loss and 5 ms jitter. The first widescreen attempt (`NetworkMatch-xeakqn7i`) lost its connection during battlefield loading before a reaction appeared. The strike and return completed on `NetworkMatch-qpnrfubu` but none of its attacks offered a reaction, so its decline check failed to exercise the case. The widescreen timeout case `NetworkMatch-28tsvu86` passed using the full server timer.

In the same ultrawide host and guest capture, both attack result panels showed the final numeric replacement miss after the physical roll. The guest showed Bellowing Challenge's unlock with the result panel after the dice viewport closed. The unlock did not overlay the rolling frames in that capture. The montage is `Saved/Diagnostics/U02843/HostGuestFeedback2560.jpg`.

Explicit pass and a duplicate reply to the same token passed in `NetworkMatch-ame9acdr`. The timeout trace recorded three separate 45-second choice windows followed by damage presentation and then activation finish. The activation did not advance during those windows. Several consecutive expired offers can still prolong a single attack. Normal multiplayer departure during battle preparation (`NetworkMatch-d4xe40lc`) and at results (`NetworkMatch-4wevdszm`) passed with emulated networking and returned the surviving seat to the menu.

Runebound/Omenwood passed at 1600×900 normally (`NetworkMatch-t0ztna1x`) and at 2560×1080 reversed (`NetworkMatch-gnotdxpy`). Both scenarios ran at 35 ms latency, 1% loss and 5 ms jitter. These runs verified both rendered seats and synchronized combat through campaign return. The two factions do not exercise a Kingsworn or Ironfist reaction.

## Measured approach

The driver traces weighted reverse routes to legal attack anchors and logs the best cost before and after a proposed move. Production AI instead scores local destinations around one enemy, filters non-improving contact stops and revalidates its chosen anchor against authoritative movement. Their telemetry is separate. This natural two-seat fixture has not produced production `[ClashHunt]` samples, so the route numbers below characterize the driver. Existing AI decision and revolt automation passed.

The Lion and Iron Fist comparison run resolved its first nonempty attack pools in rounds 6, 7 and 21 on its three maps. Clash also reached first attack contact at round 6 on the same capital revolt site. The earlier release has no equivalent directional route entries for a loop count comparison. The route summary distinguishes actual proposed relocations from repeated scans that keep the same anchor.

## Natural campaign and route replay

The reversed, emulated multiplayer replay `NetworkMatch-p_zc4ngd` passed through a natural capital revolt, populated neutral conquest, and a third tactical battle with two legal withdrawals. The final attack captured territory 34. The report records eight occupying fighters, two dead attackers, one wounded attacker returned to territory 6 at 9/17 HP, and a defending withdrawal to refuge 37. The restored campaign retained the artifact carrier. A disposable save taken after neutral conquest passed cold relaunch and same-process fresh manual setup in `FourArmies-9dsa8ydh`.

| Engagement | Prior first attack round | Clash first attack round |
| --- | ---: | ---: |
| Capital revolt, same site | 6 | 6 |
| Neutral conquest, different site | 7 | 5 |
| Withdrawal battle, different site | 21 | 13 |

The final withdrawal battle ended in round 25. The two peers logged 60 and 215 relocation proposals during that engagement without a repeated directed step in the same tracked fighter route. Earlier logs lacked this instrumentation. The changed battle sites prevent attributing the faster first contact to routing alone. A controlled replay on the prior battlefield with the same rosters and a separate production tactical AI capture are still needed.

Live multiplayer coverage remains incomplete for each of the five effects independently, including mirrored expenditure state and isolated numeric-only attacks. The physical pool followed by a numeric Steadfast replacement was verified. A fresh packaged tactical rendering pass and separate-machine testing were outside the executed evidence.


The withdrawal cold relaunch also passed (`FourArmies-u2fo0e4y`). The cold process restored 10 fighters, 11 warband reports and the postbattle artifact custody. The restored Fate retained round 2, card 30 and one draw. The same-process restart verified fresh manual deployment and exited normally.

The publication builds of SkaldEditor and Skald Win64 Development succeeded after the development-only reaction scenarios were added (`Saved/Diagnostics/U02843/SkaldEditor-publication.log` and `Skald-publication.log`).


The guest accepted Steadfast Discipline through the visible 1600x900 widget in `NetworkMatch-3x208j0n`. The prompt stayed legible over the tactical HUD, with both buttons and the timeout text visible. The concurrent local DX12 peers produced a video-memory budget warning. This is rendered loopback evidence on one GPU. The screenshot is `Saved/Diagnostics/U02843/GuestClash1600.jpg`.

The first reaction disconnect run (`NetworkMatch-tkniyrok`) closed the guest connection before answering. The host recorded the abandonment defeat, but the attack timer expired and the host stayed in battle instead of reaching the terminal screen. The correction evaluates abandonment during tactical play from the remaining eligible participants, using the same terminal publication and travel path as a conquest result. Ordinary overworld territory elimination still evaluates territory ownership. The test driver's post-attack checkpoint also waits for the current fighter's pending decision and damage resolution.

The completed tactical abandonment retest `NetworkMatch-2ldoi_hd` passed at 35 ms latency, 1% loss and 5 ms jitter. The guest disconnected while a choice was open. Using the live turn manager controllers excluded stale player-state entries from the survivor decision. The host recorded player 257's defeat, identified player 256 as winner, issued one EndScreen travel and returned to the menu. No reaction expiry or attack resolution occurred after departure. Preparation disconnect also passed on the final build (`NetworkMatch-5fw9g77k`). An earlier results-disconnect check passed, while `NetworkMatch-nzipvle0` on the final build rejected differing first-frame army summaries (host 6, guest 5 on the source). That host did start EndScreen travel.

UHT reran successfully when the terminal helper declaration changed. Both final Win64 Development targets passed (`Skald-tactical-final.log`, `SkaldEditor-tactical-final.log`). The preceding terminal-refactor build reran all 97 default fixtures successfully, 31 with warnings (`NetworkMatch-vihtt5nj`). The later 1600x900 capture retry `NetworkMatch-yvkri_zg` timed out after two attacks and a guest activation with no third attack. The original successful guest prompt capture is retained.

The isolated results-stage rerun `NetworkMatch-a97575z5` passed with matching battle return, defeat, winner and menu checkpoints. The final default (`NetworkMatch-9lfe6vmj`), Measured Battlefield (`NetworkMatch-6w37wmqx`) and Champions (`NetworkMatch-wwii5tcp`) fixture runs passed 97, four and four tests respectively, with zero failures and zero skips.
