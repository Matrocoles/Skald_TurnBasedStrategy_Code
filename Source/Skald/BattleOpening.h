#pragma once

namespace SkaldOpening {
enum class Action { Wait, Frame, Verify, Release };

// Never retry a successful opening because of a HUD refresh or an initiative change.
constexpr Action Decide(bool Ready, bool Manual, bool Verified, bool Requested,
                        bool OnScreen, double Age) {
  if (!Ready) return Action::Wait;
  if (Manual || Verified) return Action::Release;
  if (!Requested) return Action::Frame;
  if (OnScreen) return Action::Verify;
  return Age >= 0.65 ? Action::Frame : Action::Wait;
}

constexpr bool Visible(double X, double Y, int Width, int Height, double Down) {
  return Width>0 && Height>0 && Down>0.1 && X>=Width*.08 && X<=Width*.92 &&
         Y>=Height*.08 && Y<=Height*.92;
}
}
