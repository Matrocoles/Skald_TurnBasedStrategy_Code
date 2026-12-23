#pragma once
// Volume II 8.1–8.3. Capacity is shared across all exits on one side.
namespace SkaldExit {
constexpr bool Fits(int Cost, int Used, int Capacity) {
    return Cost > 0 && Used >= 0 && Capacity >= Used && Cost <= Capacity - Used;
}
constexpr bool Edge(int X, int Y, int Width, int Height) {
    return X >= 0 && Y >= 0 && X < Width && Y < Height &&
        (!X || !Y || X == Width - 1 || Y == Height - 1);
}
constexpr bool Allowed(bool Attacking, bool Revolt, bool Capital, bool Guard, bool Neutral,
                       bool AtEdge, bool Engaged, bool Standing, int Actions) {
    if (!Standing || Engaged || !AtEdge || Actions <= 0) return false;
    return Attacking ? !Revolt : !Neutral && !Guard && (!Capital || Revolt);
}
constexpr int Losses(int Sent, int Holding, int Left) {
    return Holding >= 0 && Left >= 0 && Sent >= Holding && Sent - Holding >= Left
        ? Sent - Holding - Left : -1;
}
}
