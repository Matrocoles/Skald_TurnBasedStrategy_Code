#pragma once
#include "TotalWarRules.h"
#include <string_view>

// Survey of T_Skald_Overworld_8K, map revision 02. Units are 1/1250 of the
// texture width, measured from top left. Leave printed names and stars clear.
namespace SkaldPrint {
struct Anchor { const char *Name; double X, Y; };
inline constexpr Anchor Pins[] = {
  {"Howling Veil",504,177}, {"Thond",443,209}, {"Elmyre",357,214},
  {"Skarlstorm",535,246}, {"Direford",606,212}, {"Grimrest",688,227},
  {"Argoth",555,343}, {"Lakehold",674,326},
  {"Erif",240,343}, {"Nevar",222,422}, {"Frayton",219,515},
  {"Achre",351,399}, {"Past Fields",305,539}, {"Uris",420,481},
  {"Rylan",514,441}, {"Chala",453,342},
  {"Sugira",378,784}, {"Blindshade",428,591}, {"Whimswallow",531,586},
  {"Oria",484,748}, {"Forgotten Coast",299,682}, {"Sunder Isle",175,804},
  {"Broken Plains",607,475}, {"Everlands",693,445}, {"Timberock",767,325},
  {"Omenwick",861,182}, {"Armen's Grasp",913,248}, {"Volkrum",867,383},
  {"Bakas",982,383}, {"Kesis",1070,337}, {"Vigilmoore",789,478},
  {"Volcridge",1044,201}, {"Dawnmere",1041,735}, {"Killbrooke",992,501},
  {"Hazel Hollow",856,719}, {"Sirholde",967,798}, {"Styr",893,564},
  {"Brell",609,844}, {"Revel",728,818}, {"Essivar",659,581},
  {"Velaria",688,668}, {"Caldemire",767,625}
};
constexpr int Index(std::string_view Name) {
  for (int I=0; I<int(sizeof(Pins)/sizeof(Pins[0])); ++I)
    if (Name == Pins[I].Name) return I;
  return -1;
}
constexpr bool Complete() {
  if constexpr (sizeof(Pins)/sizeof(Pins[0]) != sizeof(SkaldTotalWar::Cards)/sizeof(SkaldTotalWar::Cards[0])) return false;
  int I=0;
  for (auto Card : SkaldTotalWar::Cards)
    if (Index(Card.Name) != I++) return false;
  return true;
}
static_assert(Complete(), "Match every printed anchor to its Atlas card");
struct UV { double U, V; };
constexpr UV Position(Anchor Pin, int Turns=0, bool Mirror=false) {
  UV P{Pin.X/1250., Pin.Y/937.5};
  if (Mirror) P.U = 1.-P.U;
  for (int I=0; I<(Turns&3); ++I) P = {1.-P.V, P.U};
  return P;
}
}
