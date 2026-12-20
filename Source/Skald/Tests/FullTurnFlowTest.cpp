#include "Misc/AutomationTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS
#include "Components/TextBlock.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"
#include "UI/SkaldMainHUDWidget.h"
#include "UObject/UnrealType.h"
#include "WorldMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFullTurnFlowTest, "Skald.Turn.FullFlow",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FSkaldFullTurnFlowTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager *TM = World->SpawnActor<ATurnManager>();
  ASkaldPlayerController *PC = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState *PS = World->SpawnActor<ASkaldPlayerState>();
  AWorldMap *Map = World->SpawnActor<AWorldMap>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("PlayerController"), PC);
  TestNotNull(TEXT("PlayerState"), PS);
  TestNotNull(TEXT("WorldMap"), Map);
  if (!TM || !PC || !PS || !Map) {
    return false;
  }

  ASkaldGameMode* GameMode = World->SpawnActor<ASkaldGameMode>();
  if (!TestNotNull(TEXT("Game mode"), GameMode)) {
    return false;
  }
  Skald::Tests::AttachGameModeToWorld(World, GameMode);
  ASkaldGameState* GameState = GameMode->GetGameState<ASkaldGameState>();
  if (!TestNotNull(TEXT("Game state"), GameState)) {
    return false;
  }
  PC->PlayerState = PS;
  PS->SetPlayerId(1);
  PS->SetOwner(PC);
  GameState->AddPlayerState(PS);
  PC->SetTurnManager(TM);
  TM->RegisterController(PC);

  FString LocalPlayerError;
  ULocalPlayer* LocalPlayer = World->GetGameInstance()->CreateLocalPlayer(0, LocalPlayerError, false);
  if (!TestNotNull(TEXT("Local player"), LocalPlayer)) {
    return false;
  }
  PC->SetPlayer(LocalPlayer);

  USkaldMainHUDWidget *HUD = NewObject<USkaldMainHUDWidget>(PC);
  HUD->SetOwningPlayer(PC);
  HUD->EndingTurnText = NewObject<UTextBlock>(HUD);
  HUD->InitiativeText = NewObject<UTextBlock>(HUD);
  HUD->DeployableUnitsText = NewObject<UTextBlock>(HUD);
  HUD->ResourcesText = NewObject<UTextBlock>(HUD);

  FObjectProperty *HUDProp = FindFProperty<FObjectProperty>(
      ASkaldPlayerController::StaticClass(), TEXT("MainHUD"));
  FObjectProperty *HUDRefProp = FindFProperty<FObjectProperty>(
      ASkaldPlayerController::StaticClass(), TEXT("HUDRef"));
  HUDProp->SetObjectPropertyValue_InContainer(PC, HUD);
  HUDRefProp->SetObjectPropertyValue_InContainer(PC, HUD);

  HUD->OnEngineeringRequested.AddDynamic(
      PC, &ASkaldPlayerController::HandleEngineeringRequested);
  HUD->OnDigTreasureRequested.AddDynamic(
      PC, &ASkaldPlayerController::HandleDigTreasureRequested);
  HUD->OnMoveRequested.AddDynamic(PC,
                                  &ASkaldPlayerController::HandleMoveRequested);

  ATerritory *T1 = World->SpawnActor<ATerritory>();
  ATerritory *T2 = World->SpawnActor<ATerritory>();
  TestNotNull(TEXT("Territory1"), T1);
  TestNotNull(TEXT("Territory2"), T2);
  if (!T1 || !T2) {
    return false;
  }

  T1->TerritoryID = 1;
  T1->bIsCapital = true;
  T1->OwningPlayer = PS;
  T1->bHasTreasure = true;
  T1->ArmyUnits = 5;
  T2->TerritoryID = 2;
  T2->OwningPlayer = PS;
  T2->ArmyUnits = 0;
  T1->AdjacentTerritories = {T2};
  T2->AdjacentTerritories = {T1};
  ASkaldPlayerController* Opponent = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState* OpponentState = World->SpawnActor<ASkaldPlayerState>();
  OpponentState->SetPlayerId(2);
  OpponentState->SetOwner(Opponent);
  Opponent->PlayerState = OpponentState;
  GameState->AddPlayerState(OpponentState);
  TM->RegisterController(Opponent);
  ATerritory* OpponentTerritory = World->SpawnActor<ATerritory>();
  OpponentTerritory->TerritoryID = 3;
  OpponentTerritory->OwningPlayer = OpponentState;
  Map->Territories = {T1, T2, OpponentTerritory};

  PS->Resources = 20;

  // This fixture creates its territories directly, bypassing world startup.
  // Mark startup complete so the normal phase broadcast reaches the HUD.
  FSkaldGameModeAutomationAccessor::SetMatchWorld(*GameMode, Map, TM);
  TM->StartTurns(PC);
  TestEqual(TEXT("Overview order contains both eligible players"), GameState->OverviewTurnOrder.Num(), 2);
  TestEqual(TEXT("Overview begins with the authoritative turn counter"), GameState->OverviewTurnNumber,
            TM->GetStrategicTurnNumber());
  TestEqual(TEXT("Start in reinforcement"), TM->GetCurrentPhase(),
            ETurnPhase::Reinforcement);

  PC->EndPhase(); // to attack
  PC->EndPhase(); // to engineering
  TestEqual(TEXT("Engineering phase"), TM->GetCurrentPhase(),
            ETurnPhase::Engineering);
  HUD->OnTerritoryClickedUI(T1);
  TestEqual(TEXT("Resources after engineering"), PS->Resources, 10);

  PC->EndPhase(); // to treasure
  TestEqual(TEXT("Treasure phase"), TM->GetCurrentPhase(),
            ETurnPhase::Treasure);
  HUD->OnTerritoryClickedUI(T1);
  TestEqual(TEXT("Resources after treasure"), PS->Resources, 15);
  TestFalse(TEXT("Treasure cleared"), T1->bHasTreasure);

  PC->EndPhase(); // to movement
  TestEqual(TEXT("Movement phase"), TM->GetCurrentPhase(),
            ETurnPhase::Movement);
  HUD->OnTerritoryClickedUI(T1);
  HUD->OnTerritoryClickedUI(T2);
  HUD->SubmitMove(T1->TerritoryID, T2->TerritoryID, 2);
  TestEqual(TEXT("Source after move"), T1->ArmyUnits, 3);
  TestEqual(TEXT("Target after move"), T2->ArmyUnits, 2);

  PC->EndPhase(); // to end turn
  TestEqual(TEXT("EndTurn phase"), TM->GetCurrentPhase(), ETurnPhase::EndTurn);
  TestEqual(TEXT("EndingTurn visible"), HUD->EndingTurnText->GetVisibility(),
            ESlateVisibility::Visible);

  PC->EndPhase(); // to revolt
  TestEqual(TEXT("Revolt phase"), TM->GetCurrentPhase(), ETurnPhase::Revolt);
  TestEqual(TEXT("EndingTurn hidden"), HUD->EndingTurnText->GetVisibility(),
            ESlateVisibility::Collapsed);

  PC->EndTurn();
  TestEqual(TEXT("Cycle back to reinforcement"), TM->GetCurrentPhase(),
            ETurnPhase::Reinforcement);
  TestEqual(TEXT("Overview turn counter follows strategic progression"), GameState->OverviewTurnNumber,
            TM->GetStrategicTurnNumber());
  TestEqual(TEXT("Second strategic turn"), GameState->OverviewTurnNumber, 2);

  return true;
}
#endif  // WITH_AUTOMATION_TESTS
#endif  // defined(WITH_AUTOMATION_TESTS)
