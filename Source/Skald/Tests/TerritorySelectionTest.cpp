#include "TerritorySelectionTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Territory.h"
#include "Skald_PlayerState.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_TurnManager.h"
#include "Components/PrimitiveComponent.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "WorldMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritorySelectionFlowTest,
                                 "Skald.World.TerritorySelection",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FTerritorySelectionFlowTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  AWorldMap *Map = World->SpawnActor<AWorldMap>();
  ATerritory *Terr = World->SpawnActor<ATerritory>();
  ATerritory *OtherTerr = World->SpawnActor<ATerritory>();
  ATerritorySelectionTestPC *PC =
      World->SpawnActor<ATerritorySelectionTestPC>();
  FString Error;
  ULocalPlayer *LocalPlayer =
      World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
  TestNotNull(TEXT("LocalPlayer"), LocalPlayer);
  if (!LocalPlayer) {
    return false;
  }

  TestNotNull(TEXT("WorldMap"), Map);
  TestNotNull(TEXT("Territory"), Terr);
  TestNotNull(TEXT("Second Territory"), OtherTerr);
  TestNotNull(TEXT("PlayerController"), PC);
  if (!Map || !Terr || !OtherTerr || !PC) {
    World->GetGameInstance()->RemoveLocalPlayer(LocalPlayer);
    return false;
  }

  ASkaldPlayerState* PlayerState = World->SpawnActor<ASkaldPlayerState>();
  if (!TestNotNull(TEXT("PlayerState"), PlayerState)) {
    return false;
  }
  PC->SetPlayer(LocalPlayer);
  PC->PlayerState = PlayerState;
  PlayerState->SetOwner(PC);
  PlayerState->SetPlayerId(1);

  Terr->TerritoryID = 99;
  Terr->OwningPlayer = PlayerState;
  Map->RegisterTerritory(Terr);
  OtherTerr->TerritoryID = 123;
  Map->RegisterTerritory(OtherTerr);

  ASkaldGameMode* GameMode = World->SpawnActor<ASkaldGameMode>();
  ATurnManager* TurnManager = World->SpawnActor<ATurnManager>();
  if (!TestNotNull(TEXT("GameMode"), GameMode) ||
      !TestNotNull(TEXT("TurnManager"), TurnManager)) {
    return false;
  }
  Skald::Tests::AttachGameModeToWorld(World, GameMode);
  ASkaldGameState* GameState = GameMode->GetGameState<ASkaldGameState>();
  if (!TestNotNull(TEXT("GameState"), GameState)) {
    return false;
  }
  GameState->AddPlayerState(PlayerState);
  TurnManager->RegisterController(PC);
  TurnManager->StartTurns(PC);

  UPrimitiveComponent *Mesh = Terr->FindComponentByClass<UPrimitiveComponent>();
  TestNotNull(TEXT("Mesh component"), Mesh);
  if (!Mesh) {
    World->GetGameInstance()->RemoveLocalPlayer(LocalPlayer);
    return false;
  }

  Terr->HandleClicked(Mesh, EKeys::LeftMouseButton);

  TestTrue(TEXT("ServerSelectTerritory called"), PC->bServerSelectCalled);
  TestEqual(TEXT("SelectedTerritory updated"), Map->SelectedTerritory, Terr);

  const int32 RemotePlayerId = 4242;
  Map->SelectTerritory(OtherTerr, false, RemotePlayerId);
  TestEqual(TEXT("Remote selection cached"),
            Map->GetSelectionForPlayer(RemotePlayerId), OtherTerr);
  TestEqual(TEXT("Local selection unaffected by remote player"),
            Map->SelectedTerritory, Terr);

  Map->SelectTerritory(nullptr, false, RemotePlayerId);
  TestNull(TEXT("Remote deselection cleared cache"),
           Map->GetSelectionForPlayer(RemotePlayerId));

  PlayerState->SetSelectedTerritory(nullptr);
  TestNull(TEXT("Replicated deselection clears the local map cache"), Map->GetLocalSelection());
  TestNull(TEXT("Replicated deselection clears per-player selection"), Map->GetSelectionForPlayer(PlayerState->GetStablePlayerId()));
  TestNull(TEXT("Replicated deselection clears highlighted territory"), Map->SelectedTerritory);

  GameState->SetActivePlayerId(RemotePlayerId);
  Map->SelectTerritory(OtherTerr, false, RemotePlayerId);
  TestEqual(TEXT("Active remote selection is visible"), Map->SelectedTerritory, OtherTerr);
  Map->SelectTerritory(nullptr, false, RemotePlayerId);
  TestNull(TEXT("Active remote deselection clears displayed selection"), Map->SelectedTerritory);
  GameState->SetActivePlayerId(PlayerState->GetStablePlayerId());

  OtherTerr->bPrintedAnchor = true;
  PC->SetTurnManager(TurnManager);
  PC->bServerSelectCalled = false;
  TestTrue(TEXT("Foreign printed holding supports deployment inspection"), PC->IsPrintedForeignDeploymentInspection(OtherTerr));
  PC->RequestSelectTerritory(OtherTerr);
  TestFalse(TEXT("Foreign inspection does not request server selection"), PC->bServerSelectCalled);
  TestNull(TEXT("Foreign inspection preserves no authoritative deployment target"), PlayerState->GetSelectedTerritory());
  TestTrue(TEXT("Foreign holding shows local inspection"), OtherTerr->IsSelectionVisibleToLocalPlayer());
  PC->RequestSelectTerritory(nullptr);
  TestFalse(TEXT("Closing inspection clears local visual"), OtherTerr->IsSelectionVisibleToLocalPlayer());

  World->GetGameInstance()->RemoveLocalPlayer(LocalPlayer);
  return true;
}
#endif  // WITH_AUTOMATION_TESTS
#endif  // defined(WITH_AUTOMATION_TESTS)
