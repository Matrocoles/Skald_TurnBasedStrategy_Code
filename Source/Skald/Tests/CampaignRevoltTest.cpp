#include "SkaldSaveGame.h"
#include "CampaignRevolt.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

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
#endif
