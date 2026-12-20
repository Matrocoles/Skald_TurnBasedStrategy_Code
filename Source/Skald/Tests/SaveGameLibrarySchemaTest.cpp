#include "Misc/AutomationTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS

#include "Kismet/GameplayStatics.h"
#include "SkaldSaveGame.h"
#include "SkaldSaveGameLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldSaveGameLibrarySchemaTest,
                                 "Skald.SaveGame.SchemaAndUtc",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FSkaldSaveGameLibrarySchemaTest::RunTest(const FString &Parameters) {
  USkaldSaveGame *Save = Cast<USkaldSaveGame>(
      UGameplayStatics::CreateSaveGameObject(USkaldSaveGame::StaticClass()));
  TestNotNull(TEXT("Save game object created"), Save);
  if (!Save) {
    return false;
  }

  const FString Slot = FString(TEXT("Automation_SchemaUtc_")) + FGuid::NewGuid().ToString();
  const bool bSaved = USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0);
  TestTrue(TEXT("Save succeeds"), bSaved);
  TestTrue(TEXT("UTC save date populated"), Save->SaveDateUtc != FDateTime());
  TestEqual(TEXT("Schema version written"), Save->SaveSchemaVersion,
            USkaldSaveGame::CurrentSchemaVersion);
  UGameplayStatics::DeleteGameInSlot(Slot, 0);

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldSaveGameIntegrityTest,
                                 "Skald.SaveGame.MatchIntegrity",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FSkaldSaveGameIntegrityTest::RunTest(const FString& Parameters) {
  USkaldSaveGame* Save = NewObject<USkaldSaveGame>();
  FText Error;
  TestFalse(TEXT("An incomplete snapshot is rejected"),
            USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  FPlayerSaveStruct& Player = Save->Players.AddDefaulted_GetRef();
  Player.PlayerID = 7;
  Player.DeployableUnits = 4;
  FS_Territory& Territory = Save->Territories.AddDefaulted_GetRef();
  Territory.TerritoryID = 2;
  Territory.OwnerPlayerID = 7;
  Territory.ArmyUnits = 3;
  Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 7;
  Save->GameFlow.bTurnsStarted = true;
  Save->GameFlow.TurnNumber = 6;
  Save->GameFlow.RoundNumber = 3;
  TestTrue(TEXT("Stable snapshot passes validation"),
           USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Territory.OwnerPlayerID = 99;
  TestFalse(TEXT("Unknown owner is rejected"),
            USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Territory.OwnerPlayerID = 7;
  Player.IsEliminated = true;
  TestFalse(TEXT("Eliminated active player is rejected"),
            USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Player.IsEliminated = false;
  const FPlayerSaveStruct Duplicate = Player;
  Save->Players.Add(Duplicate);
  TestFalse(TEXT("Duplicate players are rejected"),
            USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Save->Players.Pop();
  Save->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion + 1;
  TestFalse(TEXT("Future schema is rejected"),
            USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Save->SaveSchemaVersion = 1;
  TestTrue(TEXT("Compatible schema is accepted"),
           USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));

  const FString Slot = FString(TEXT("Automation_MatchIntegrity_")) + FGuid::NewGuid().ToString();
  TestTrue(TEXT("Initial write succeeds"), USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0));
  Save->Players[0].DeployableUnits = 8;
  TestTrue(TEXT("Replacement write succeeds"), USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0));
  USkaldSaveGame* Replacement = USkaldSaveGameLibrary::LoadSkaldGame(Slot, 0);
  if (TestNotNull(TEXT("Replacement can be read"), Replacement)) {
    TestEqual(TEXT("Replacement budget"), Replacement->Players[0].DeployableUnits, 8);
    TestEqual(TEXT("Turn number"), Replacement->GameFlow.TurnNumber, 6);
    TestEqual(TEXT("Round number"), Replacement->GameFlow.RoundNumber, 3);
  }
  UGameplayStatics::DeleteGameInSlot(Slot, 0);
  USkaldSaveGame* Previous = USkaldSaveGameLibrary::LoadSkaldGame(Slot, 0);
  if (TestNotNull(TEXT("Missing primary recovers the previous version"), Previous)) {
    TestEqual(TEXT("Prior budget survives replacement"), Previous->Players[0].DeployableUnits, 4);
  }
  UGameplayStatics::DeleteGameInSlot(Slot + TEXT(".previous"), 0);
  return true;
}

#endif
#endif
