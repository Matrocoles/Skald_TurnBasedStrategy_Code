#include "../Source/Skald/PrintedAtlas.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace SkaldPrint;
int main(int argc, char**) {
  assert(Index("Spring Isle")==-1);
  int Count=0;
  for (auto A : Pins) {
    auto P=Position(A);
    if (argc>1) std::printf("%f %f\n",1250*P.U,937.5*P.V);
    assert(P.U>0 && P.U<1 && P.V>0 && P.V<1);
    for (int Turn=0; Turn<4; ++Turn) {
      for (bool Flip : {false,true}) {
        auto Q=Position(A,Turn,Flip);
        assert(Q.U>0 && Q.U<1 && Q.V>0 && Q.V<1);
        for (auto B : Pins) if (Index(A.Name)!=Index(B.Name)) {
          auto Other=Position(B,Turn,Flip);
          assert(std::hypot(Q.U-Other.U,Q.V-Other.V)>.047);
        }
        ++Count;
      }
    }
  }
  assert(Position(Pins[Index("Frayton")]).U<.2);
  assert(Position(Pins[Index("Killbrooke")]).U>.75);
  if (argc==1) std::printf("%d printed anchor orientations passed\n",Count);
}
