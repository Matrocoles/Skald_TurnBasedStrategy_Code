#include "SkaldSaveGame.h"
#include "Maritime.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGameLibrary.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"
#include "Tests/TurnManagerTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldSeaSaveTest,
    "Skald.Campaign.Maritime.Save",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldSeaSaveTest::RunTest(const FString&) {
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
  Save->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion;
  Save->Territories[0].IsCapital = false;
  Save->Territories[0].TerritoryName = TEXT("Frayton");
  Save->Territories[1].TerritoryName = TEXT("Killbrooke");
  auto& Fleet = Player.Campaign.Fleet;
  Fleet.From = 1;
  Fleet.To = 2;
  Fleet.Points = 21;
  SkaldWorks::Stock Load;
  Load.Qty[SkaldWorks::Boat] = 2;
  Fleet.Cargo.Write(Load);
  Fleet.Cargo.Artifacts = 4;
  auto& Order = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Order.bOcean = true;
  Order.TerritoryID = 2;
  TestTrue(TEXT("Fleet at sea"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  const FString Slot = TEXT("Automation_Maritime_") + FGuid::NewGuid().ToString();
  if (!TestTrue(TEXT("Write isolated fleet slot"), USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0))) return false;
  auto* Loaded = USkaldSaveGameLibrary::LoadSkaldGame(Slot, 0);
  UGameplayStatics::DeleteGameInSlot(Slot, 0);
  if (!TestNotNull(TEXT("Read isolated fleet slot"), Loaded)) return false;
  if (!TestEqual(TEXT("One restored player"), Loaded->Players.Num(), 1)) return false;
  const auto& Restored = Loaded->Players[0].Campaign.Fleet;
  TestEqual(TEXT("Restored points"), Restored.Points, 21);
  TestEqual(TEXT("Restored boats"), Restored.Cargo.Read().Qty[SkaldWorks::Boat], 2);
  TestEqual(TEXT("Restored relic custody"), Restored.Cargo.Artifacts, 4);
  TestEqual(TEXT("Unrolled crossing"), Restored.Die, 0);
  Fleet.Die = 5;
  Fleet.Points = 19;
  const FString ArrivingSlot = Slot + TEXT("_Arrival");
  if (!TestTrue(TEXT("Write post-attrition fleet"), USkaldSaveGameLibrary::SaveSkaldGame(Save, ArrivingSlot, 0))) return false;
  auto* Arriving = USkaldSaveGameLibrary::LoadSkaldGame(ArrivingSlot, 0);
  UGameplayStatics::DeleteGameInSlot(ArrivingSlot, 0);
  if (!TestNotNull(TEXT("Read post-attrition fleet"), Arriving)) return false;
  if (!TestEqual(TEXT("One arriving player"), Arriving->Players.Num(), 1)) return false;
  TestEqual(TEXT("Recorded D10 survives save"), Arriving->Players[0].Campaign.Fleet.Die, 5);
  TestEqual(TEXT("Survivors persist"), Arriving->Players[0].Campaign.Fleet.Points, 19);
  Fleet.Die = 0;
  Fleet.Points = 21;
  Save->Territories[0].Relics.Held = 4;
  TestFalse(TEXT("Duplicate custody"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  Save->Territories[0].Relics.Held = 0;
  Fleet.Points = 41;
  TestFalse(TEXT("Exceeded capacity"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  Fleet.Points = 21;
  Fleet.To = 1;
  TestFalse(TEXT("Invalid endpoint"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  Fleet.From=2;
  Fleet.To=1;
  Fleet.Points=3;
  Load.Qty[SkaldWorks::Boat]=1;
  Fleet.Cargo.Write(Load);
  Fleet.Cargo.Artifacts=4;
  Player.Campaign.Turn=Player.Campaign.FateRound=2;
  Player.Campaign.FateHistory={16};
  Player.Campaign.EndActions.Reset();
  Save->GameFlow.CurrentPhase=ETurnPhase::Attack;
  auto& Returning=Player.Campaign.LastBattle.AddDefaulted_GetRef();
  Returning.Identity=FGuid::NewGuid(); Returning.Profile=TEXT("Returning");
  Returning.Site=1; Returning.Cost=3; Returning.Maximum=10; Returning.HP=4;
  Returning.FirstRoll=2; Returning.Kit=4; Returning.bHurt=Returning.bWithdrew=Returning.bAtSea=true;
  Player.Campaign.RecoveryId=FGuid::NewGuid();
  Player.Campaign.bPhysicians=true;
  TestTrue(TEXT("Returning wounded fleet with pending choice"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  const FString ReturningSlot=Slot+TEXT("_Returning");
  if (!TestTrue(TEXT("Write returning fleet"),USkaldSaveGameLibrary::SaveSkaldGame(Save,ReturningSlot,0))) return false;
  auto* ReturnSave=USkaldSaveGameLibrary::LoadSkaldGame(ReturningSlot,0);
  UGameplayStatics::DeleteGameInSlot(ReturningSlot,0);
  if (!TestNotNull(TEXT("Read returning fleet"),ReturnSave)) return false;
  const auto& RestoredSeat=ReturnSave->Players[0].Campaign;
  TestTrue(TEXT("Pending report and reversed endpoints persist"),RestoredSeat.bPhysicians &&
      RestoredSeat.Fleet.From==2 && RestoredSeat.Fleet.To==1 && RestoredSeat.Fleet.Points==3 &&
      RestoredSeat.LastBattle.Num()==1 && RestoredSeat.LastBattle[0].bAtSea &&
      RestoredSeat.LastBattle[0].Identity==Returning.Identity && RestoredSeat.LastBattle[0].HP==4);
  Returning.Cost=4;
  TestFalse(TEXT("Reject returning fighter total beyond manifest"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
  return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldSeaAuthorityTest,
    "Skald.Campaign.Maritime.Authority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldSeaAuthorityTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, Mode);
  auto* Turns = World->SpawnActor<ATurnManager>();
  auto* State = Mode->GetGameState<ASkaldGameState>();
  auto* Active = World->SpawnActor<ASkaldPlayerController>();
  auto* Rival = World->SpawnActor<ASkaldPlayerController>();
  for (auto* Controller : {Active, Rival}) {
    auto* Player = World->SpawnActor<ASkaldPlayerState>();
    Controller->PlayerState = Player;
    Player->SetOwner(Controller);
    Player->SetPlayerId(Controller == Active ? 101 : 202);
    Player->Faction = Controller == Active ? ESkaldFaction::Human : ESkaldFaction::Orc;
    Player->Campaign.Version = 1;
    Player->Campaign.Turn = 2;
    State->AddPlayerState(Player);
    Turns->RegisterController(Controller);
  }
  auto* Owner = Active->GetPlayerState<ASkaldPlayerState>();
  auto* Map = World->SpawnActor<AWorldMap>();
  for (int32 Id=1; Id<=6; ++Id) {
    auto* Site = World->SpawnActor<ATerritory>();
    Site->TerritoryID = Id;
    Site->OwningPlayer = Id == 5 ? Rival->GetPlayerState<ASkaldPlayerState>() : Owner;
    Site->ArmyUnits = 35;
    Site->bIsCapital = Id != 4;
    Site->bAtlasRules = true;
    Map->Territories.Add(Site);
  }
  FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  Game->SavedTurnIndex = 0;
  Game->SavedTurnPlayerId = Owner->GetStablePlayerId();
  Game->SavedTurnPhase = ETurnPhase::EndActions;
  Game->bResumeTurns = true;
  if (!TestTrue(TEXT("Restore end phase"), Turns->AttemptResumeSavedTurnState())) return false;
  auto* From = Map->GetTerritoryById(1);
  auto* To = Map->GetTerritoryById(2);
  From->TerritoryName = TEXT("Brell");
  To->TerritoryName = TEXT("Oria");
  From->bIsCapital = To->bIsCapital = false;
  From->AdjacentTerritories = {To};
  To->AdjacentTerritories = {From};
  FSkaldStores Empty;
  TestFalse(TEXT("No boat"), Map->FortifyWithEquipment(From,To,1,Empty));
  SkaldWorks::Stock Dock;
  Dock.Qty[SkaldWorks::Boat] = 1;
  Dock.Qty[SkaldWorks::Ladders] = 1;
  From->Equipment.Write(Dock);
  FSkaldStores TooMuchCargo;
  TooMuchCargo.Write(Dock);
  TestFalse(TEXT("One point cannot escort two tokens"), Map->FortifyWithEquipment(From,To,1,TooMuchCargo));
  TestEqual(TEXT("Rejected cargo preserves origin"), From->ArmyUnits, 35);
  TestEqual(TEXT("Rejected cargo leaves ferry"), SkaldSea::Boats(From), 1);
  TestFalse(TEXT("Cannot invent trips"), Map->FortifyWithEquipment(From,To,21,Empty));
  TArray<ATerritory*> Route;
  TestFalse(TEXT("Reverse requires own ferry"), Map->FindTransportPath(To,From,Route,20,0));
  auto* Inland = Map->GetTerritoryById(4);
  From->AdjacentTerritories.Add(Inland);
  Inland->AdjacentTerritories = {From,To};
  To->AdjacentTerritories.Add(Inland);
  TestTrue(TEXT("Alternate inland path"), Map->FindTransportPath(From,To,Route,21,0));
  TestEqual(TEXT("Alternate has two legs"), Route.Num(), 3);
  From->AdjacentTerritories = {To};
  To->AdjacentTerritories = {From};
  Inland->AdjacentTerritories.Reset();
  TestTrue(TEXT("Full ferry"), Map->FortifyWithEquipment(From,To,20,Empty));
  TestTrue(TEXT("Ferry usable again"), Map->FortifyWithEquipment(From,To,1,Empty));
  TestEqual(TEXT("Boat remains"),SkaldSea::Boats(From),1);
  From->TerritoryName = TEXT("Frayton");
  To->TerritoryName = TEXT("Killbrooke");
  From->AdjacentTerritories.Reset();
  To->AdjacentTerritories.Reset();
  const int32 Before = To->ArmyUnits;
  From->Relics.Held = 4;
  FSkaldStores Cargo;
  Cargo.Artifacts = 4;
  TestTrue(TEXT("Delayed crossing"), Map->FortifyWithEquipment(From,To,10,Cargo));
  TestEqual(TEXT("Three legal actions"),Owner->Campaign.EndActions.Num(),3);
  TestEqual(TEXT("No instant delivery"),To->ArmyUnits,Before);
  TestEqual(TEXT("Capacity relocated"),SkaldSea::Boats(From),0);
  TestEqual(TEXT("Manifest"),Owner->Campaign.Fleet.Points,10);
  TestEqual(TEXT("Relic removed from port"), From->Relics.Held, 0);
  TestEqual(TEXT("Relic travels with fleet"), Owner->Campaign.Fleet.Cargo.Artifacts, 4);
  TestFalse(TEXT("No fourth action or second departure"), Map->FortifyWithEquipment(From,To,1,Empty));
  // Resume the rival's end phase in this controlled fixture, then execute the
  // normal next-turn opening and attack transition on the travelling seat.
  Game->SavedTurnPlayerId = Rival->GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId();
  Game->SavedTurnPhase = ETurnPhase::EndActions;
  Game->bResumeTurns = true;
  if (!TestTrue(TEXT("Restore rival end phase"), Turns->AttemptResumeSavedTurnState())) return false;
  Turns->AdvanceTurn();
  const int32 Die = Owner->Campaign.Fleet.Die;
  if (!TestTrue(TEXT("One authoritative D10"), Die >= 1 && Die <= 10)) return false;
  const int32 Survivors = 10 - SkaldSea::Loss(Die, 10);
  TestEqual(TEXT("Exact attrition"), Owner->Campaign.Fleet.Points, Survivors);
  TestEqual(TEXT("Still at sea during reinforcement"), To->ArmyUnits, Before);
  Active->SetTurnManager(Turns);
  Rival->SetTurnManager(Turns);
  const int32 Grant = Owner->DeployableUnits;
  Active->ServerAutoDeploy(Owner->Campaign.Turn-1, false);
  TestEqual(TEXT("Stale automatic grant rejected"), Owner->DeployableUnits, Grant);
  Active->ServerAutoDeploy(Owner->Campaign.Turn, false);
  if (!TestEqual(TEXT("Reserve allocated"), Owner->DeployableUnits, 0)) return false;
  Turns->BeginAttackPhase();
  TestEqual(TEXT("Friendly landing once"), To->ArmyUnits, Before + Survivors);
  TestEqual(TEXT("Relic delivered"), To->Relics.Held, 4);
  TestEqual(TEXT("Boat delivered"), SkaldSea::Boats(To), 1);
  TestEqual(TEXT("Fleet cleared"), Owner->Campaign.Fleet.Points, 0);
  Turns->ResolveLanding();
  TestEqual(TEXT("Duplicate landing ignored"), To->ArmyUnits, Before + Survivors);
  Active->ServerScuttle(To->TerritoryID, Owner->Campaign.Turn, 1);
  TestEqual(TEXT("No scuttling during Attack"), SkaldSea::Boats(To), 1);
  Turns->AdvancePhase();
  Rival->ServerScuttle(To->TerritoryID, Rival->GetPlayerState<ASkaldPlayerState>()->Campaign.Turn, 1);
  TestEqual(TEXT("Rival cannot scuttle"), SkaldSea::Boats(To), 1);
  Active->ServerScuttle(To->TerritoryID, Owner->Campaign.Turn, 1);
  TestEqual(TEXT("Legal scuttle removes one boat"), SkaldSea::Boats(To), 0);
  Active->ServerScuttle(To->TerritoryID, Owner->Campaign.Turn, 1);
  TestEqual(TEXT("Duplicate scuttle rejected"), SkaldSea::Boats(To), 0);
  TestEqual(TEXT("Scuttle spends no end action"), Owner->Campaign.EndActions.Num(), 0);
  return true;
}
#endif
#endif
