# U02.6 • The Fates of Skald

Development build based on printed atlas 57285eff95d6eccdcb802cadf11aad5480e2c892.
Sources are Volume II §4.1 and Volume I §10.9, amendment 102.

## Play

Round one is quiet. The opening player triggers one server draw from round two onward before ocean attrition. Both players see the same public card. Click the bottom-right seal to open the chronicle. Earlier cards are historical. The current round alone applies. The reveal fades without capturing clicks. Royal Amnesty has separate choices for the owner before revolutionary faction selection. The AI uses its first opportunity.

The server samples uniformly without replacement from the remaining IDs. All 30 return after exhaustion. No redraw for lack of a target. Both campaign seats carry the same public history, round and frozen Guild beneficiary. No future order is sent. Saving preserves the remaining set, without promising an identical future random sequence after reload. Legacy saves begin at the next round opening. The second seat's previous action log is checked against its own turn. An eligible bonus is recorded first. The ordinary budget stays at three. Safe Passage records resolved ocean attrition with code 11, leaving zero as pending.

## Coverage

- Campaign logic implemented for 03–05, 07–15, 18, 22, 26–30 including the intentional no-op 30. Engineering, searches and fortification keep ordinary restrictions. The HUD total includes restricted actions.
- Tactical 21 uses artifact suppression whilst retaining custody. 01 and 02 apply to current grid movement and ranged attack paths. Exact tabletop distance, Charge, spell and structure distinctions remain to verify with the canonical profiles.
- Eight cards remain visible with a reference label. 06 and 23 need authoritative weapon and spell classification. 16 needs individual recovery. 17 and 24 need optional per-side decision windows before Disengage and priority resolution, with no double reroll. 19 and 20 need unique ability locks and ordered unlock choices. 25 needs the battlefield roller's choice and usage across both turns. Keep the full deck and do not replace these draws. Do not claim full tabletop parity.
- The reveal may replay when the HUD is reconstructed. This does not spend a new card.

## Local installation

Copy just Content/SkaldHUD/FateAtlas.png from Skald-Fates.zip before building. Preserve different existing artwork. SHA-256 f9e85b1bfe8a682538e72fccb4df3640159428d0569f83fb97495f86bf4ae51c. Five columns by six rows, 229 pixels per image, in ID order. The optional runtime dependency stages the PNG when present. No LFS upload. A text-only HUD remains available.

## Verification

Portable C++ and Python checks ran in the development workspace. Unreal, packaging and visual checks require the local project.

1. Build UE 5.5.4 Win64 Development Editor with UHT. Run the full suite including Skald.Campaign.Fate.Orders and compile the affected Blueprints.
2. Run Scripts/test_network_match.py with --campaign-turns using the established project arguments. The harness defaults to editor fixture 30 for fixed-budget regressions. Run again with SKALD_TEST_FATE set to 4, 5 and 15 separately. Confirm the logged two grants per peer and identical round-two draw, including reversed initiative with 35 ms latency, 1% loss, 5 ms jitter. Clear the environment variable afterward. Outside this harness the normal editor game draws randomly. Development editor parameter -SkaldTestFate=N forces an available ID. It cannot repeat an already spent card.
3. Separately exercise 03 and 28 at sea, 07–12 in revolts including a pending Amnesty save, 13/14/18/26/29 in each order with rejection of invalid fourth and fifth orders, 22 with a three and 27 at offering. Verify 11 after an ownership change. Restore both halves of the round. Try duplicate RPCs, AI and a fresh match.
4. Compare 01, 02, 21 on the grid, AI and HUD before and after battle travel. Verify unmodified stats and artifact custody in the next ordinary battle. Test 30-card exhaustion and legacy saves.
5. Inspect host and client at 1600×900 and 2560×1080, including click-through reveal, sound, navigation, missing texture, full labels, card history and Royal Amnesty. Retain screenshots locally. Record failures and missing coverage in the handoff.

## Local integration evidence

See [U02.6 validation](U02-6-Validation.md) for the verified editor build, regression counts, rendered interfaces, campaign and natural combat outcomes, save restoration and remaining artwork and tabletop discrepancies.

The [illustrated integration follow-up](U02-6-Illustrated-Validation.md) verifies the installed PNG, all card mappings, rendered illustrations, fallback and packaged asset integrity.
