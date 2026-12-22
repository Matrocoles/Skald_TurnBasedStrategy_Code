#include "TacticalArtifacts.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "FighterPawn.h"
#include "Misc/AutomationTest.h"
#include "Skald_GameState.h"
#include "Skald_GameMode.h"
#include "Skald_GameInstance.h"
#include "GridBattleManager.h"
#include "GridOverlayActor.h"
#include "GridOverlayComponent.h"
#include "UObject/UnrealType.h"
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
  State->BattleFate=21;
  TestEqual(TEXT("Suppressed"),Second->EffectiveKit(),0);
  TestEqual(TEXT("Still carried"),Second->CarriedKit,SkaldKit::Crown|SkaldKit::Amulet);
  State->bSuppressArtifacts=false;
  Second->Stats.Movement=5;
  Second->Stats.AttackRange=9;
  Second->SetAttackType(EFighterAttackType::Ranged);
  State->BattleFate=1;
  TestEqual(TEXT("Winter effective movement"),Second->FateMovement(),4);
  TestEqual(TEXT("Winter preserves printed movement"),Second->Stats.Movement,5);
  Second->Stats.Movement=1;
  TestEqual(TEXT("Winter minimum movement"),Second->FateMovement(),1);
  State->BattleFate=2;
  TestEqual(TEXT("Mist effective ranged attack"),Second->FateRange(),6);
  TestEqual(TEXT("Mist preserves printed range"),Second->Stats.AttackRange,9);
  Second->SetAttackType(EFighterAttackType::Melee);
  TestEqual(TEXT("Mist leaves melee alone"),Second->FateRange(),9);
  State->BattleFate=0;
  State->ArtifactDrops=SkaldKit::Blade;
  State->ArtifactCells[1]=Second->GetCurrentCell();
  Second->BeginActivation();
  Second->OnKitActivation(true);
  TestEqual(TEXT("AI picks up a compatible nearby item"),Second->ActiveKit,SkaldKit::Amulet|SkaldKit::Blade);
  TestEqual(TEXT("AI pickup consumes one action"),Second->GetActionsRemaining(),1);
  TestEqual(TEXT("AI pickup removes drop"),State->ArtifactDrops,0);
  // A genuinely new engagement is initialized independently from the old roster.
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  if (!TestNotNull(TEXT("Game instance"),Game)) return false;
  auto* Manager = NewObject<UGridBattleManager>(Game);
  Game->GridBattleManager = Manager;
  TArray<FFighter> Attackers, Defenders;
  Attackers.AddDefaulted(); Defenders.AddDefaulted();
  Attackers[0].Faction = ESkaldFaction::Human;
  Attackers[0].Stats.Health = 5;
  Defenders[0].Faction = ESkaldFaction::Orc;
  Defenders[0].Stats.Health = 5;
  Manager->InitBattle(Attackers,Defenders);
  auto* FreshAttacker = World->SpawnActor<AFighterPawn>();
  auto* FreshDefender = World->SpawnActor<AFighterPawn>();
  if (!FreshAttacker || !FreshDefender) return false;
  FreshAttacker->Faction = ESkaldFaction::Human;
  FreshDefender->Faction = ESkaldFaction::Orc;
  FreshAttacker->Stats.Health = FreshDefender->Stats.Health = 5;
  Manager->RegisterFighter(FreshAttacker,true);
  Manager->RegisterFighter(FreshDefender,false);
  State->bSuppressArtifacts = true;
  State->BattleFate = 21;
  State->ArtifactReserve = SkaldKit::Crown;
  State->ArtifactDrops = SkaldKit::Blade;
  State->ArtifactPlanning = 1;
  Game->ArtifactsLeftAtOrigin = SkaldKit::Crown;
  State->BeginArtifactPlanning(FS_BattlePayload{});
  TestEqual(TEXT("Next battle clears Fate"),State->BattleFate,0);
  TestFalse(TEXT("Next battle clears suppression"),State->bSuppressArtifacts);
  TestEqual(TEXT("New battle clears spent items"),State->ArtifactSpent,0);
  TestEqual(TEXT("New battle clears unclaimed drops"),State->ArtifactDrops,0);
  TestEqual(TEXT("New battle clears planning"),State->ArtifactPlanning,0);
  TestEqual(TEXT("New battle clears reserved items"),State->ArtifactReserve,0);
  TestEqual(TEXT("New battle clears origin mask"),Game->ArtifactsLeftAtOrigin,0);
  TestTrue(TEXT("Fresh roster has no kit"), !FreshAttacker->CarriedKit && !FreshDefender->CarriedKit &&
      !FreshAttacker->EffectiveKit() && !FreshDefender->EffectiveKit());

  // Exercise the real disengage command on a grid with two engaging enemies.
  auto* GridActor = World->SpawnActor<AGridOverlayActor>();
  auto* ExtraEnemy = World->SpawnActor<AFighterPawn>();
  const auto* CellProperty = FindFProperty<FStructProperty>(AFighterPawn::StaticClass(), TEXT("CurrentCell"));
  if (!GridActor || !ExtraEnemy || !CellProperty) return false;
  if (!GridActor->HasActorBegunPlay()) GridActor->DispatchBeginPlay();
  auto* Grid = GridActor->FindComponentByClass<UGridOverlayComponent>();
  if (!Grid) return false;
  ExtraEnemy->Faction = ESkaldFaction::Orc;
  ExtraEnemy->Stats.Health = 5;
  Manager->RegisterFighter(ExtraEnemy,false);
  const FIntPoint Start(10,10), Exit(8,10), EnemyOne(10,11), EnemyTwo(11,10);
  *CellProperty->ContainerPtrToValuePtr<FIntPoint>(FreshAttacker)=Start;
  *CellProperty->ContainerPtrToValuePtr<FIntPoint>(FreshDefender)=EnemyOne;
  *CellProperty->ContainerPtrToValuePtr<FIntPoint>(ExtraEnemy)=EnemyTwo;
  Grid->SetOccupied(Start,true);
  Grid->SetOccupied(EnemyOne,true);
  Grid->SetOccupied(EnemyTwo,true);
  FreshAttacker->Stats.Movement=4;
  FreshAttacker->MovementSpeed=0.f;
  FreshAttacker->BeginActivation();
  FreshAttacker->bIsEngaged=true;
  int32 Seed=0;
  for (; Seed<10000; ++Seed) {
    FRandomStream Probe(Seed);
    const int32 A=Probe.RandRange(1,6), B=Probe.RandRange(1,6), C=Probe.RandRange(1,6);
    if (A<4 && B>=4 && C>=4) break;
  }
  if (!TestTrue(TEXT("Disengage fixture seed found"),Seed<10000)) return false;
  Game->CombatRandomStream.Initialize(Seed);
  TestFalse(TEXT("One failed enemy check defeats the entire action"),FreshAttacker->TryDisengageToCell(Exit));
  TestEqual(TEXT("Failed check consumes one action"),FreshAttacker->GetActionsRemaining(),1);
  TestEqual(TEXT("Failed check keeps original cell"),FreshAttacker->GetCurrentCell(),Start);
  FreshAttacker->CarriedKit=FreshAttacker->ActiveKit=SkaldKit::Boots;
  Game->CombatRandomStream.Initialize(Seed);
  TestTrue(TEXT("Boots reroll permits exit when all checks pass"),FreshAttacker->TryDisengageToCell(Exit));
  TestEqual(TEXT("Boots used once"),State->ArtifactSpent,SkaldKit::Boots);
  TestEqual(TEXT("Successful exit consumes last action"),FreshAttacker->GetActionsRemaining(),0);
  TestEqual(TEXT("Successful exit moves"),FreshAttacker->GetCurrentCell(),Exit);
  Grid->SetOccupied(Exit,false);
  Grid->SetOccupied(Start,true);
  *CellProperty->ContainerPtrToValuePtr<FIntPoint>(FreshAttacker)=Start;
  FreshAttacker->CarriedKit=FreshAttacker->ActiveKit=0;
  FreshAttacker->Faction=ESkaldFaction::Elf;
  FreshAttacker->BeginActivation();
  FreshAttacker->bIsEngaged=true;
  for (Seed=0; Seed<10000; ++Seed) {
    FRandomStream Probe(Seed);
    if (Probe.RandRange(1,6)==3 && Probe.RandRange(1,6)==3) break;
  }
  Game->CombatRandomStream.Initialize(Seed);
  TestTrue(TEXT("Elven Agility accepts two threes"),FreshAttacker->TryDisengageToCell(Exit));
  TestEqual(TEXT("Agility still spends one action"),FreshAttacker->GetActionsRemaining(),1);
  FreshAttacker->Faction=ESkaldFaction::Human;
  FreshAttacker->CarriedKit=FreshAttacker->ActiveKit=SkaldKit::Pendant;
  FreshAttacker->Stats.Movement=3;
  const FIntPoint FarExit(5,10);
  Grid->SetCellDifficult(Exit,true);
  TestEqual(TEXT("Pendant preview can traverse difficult terrain"),FreshAttacker->PreviewMove(FarExit).Block,ESkaldTacticalBlock::None);
  FreshAttacker->MoveToCell(FarExit);
  TestEqual(TEXT("Pendant actual move matches preview"),FreshAttacker->GetCurrentCell(),FarExit);
  TestTrue(TEXT("Pendant use spent"),!!(State->ArtifactSpent & SkaldKit::Pendant));
  TestEqual(TEXT("Pendant does not grant an action"),FreshAttacker->GetActionsRemaining(),0);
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

  Skald::Tests::FScopedAutomationTestWorld Fixture;
  auto* World=Fixture.Get();
  if (!World) return false;
  auto* Mode=World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World,Mode);
  auto* State=World->GetGameState<ASkaldGameState>();
  auto* Game=World->GetGameInstance<USkaldGameInstance>();
  auto* Attacker=World->SpawnActor<AFighterPawn>();
  auto* Ally=World->SpawnActor<AFighterPawn>();
  auto* Defender=World->SpawnActor<AFighterPawn>();
  if (!State || !Game || !Attacker || !Ally || !Defender) return false;
  auto* Manager=NewObject<UGridBattleManager>(Game);
  Game->GridBattleManager=Manager;
  for (auto* Unit : {Attacker,Ally,Defender}) {
    Unit->Stats.Health=10;
    Unit->Stats.AttackDice=2;
    Unit->Stats.AttackDamage=1;
    Unit->Stats.Strength=3;
    Unit->Stats.Defence=3;
    Unit->Faction=Unit==Defender ? ESkaldFaction::Orc : ESkaldFaction::Human;
    Manager->RegisterFighter(Unit,Unit!=Defender);
  }
  Ally->CarriedKit=Ally->ActiveKit=SkaldKit::Crown;
  Attacker->bKitFullAttack=true;
  Attacker->DeclareKitAttack(Defender);
  TestEqual(TEXT("Dominion adds one allied die"),Attacker->PendingAttackAttackerSnapshot.AttackDice,3);
  TestEqual(TEXT("Dominion spent on Crown"),State->ArtifactSpent,SkaldKit::Crown);
  Attacker->DeclareKitAttack(Defender);
  TestEqual(TEXT("Dominion cannot be reused this round"),Attacker->PendingAttackAttackerSnapshot.AttackDice,2);
  State->ArtifactSpent=0;
  Attacker->CarriedKit=Attacker->ActiveKit=SkaldKit::Gloves|SkaldKit::Ring;
  Defender->CarriedKit=Defender->ActiveKit=SkaldKit::Veil;
  Attacker->DeclareKitAttack(Defender);
  TestEqual(TEXT("Gauntlets add a full attack die"),Attacker->PendingAttackAttackerSnapshot.AttackDice,3);
  TestEqual(TEXT("Ring adds Power"),Attacker->PendingAttackAttackerSnapshot.Strength,4);
  TestEqual(TEXT("Whisper melee Armour"),Attacker->PendingAttackDefenderSnapshot.Defence,4);
  TestEqual(TEXT("Whisper ranged Armour"),Defender->KitDisplayStats(false).Defence,5);
  TestEqual(TEXT("Dominion does not stack with ATK artifact"),State->ArtifactSpent,0);
  Attacker->PendingAttackTarget=Defender;
  Attacker->PendingAttackDiceResult.StartingHealth=10;
  Attacker->PendingAttackDiceResult.DiceOutcomes.SetNum(3);
  for (auto& Face : Attacker->PendingAttackDiceResult.DiceOutcomes) { Face.RollValue=1; Face.bHit=false; Face.Damage=0; }
  int32 Seed=0;
  for (; Seed<10000; ++Seed) { FRandomStream Probe(Seed); if (Probe.RandRange(1,6)==6) break; }
  Game->CombatRandomStream.Initialize(Seed);
  Attacker->PrepareKitDamage();
  const auto& Dice=Attacker->PendingAttackDiceResult.DiceOutcomes;
  TestTrue(TEXT("Gauntlet rerolls one failed die into a hit"),Dice[0].bHit && Dice[0].RollValue==6 && !Dice[1].bHit && !Dice[2].bHit);
  TestEqual(TEXT("Gloves and Ring spent"),State->ArtifactSpent,SkaldKit::Gloves|SkaldKit::Ring);
  const int32 RandomAfter=Game->CombatRandomStream.GetCurrentSeed(), DamageAfter=Attacker->PendingAttackDiceResult.TotalDamage;
  Attacker->PrepareKitDamage();
  TestEqual(TEXT("Repeated damage preparation consumes no rolls"),Game->CombatRandomStream.GetCurrentSeed(),RandomAfter);
  TestEqual(TEXT("Repeated preparation does not add damage"),Attacker->PendingAttackDiceResult.TotalDamage,DamageAfter);
  Attacker->CarriedKit=Attacker->ActiveKit=SkaldKit::Blade;
  Defender->CarriedKit=Defender->ActiveKit=SkaldKit::Heart;
  Attacker->DeclareKitAttack(Defender);
  TestEqual(TEXT("Blade adds Power"),Attacker->PendingAttackAttackerSnapshot.Strength,5);
  TestEqual(TEXT("Heart adds Armour"),Attacker->PendingAttackDefenderSnapshot.Defence,5);
  Defender->CarriedKit=Defender->ActiveKit=SkaldKit::Plate;
  TestEqual(TEXT("Breastplate adds Armour"),Defender->KitDisplayStats().Defence,4);
  return true;
}
#endif
