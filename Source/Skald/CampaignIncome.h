#pragma once

// OT-6. The ordering here is TotalWarRules.h realm order, not CSV row order.
namespace SkaldCampaign {
constexpr int RealmSize[] = {0,8,8,6,10,5,5};
constexpr int RealmBonus[] = {0,4,4,3,5,3,3};
struct Holdings {
  int Count = 0;
  int Capitals = 0;
  int ByRealm[7]{};
  void Add(int Realm, bool Capital) {
    ++Count;
    if (Capital) ++Capitals;
    if (Realm >= 1 && Realm <= 6) ++ByRealm[Realm];
  }
  int Bonus() const {
    int Sum = 0;
    for (int I=1; I<=6; ++I)
      if (ByRealm[I] == RealmSize[I]) Sum += RealmBonus[I];
    return Sum;
  }
  int Base(bool First) const { return First ? 7 : Count / 3; }
  int Award(bool First) const { return Capitals ? Base(First) + Bonus() : 0; }
};
constexpr int Deficit(int Points) { return Points < 10 ? 10 - Points : 0; }
// One order may finish the final deficit and deploy its surplus at that site.
constexpr int Limit(int Available, int LocalNeed, int TotalNeed) {
  return TotalNeed > LocalNeed && Available > LocalNeed ? LocalNeed : Available;
}
constexpr bool CanTarget(int Turn, int Distinct, bool Repeat) {
  return Turn != 1 || Distinct < 2 || Repeat;
}
}
