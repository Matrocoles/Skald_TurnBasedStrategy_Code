#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "TotalWarRules.h"
#include "UI/OpeningChoiceWidget.h"
#include "WorldMap.h"
#include "Territory.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Kismet/GameplayStatics.h"

#if !UE_BUILD_SHIPPING
// Run on each local human controller. Never assign replicated values or bypass an RPC.
void ASkaldPlayerController::TickOpeningProbe(float Seconds) {
  static const bool Enabled = FParse::Param(FCommandLine::Get(), TEXT("SkaldOpeningProbe"));
  if (!Enabled || !IsLocalController()) return;
  ProbeDelay -= Seconds;
  if (ProbeDelay > 0.f) return;
  ProbeDelay = .25f;
  auto *Seat = GetPlayerState<ASkaldPlayerState>();
  if (!Seat || Seat->bIsAI) return;
  if (OpeningRollPurpose && bAwaitingStrategicInitiativeRoll) {
    if (ProbePurpose != OpeningRollPurpose || ProbeRound != PendingStrategicInitiativeRound) {
      ProbePurpose = OpeningRollPurpose;
      ProbeRound = PendingStrategicInitiativeRound;
      ProbeRemaining = -1;
      ProbeChoice = false;
      HandleStrategicInitiativeRollRequested();
    }
    return;
  }
  if (OpeningChoice) {
    if (!ProbeChoice) {
      ProbeChoice = true;
      const bool Reverse = FParse::Param(FCommandLine::Get(),TEXT("SkaldReverseChoices"));
      ServerChooseFirst(OpeningChoice->bCampaign, OpeningChoice->bCampaign == Reverse);
    }
    return;
  }
  if (!Seat->bTabletopSetup || ProbePurpose != 1 || !TurnManager ||
      TurnManager->GetCurrentPhase() != ETurnPhase::ArmyPlacement || !IsMyTurn() ||
      Seat->DeployableUnits <= 0 || ProbeRemaining == Seat->DeployableUnits) return;
  auto *Board = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(GetWorld(),AWorldMap::StaticClass()));
  if (!Board) return;
  ATerritory *Best = nullptr;
  int32 Owned = 0;
  for (ATerritory *T : Board->Territories) {
    if (!T || !T->bAtlasRules || T->OwningPlayer != Seat) continue;
    ++Owned;
    if (!Best || T->ArmyUnits < Best->ArmyUnits) Best = T;
  }
  if (Owned != SkaldTotalWar::Holdings || !Best) return;
  ProbeRemaining = Seat->DeployableUnits;
  ServerDeployUnits(Best->TerritoryID,SkaldTotalWar::BatchLimit(ProbeRemaining));
}
#endif
