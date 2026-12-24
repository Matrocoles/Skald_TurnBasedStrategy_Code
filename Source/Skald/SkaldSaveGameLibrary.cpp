#include "SkaldSaveGameLibrary.h"
#include "FourArmies.h"
#include "CampaignSea.h"
#include "Kismet/GameplayStatics.h"
#include "SkaldSaveGame.h"
#include "SkaldLogging.h"

namespace {
const TCHAR* PreviousSaveSuffix = TEXT(".previous");
}

bool USkaldSaveGameLibrary::SaveSkaldGame(USkaldSaveGame *SaveGameObject,
                                          const FString &SlotName,
                                          int32 UserIndex) {
  if (SlotName.IsEmpty() || SlotName.EndsWith(PreviousSaveSuffix)) {
    return false;
  }
  if (!SaveGameObject) {
    SaveGameObject = Cast<USkaldSaveGame>(
        UGameplayStatics::CreateSaveGameObject(USkaldSaveGame::StaticClass()));
    if (!SaveGameObject) {
      return false;
    }
  }

  SaveGameObject->SaveName = SlotName;
  SaveGameObject->SaveDate = FDateTime::Now();
  SaveGameObject->SaveDateUtc = FDateTime::UtcNow();
  SaveGameObject->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion;

  TArray<uint8> NewBytes;
  if (!UGameplayStatics::SaveGameToMemory(SaveGameObject, NewBytes)) {
    return false;
  }

  TArray<uint8> PreviousBytes;
  const FString PreviousSlot = SlotName + PreviousSaveSuffix;
  if (UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex)) {
    if (!UGameplayStatics::LoadDataFromSlot(PreviousBytes, SlotName, UserIndex)) {
      return false;
    }
    const USkaldSaveGame* Previous = Cast<USkaldSaveGame>(
        UGameplayStatics::LoadGameFromMemory(PreviousBytes));
    if (Previous && (Previous->SaveSchemaVersion > USkaldSaveGame::CurrentSchemaVersion ||
                     Previous->bFourArmiesRoster != SaveGameObject->bFourArmiesRoster)) {
      return false;
    }
    if (Previous &&
        !UGameplayStatics::SaveDataToSlot(PreviousBytes, PreviousSlot, UserIndex)) {
      return false;
    }
  }

  if (UGameplayStatics::SaveDataToSlot(NewBytes, SlotName, UserIndex)) {
    return true;
  }
  if (!PreviousBytes.IsEmpty()) {
    UGameplayStatics::SaveDataToSlot(PreviousBytes, SlotName, UserIndex);
  }
  return false;
}

USkaldSaveGame *USkaldSaveGameLibrary::LoadSkaldGame(const FString &SlotName,
                                                     int32 UserIndex) {
  USkaldSaveGame *LoadedGame = Cast<USkaldSaveGame>(
      UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
  if (!LoadedGame && UGameplayStatics::DoesSaveGameExist(SlotName + PreviousSaveSuffix, UserIndex)) {
    LoadedGame = Cast<USkaldSaveGame>(
        UGameplayStatics::LoadGameFromSlot(SlotName + PreviousSaveSuffix, UserIndex));
    if (LoadedGame) {
      UE_LOG(LogSkald, Warning, TEXT("Recovered the previous save for slot %s"), *SlotName);
    }
  }
  if (LoadedGame) {
    LoadedGame->SaveName = SlotName;
    if (LoadedGame->SaveDateUtc == FDateTime()) {
      LoadedGame->SaveDateUtc = LoadedGame->SaveDate;
    }
    if (LoadedGame->SaveSchemaVersion == 0) {
      LoadedGame->SaveSchemaVersion = 1;
    }
  }
  return LoadedGame;
}

bool USkaldSaveGameLibrary::HasSkaldSave(const FString& SlotName, int32 UserIndex) {
  return UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex) ||
         UGameplayStatics::DoesSaveGameExist(SlotName + PreviousSaveSuffix, UserIndex);
}

bool USkaldSaveGameLibrary::ValidateMatchSnapshot(const USkaldSaveGame& Save, FText& OutError) {
  if (Save.SaveSchemaVersion < 0 || Save.SaveSchemaVersion > USkaldSaveGame::CurrentSchemaVersion) {
    OutError = NSLOCTEXT("SkaldSave", "Schema", "This save uses an unsupported format.");
    return false;
  }
  if (Save.bFourArmiesRoster != SkaldArmies::Enabled()) {
    OutError = NSLOCTEXT("SkaldSave", "RosterMode", "Open this save in the roster mode used to create it.");
    return false;
  }

  OutError = NSLOCTEXT("SkaldSave", "Invalid", "This save contains incomplete or inconsistent match data.");
  if (Save.Players.IsEmpty() || Save.Territories.IsEmpty()) {
    return false;
  }

  TSet<int32> PlayerIds;
  TSet<int32> EligibleIds;
  for (const FPlayerSaveStruct& Player : Save.Players) {
    if (Player.PlayerID <= 0 || PlayerIds.Contains(Player.PlayerID) || Player.Resources < 0 ||
        Player.DeployableUnits < INDEX_NONE) {
      return false;
    }
    PlayerIds.Add(Player.PlayerID);
    if (!Player.IsEliminated) {
      EligibleIds.Add(Player.PlayerID);
    }
  }

  int32 PendingRollOwner = 0;
  int32 PendingSite = 0;
  bool NeedsBoardRoll = false;
  int32 Discovered = 0;
  TSet<int32> TerritoryIds;
  for (const FS_Territory& Territory : Save.Territories) {
    if (Territory.TerritoryID <= 0 || TerritoryIds.Contains(Territory.TerritoryID) ||
        Territory.ArmyUnits < 0 ||
        (Territory.OwnerPlayerID > 0 && !PlayerIds.Contains(Territory.OwnerPlayerID)) ||
        (Territory.CapitalOwner > 0 && !PlayerIds.Contains(Territory.CapitalOwner))) {
      return false;
    }
    if (!Territory.Equipment.Read().Valid(Territory.IsCapital)) return false;
    const auto& Relics = Territory.Relics;
    const int32 Local = Relics.Held | Relics.Retired;
    if (Territory.Equipment.Artifacts || !SkaldRelics::Valid(Local) ||
        (Relics.Held & Relics.Retired) || (Discovered & Local) ||
        Relics.Attempts < 0 || Relics.Attempts > 2 || (Relics.bDiscovered && !Relics.Attempts) ||
        (Territory.IsCapital && Relics.Attempts)) return false;
    Discovered |= Local;
    const auto& Unrest = Territory.Unrest;
    if (Unrest.DueTurn < 0 || Unrest.Die < 0 || Unrest.Die > 6 ||
        Unrest.BoardDie < 0 || Unrest.BoardDie > 6 ||
        (Unrest.bNeutral && Territory.OwnerPlayerID > 0) ||
        (Unrest.bNewNeutral && !Unrest.bNeutral) ||
        (Unrest.DueTurn && (Territory.OwnerPlayerID <= 0 || Unrest.bCleared)) ||
        (Unrest.bNeutral && (Unrest.NeutralFaction == ESkaldFaction::None ||
                            Unrest.NeutralFaction > ESkaldFaction::Ravpack))) return false;
    if (Unrest.Die) {
      if (PendingRollOwner || !Unrest.DueTurn || Unrest.Adjustment < -3 || Unrest.Adjustment > 4 ||
          Unrest.Die + Unrest.Adjustment > 2 || (Territory.IsCapital && Unrest.BoardDie != 0)) return false;
      PendingRollOwner = Territory.OwnerPlayerID;
      PendingSite = Territory.TerritoryID;
      NeedsBoardRoll = !Territory.IsCapital && !Unrest.BoardDie;
    }
    TerritoryIds.Add(Territory.TerritoryID);
  }

  for (const auto &Player : Save.Players) {
    const auto &Fleet = Player.Campaign.Fleet;
    if (!Fleet.Points) {
      if (Fleet.Die || Fleet.From || Fleet.To || Fleet.Cargo.Artifacts || !Fleet.Cargo.Counts.IsEmpty()) return false;
      continue;
    }
    auto FindPort = [&](int32 Id) {
      return Save.Territories.FindByPredicate([Id](const FS_Territory& T){ return T.TerritoryID == Id; });
    };
    const auto *From = FindPort(Fleet.From);
    const auto *To = FindPort(Fleet.To);
    if (Player.IsEliminated || Player.Campaign.Version != 1 || !From || !To ||
        SkaldSea::Classify(TCHAR_TO_UTF8(*From->TerritoryName), TCHAR_TO_UTF8(*To->TerritoryName)) != SkaldSea::Route::Ocean ||
        Fleet.Die < 0 || Fleet.Die > 11 || !Fleet.Cargo.Read().Fits(Fleet.Points) ||
        Fleet.Cargo.Read().Qty[SkaldWorks::Boat] < SkaldSea::Required(Fleet.Points) ||
        !SkaldRelics::Valid(Fleet.Cargo.Artifacts) || (Fleet.Cargo.Artifacts & Discovered)) return false;
    Discovered |= Fleet.Cargo.Artifacts;
  }

  const FSkaldGameFlowSaveData& Flow = Save.GameFlow;
  if (Flow.PendingBattle.FromTerritoryID != 0 || Flow.PendingBattle.TargetTerritoryID != 0 ||
      Flow.PendingBattlePreparation.FromTerritoryID != 0 ||
      Flow.PendingBattlePreparation.TargetTerritoryID != 0) {
    OutError = NSLOCTEXT("SkaldSave", "BattleSnapshot", "This save was made during an unfinished battle.");
    return false;
  }
  const FSkaldCampaignSeat* PublicFate = nullptr;
  const bool bHasOrder = !Flow.TurnOrder.IsEmpty();
  const ETurnPhase Phase = bHasOrder ? Flow.CurrentPhase : Save.SavedTurnPhase;
  for (const auto& Player : Save.Players) {
    const auto& Seat = Player.Campaign;
    if (Seat.Version != 1) continue;
    if (Seat.Turn < 0 || Seat.Turn == MAX_int32 || Seat.EndActions.Num() > SkaldCampaign::BaseActions+1) return false;
    if (Seat.GuildRecipient && !PlayerIds.Contains(Seat.GuildRecipient)) return false;
    if (!Seat.Warband.IsEmpty() && !Seat.RecoveryId.IsValid()) return false;
    if (Seat.RecoveryId.IsValid()==Seat.LastBattle.IsEmpty()) return false;
    if (Seat.bPhysicians && (Seat.Fate()!=16 || Phase!=ETurnPhase::Attack)) return false;
    if (Seat.DeedWindow.IsValid()==Seat.DeedCandidates.IsEmpty()) return false;
    TSet<FGuid> DecisionIds;
    for (const auto& Candidate:Seat.DeedCandidates) {
      if (!Candidate.Identity.IsValid() || DecisionIds.Contains(Candidate.Identity) ||
          Candidate.Profile.IsNone() || Candidate.Cost<=0 || Candidate.Maximum<=0 ||
          Candidate.HP<0 || Candidate.HP>Candidate.Maximum || Candidate.Deeds<0 || Candidate.Deeds>255 ||
          (!Candidate.HP && Candidate.Deeds) || Candidate.PersonalKills<0 ||
          Candidate.ReactionKills<0 || Candidate.ReactionKills>Candidate.PersonalKills ||
          Candidate.Marker<0 || Candidate.Marker>SkaldLegend::Limit) return false;
      DecisionIds.Add(Candidate.Identity);
    }
    TSet<FGuid> LegendIds;
    TSet<FString> LegendNames;
    TSet<int32> ActiveMarkers;
    for (const auto& L:Seat.Legends) {
      const FString Name=L.WarriorName.TrimStartAndEnd().ToLower();
      if (!L.Identity.IsValid() || LegendIds.Contains(L.Identity) || Name.IsEmpty() || Name.Len()>32 ||
          LegendNames.Contains(Name) || L.Marker<1 || L.Marker>SkaldLegend::Limit ||
          L.Faction==ESkaldFaction::None || L.Profile.IsNone() || L.Cost<=0 ||
          L.Survived<1 || L.Survived==MAX_int32 || L.Slain<0 || L.Slain==MAX_int32 ||
          !L.LastEngagement.IsValid() || L.Titles<=0 || L.Titles>255) return false;
      TSet<FGuid> Engagements;
      for (const auto& Entry : L.History) {
        if (!Entry.Battle.IsValid() || Engagements.Contains(Entry.Battle) ||
            Entry.Site<0 || Entry.PersonalKills<0 || Entry.Deeds<0 || Entry.Deeds>255 ||
            (Entry.Deeds & ~L.Titles) || (!Entry.bSurvived && Entry.Deeds)) return false;
        Engagements.Add(Entry.Battle);
      }
      if (!L.History.IsEmpty() && L.History.Last().Battle!=L.LastEngagement) return false;
      LegendIds.Add(L.Identity);
      LegendNames.Add(Name);
      if (L.bArchived) continue;
      if (ActiveMarkers.Contains(L.Marker) || L.Site<=0) return false;
      ActiveMarkers.Add(L.Marker);
      if (L.bAtSea) {
        const int32 Held=SkaldLegend::Reserved(Seat.Legends,L.Site,false,true);
        if (L.bGuard || L.Site!=Seat.Fleet.To || Held<0 || Held>Seat.Fleet.Points) return false;
      } else {
        const auto* Home=Save.Territories.FindByPredicate([&](const FS_Territory& T){return T.TerritoryID==L.Site;});
        if (!Home || Home->OwnerPlayerID!=Player.PlayerID) return false;
        const int32 Guard=SkaldLegend::Reserved(Seat.Legends,L.Site,true,false);
        const int32 Mobile=SkaldLegend::Reserved(Seat.Legends,L.Site,false,false);
        if (Guard<0 || Guard>(Home->IsCapital ? 10 : 0) || Mobile<0 ||
            int64(Guard)+Mobile>Home->ArmyUnits) return false;
      }
    }
    TSet<FGuid> Members;
    TMap<int32,int64> PaidBySite;
    int32 Carried=0;
    for (const auto& R : Seat.Warband) {
      if (!R.Identity.IsValid() || Members.Contains(R.Identity) || R.Profile.IsNone() ||
          R.Cost<=0 || R.HP<=0 || R.HP>R.Maximum || (R.bStationed && !R.bHold) ||
          !SkaldRelics::Valid(R.Kit) || (Carried & R.Kit)) return false;
      Members.Add(R.Identity);
      Carried |= R.Kit;
      PaidBySite.FindOrAdd(R.Site)+=R.Cost;
      const auto* Location=Save.Territories.FindByPredicate([&](const FS_Territory& T){return T.TerritoryID==R.Site;});
      if (!Location || Location->OwnerPlayerID!=Player.PlayerID) return false;
      if (Phase==ETurnPhase::Attack && (PaidBySite[R.Site]>Location->ArmyUnits ||
          (R.Kit & ~Location->Relics.Held))) return false;
    }
    TSet<FGuid> Reports;
    int32 Replacements=0, Dice=0;
    int64 ReturningPoints=0;
    int32 ReturningKit=0;
    for (const auto& R : Seat.LastBattle) {
      if (!R.Identity.IsValid() || Reports.Contains(R.Identity) || R.Profile.IsNone() || R.Cost<=0 ||
          R.Maximum<=0 || R.HP<0 || R.HP>R.Maximum || R.FirstRoll<0 || R.FirstRoll>10 ||
          R.Replacement<0 || R.Replacement>10 ||
          (R.FirstRoll!=0)!=SkaldMarch::Eligible(R.HP,R.Maximum,R.bHurt)) return false;
      Reports.Add(R.Identity);
      if (R.FirstRoll) ++Dice;
      if (R.Replacement && (!R.FirstRoll || Seat.Fate()!=16 || Seat.bPhysicians || ++Replacements>1)) return false;
      if (R.bAtSea) {
        ReturningPoints+=R.Cost;
        if (!R.bWithdrew || !R.HP || Seat.Fleet.To!=R.Site || Members.Contains(R.Identity) ||
            (ReturningKit & R.Kit) || (R.Kit & ~Seat.Fleet.Cargo.Artifacts)) return false;
        ReturningKit|=R.Kit;
      }
      if (Seat.bPhysicians && R.HP>0 && !R.bAtSea && !Seat.Warband.ContainsByPredicate([&](const FSkaldWarrior& M) {
         return M.Identity==R.Identity && M.HP==R.HP && M.Maximum==R.Maximum &&
                M.Cost==R.Cost && M.Profile==R.Profile && M.Site==R.Site;
      })) return false;
    }
    if (ReturningPoints && (ReturningPoints!=Seat.Fleet.Points ||
        ReturningKit!=Seat.Fleet.Cargo.Artifacts)) return false;
    if (Seat.bPhysicians && !Dice) return false;
    if (Seat.Fleet.Die==11 && Seat.OrderFate()!=28) return false;
    if (Seat.AmnestySite && (Player.PlayerID!=PendingRollOwner || Seat.AmnestySite!=PendingSite)) return false;
    if (NeedsBoardRoll && Player.PlayerID==PendingRollOwner && !Seat.AmnestySite) return false;
    if ((Seat.bUsedAmnesty || Seat.AmnestySite) && Seat.Fate()!=10) return false;
    if (Seat.AmnestySite && (Seat.bUsedAmnesty || Phase!=ETurnPhase::Revolt)) return false;
    if (Seat.FateHistory.IsEmpty()) {
      if (Seat.FateRound || Seat.GuildRecipient) return false;
    } else if (Seat.FateRound<2 || Seat.FateRound-1<Seat.FateHistory.Num() ||
               Seat.FateRound<Seat.Turn || Seat.FateRound>Seat.Turn+int32(!Seat.bOpensRound) ||
               !SkaldFate::Valid(Seat.FateHistory) || (Seat.Fate()!=11 && Seat.GuildRecipient)) return false;
    if (PublicFate && (PublicFate->FateHistory!=Seat.FateHistory ||
        PublicFate->FateRound!=Seat.FateRound || PublicFate->GuildRecipient!=Seat.GuildRecipient)) return false;
    PublicFate = &Seat;
    bool UsedBonus=false;
    for (const auto& Order : Seat.EndActions) {
      if (Order.bBuiltLadders && !Order.bEngineering) return false;
      if (Order.bFateBonus) {
        if (UsedBonus || !SkaldFate::Grants(Seat.OrderFate(),Order.FateKind())) return false;
        UsedBonus=true;
      }
    }
    if (Seat.EndActions.Num()>SkaldCampaign::BaseActions && !UsedBonus) return false;
    TSet<int32> UsedCapitals;
    if (!SkaldRelics::Valid(Seat.EligibleRelics) || (Seat.EligibleRelics & ~Discovered)) return false;
    if (Seat.bChoosingRelics) {
      if (!Seat.EligibleRelics || PendingRollOwner || Phase != ETurnPhase::Revolt) return false;
      int32 Present = 0;
      for (const auto& T : Save.Territories) {
        if (T.OwnerPlayerID != Player.PlayerID) continue;
        if (T.Unrest.DueTurn && T.Unrest.DueTurn <= Seat.Turn) return false;
        if (T.IsCapital) Present |= T.Relics.Held;
      }
      if (Seat.EligibleRelics & ~Present) return false;
    }
    int32 Locked = 0;
    for (const auto& Action : Seat.EndActions) {
      if (!TerritoryIds.Contains(Action.TerritoryID) || !Action.Cargo.Read().Fits(Action.Points)) return false;
      const int32 Items = Action.Discovery | Action.Cargo.Artifacts;
      if (!SkaldRelics::Valid(Items) || (Items & ~Discovered) || (Locked & Items) ||
          (Action.Cargo.Artifacts && Action.Points <= 0) || Action.BeforeArrival < INDEX_NONE) return false;
      Locked |= Items;
      if (Action.bOcean) {
        if (Action.bEngineering || Action.Points || Action.SearchDie || Items || !Action.Cargo.Counts.IsEmpty() ||
            Action.RarityDie || Action.TableDie || Action.Rerolls || Action.BeforeArrival != INDEX_NONE) return false;
        continue;
      }
      if (Action.SearchDie) {
        if (Action.bEngineering || Action.Points || Action.SearchDie < 1 || Action.SearchDie > 4 ||
            Action.Rerolls < 0 || Action.BeforeArrival != INDEX_NONE) return false;
        if (Action.SearchDie == 4 || (Seat.OrderFate()==22 && Action.SearchDie==3)) {
          const bool Major = Action.RarityDie <= 3;
          if (Action.RarityDie < 1 || Action.RarityDie > 10 || Action.TableDie < 1 ||
              Action.TableDie > (Major ? 6 : 7) ||
              Action.Discovery != SkaldRelics::Bit(Major ? (Action.TableDie-1)/2 : Action.TableDie+2)) return false;
        } else if (Action.Discovery || Action.RarityDie || Action.TableDie || Action.Rerolls) return false;
        continue;
      }
      if (Action.Discovery || Action.RarityDie || Action.TableDie || Action.Rerolls) return false;
      if (!Action.bEngineering) {
        if (Action.Points <= 0) return false;
        continue;
      }
      // Old turns may refer to a capital subsequently lost to another seat.
      const auto* Site = Save.Territories.FindByPredicate([&](const FS_Territory& T) {
        return T.TerritoryID == Action.TerritoryID;
      });
      if (Action.Points || !Site || !Site->IsCapital || UsedCapitals.Contains(Action.TerritoryID)) return false;
      UsedCapitals.Add(Action.TerritoryID);
    }
  }
  if (Phase > ETurnPhase::EndActions) {
    return false;
  }
  TSet<int32> TurnIds;
  for (const FSkaldTurnParticipantSaveData& Participant : Flow.TurnOrder) {
    if (!PlayerIds.Contains(Participant.PlayerId) || TurnIds.Contains(Participant.PlayerId)) {
      return false;
    }
    TurnIds.Add(Participant.PlayerId);
  }
  if (Flow.bTurnsStarted || Save.bTurnsStarted) {
    if (bHasOrder && !Flow.TurnOrder.IsValidIndex(Flow.ActiveTurnIndex)) {
      return false;
    }
    const int32 ActiveId = bHasOrder ? Flow.TurnOrder[Flow.ActiveTurnIndex].PlayerId
                                    : Save.SavedTurnPlayerID;
    if (PendingRollOwner && (Phase != ETurnPhase::Revolt || ActiveId != PendingRollOwner)) return false;
    for (const auto& Player : Save.Players)
      if ((Player.Campaign.bChoosingRelics || Player.Campaign.bPhysicians) && Player.PlayerID != ActiveId) return false;
    if (Phase == ETurnPhase::EndActions) {
      for (const auto& Player : Save.Players) {
        if (Player.PlayerID != ActiveId) continue;
        if (Player.Campaign.Version != 1 || Player.Campaign.Turn < 1) return false;
        for (const auto& Action : Player.Campaign.EndActions) {
          if (!Action.bEngineering && !Action.SearchDie && !Action.Cargo.Artifacts && Action.Cargo.Counts.IsEmpty()) continue;
          const auto* Site = Save.Territories.FindByPredicate([&](const FS_Territory& T) {
            return T.TerritoryID == Action.TerritoryID;
          });
          if (!Site || Site->OwnerPlayerID != ActiveId ||
              ((Action.Discovery | Action.Cargo.Artifacts) & ~Site->Relics.Held) ||
              (Action.SearchDie && (Site->IsCapital || !Site->Relics.Attempts ||
                  (Action.Discovery && !Site->Relics.bDiscovered)))) return false;
        }
      }
    }
    if (!EligibleIds.Contains(ActiveId)) {
      return false;
    }
  }
  OutError = FText::GetEmpty();
  return true;
}
