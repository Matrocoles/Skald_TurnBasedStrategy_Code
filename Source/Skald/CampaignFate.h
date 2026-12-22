#pragma once

// Volume II 4.1. Draw uniformly from the undealt cards. Only public history
// travels between worlds or to clients. The next card is never exposed.
namespace SkaldFate {
constexpr int Count = 30;
enum class Order { Any, Build, Ladders, Move, Search };
constexpr bool Grants(int Card, Order Kind) {
    return Card == 29 || ((Card==13 || Card==14 || Card==18 || Card==26) &&
        (Kind==Order::Any || (Card==13 && (Kind==Order::Build || Kind==Order::Ladders)) ||
         (Card==14 && Kind==Order::Move) || (Card==18 && Kind==Order::Ladders) ||
         (Card==26 && Kind==Order::Search)));
}
template<class List>
bool Valid(const List& History) {
    unsigned Seen = 0;
    int I = 0;
    for (int Card : History) {
        if (I++ % Count == 0) Seen = 0;
        if (Card<1 || Card>Count || (Seen & (1u << Card))) return false;
        Seen |= 1u << Card;
    }
    return true;
}
template<class List, class Random>
int Draw(const List& History, int Size, Random Pick, int Fixture=0) {
    const int Used = Size % Count;
    unsigned Seen = 0;
    for (int I=Size-Used; I<Size; ++I) Seen |= 1u << History[I];
    if (Fixture>0 && Fixture<=Count && !(Seen & (1u<<Fixture))) return Fixture;
    int Rank = Pick(Count-Used);
    for (int Id=1; Id<=Count; ++Id)
        if (!(Seen & (1u<<Id)) && Rank--==0) return Id;
    return 0;
}
constexpr int Income(int Card,int Base,bool Guilds) {
    return Card==5 ? (Base<2 ? 0 : Base-2) :
        Base + ((Card==4 || (Card==11 && Guilds)) ? 2 : Card==15 ? 3 : 0);
}
constexpr int Loyalty(int Card) { return Card==7 ? -1 : Card==8 ? 1 : 0; }
template<class Actions>
int Remaining(int Card,const Actions& History,Order Kind) {
    int Normal=3;
    bool Bonus=Grants(Card,Kind);
    for (const auto& Entry : History) {
        if (Entry.bFateBonus) Bonus=false;
        else --Normal;
    }
    return Normal + int(Bonus);
}
}
