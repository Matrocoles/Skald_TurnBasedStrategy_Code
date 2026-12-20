#include "SkaldSaveGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCampaignTurnSaveTest,
    "Skald.Campaign.EndActions.SaveRoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCampaignTurnSaveTest::RunTest(const FString&) {
  auto *Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
  auto &Seat = Save->Players.AddDefaulted_GetRef().Campaign;
  Seat.Version = 1;
  Seat.Turn = 2;
  Seat.bOpensRound = true;
  Seat.AttackTargets.Add(12);
  for (int32 Points : {2, 3}) {
    auto &Transfer = Seat.EndActions.AddDefaulted_GetRef();
    Transfer.TerritoryID = 7;
    Transfer.Points = Points;
  }

  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Serialize campaign"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto *Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!TestNotNull(TEXT("Read campaign"), Loaded) ||
      !TestEqual(TEXT("Seat count"), Loaded->Players.Num(), 1)) return false;
  auto &Restored = Loaded->Players[0].Campaign;
  TestTrue(TEXT("Action phase"), Loaded->GameFlow.CurrentPhase == ETurnPhase::EndActions);
  TestTrue(TEXT("Selected opener"), Restored.bOpensRound);
  TestTrue(TEXT("Attack history"), Restored.AttackTargets.Contains(12));
  TestEqual(TEXT("One remaining action"), SkaldCampaign::Remaining(Restored.EndActions.Num()), 1);
  TestEqual(TEXT("Incoming points locked"), Restored.Fortifiable(7, 7), 2);
  SkaldCampaign::BeginTurn(Restored, [](SkaldCampaign::OpeningStep) {});
  TestEqual(TEXT("Next round"), Restored.Turn, 3);
  TestEqual(TEXT("Fresh budget"), SkaldCampaign::Remaining(Restored.EndActions.Num()), 3);
  TestEqual(TEXT("Old locks cleared"), Restored.Fortifiable(7, 7), 7);
  TestTrue(TEXT("Old targets cleared"), Restored.AttackTargets.IsEmpty());
  return true;
}
#endif
