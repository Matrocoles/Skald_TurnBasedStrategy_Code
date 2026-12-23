#include "../Source/Skald/PresentationRules.h"
#include <cassert>
#include <initializer_list>
using namespace SkaldPresentation;
int main() {
    for(auto Address: {"localhost","192.168.1.20:7777","host-2.local:65535","127.0.0.1:1"})
        assert(CanJoin(Address));
    for(auto Address: {"","a:",":7777","a:0","a:65536","256.0.0.1","192.168.1","a..b","-x","host?a","host/a","a b","https://example.com","x:1:2"})
        assert(!CanJoin(Address));
    assert(Center(true,.36,false) && !Center(true,.361,false));
    assert(!Center(false,.1,false) && !Center(true,.2,true));
    assert(!Dragged(36.) && Dragged(36.01));
    for(int Sides: {4,6,10}) for(int Face=1;Face<=Sides;++Face) {
        assert(!Embers(false,Sides,Face));
        assert(Embers(true,Sides,Face)==(Sides==6 && Face==6));
    }
}
