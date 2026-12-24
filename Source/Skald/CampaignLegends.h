#pragma once

// TT-15-1, OT-11-5, amendments 103 and 104. No combat stats live here.
namespace SkaldLegend {
constexpr int Limit = 5;
enum Title : int {
    Bloodhand=1, Beastslayer=2, Deathless=4, RelicHunter=8,
    Legendslayer=16, Conqueror=32, Defiant=64, Sentinel=128
};
constexpr const char* Names[] = {
    "The Bloodhand", "The Beastslayer", "The Deathless", "The Relic Hunter",
    "The Legendslayer", "The Conqueror", "The Defiant", "The Sentinel"
};

enum class Cause { Attack, Reaction, Secondary, Charge, Ability, Artillery, Structure, Fall, Hazard, Abstract };
constexpr bool Personal(Cause Source) {
    return Source==Cause::Attack || Source==Cause::Reaction || Source==Cause::Secondary ||
           Source==Cause::Charge || Source==Cause::Ability;
}

// The battle owner deduplicates victim identities before calling this function.
template<class Row>
void Credit(Row& R, Cause Source, bool Enemy, bool Beast, bool Named, int VictimKit) {
    if (!Enemy || !Personal(Source)) return;
    ++R.PersonalKills;
    if (Source==Cause::Reaction) ++R.ReactionKills;
    R.VictimKit |= VictimKit;
    R.bSlewBeast |= Beast;
    R.bSlewLegend |= Named;
}

template<class Row>
int Earned(const Row& R, bool EligibleSide, bool FinalPhase, bool Won,
           bool ExternalSiege, int OwnDeployment, int EnemyDeployment) {
    if (!FinalPhase || !EligibleSide || R.HP<=0 || OwnDeployment<=0 || EnemyDeployment<=0) return 0;
    int Mask=0;
    if (R.PersonalKills>=3) Mask |= Bloodhand | (ExternalSiege ? Conqueror : 0);
    if (R.bSlewBeast) Mask |= Beastslayer;
    if (Won && R.HP==1) Mask |= Deathless;
    if ((R.Kit & R.VictimKit)!=0) Mask |= RelicHunter;
    if (R.bSlewLegend) Mask |= Legendslayer;
    if (Won && EnemyDeployment>=2LL*OwnDeployment) Mask |= Defiant;
    if (R.ReactionKills>=2) Mask |= Sentinel;
    return Mask;
}

template<class Row>
void Begin(Row& R) {
    R.PersonalKills=R.ReactionKills=R.VictimKit=R.Deeds=0;
    R.bSlewBeast=R.bSlewLegend=false;
}

// A marker can be reused after death. The underlying fighter identity cannot.
template<class List>
int FreeMarker(const List& Records) {
    int Used=0;
    for (const auto& R : Records) {
        if (R.bArchived) continue;
        if (R.Marker<1 || R.Marker>Limit || (Used & (1<<R.Marker))) return 0;
        Used |= 1<<R.Marker;
    }
    for (int I=1; I<=Limit; ++I) if (!(Used & (1<<I))) return I;
    return 0;
}

template<class List>
int Reserved(const List& Records,int Site,bool Guard,bool Sea) {
    long long Sum=0;
    for (const auto& R : Records) {
        if (R.bArchived || R.Site!=Site || R.bGuard!=Guard || R.bAtSea!=Sea) continue;
        if (R.Cost<=0 || (Guard && Sea)) return -1;
        Sum+=R.Cost;
        if (Sum>2147483647) return -1;
    }
    return int(Sum);
}

// Order checks (ownership, route, escort, actions and occupation) remain with the campaign.
template<class List>
bool CanSend(const List& Records,int Site,bool Sea,int Pool,int Points,int MarkerMask) {
    const int Held=Reserved(Records,Site,false,Sea);
    if (Held<0 || Pool<Held || Points<=0 || Points>Pool || MarkerMask<0) return false;
    int Remaining=Points;
    for (const auto& R : Records) {
        if (R.bArchived) continue;
        if (R.Marker<1 || R.Marker>Limit) return false;
        const int Bit=1<<(R.Marker-1);
        if (!(MarkerMask & Bit)) continue;
        if (R.Site!=Site || R.bAtSea!=Sea || R.bGuard || R.Cost>Remaining || R.Cost<=0) return false;
        MarkerMask &= ~Bit;
        Remaining-=R.Cost;
    }
    return MarkerMask==0 && Remaining<=Pool-Held;
}

// -1 means the legend cannot join. Released ordinary points stay in this capital.
constexpr int Displaced(int Garrison,int NamedGuard,int Cost) {
    if (Garrison<0 || Garrison>10 || NamedGuard<0 || NamedGuard>Garrison ||
        Cost<=0 || Cost>10-NamedGuard) return -1;
    return Cost>10-Garrison ? Cost-(10-Garrison) : 0;
}

// Validate the owner's entire ordered casualty choice before applying any mutation.
// Call once per resolved voyage. Site is the traveling group's stable key.
template<class List,class Choices>
bool Attrition(List& Records,int Site,int& Points,int Loss,const Choices& Markers) {
    const int Held=Reserved(Records,Site,false,true);
    if (Held<0 || Points<Held || Loss<0) return false;
    const int Left=Points-(Loss>Points ? Points : Loss);
    int Needed=Held-Left;
    int Selected=0;
    for (int Marker : Markers) {
        if (Needed<=0 || Marker<1 || Marker>Limit || (Selected & (1<<Marker))) return false;
        bool Found=false;
        for (const auto& R : Records) {
            if (R.bArchived || R.Marker!=Marker) continue;
            if (Found || R.Site!=Site || !R.bAtSea || R.bGuard) return false;
            Found=true;
            Needed-=R.Cost;
        }
        if (!Found) return false;
        Selected |= 1<<Marker;
    }
    if (Needed>0) return false;
    for (auto& R : Records)
        if (!R.bArchived && R.Marker>=1 && R.Marker<=Limit && (Selected & (1<<R.Marker))) R.bArchived=true;
    Points=Left;
    return true;
}
}

namespace SkaldLegend {
// All inputs besides selections must come from the authoritative settlement.
// Apply casualties before promotions, so dead legends release markers immediately.
// The caller consumes the pending engagement on success (including an empty selection).
template<class List,class Rows,class Picks,class Token,class Faction>
bool Settle(List& Records,const Rows& Report,const Picks& Choices,const Token& Battle,Faction Side) {
    if (!Battle.IsValid() || Side==Faction::None) return false;
    auto Next=Records;
    for (const auto& R:Next) if (R.LastEngagement==Battle) return false;
    for (const auto& Row:Report) {
        if (!Row.Identity.IsValid() || Row.Profile.IsNone() || Row.Cost<=0 ||
            Row.HP<0 || Row.HP>Row.Maximum || Row.PersonalKills<0 || Row.Deeds<0 || Row.Deeds>255 ||
            (Row.HP>0 && (Row.Site<=0 || (Row.bGuard && Row.bAtSea)))) return false;
        for (const auto& Other:Report)
            if (&Other!=&Row && Other.Identity==Row.Identity) return false;
        bool Matched=false;
        for (auto& R:Next) {
            if (R.Identity!=Row.Identity) continue;
            if (Matched || R.bArchived || R.Marker!=Row.Marker || R.Profile!=Row.Profile ||
                R.Cost!=Row.Cost || R.Faction!=Side || (R.bGuard && Row.HP>0 &&
                (!Row.bGuard || Row.Site!=R.Site))) return false;
            Matched=true;
            R.LastEngagement=Battle;
            if (R.Slain<0 || R.Slain>2147483647-Row.PersonalKills || R.Survived>=2147483647) return false;
            R.Slain+=Row.PersonalKills;
            if (!Row.HP) { R.bArchived=true; continue; }
            ++R.Survived;
            R.Site=Row.Site;
            R.bGuard=Row.bGuard;
            R.bAtSea=Row.bAtSea;
            R.Titles|=Row.Deeds;
        }
        if (Matched!=(Row.Marker!=0)) return false;
    }
    for (const auto& Pick:Choices) {
        const int Slot=FreeMarker(Next);
        auto Label=Pick.WarriorName.TrimStartAndEnd();
        if (!Slot || Label.IsEmpty()) return false;
        for (const auto& R:Next)
            if (R.Identity==Pick.Identity || R.WarriorName.ToLower()==Label.ToLower()) return false;
        bool Found=false;
        for (const auto& Row:Report) {
            if (Row.Identity!=Pick.Identity) continue;
            if (Row.HP<=0 || Row.Marker || !Row.Deeds || (Row.Deeds & ~255)) return false;
            auto& R=Next.Emplace_GetRef();
            R.Identity=Row.Identity;
            R.Profile=Row.Profile;
            R.Faction=Side;
            R.Cost=Row.Cost;
            R.WarriorName=Label;
            R.Marker=Slot;
            R.Site=Row.Site;
            R.bGuard=Row.bGuard;
            R.bAtSea=Row.bAtSea;
            R.Titles=Row.Deeds;
            R.Slain=Row.PersonalKills;
            R.Survived=1;
            R.LastEngagement=Battle;
            Found=true;
        }
        if (!Found) return false;
    }
    Records=Next;
    return true;
}
}
