#pragma once

// Volume II OT-9. Indices 0..9 are persisted. Each ladder count represents
// one transport token, including recovered sets with fewer than three ladders.
namespace SkaldWorks {
enum Item : int {
    Ladders, Ram, Tower, Trebuchet, Boat, Pair, Single,
    FixedTrebuchet, Ballista, Gate, Count
};
enum Order : int { Emplace = Count, Mobilize };
enum class Issue { Ok, Unknown, Full, NeedMobile, NeedFixed, Invalid };

constexpr bool Mobile(int Kind) { return Kind >= 0 && Kind < FixedTrebuchet; }
constexpr int Limit(int Kind) {
    return Kind == FixedTrebuchet ? 2 : Kind == Ballista ? 3 : Kind == Gate ? 1 : 2147483647;
}
struct Stock {
    int Qty[Count]{};
    bool Valid(bool Capital) const {
        for (int I=0; I<Count; ++I)
            if (Qty[I]<0 || Qty[I]>Limit(I) || (!Capital && !Mobile(I) && Qty[I])) return false;
        return true;
    }
    bool Fits(int Escorts) const {
        if (Escorts<0 || !Valid(false)) return false;
        for (int N : Qty) {
            if (N>Escorts) return false;
            Escorts-=N;
        }
        return true;
    }
    int LadderToken() const {
        return Qty[Single]>0 ? Single : Qty[Pair]>0 ? Pair : Qty[Ladders]>0 ? Ladders : -1;
    }
    bool CanAssault(int Points) const { return Points>=20 && LadderToken()>=0; }
};

inline bool LandLadders(Stock& Origin, Stock& Target, int Token) {
    if ((Token!=Ladders && Token!=Pair && Token!=Single) || &Origin==&Target ||
        Origin.Qty[Token]<=0 || Target.Qty[Token]>=Limit(Token)) return false;
    --Origin.Qty[Token];
    ++Target.Qty[Token];
    return true;
}

inline Issue Construct(Stock& At, int Command) {
    if (!At.Valid(true)) return Issue::Invalid;
    if (Command<0 || Command>Mobilize || Command==Single || Command==Pair) return Issue::Unknown;
    int Product=Command;
    int Input=-1;
    if (Command==Emplace) {
        if (!At.Qty[Trebuchet]) return Issue::NeedMobile;
        Input=Trebuchet;
        Product=FixedTrebuchet;
    } else if (Command==Mobilize) {
        if (!At.Qty[FixedTrebuchet]) return Issue::NeedFixed;
        Input=FixedTrebuchet;
        Product=Trebuchet;
    }
    if (At.Qty[Product]>=Limit(Product)) return Issue::Full;
    if (Input>=0) --At.Qty[Input];
    ++At.Qty[Product];
    return Issue::Ok;
}

// Arrivals are locked by this seat's current action history, which survives
// save/load. Use the older interchangeable tokens first for onward transfers.
template<class History>
Stock Available(const Stock& At, const History& Actions, int Site) {
    Stock Free=At;
    for (const auto& Action : Actions) {
        if (Action.TerritoryID!=Site || Action.Points<=0) continue;
        const auto Delivered=Action.Cargo.Read();
        for (int I=0; I<FixedTrebuchet; ++I)
            Free.Qty[I]=Free.Qty[I]>Delivered.Qty[I] ? Free.Qty[I]-Delivered.Qty[I] : 0;
    }
    return Free;
}

inline bool Transfer(Stock& From, Stock& To, const Stock& Free, Stock Cargo, int Escorts) {
    if (&From==&To || !From.Valid(true) || !To.Valid(true) || !Cargo.Fits(Escorts)) return false;
    for (int I=0; I<FixedTrebuchet; ++I) {
        const int N=Cargo.Qty[I];
        if (N>Free.Qty[I] || N>From.Qty[I] || N>Limit(I)-To.Qty[I]) return false;
    }
    for (int I=0; I<FixedTrebuchet; ++I) {
        From.Qty[I]-=Cargo.Qty[I];
        To.Qty[I]+=Cargo.Qty[I];
    }
    return true;
}
}
