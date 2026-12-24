#include <cassert>
#include <set>
#include <string>
struct Row {
    const char *id, *name;
    int cost,hp,armour,move,power,dice,reach,damage,critical;
    bool ranged;
    const char *mesh;
};
constexpr Row catalog[] = {
#include "../Source/Skald/FourArmiesData.inl"
};
static_assert(sizeof(catalog)/sizeof(Row)==44);
int main(){
    std::set<std::string> keys, meshes;
    for (std::string side : {"KIN","IRN","RUN","OME"}) {
        bool possible[121]={true};
        int count=0, ranged=0;
        for (auto& r: catalog) {
            const std::string key=r.id;
            if(key.substr(0,3)!=side) continue;
            ++count;
            assert(keys.insert(key).second && meshes.insert(r.mesh).second);
            assert(r.cost>=1 && r.cost<=5 && r.hp>0 && r.armour>0 && r.move>0);
            assert(r.power>0 && r.dice>0 && r.reach>0 && r.critical>=r.damage && r.damage>0);
            ranged+=r.ranged;
            for(int n=r.cost;n<=120;++n) possible[n]|=possible[n-r.cost];
            if(key=="IRN-09") assert(r.hp==50 && r.damage==4 && r.critical==7);
            if(key=="RUN-09") assert(r.hp==46 && r.power==6 && r.cost==5);
            if(key=="OME-03") assert(r.reach==15 && r.ranged);
        }
        assert(count==11 && ranged==2);
        for(bool n: possible) assert(n);
    }
}
