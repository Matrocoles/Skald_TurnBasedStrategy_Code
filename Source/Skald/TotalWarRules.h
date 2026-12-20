#pragma once

// Volume II v2.4, amendments through 105, map revision 02. These indices
// belong to the printed atlas only. Never substitute them for saved actor IDs.
namespace SkaldTotalWar {
constexpr int Regular = 90;
constexpr int Holdings = 21;
constexpr int Capitals = 3;
constexpr int Garrison = 10;
constexpr int Batch = 5;
constexpr int Reserve = Regular - Holdings;
constexpr int BatchLimit(int Remaining) { return Remaining < Batch ? Remaining : Batch; }
constexpr bool LegalBatch(int Amount, int Remaining) {
  return Amount > 0 && Amount <= BatchLimit(Remaining);
}
constexpr int WinnerIndex(int A, int B) { return A == B ? -1 : (A > B ? 0 : 1); }
constexpr int FirstIndex(int Winner, bool Self) { return Self ? Winner : 1 - Winner; }
constexpr int Mobile(int Total, bool ProtectedCapital) {
  const int Retain = ProtectedCapital ? Garrison : 1;
  return Total > Retain ? Total - Retain : 0;
}
struct FCard { const char* Name; int Realm; bool Capital; };
enum class ERoute { Land, Bridge, Sea, Ocean };
struct FLink { int A; int B; ERoute Kind; };
constexpr FCard Cards[] = {
  {"Howling Veil", 1, true}, // Shattered Range
  {"Thond", 1, false}, // Shattered Range
  {"Elmyre", 1, false}, // Shattered Range
  {"Skarlstorm", 1, false}, // Shattered Range
  {"Direford", 1, false}, // Shattered Range
  {"Grimrest", 1, false}, // Shattered Range
  {"Argoth", 1, false}, // Shattered Range
  {"Lakehold", 1, false}, // Shattered Range
  {"Erif", 2, false}, // Ivory Badlands
  {"Nevar", 2, false}, // Ivory Badlands
  {"Frayton", 2, false}, // Ivory Badlands
  {"Achre", 2, true}, // Ivory Badlands
  {"Past Fields", 2, false}, // Ivory Badlands
  {"Uris", 2, false}, // Ivory Badlands
  {"Rylan", 2, false}, // Ivory Badlands
  {"Chala", 2, false}, // Ivory Badlands
  {"Sugira", 3, true}, // Sunder Dunes
  {"Blindshade", 3, false}, // Sunder Dunes
  {"Whimswallow", 3, false}, // Sunder Dunes
  {"Oria", 3, false}, // Sunder Dunes
  {"Forgotten Coast", 3, false}, // Sunder Dunes
  {"Sunder Isle", 3, false}, // Sunder Dunes
  {"Broken Plains", 4, false}, // Frostpeak Plains
  {"Everlands", 4, false}, // Frostpeak Plains
  {"Timberock", 4, false}, // Frostpeak Plains
  {"Omenwick", 4, false}, // Frostpeak Plains
  {"Armen's Grasp", 4, false}, // Frostpeak Plains
  {"Volkrum", 4, false}, // Frostpeak Plains
  {"Bakas", 4, false}, // Frostpeak Plains
  {"Kesis", 4, false}, // Frostpeak Plains
  {"Vigilmoore", 4, false}, // Frostpeak Plains
  {"Volcridge", 4, true}, // Frostpeak Plains
  {"Dawnmere", 5, true}, // Wynstorm Coast
  {"Killbrooke", 5, false}, // Wynstorm Coast
  {"Hazel Hollow", 5, false}, // Wynstorm Coast
  {"Sirholde", 5, false}, // Wynstorm Coast
  {"Styr", 5, false}, // Wynstorm Coast
  {"Brell", 6, false}, // Fallbrink
  {"Revel", 6, true}, // Fallbrink
  {"Essivar", 6, false}, // Fallbrink
  {"Velaria", 6, false}, // Fallbrink
  {"Caldemire", 6, false}, // Fallbrink
};
constexpr FLink Links[] = {
  {0, 4, ERoute::Land},
  {0, 3, ERoute::Land},
  {0, 1, ERoute::Land},
  {1, 2, ERoute::Land},
  {1, 3, ERoute::Land},
  {1, 15, ERoute::Sea},
  {2, 15, ERoute::Sea},
  {2, 8, ERoute::Sea},
  {3, 6, ERoute::Land},
  {3, 15, ERoute::Land},
  {3, 4, ERoute::Land},
  {4, 5, ERoute::Land},
  {4, 7, ERoute::Land},
  {5, 7, ERoute::Land},
  {5, 24, ERoute::Sea},
  {6, 22, ERoute::Land},
  {6, 15, ERoute::Land},
  {6, 7, ERoute::Land},
  {6, 14, ERoute::Land},
  {7, 23, ERoute::Land},
  {7, 24, ERoute::Land},
  {8, 11, ERoute::Land},
  {8, 9, ERoute::Land},
  {9, 11, ERoute::Land},
  {9, 10, ERoute::Land},
  {10, 12, ERoute::Land},
  {10, 33, ERoute::Ocean},
  {11, 13, ERoute::Land},
  {12, 17, ERoute::Land},
  {12, 20, ERoute::Land},
  {12, 13, ERoute::Land},
  {13, 17, ERoute::Land},
  {13, 14, ERoute::Land},
  {13, 18, ERoute::Land},
  {14, 22, ERoute::Land},
  {14, 15, ERoute::Land},
  {14, 18, ERoute::Land},
  {16, 20, ERoute::Land},
  {16, 19, ERoute::Land},
  {16, 21, ERoute::Sea},
  {17, 20, ERoute::Land},
  {17, 19, ERoute::Land},
  {17, 18, ERoute::Land},
  {18, 22, ERoute::Land},
  {18, 39, ERoute::Land},
  {18, 19, ERoute::Land},
  {18, 40, ERoute::Land},
  {19, 40, ERoute::Land},
  {19, 37, ERoute::Sea},
  {20, 21, ERoute::Sea},
  {22, 39, ERoute::Land},
  {22, 23, ERoute::Land},
  {23, 39, ERoute::Land},
  {23, 24, ERoute::Land},
  {23, 30, ERoute::Land},
  {24, 25, ERoute::Land},
  {24, 27, ERoute::Land},
  {25, 26, ERoute::Land},
  {25, 31, ERoute::Sea},
  {26, 28, ERoute::Land},
  {26, 27, ERoute::Land},
  {26, 31, ERoute::Bridge},
  {27, 28, ERoute::Land},
  {27, 33, ERoute::Land},
  {27, 30, ERoute::Land},
  {28, 29, ERoute::Land},
  {28, 33, ERoute::Land},
  {29, 31, ERoute::Sea},
  {30, 41, ERoute::Land},
  {30, 36, ERoute::Land},
  {32, 35, ERoute::Land},
  {33, 36, ERoute::Land},
  {34, 41, ERoute::Land},
  {34, 35, ERoute::Land},
  {34, 36, ERoute::Land},
  {34, 40, ERoute::Land},
  {35, 36, ERoute::Land},
  {36, 41, ERoute::Land},
  {37, 38, ERoute::Land},
  {37, 40, ERoute::Bridge},
  {38, 40, ERoute::Sea},
  {39, 41, ERoute::Land},
  {39, 40, ERoute::Land},
  {40, 41, ERoute::Land},
};
static_assert(sizeof(Cards)/sizeof(Cards[0]) == 2 * Holdings, "Incomplete atlas");
static_assert(sizeof(Links)/sizeof(Links[0]) == 84, "Incomplete routes");
}
