# U03.2.3 | Physical dice investigation

Reconstructed from f2a59f70. This is an instrumentation checkpoint. No changes to RNG, face selection, retries, timing, or network outcomes. No binary assets.

## Reproduce

Build Development with the same local U03.2.2 maps. Repeat the normal Arena engagement with the original settings and capture one fresh host log per run. Keep LogSkaldDice at Log or more verbose. Run from the repository root.

    python -m unittest discover -s Tests -p test_dice_recovery_audit.py
    python Scripts/dice_recovery_audit.py Host.log

Look up recovery_ids in the host log. Each non-shipping [DiceDecision] records one unresolved die just before a retry or fallback. Attempt starts at 1. Index starts at 0. Timeout is independent of Reason. Local is arena-relative, Rotation is world space, Speed is cm/s and SpinDeg is degrees/s. FrameMs is world delta at the decision, not GPU or Chaos execution time. Missing bodies have sentinel velocities. Missing poses use zero position. Match timestamps to a physics trace before attributing a cause.

Counts are per manager GUID. Other or unknown includes numeric starts and partial evidence. A truncated log cannot prove completion. Compare peer network IDs and values independently. Legacy logs have no per-die reasons.

## Checks and remaining work

Compiled SkaldDiceManager.cpp alone with MSVC 14.38 and UE 5.5.4 Game Development response settings without PCH. Four analyzer tests passed. U0321 wideReview host log yielded 222 submissions, 221 physical and one recovery with two timeout retries on that roll.

Pending full editor/game builds, matched Arena reproduction of the 29 historical recoveries, reversed multiplayer regression and packaged validation. No claim of a runtime fix. Keep elevation disabled and retain the U03.2.2 validation checklist.
