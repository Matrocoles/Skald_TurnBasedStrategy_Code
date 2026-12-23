#include "../Source/Skald/BattleOpening.h"
#include <cassert>
using namespace SkaldOpening;
int main() {
  assert(Decide(false,false,false,false,false,5)==Action::Wait);
  assert(Decide(true,false,false,false,false,0)==Action::Frame);
  assert(Decide(true,false,false,true,false,.6)==Action::Wait);
  assert(Decide(true,false,false,true,false,.66)==Action::Frame);
  assert(Decide(true,false,false,true,true,.2)==Action::Verify);
  assert(Decide(true,false,true,true,false,10)==Action::Release);
  assert(Decide(true,true,false,true,false,10)==Action::Release);
  assert(Visible(800,450,1600,900,.7));
  assert(Visible(1280,540,2560,1080,.7));
  assert(!Visible(800,450,1600,900,-.7));
  assert(!Visible(800,10,1600,900,.7));
  assert(!Visible(0,0,0,0,.7));
}
