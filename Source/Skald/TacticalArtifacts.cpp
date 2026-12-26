#include "TacticalArtifacts.h"
#include "ArtifactCatalogue.h"
#include "ChampionRules.h"
#include "Skald_GameState.h"
#include "Skald_GameInstance.h"
#include "Skald_PlayerController.h"
#include "FighterPawn.h"
#include "Engine/World.h"
#include "GridBattleManager.h"

namespace {
ASkaldGameState* KitState(const AFighterPawn* Pawn) {
  return Pawn && Pawn->GetWorld() ? Pawn->GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
}
void ChangeKit(AFighterPawn* Unit, int32 Mask) {
  const int32 Before = Unit->EffectiveKit();
  Unit->ActiveKit = Mask & Unit->CarriedKit;
  Unit->ReservedKit &= Unit->ActiveKit;
  // The legacy movement/pathfinding code reads replicated Movement directly.
  Unit->Stats.Movement += 2 * (int32(!!(Unit->EffectiveKit() & SkaldKit::Move)) -
                               int32(!!(Before & SkaldKit::Move)));
  Unit->ForceNetUpdate();
}
}

void ASkaldGameState::BeginArtifactPlanning(const FS_BattlePayload& Payload) {
  auto* GI = GetGameInstance<USkaldGameInstance>();
  if (!HasAuthority() || !GI || !GI->GridBattleManager) return;
  BattleFate = Payload.BattleFate;
  bSuppressArtifacts = BattleFate==21;
  ForceNetUpdate();
  ArtifactPlanning = ArtifactSpent = ArtifactDrops = 0;
  ArtifactReserve = 0;
  GI->ArtifactsLeftAtOrigin = 0;
  GetWorldTimerManager().ClearTimer(ArtifactDeadline);
  ArtifactCells.Init(FIntPoint::ZeroValue, 10);
  ArtifactNotice.Reset();
  SetBattleRoundState(0, ESkaldFaction::None, 0, 0, true);
  const bool bHasArtifacts = (Payload.AttackingArtifacts | Payload.DefendingArtifacts) != 0;
  if (!bHasArtifacts && !SkaldChampions::Enabled()) {
    GI->GridBattleManager->StartRound();
    return;
  }
  const auto Units = GI->GridBattleManager->GetInitiativeOrderSnapshot();
  int32 Slot = 0;
  for (auto* Unit : Units) Unit->BattleSlot = ++Slot;
  if (!bHasArtifacts) {
    GI->GridBattleManager->StartRound();
    return;
  }
  for (bool AttackSide : {true,false}) {
    const int32 Items = AttackSide ? Payload.AttackingArtifacts : Payload.DefendingArtifacts;
    if (!Items) continue;
    TArray<AFighterPawn*> Team;
    for (auto* Unit : Units)
      if (Unit->bIsAttacker == AttackSide && Unit->IsAlive()) Team.Add(Unit);
    if (Team.IsEmpty()) continue;
    if (!GI->GridBattleManager->IsSideControlledByAI(AttackSide))
      ArtifactPlanning |= AttackSide ? 1 : 2;
    for (int32 I=0; I<10; ++I) {
      const int32 Flag = SkaldKit::Bit(I);
      if (!(Items & Flag)) continue;
      AFighterPawn* Best = nullptr;
      int32 BestScore = MIN_int32;
      for (auto* Unit : Team) {
        if (AttackSide && Payload.Marching.IsValidIndex(Unit->CampaignIndex) &&
            (Payload.Marching[Unit->CampaignIndex].Kit & Flag)) {
          Best=Unit;
          break;
        }
        const int32 Score = ((Unit->ActiveKit & SkaldKit::Conflicts(Flag)) ? -10000 : 0)
            + ((Flag & SkaldKit::Armour) ? Unit->Stats.Health : Unit->Stats.AttackDice)
            + ((Flag == SkaldKit::Gloves && Unit->GetAttackType()==EFighterAttackType::Melee) ? 50 : 0);
        if (Score > BestScore) { Best = Unit; BestScore = Score; }
      }
      Best->CarriedKit |= Flag;
      if (!(Best->ActiveKit & SkaldKit::Conflicts(Flag))) ChangeKit(Best,Best->ActiveKit|Flag);
    }
  }
  ForceNetUpdate();
  if (!ArtifactPlanning) { FinishArtifactPlanning(); return; }
  GetWorldTimerManager().SetTimer(ArtifactDeadline,this,&ASkaldGameState::FinishArtifactPlanning,45.f,false);
}

void ASkaldGameState::FinishArtifactPlanning() {
  GetWorldTimerManager().ClearTimer(ArtifactDeadline);
  ArtifactPlanning = 0;
  ForceNetUpdate();
  auto* GI = GetGameInstance<USkaldGameInstance>();
  if (!GI || !GI->GridBattleManager || GI->GridBattleManager->GetCurrentRound()!=0 ||
      GI->GridBattleManager->HasBroadcastBattleConclusion()) return;
  GI->ArtifactsLeftAtOrigin = ArtifactReserve & GI->PendingBattle.AttackingArtifacts;
  for (auto* Unit : GI->GridBattleManager->GetInitiativeOrderSnapshot()) {
    if (!Unit->bIsAttacker || !(Unit->CarriedKit & ArtifactReserve)) continue;
    ChangeKit(Unit,Unit->ActiveKit & ~ArtifactReserve);
    Unit->CarriedKit &= ~ArtifactReserve;
  }
  ArtifactReserve = 0;
  GI->GridBattleManager->StartRound();
}

void ASkaldGameState::DropArtifacts(AFighterPawn* Carrier) {
  if (!HasAuthority() || !Carrier || Carrier->IsAlive() || !Carrier->CarriedKit || ArtifactCells.Num()!=10) return;
  for (int32 I=0; I<10; ++I)
    if (Carrier->CarriedKit & SkaldKit::Bit(I)) ArtifactCells[I] = Carrier->GetCurrentCell();
  ArtifactDrops |= Carrier->CarriedKit;
  ChangeKit(Carrier,0);
  Carrier->CarriedKit = 0;
  ForceNetUpdate();
}

int32 AFighterPawn::EffectiveKit() const {
  const auto* State = KitState(this);
  return State && !State->bSuppressArtifacts ? ActiveKit : 0;
}

int32 AFighterPawn::FateMovement() const {
  const auto* State = KitState(this);
  return State && State->BattleFate==1 && Stats.Movement>0 ? FMath::Max(1,Stats.Movement-1) : Stats.Movement;
}

int32 AFighterPawn::FateRange() const {
  const auto* State = KitState(this);
  return State && State->BattleFate==2 && GetAttackType()==EFighterAttackType::Ranged ?
      FMath::Min(6,int32(Stats.AttackRange)) : Stats.AttackRange;
}

FFighterStats AFighterPawn::KitDisplayStats(bool Melee) const {
  auto Value = Stats;
  Value.Movement = FateMovement();
  Value.AttackRange = FateRange();
  const int32 Mask = EffectiveKit();
  Value.Strength += SkaldKit::Strength(Mask);
  Value.Defence += SkaldKit::Defence(Mask,Melee);
  Value.AttackDice += SkaldKit::Dice(Mask);
  Value.AttackDamage += !!(Mask & SkaldKit::Blade);
  return Value;
}

int32 AFighterPawn::ReadyKit() const {
  const auto* State = KitState(this);
  return State ? EffectiveKit() & ~(State->ArtifactSpent | ReservedKit) : 0;
}

void AFighterPawn::SpendKit(int32 Flag, const FString& Notice) {
  auto* State = KitState(this);
  if (!HasAuthority() || !State || !(ReadyKit() & Flag)) return;
  State->ArtifactSpent |= Flag;
  State->ArtifactNotice = SkaldRelics::TitleFor(Flag) + TEXT("   /   ") + Notice;
  State->ForceNetUpdate();
}

bool AFighterPawn::PickUpKit(int32 Index, int32 Choice) {
  auto* State = KitState(this);
  const int32 Flag = SkaldKit::Bit(Index);
  if (!HasAuthority() || !State || !(State->ArtifactDrops & Flag) || !State->ArtifactCells.IsValidIndex(Index) ||
      !IsAlive() || !IsCurrentlyActive() || IsMoving() || IsResolvingQueuedAttack() ||
      !SkaldKit::Contact(GetFootprintDistanceToCell(State->ArtifactCells[Index])) || !ConsumeAction()) return false;
  State->ArtifactDrops &= ~Flag;
  CarriedKit |= Flag;
  if (Choice == 1) ChangeKit(this,SkaldKit::Equip(ActiveKit,Flag));
  ForceNetUpdate();
  State->ForceNetUpdate();
  return true;
}

void AFighterPawn::OnKitActivation(bool AutoPickup) {
  if (!HasAuthority() || !IsAlive()) return;
  if ((ReadyKit() & SkaldKit::Amulet) && Stats.Health < GetMaxHealth()) {
    auto* GI = GetGameInstance<USkaldGameInstance>();
    const int32 Roll = GI->CombatRandomStream.RandRange(1,6);
    Stats.Health = FMath::Min(Stats.Health+Roll,GetMaxHealth());
    SpendKit(SkaldKit::Amulet,FString::Printf(TEXT("Healing D6   %d"),Roll));
    OnHealthChanged.Broadcast(Stats.Health);
    ForceNetUpdate();
  }
  if (AutoPickup && GetActionsRemaining()>1)
    for (int32 I=0; I<10; ++I)
      if (PickUpKit(I,(ActiveKit & SkaldKit::Conflicts(SkaldKit::Bit(I))) ? 0 : 1)) break;
}

void ASkaldPlayerController::ServerBattleArtifact_Implementation(AFighterPawn* Carrier, int32 Index, int32 Command) {
  auto* Battle = GetBattleManager();
  auto* State = GetWorld()->GetGameState<ASkaldGameState>();
  DetermineControlledBattleSide();
  const int32 Flag = SkaldKit::Bit(Index);
  if (!Flag || !State || !Battle || Battle->HasBroadcastBattleConclusion() ||
      !IsValid(Carrier) || !Carrier->IsAlive() || !IsFriendlyFighter(Carrier)) return;
  const auto Units = Battle->GetInitiativeOrderSnapshot();
  if (!Units.Contains(Carrier)) return;
  const int32 Side = Carrier->bIsAttacker ? 1 : 2;
  if (Command==4 || Command==5) {
    if (State->ArtifactPlanning || Battle->GetActiveFighter()!=Carrier || Battle->IsAwaitingAttackPresentation()) return;
    if (Carrier->PickUpKit(Index,Command==4 ? 1 : 0) && Carrier->GetActionsRemaining()==0 && Battle->GetActiveFighter()==Carrier)
      Battle->FinishActivation(Carrier);
    return;
  }
  if (!(Carrier->CarriedKit & Flag)) return;
  if (Command==3 && (Carrier->ActiveKit & Flag) && (Flag & SkaldKit::Optional)) {
    if (State->ArtifactPlanning && !(State->ArtifactPlanning & Side)) return;
    if (Carrier->IsResolvingQueuedAttack() || Battle->IsAwaitingAttackPresentation()) return;
    Carrier->ReservedKit ^= Flag;
    Carrier->ForceNetUpdate();
    return;
  }
  if (!(State->ArtifactPlanning & Side) || Battle->GetCurrentRound()!=0) return;
  if (Command==6 && Carrier->bIsAttacker) {
    // A landing roster is already at sea; its artifacts cannot return to port.
    if (State->GetActiveBattlePayload().bOceanLanding) return;
    State->ArtifactReserve ^= Flag;
    State->ForceNetUpdate();
  } else if (Command==0) {
    State->ArtifactPlanning &= ~Side;
    State->ForceNetUpdate();
    if (!State->ArtifactPlanning) State->FinishArtifactPlanning();
  } else if (Command==1) {
    const int32 First = Units.IndexOfByKey(Carrier);
    for (int32 Delta=1; Delta<Units.Num(); ++Delta) {
      auto* Next = Units[(First+Delta)%Units.Num()];
      if (Next->bIsAttacker!=Carrier->bIsAttacker || !Next->IsAlive()) continue;
      ChangeKit(Carrier,Carrier->ActiveKit & ~Flag);
      Carrier->CarriedKit &= ~Flag;
      Next->CarriedKit |= Flag;
      if (!(Next->ActiveKit & SkaldKit::Conflicts(Flag))) ChangeKit(Next,Next->ActiveKit|Flag);
      Next->ForceNetUpdate();
      break;
    }
  } else if (Command==2) {
    ChangeKit(Carrier,Carrier->ActiveKit & Flag ? Carrier->ActiveKit & ~Flag : SkaldKit::Equip(Carrier->ActiveKit,Flag));
  }
}
