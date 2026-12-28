#include "ChampionRules.h"
#include "ArtOfWar.h"
#include "FighterPawn.h"
#include "Engine/World.h"
#include "Skald_PlayerController.h"
#include "UI/BattleHUDWidget.h"
#include "Misc/CommandLine.h"
#include "PlaytestPolicy.h"
#include "Misc/Parse.h"

bool SkaldChampions::Enabled()
{
    static const bool Active=SkaldWar::Enabled() && (SkaldPlaytest::EditorDefault() || FParse::Param(FCommandLine::Get(),TEXT("SkaldChampions")));
    return Active;
}

void UGridBattleManager::StageChampionAttack(AFighterPawn* Source,AFighterPawn* Target,
    const FDiceRollResult& Result,bool Spell,double Distance)
{
    if (!SkaldChampions::Enabled() || bBattleConcluded || !IsValid(Source) || !IsValid(Target) ||
        !Source->HasAuthority() || !Target->HasAuthority() || Source==Target ||
        !InitiativeOrder.Contains(Source) || !InitiativeOrder.Contains(Target)) return;

    const FString Key=Source->GetFighterId().ToString();
    const auto* Card=SkaldPrint::Find(TCHAR_TO_UTF8(*Key));
    if (!Card || !SkaldChampions::Find(TCHAR_TO_UTF8(*Key))) return;

    SkaldChampions::Allocation Hit;
    Hit.Enemy=Source->bIsAttacker!=Target->bIsAttacker;
    Hit.Spell=Spell;
    Hit.Gap=Distance;
    Hit.PrintedRange=Card->Primary.Reach;
    Hit.Before=Result.StartingHealth;
    Hit.After=Result.EndingHealth;
    Hit.Stopped=Result.DiceOutcomes.IsEmpty() || (Result.CoverFace>0 && Result.CoverFace<4);
    for (const auto& Die:Result.DiceOutcomes)
    {
        if (Die.RollValue<1 || Die.RollValue>6) return;
        ++Hit.Dice;
        Hit.Hits+=Die.bHit ? 1 : 0;
        Hit.NaturalSix|=Die.RollValue==6;
    }
    SkaldChampions::Action Pool;
    Pool.Record(ChampionBattle,Source->ChampionState,Target->ChampionState,TCHAR_TO_UTF8(*Key),Hit);
    Pool.ClosePool(Source->ChampionState);
}

void AFighterPawn::FinishChampionInteraction()
{
    if (!HasAuthority() || !SkaldChampions::Enabled()) return;
    const bool WasLocked=!ChampionState.Unlocked();
    if (!ChampionState.Finish()) return;
    ChampionAwards=ChampionState.Earned;
    if (WasLocked) OnRep_ChampionAwards(0);
    ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("[Champions] Authority Profile=%s Faction=%d Slot=%d Side=%d Mask=%d"),
        *FighterId.ToString(),int32(Faction),BattleSlot,int32(bIsAttacker),ChampionAwards);
}

void AFighterPawn::OnRep_ChampionAwards(int32 Previous)
{
    if (!SkaldChampions::Enabled() || !ChampionAwards || !GetWorld()) return;
    if (!HasAuthority())
        UE_LOG(LogTemp,Display,TEXT("[Champions] Replicated Profile=%s Faction=%d Slot=%d Side=%d Mask=%d"),
            *FighterId.ToString(),int32(Faction),BattleSlot,int32(bIsAttacker),ChampionAwards);
    if (Previous || !IsAlive()) return;
    const auto* Profile=SkaldChampions::Find(TCHAR_TO_UTF8(*FighterId.ToString()));
    if (!Profile) return;
    for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=Cast<ASkaldPlayerController>(It->Get());
        if (PC && PC->IsLocalController() && PC->GetBattleHUD())
            PC->GetBattleHUD()->ShowChampionUnlock(this,UTF8_TO_TCHAR(Profile->Name));
    }
}
