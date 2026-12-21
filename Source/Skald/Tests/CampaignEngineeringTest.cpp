#include "SkaldSaveGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGameLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldEngineeringSaveTest,
    "Skald.Campaign.Engineering.RestoreOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldEngineeringSaveTest::RunTest(const FString&) {
  auto* Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.bTurnsStarted = true;
  Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
  Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 42;
  auto& Player = Save->Players.AddDefaulted_GetRef();
  Player.PlayerID = 42;
  Player.Resources = 0;
  Player.DeployableUnits = 0;
  Player.Campaign.Version = Player.Campaign.Turn = 1;
  for (int32 Id : {1, 2}) {
    auto& Site = Save->Territories.AddDefaulted_GetRef();
    Site.TerritoryID = Id;
    Site.OwnerPlayerID = 42;
    Site.IsCapital = Id == 1;
    Site.bAtlasRules = true;
    Site.ArmyUnits = 12;
  }
  FText Error;
  Save->SaveSchemaVersion = 2;
  TestTrue(TEXT("Pre-equipment snapshot"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Save->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion;
  SkaldWorks::Stock Stock;
  Stock.Qty[SkaldWorks::Pair] = 1;
  Stock.Qty[SkaldWorks::Ballista] = 2;
  Save->Territories[0].Equipment.Write(Stock);
  auto& Order = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Order.TerritoryID = 1;
  Order.bEngineering = true;
  auto& Move = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Move.TerritoryID = 2;
  Move.Points = 1;
  SkaldWorks::Stock Shipment;
  Shipment.Qty[SkaldWorks::Ladders] = 1;
  Move.Cargo.Write(Shipment);
  Save->Territories[1].Equipment = Move.Cargo;
  if (!TestTrue(TEXT("Legal mixed actions"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error))) return false;
  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Save"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto* Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!Loaded || !TestTrue(TEXT("Reload"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Loaded, Error)) ||
      Loaded->Players.Num()!=1 || Loaded->Territories.Num()!=2) return false;
  const auto& History = Loaded->Players[0].Campaign.EndActions;
  TestEqual(TEXT("One action left"), SkaldCampaign::Remaining(History.Num()), 1);
  TestFalse(TEXT("No second order"), SkaldCampaign::CanEngineer(History, 1, true));
  TestEqual(TEXT("Recovered pair preserved"), Loaded->Territories[0].Equipment.Read().LadderToken(), int32(SkaldWorks::Pair));
  const auto Delivered = Loaded->Territories[1].Equipment.Read();
  TestEqual(TEXT("Delivered"), Delivered.Qty[SkaldWorks::Ladders], 1);
  TestTrue(TEXT("Arrival locked"), SkaldWorks::Available(Delivered, History, 2).Fits(0));
  Move.Cargo.Counts.Reset();
  Move.Cargo.Counts.Add(1);
  TestFalse(TEXT("Truncated inventory"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Shipment.Qty[SkaldWorks::Boat] = 1;
  Move.Cargo.Write(Shipment);
  TestFalse(TEXT("Not enough escorts"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Move.Cargo = Save->Territories[1].Equipment;
  auto Repeat = Player.Campaign.EndActions[0];
  Player.Campaign.EndActions.Add(Repeat);
  TestFalse(TEXT("Repeated capital"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Player.Campaign.EndActions.Pop();
  Stock.Qty[SkaldWorks::Gate] = 2;
  Save->Territories[0].Equipment.Write(Stock);
  TestFalse(TEXT("Stacked gates"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  return true;
}
#endif
