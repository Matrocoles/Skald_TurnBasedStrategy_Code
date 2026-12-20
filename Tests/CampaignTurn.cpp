#include "../Source/Skald/CampaignTurn.h"
#include <cassert>
#include <iostream>
#include <vector>

struct Action { int TerritoryID; int Points; bool bEngineering; };
struct History : std::vector<Action> {
    void Reset() { clear(); }
    int Num() const { return static_cast<int>(size()); }
};
struct Seat {
    int Turn = 0;
    bool bOpensRound = false;
    History EndActions, AttackTargets;
};

int main() {
    using namespace SkaldCampaign;
    using Step = OpeningStep;
    for (int first : {0,1}) {
        Seat players[2];
        players[first].bOpensRound = true;
        for (int round = 1; round <= 8; ++round) {
            for (int id : {first,1-first}) {
                auto& seat = players[id];
                std::vector<Step> trace;
                BeginTurn(seat,[&](Step step) { trace.push_back(step); });
                std::vector<Step> expected{Step::Crossing, Step::Revolts, Step::CashIn, Step::Reinforcement};
                if (round > 1 && id == first) expected.insert(expected.begin(), Step::Fate);
                assert(trace == expected && seat.Turn == round);
                assert(seat.AttackTargets.empty() && seat.EndActions.empty());
                seat.AttackTargets.push_back({2,0,false});
                auto& spent = seat.EndActions;
                assert(Remaining(spent.Num()) == 3);
                spent.push_back({7,4,false});
                assert(Available(spent,7,4)==0 && Available(spent,7,6)==2);
                spent.push_back({7,2,false});
                Seat restored = seat;
                assert(Available(restored.EndActions,7,8)==2);
                assert(Available(restored.EndActions,8,8)==8);
                assert(Remaining(restored.EndActions.Num())==1);
                spent.push_back({9,2,false});
                assert(Remaining(spent.Num())==0 && !CanEngineer(spent,1,true));
            }
        }
    }
    History mixed;
    assert(!CanEngineer(mixed,4,false));
    mixed.push_back({4,0,true});
    assert(!CanEngineer(mixed,4,true) && CanEngineer(mixed,5,true));
    mixed.push_back({5,0,true});
    mixed.push_back({7,1,false});
    assert(!Remaining(mixed.Num()) && !Remaining(-1) && !Remaining(4));
    std::cout << "Campaign turn checks passed\n";
}
