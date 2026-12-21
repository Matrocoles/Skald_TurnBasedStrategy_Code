#include "TacticalArtifacts.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "FighterPawn.h"
#include "Misc/AutomationTest.h"
#include "Skald_GameState.h"
#include "Skald_GameMode.h"
#include "Skald_GameInstance.h"
#include "Tests/SkaldAutomationTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCarrierTest,"Skald.Battle.Artifacts.Custody",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCarrierTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  auto* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"),World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World,Mode);
  auto* State = World->GetGameState<ASkaldGameState>();
  auto* First = World->SpawnActor<AFighterPawn>();
  auto* Second = World->SpawnActor<AFighterPawn>();
  if (!State || !First || !Second) return false;
  State->ArtifactCells.Init(FIntPoint::ZeroValue,10);
  First->Stats.Health=4;
  First->InitializeMaxHealth(10);
  First->Stats.Health=4;
  First->CarriedKit=SkaldKit::Amulet|SkaldKit::Crown;
  First->ActiveKit=SkaldKit::Amulet;
  First->OnKitActivation(false);
  TestTrue(TEXT("Heal bounded"),First->Stats.Health>4 && First->Stats.Health<=10);
  TestEqual(TEXT("One use"),State->ArtifactSpent,SkaldKit::Amulet);
  First->Stats.Health=0;
  State->DropArtifacts(First);
  TestEqual(TEXT("Both items drop"),State->ArtifactDrops,SkaldKit::Crown|SkaldKit::Amulet);
  TestEqual(TEXT("Cleared"),First->CarriedKit,0);
  Second->InitializeMaxHealth(12);
  Second->Stats.Health=3;
  Second->BeginActivation();
  State->ArtifactCells[9]=Second->GetCurrentCell()+FIntPoint(20,20);
  TestFalse(TEXT("Distant"),Second->PickUpKit(9,1));
  TestEqual(TEXT("No cost on rejection"),Second->GetActionsRemaining(),2);
  State->ArtifactCells[9]=State->ArtifactCells[0]=Second->GetCurrentCell();
  TestTrue(TEXT("Equip"),Second->PickUpKit(9,1));
  TestFalse(TEXT("Duplicate"),Second->PickUpKit(9,1));
  TestEqual(TEXT("One action"),Second->GetActionsRemaining(),1);
  Second->OnKitActivation(false);
  TestEqual(TEXT("Pickup keeps spent state"),Second->Stats.Health,3);
  TestTrue(TEXT("Carry inactive"),Second->PickUpKit(0,0));
  TestEqual(TEXT("Active unchanged"),Second->ActiveKit,SkaldKit::Amulet);
  TestEqual(TEXT("No drops"),State->ArtifactDrops,0);
  State->bSuppressArtifacts=true;
  TestEqual(TEXT("Suppressed"),Second->EffectiveKit(),0);
  TestEqual(TEXT("Still carried"),Second->CarriedKit,SkaldKit::Crown|SkaldKit::Amulet);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldArtifactHitTest,"Skald.Battle.Artifacts.Wounds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldArtifactHitTest::RunTest(const FString&) {
  TArray<FDiceRollOutcome> Outcomes;
  Outcomes.SetNum(3);
  Outcomes[1].bHit=true;
  Outcomes[1].Damage=1;
  Outcomes[2].bHit=Outcomes[2].bCritical=true;
  Outcomes[2].Damage=4;
  const int32 Used=SkaldKit::ResolveWounds(Outcomes,SkaldKit::Ring,SkaldKit::Heart,true,true);
  TestEqual(TEXT("Spend both"),Used,SkaldKit::Ring|SkaldKit::Heart);
  TestEqual(TEXT("Miss"),Outcomes[0].Damage,0);
  TestEqual(TEXT("Net"),Outcomes[1].Damage+Outcomes[2].Damage,5);
  TestTrue(TEXT("Preserve critical"),Outcomes[2].bCritical);
  return true;
}
#endif
