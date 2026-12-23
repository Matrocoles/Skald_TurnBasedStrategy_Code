# U02.7.2 — Battle results, campaign discoveries and multiplayer lobby

The source branch builds on U02.7.1 at df3da7381123fb3adc1114786ced256a693076c8. The native UMG changes need a Windows integration build with the existing local content. The portable test covers input thresholds, D6 effects and direct connection syntax.

## Local artwork

Copy SkaldRelics.png into Content/SkaldHUD before building. SHA-256 is 3f675c999eb47bcf78f1844f9f1bb989020f80fc0ac382b9e3d8c96d7f09d870. The five-column, two-row sheet follows ArtifactCatalogue order. Keep FateAtlas.png and the existing HUD frames. The build stages the optional sheet as UFS. Test without the file as well. All artifact effects and the Close control should remain available.

## Integration checks

1. Build SkaldEditor and Skald Win64 Development in UE 5.5.4. Compile affected Blueprints and exercise the project menu path, including any derived widgets. Run the previous 91 Unreal tests, all portable suites including Tests/PresentationRules.cpp, Python checks and existing multiplayer regressions.
2. Check a miss, ordinary hit, mixed rolls and critical damage with short and long face holds. Verify centered results follow the roll, never capture input and allow the next activation. Embers mark a confirmed six on a D6 regardless of combat classification. D10 sixes should stay plain.
3. Exercise failed and successful artifact searches, table rerolls, loyalty, Amnesty, revolt battlefield and ocean attrition. Compare displayed faces with the server records. Check rapid events and battle travel for dropped results. Single results are passive. Discovery persists until Close or Escape. Escape during discovery animation advances to the card. Teach automated clients to explicitly dismiss it. Inspect each of the ten crops, title, bonus and ability. Verify no extra rolls or action costs.
4. Test single select, double focus within 360 ms, right release then Inspect and Close, right drag beyond six pixels including drag out and back. Try labels and meshes, deployment, retreat destinations, enemy inspection and open modals. Verify no movement on a single click or click-through on dismissal.
5. Hover the current illustrated Fate, open its history, change rounds, restore from save and start a fresh game. Verify long rules, reference-only cards, missing artwork and Amnesty choices.
6. Host and join through the real menu with a DNS name or IPv4 and optional port. Test malformed addresses before travel. Check two through four seats, AI reservations, guest permissions, late join, faction conflicts, readiness, launch and guest departure. Ensure a guest leaving never ends the host session.
7. Inspect rendered host and guest at 1600×900 and 2560×1080. Run both initiative orders with 35 ms latency, 1% packet loss and 5 ms jitter. Record physical input and fresh packaged testing separately from widget automation. Preserve existing assets, saves, settings and stashes. Publish source and text evidence only.
