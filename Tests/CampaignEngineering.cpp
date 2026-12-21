#include "../Source/Skald/CampaignEngineering.h"
#include "../Source/Skald/CampaignTurn.h"
#include <cassert>
#include <climits>
#include <iostream>
#include <vector>

using namespace SkaldWorks;
struct Manifest { Stock Data; Stock Read() const { return Data; } };
struct Action { int TerritoryID, Points; bool bEngineering; Manifest Cargo; };
struct History : std::vector<Action> { int Num() const { return static_cast<int>(size()); } };
bool same(const Stock& A,const Stock& B) {
    for (int i=0;i<Count;++i) if (A.Qty[i]!=B.Qty[i]) return false;
    return true;
}
int main() {
    for (int order=0;order<256;++order) {
        Stock at;
        const bool legal=order<Count && order!=Pair && order!=Single;
        assert((Construct(at,order)==Issue::Ok)==legal);
        if (legal) assert(at.Qty[order]==1);
        else assert(same(at,Stock{}));
    }
    for (int item=FixedTrebuchet;item<=Gate;++item) {
        Stock at;
        for (int i=0;i<Limit(item);++i) assert(Construct(at,item)==Issue::Ok);
        auto before=at;
        assert(Construct(at,item)==Issue::Full && same(at,before));
        assert(!at.Valid(false) && !at.Fits(INT_MAX));
    }
    Stock yard;
    assert(Construct(yard,Emplace)==Issue::NeedMobile);
    assert(Construct(yard,Mobilize)==Issue::NeedFixed);
    for (int i=0;i<4;++i) assert(Construct(yard,Trebuchet)==Issue::Ok);
    assert(Construct(yard,Emplace)==Issue::Ok && Construct(yard,Emplace)==Issue::Ok);
    assert(Construct(yard,Emplace)==Issue::Full && yard.Qty[Trebuchet]==2);
    assert(Construct(yard,Mobilize)==Issue::Ok && yard.Qty[FixedTrebuchet]==1 && yard.Qty[Trebuchet]==3);
    History history;
    assert(!SkaldCampaign::CanEngineer(history,7,false));
    history.push_back({7,0,true,{}});
    assert(!SkaldCampaign::CanEngineer(history,7,true));
    assert(SkaldCampaign::CanEngineer(history,8,true));
    for (int kind=0;kind<Count;++kind) for (int count=0;count<6;++count)
    for (int held=0;held<=count;++held) for (int send=0;send<7;++send)
    for (int escorts=1;escorts<=5;++escorts) {
        Stock from,to,locked,load;
        from.Qty[kind]=count;
        locked.Qty[kind]=held;
        load.Qty[kind]=send;
        auto h=history;
        h.push_back({8,held,false,{locked}});
        const Stock original=from;
        const bool legal=from.Valid(true) && send<=escorts && send<=count-held && (!send || Mobile(kind));
        assert(Transfer(from,to,Available(from,h,8),load,escorts)==legal);
        if (legal) assert(from.Qty[kind]==count-send && to.Qty[kind]==send);
        else assert(same(from,original) && same(to,Stock{}));
    }
    Stock cargo;
    cargo.Qty[Boat]=1;
    cargo.Qty[Ladders]=1;
    assert(!cargo.Fits(1) && cargo.Fits(2));
    assert(!cargo.CanAssault(19) && cargo.CanAssault(20));
    history.push_back({8,2,false,{cargo}});
    history.push_back({9,0,true,{}});
    assert(!SkaldCampaign::CanEngineer(history,10,true));
    assert(Available(cargo,history,8).Fits(0));
    history.clear();
    assert(same(Available(cargo,history,8),cargo));
    Stock target;
    assert(!LandLadders(cargo,target,Boat));
    assert(LandLadders(cargo,target,Ladders) && target.Qty[Ladders]==1);
    assert(!cargo.CanAssault(100) && !LandLadders(cargo,target,Ladders));
    cargo.Qty[Pair]=1;
    cargo.Qty[Single]=1;
    assert(cargo.LadderToken()==Single && LandLadders(cargo,target,Single));
    assert(cargo.LadderToken()==Pair && LandLadders(cargo,target,Pair));
    assert(target.Qty[Pair]==1 && target.Qty[Single]==1 && target.Qty[Ladders]==1);
    cargo.Qty[Boat]=-1;
    assert(!cargo.Fits(INT_MAX));
    cargo.Qty[Boat]=INT_MAX;
    assert(Construct(cargo,Boat)==Issue::Full);
    cargo.Qty[Ram]=1;
    assert(!cargo.Fits(INT_MAX));
    std::cout<<"Engineering: 256 command values, 7350 transfer cases, caps, conversions and assault checks passed.\n";
}
