#include "SkaldSaveGame.h"
#include "CampaignRevolt.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "FighterDataLibrary.h"
#include "SkaldSaveGameLibrary.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "Skald_AIController.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRevoltSaveTest,
    "Skald.Campaign.Revolt.SaveMidChoice",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRevoltSaveTest::RunTest(const FString&) {
  auto *Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.CurrentPhase = ETurnPhase::Revolt;
  Save->Territories.SetNum(2);
  auto &Roll = Save->Territories[0].Unrest;
  Roll.Die = 3;
  Roll.DueTurn = 2;
  Roll.Adjustment = -1;
  Roll.BoardDie = 6;
  auto &Independent = Save->Territories[1].Unrest;
  Independent.bNeutral = Independent.bNewNeutral = true;
  Independent.NeutralFaction = ESkaldFaction::Orc;
  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Write"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto *Restored = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!TestNotNull(TEXT("Read"), Restored) ||
      !TestEqual(TEXT("Territories"), Restored->Territories.Num(), 2)) return false;
  TestTrue(TEXT("Opening phase"), Restored->GameFlow.CurrentPhase == ETurnPhase::Revolt);
  const auto &Saved = Restored->Territories[0].Unrest;
  TestTrue(TEXT("No reroll"), Saved.DueTurn == 2 && Saved.Die == 3 && Saved.Adjustment == -1 && Saved.BoardDie == 6);
  auto &Neutral = Restored->Territories[1];
  TestTrue(TEXT("Retain faction"), Neutral.Unrest.NeutralFaction == ESkaldFaction::Orc);
  Neutral.ArmyUnits = 0;
  SkaldRevolt::EndNeutralTurn(Neutral.Unrest, Neutral.ArmyUnits, MAX_int32);
  TestEqual(TEXT("Skip creation turn"), Neutral.ArmyUnits, 0);
  SkaldRevolt::EndNeutralTurn(Neutral.Unrest, Neutral.ArmyUnits, MAX_int32);
  TestEqual(TEXT("Grow on following seat"), Neutral.ArmyUnits, 1);
  return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRevoltRosterDataTest,
    "Skald.Campaign.Revolt.LocalRosterCosts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRevoltRosterDataTest::RunTest(const FString&) {
  for (int32 Index = 1; Index <= int32(ESkaldFaction::Ravpack); ++Index) {
    const auto Faction = ESkaldFaction(Index);
    const auto Definitions = UFighterDataLibrary::GetFightersForFaction(nullptr, Faction);
    if (!TestTrue(TEXT("Faction has local fighter data"), Definitions.Num() > 0)) continue;
    for (int32 Budget = 1; Budget <= 120; ++Budget) {
      TArray<int32> Picks;
      if (!TestTrue(FString::Printf(TEXT("Faction %d budget %d exact selection"), Index, Budget),
                    SkaldRevolt::FullRoster(Definitions, Budget, Picks))) continue;
      int32 Cost = 0;
      for (int32 Pick : Picks) {
        if (!TestTrue(TEXT("Legal fighter index"), Definitions.IsValidIndex(Pick))) continue;
        TestTrue(TEXT("Faction matches roster"), Definitions[Pick].Faction == Faction);
        Cost += Definitions[Pick].Stats.ArmyCost;
      }
      TestEqual(TEXT("Full budget"), Cost, Budget);
    }
  }
  return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRevoltRestoreAndContinueTest,
    "Skald.Campaign.Revolt.RestoreAndContinue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRevoltRestoreAndContinueTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, Mode);
  auto* Human = World->SpawnActor<ASkaldPlayerController>();
  auto* Rival = World->SpawnActor<ASkaldPlayerController>();
  for (auto* PC : {Human, Rival}) {
    auto* PS = World->SpawnActor<ASkaldPlayerState>();
    PC->PlayerState = PS;
    PS->SetOwner(PC);
    PS->SetPlayerId(PC == Human ? 101 : 102);
  }

  auto* Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.bTurnsStarted = true;
  Save->GameFlow.CurrentPhase = ETurnPhase::Revolt;
  Save->GameFlow.TurnNumber = 3;
  Save->GameFlow.RoundNumber = 2;
  for (int32 Id : {501, 502}) {
    Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = Id;
    Save->Controllers.AddDefaulted_GetRef().PlayerId = Id;
    auto& PS = Save->Players.AddDefaulted_GetRef();
    PS.PlayerID = Id;
    PS.Faction = Id == 501 ? ESkaldFaction::Human : ESkaldFaction::Orc;
    PS.DeployableUnits = 0;
    PS.Campaign.Version = 1;
    PS.Campaign.Turn = Id == 501 ? 2 : 1;
    PS.Campaign.bOpensRound = Id == 501;
  }
  auto AddSite = [&](int32 Id, int32 Owner, int32 Points, bool Capital) -> FS_Territory& {
    auto& Site = Save->Territories.AddDefaulted_GetRef();
    Site.TerritoryID = Id;
    Site.OwnerPlayerID = Owner;
    Site.ArmyUnits = Points;
    Site.IsCapital = Capital;
    Site.bAtlasRules = true;
    return Site;
  };
  auto& Rolled = AddSite(1,501,5,false);
  Rolled.AdjacentIDs = {2};
  Rolled.Unrest.DueTurn = 2;
  Rolled.Unrest.Die = 1;
  Rolled.Unrest.Adjustment = 0;
  Rolled.Unrest.BoardDie = 3;
  AddSite(2,501,12,true).AdjacentIDs = {1,3,5,6};
  AddSite(3,501,6,false).Unrest.DueTurn = 2;
  AddSite(4,502,10,true);
  AddSite(5,501,1,false).AdjacentIDs = {2};
  auto& Empty = AddSite(6,0,0,false);
  Empty.AdjacentIDs = {2};
  Empty.Unrest.bNeutral = Empty.Unrest.bNewNeutral = true;
  Empty.Unrest.NeutralFaction = ESkaldFaction::Dwarf;
  FText Error;
  if (!TestTrue(TEXT("Valid mid-revolt snapshot"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error))) return false;
  const FString Slot = TEXT("Automation_Revolt_") + FGuid::NewGuid().ToString();
  if (!TestTrue(TEXT("Write disposable save"), USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0))) return false;
  auto* Loaded = USkaldSaveGameLibrary::LoadSkaldGame(Slot, 0);
  UGameplayStatics::DeleteGameInSlot(Slot, 0);
  if (!TestNotNull(TEXT("Read disposable save"), Loaded)) return false;

  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  Game->LoadedSaveGame = Loaded;
  if (!Mode->HasActorBegunPlay()) Mode->DispatchBeginPlay();
  FSkaldGameModeAutomationAccessor::RegisterPlayer(Mode, Human);
  FSkaldGameModeAutomationAccessor::RegisterPlayer(Mode, Rival);
  auto* Map = World->SpawnActor<AWorldMap>();
  for (int32 Id=1; Id<=6; ++Id) {
    auto* Site = World->SpawnActor<ATerritory>();
    Site->TerritoryID = Id;
    Map->Territories.Add(Site);
  }
  FSkaldGameModeAutomationAccessor::TryInitializeWorldAndStart(*Mode);
  auto* Turns = Mode->GetTurnManager();
  if (!TestNotNull(TEXT("Restored turn manager"), Turns)) return false;
  Human = Turns->GetActiveController();
  if (!TestNotNull(TEXT("Restored owner"), Human)) return false;
  auto* Owner = Human->GetPlayerState<ASkaldPlayerState>();
  for (auto* PC : Turns->GetControllers()) if (PC != Human) Rival = PC;
  auto* Regular = Map->GetTerritoryById(1);
  auto* Capital = Map->GetTerritoryById(2);
  auto* Loyal = Map->GetTerritoryById(3);
  auto* EmptyNeutral = Map->GetTerritoryById(6);
  TestNull(TEXT("Save was consumed"), Game->LoadedSaveGame);
  TestEqual(TEXT("Restored revolt phase"), Turns->GetCurrentPhase(), ETurnPhase::Revolt);
  TestEqual(TEXT("Restored campaign turn"), Owner->Campaign.Turn, 2);
  TestEqual(TEXT("Income withheld"), Owner->DeployableUnits, 0);
  TestEqual(TEXT("Stored die"), Regular->Unrest.Die, 1);
  TestEqual(TEXT("Stored board"), Regular->Unrest.BoardDie, 3);
  Turns->ChooseRevolt(Human,1,2,ESkaldFaction::None);
  TestEqual(TEXT("Cannot reroll resolved check"), Regular->Unrest.Die, 1);
  Turns->ChooseRevolt(Human,1,2,ESkaldFaction::Dwarf);
  TestFalse(TEXT("Owner cannot select revolutionaries"), Turns->HasPendingBattlePreparation());
  Turns->ChooseRevolt(Rival,1,2,ESkaldFaction::Dwarf);
  if (!TestTrue(TEXT("Revolt battle prepared"), Turns->HasPendingBattlePreparation())) return false;
  const auto Pending = Turns->GetPendingBattlePreparation();
  TestTrue(TEXT("Internal revolt payload"), Pending.bRevolt && !Pending.IsCapitalAttack);
  TestEqual(TEXT("No external attacker"), Pending.FromTerritoryID, Pending.TargetTerritoryID);
  TestEqual(TEXT("Rounded revolutionary budget"), Pending.ArmyCountSent, 3);
  TestEqual(TEXT("Full defending budget"), Pending.DefenderArmyCount, 5);
  TestEqual(TEXT("Chosen faction"), Pending.AttackerFaction, ESkaldFaction::Dwarf);

  const int32 DestinationBefore = Capital->ArmyUnits;
  Human->ServerRequestRetreat();
  Human->ServerConfirmRetreatDestination(2);
  TestTrue(TEXT("Withdrew to adjacent friendly capital"), Capital->ArmyUnits == DestinationBefore + 5);
  TestTrue(TEXT("Neutral ownership, no reward to commander"), Regular->Unrest.bNeutral && Regular->OwningPlayer == nullptr);
  TestEqual(TEXT("Revolutionary points retained"), Regular->ArmyUnits, 3);
  TestEqual(TEXT("No reinforcement before remaining check"), Owner->DeployableUnits, 0);
  Turns->SetRevoltTestRoll(3,6,3);
  Turns->ChooseRevolt(Human,3,2,ESkaldFaction::None);
  TestTrue(TEXT("Unsuccessful revolt marked cleared"), Loyal->Unrest.bCleared && !Loyal->Unrest.DueTurn);
  Skald::Tests::TickAutomationTimers(*World, 25, .25f);
  TestEqual(TEXT("Reinforcement follows all checks"), Turns->GetCurrentPhase(), ETurnPhase::Reinforcement);
  TestEqual(TEXT("Post-revolt floor grant"), Owner->DeployableUnits, 1);
  Human->ServerDeployUnits(2, 1);
  Human->EndPhase();
  const int32 SourceBefore = Capital->ArmyUnits;
  Human->ServerHandleAttack(2,6,1,false);
  TestTrue(TEXT("Empty neutral conquered without combat"), EmptyNeutral->OwningPlayer == Owner && !Turns->HasPendingBattlePreparation());
  TestEqual(TEXT("Committed source point removed"), Capital->ArmyUnits, SourceBefore-1);
  TestEqual(TEXT("Occupation recorded"), EmptyNeutral->ArmyUnits, 1);
  TestEqual(TEXT("Neutral capture schedules new check"), EmptyNeutral->Unrest.DueTurn, 3);
  Human->EndPhase();
  Human->EndTurn();
  TestEqual(TEXT("No neutral growth on creation turn"), Regular->ArmyUnits, 3);
  auto* Opponent = Rival->GetPlayerState<ASkaldPlayerState>();
  Rival->ServerDeployUnits(4,Opponent->DeployableUnits);
  Rival->EndPhase();
  Rival->EndPhase();
  Turns->FateTestCard = 30;
  Rival->EndTurn();
  TestEqual(TEXT("Neutral growth on following turn"), Regular->ArmyUnits, 4);

  auto* Example = World->SpawnActor<ATerritory>();
  Example->OwningPlayer = Opponent;
  Example->Unrest.ClearedOwner = Owner->GetStablePlayerId();
  Example->Unrest.ClearedTurn = Owner->Campaign.Turn - 1;
  Example->RecordConquest(Owner);
  TestTrue(TEXT("Immediate opponent recapture exempt"), Example->Unrest.bCleared && Example->Unrest.DueTurn == 0);
  Example->OwningPlayer = Opponent;
  Example->Unrest.ClearedOwner = Owner->GetStablePlayerId();
  Example->Unrest.ClearedTurn = Owner->Campaign.Turn - 2;
  Example->RecordConquest(Owner);
  TestEqual(TEXT("Late recapture not exempt"), Example->Unrest.DueTurn, Owner->Campaign.Turn+1);

  Turns->SetRevoltTestRoll(6,6,3);
  Turns->ChooseRevolt(Human,6,3,ESkaldFaction::None);
  Skald::Tests::TickAutomationTimers(*World, 25, .25f);
  Human->ServerDeployUnits(2,Owner->DeployableUnits);
  Human->EndPhase();
  Human->ServerHandleAttack(2,1,5,false);
  if (!TestTrue(TEXT("Populated neutral prepares ordinary battle"), Turns->HasPendingBattlePreparation())) return false;
  const auto NeutralBattle = Turns->GetPendingBattlePreparation();
  TestTrue(TEXT("Neutral defender payload"), NeutralBattle.bNeutralDefence && !NeutralBattle.bRevolt);
  TestEqual(TEXT("Neutral defender strength"), NeutralBattle.DefenderArmyCount, 4);
  TestEqual(TEXT("Opposite player commands neutral"), NeutralBattle.DefenderPlayerID, Opponent->GetStablePlayerId());
  TestEqual(TEXT("Neutral faction retained"), NeutralBattle.DefenderFaction, ESkaldFaction::Dwarf);
  Rival->ServerRequestRetreat();
  TestTrue(TEXT("Neutral command cannot withdraw"), Turns->HasPendingBattlePreparation() && Regular->Unrest.bNeutral);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRevoltAICommanderTest,
    "Skald.Campaign.Revolt.AICommanderCapital",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRevoltAICommanderTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, Mode);
  auto* GS = Mode->GetGameState<ASkaldGameState>();
  auto* Turns = World->SpawnActor<ATurnManager>();
  auto* Human = World->SpawnActor<ASkaldPlayerController>();
  auto* AI = World->SpawnActor<ASkaldAIController>();
  ASkaldPlayerState* Owner = nullptr;
  for (ASkaldPlayerController* PC : {Human, static_cast<ASkaldPlayerController*>(AI)}) {
    auto* PS = World->SpawnActor<ASkaldPlayerState>();
    PC->PlayerState = PS;
    PS->SetOwner(PC);
    PS->SetPlayerId(PC == Human ? 101 : 202);
    PS->Faction = PC == Human ? ESkaldFaction::Human : ESkaldFaction::Orc;
    PS->bIsAI = PC == AI;
    PS->Campaign.Version = 1;
    if (PC == Human) Owner = PS;
    GS->AddPlayerState(PS);
    Turns->RegisterController(PC);
  }
  auto* Map = World->SpawnActor<AWorldMap>();
  auto* Capital = World->SpawnActor<ATerritory>();
  auto* Friend = World->SpawnActor<ATerritory>();
  auto* Enemy = World->SpawnActor<ATerritory>();
  Capital->TerritoryID = 1;
  Friend->TerritoryID = 2;
  Enemy->TerritoryID = 3;
  Capital->OwningPlayer = Friend->OwningPlayer = Owner;
  Enemy->OwningPlayer = AI->GetPlayerState<ASkaldPlayerState>();
  Capital->ArmyUnits = 14;
  Enemy->ArmyUnits = 10;
  Friend->ArmyUnits = 1;
  Capital->bIsCapital = Enemy->bIsCapital = true;
  Capital->bAtlasRules = Friend->bAtlasRules = Enemy->bAtlasRules = true;
  Capital->AdjacentTerritories = {Friend, Enemy};
  Friend->AdjacentTerritories = {Capital};
  Enemy->AdjacentTerritories = {Capital};
  Capital->Unrest.DueTurn = 1;
  Map->Territories = {Capital,Friend,Enemy};
  FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode,Map,Turns);
  Turns->SetRevoltTestRoll(1,1,3);
  Turns->StartTurns(Human);
  TestEqual(TEXT("Revolt precedes income"), Turns->GetCurrentPhase(), ETurnPhase::Revolt);
  Turns->ChooseRevolt(Human,1,1,ESkaldFaction::None);
  Skald::Tests::TickAutomationTimers(*World, 12, .25f);
  if (!TestTrue(TEXT("AI rival chose an eligible faction"), Turns->HasPendingBattlePreparation())) return false;
  const auto Battle = Turns->GetPendingBattlePreparation();
  TestTrue(TEXT("Revolt commanded by AI"), Battle.bRevolt && Battle.bAttackerIsAI);
  TestTrue(TEXT("No external siege"), !Battle.IsCapitalAttack);
  TestEqual(TEXT("Capital town board"), Battle.RevoltBoardDie, 0);
  TestEqual(TEXT("Reserve whole garrison"), Battle.RevoltGarrison, 10);
  TestEqual(TEXT("Capital strength includes full garrison"), Battle.ArmyCountSent, 7);
  TestEqual(TEXT("No defender deduction"), Capital->ArmyUnits, 14);
  Human->ServerRequestRetreat();
  Human->ServerConfirmRetreatDestination(2);
  TestEqual(TEXT("Only regulars move"), Friend->ArmyUnits, 5);
  TestTrue(TEXT("Town still contested"), Turns->HasPendingBattlePreparation() && !Capital->Unrest.bNeutral);
  const auto Remaining = Turns->GetPendingBattlePreparation();
  TestTrue(TEXT("Original revolt retained"), Remaining.bRevolt && Remaining.ArmyCountSent == 7 &&
      Remaining.DefenderArmyCount == 10 && Remaining.AttackerFaction == Battle.AttackerFaction);
  Human->ServerRequestRetreat();
  Human->ServerConfirmRetreatDestination(2);
  TestTrue(TEXT("Garrison cannot leave on repeat request"), Capital->OwningPlayer == Owner &&
      Capital->ArmyUnits == 10 && Friend->ArmyUnits == 5 && Turns->HasPendingBattlePreparation());
  TestEqual(TEXT("No grant while battle pending"), Owner->DeployableUnits, 0);
  return true;
}
#endif
#endif
