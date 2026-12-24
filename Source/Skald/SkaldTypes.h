#pragma once

#include "CoreMinimal.h"
#include "CampaignTurn.h"
#include "CampaignArtifacts.h"
#include "CampaignEngineering.h"
#include "CampaignFate.h"
#include "CampaignWarband.h"
#include "CampaignLegends.h"
#include "SkaldTypes.generated.h"

class UTexture2D;

// Keep generated.h last among includes in this header!

// Gameplay-wide constants
namespace SkaldConstants
{
    // Minimum army units required to attack a capital
    static constexpr int32 CapitalAttackArmyRequirement = 10;
}

// Utility helpers for gameplay checks
namespace SkaldHelpers
{
    // Returns true if the given attack meets the capital requirement.
    inline bool MeetsCapitalAttackRequirement(bool bTargetIsCapital, int32 ArmySent)
    {
        return !bTargetIsCapital || ArmySent >= SkaldConstants::CapitalAttackArmyRequirement;
    }
}

UENUM(BlueprintType)
enum class ETurnPhase : uint8
{
    ArmyPlacement UMETA(DisplayName = "Army Placement"),
    Reinforcement UMETA(DisplayName = "Reinforcement"),
    Attack        UMETA(DisplayName = "Attack"),
    Engineering   UMETA(DisplayName = "Engineering"),
    Treasure      UMETA(DisplayName = "Treasure"),
    Movement      UMETA(DisplayName = "Movement"),
    EndTurn       UMETA(DisplayName = "EndTurn"),
    Revolt        UMETA(DisplayName = "Revolt"),
    EndActions    UMETA(DisplayName = "End-of-Turn Actions"),
};

inline bool IsFortificationPhase(ETurnPhase Phase)
{
    return Phase == ETurnPhase::Movement || Phase == ETurnPhase::EndActions;
}

/** Factions a player or fighter can belong to. */
UENUM(BlueprintType)
enum class ETravelStateValidity : uint8
{
    Invalid,
    Partial,
    Complete
};

UENUM(BlueprintType)
enum class ESkaldFaction : uint8
{
    None       UMETA(DisplayName = "None"),
    Human      UMETA(DisplayName = "Human Faction"),
    Orc        UMETA(DisplayName = "Orc Faction"),
    Dwarf      UMETA(DisplayName = "Dwarf Faction"),
    Elf        UMETA(DisplayName = "Elf Faction"),
    LizardFolk UMETA(DisplayName = "Lizard Folk Faction"),
    Undead     UMETA(DisplayName = "Undead Faction"),
    Gnoll      UMETA(DisplayName = "Gnoll Faction"),
    Goblin     UMETA(DisplayName = "Goblin Faction"),
    Empire     UMETA(DisplayName = "IronLegion"),
    Inflicted  UMETA(DisplayName = "The Inflicted"),
    FrogFolk   UMETA(DisplayName = "ToadFolk"),
    Ravpack    UMETA(DisplayName = "Ravpack"),
};

UENUM(BlueprintType)
enum class ESiegeWeapon : uint8
{
    BatteringRam UMETA(DisplayName = "BatteringRam"),
    Trebuchet    UMETA(DisplayName = "Trebuchet"),
    SiegeTower   UMETA(DisplayName = "SiegeTower"),
    Catapult     UMETA(DisplayName = "Catapult"),
};

UENUM(BlueprintType)
enum class EBattleStats : uint8
{
    // Example entries; keep your real ones
    Attack       UMETA(DisplayName = "Attack"),
    Defense      UMETA(DisplayName = "Defense"),
    Speed        UMETA(DisplayName = "Speed"),
    // ...
};

USTRUCT(BlueprintType)
struct SKALD_API FS_ArmyUnit
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 UnitID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 OwnerPlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ArmyUnits = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool HasTreasure = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AssignedSiegeID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsSelected = false;
};

// A campaign fighter is a paid instance, independent of pawn lifetime.
// Site is the current holding. Dead entries live only in the last report.
USTRUCT()
struct SKALD_API FSkaldWarrior
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FGuid Identity;
    UPROPERTY(SaveGame)
    FName Profile;
    UPROPERTY(SaveGame)
    int32 Site = 0;
    UPROPERTY(SaveGame)
    int32 Cost = 0;
    UPROPERTY(SaveGame)
    int32 Maximum = 0;
    UPROPERTY(SaveGame)
    int32 HP = 0;
    UPROPERTY(SaveGame)
    int32 Kit = 0;
    UPROPERTY(SaveGame)
    bool bHold = false;
    UPROPERTY(SaveGame)
    bool bStationed = false;
    UPROPERTY(SaveGame)
    bool bAtSea = false;
    UPROPERTY(SaveGame)
    bool bWithdrew = false;
    UPROPERTY(SaveGame)
    bool bHurt = false;
    UPROPERTY(SaveGame)
    int32 FirstRoll = 0;
    UPROPERTY(SaveGame)
    int32 Replacement = 0;
    // Server-side evidence for one engagement. HP is captured before recovery.
    UPROPERTY(SaveGame)
    int32 PersonalKills = 0;
    UPROPERTY(SaveGame)
    int32 ReactionKills = 0;
    UPROPERTY(SaveGame)
    int32 VictimKit = 0;
    UPROPERTY(SaveGame)
    int32 Deeds = 0;
    UPROPERTY(SaveGame)
    bool bSlewBeast = false;
    UPROPERTY(SaveGame)
    bool bSlewLegend = false;
    UPROPERTY(SaveGame)
    bool bGuard = false;
    UPROPERTY(SaveGame)
    int32 Marker = 0;
};

USTRUCT()
struct SKALD_API FSkaldLegendChoice
{
    GENERATED_BODY()
    UPROPERTY()
    FGuid Identity;
    UPROPERTY()
    FString WarriorName;
};

USTRUCT()
struct SKALD_API FSkaldLegendEngagement
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FGuid Battle;
    UPROPERTY(SaveGame)
    int32 Site = 0;
    UPROPERTY(SaveGame)
    int32 PersonalKills = 0;
    UPROPERTY(SaveGame)
    int32 Deeds = 0;
    UPROPERTY(SaveGame)
    bool bSurvived = false;
};

USTRUCT()
struct SKALD_API FSkaldLegendRecord
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FGuid Identity;
    UPROPERTY(SaveGame)
    FString WarriorName;
    UPROPERTY(SaveGame)
    ESkaldFaction Faction = ESkaldFaction::None;
    UPROPERTY(SaveGame)
    FName Profile;
    UPROPERTY(SaveGame)
    int32 Marker = 0;
    UPROPERTY(SaveGame)
    int32 Cost = 0;
    UPROPERTY(SaveGame)
    int32 Site = 0;
    UPROPERTY(SaveGame)
    bool bGuard = false;
    UPROPERTY(SaveGame)
    bool bAtSea = false;
    UPROPERTY(SaveGame)
    bool bArchived = false;
    UPROPERTY(SaveGame)
    int32 Titles = 0;
    UPROPERTY(SaveGame)
    int32 Survived = 0;
    UPROPERTY(SaveGame)
    int32 Slain = 0;
    UPROPERTY(SaveGame)
    FGuid LastEngagement;
    UPROPERTY(SaveGame)
    TArray<FSkaldLegendEngagement> History;
};

USTRUCT()
struct SKALD_API FSkaldExitRoute
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Site = 0;
    UPROPERTY()
    int32 Capacity = 0;
    UPROPERTY()
    FString Name;
};

USTRUCT()
struct SKALD_API FSkaldWithdrawals
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Attack = 0;
    UPROPERTY()
    int32 Defence = 0;
    UPROPERTY()
    int32 AttackKit = 0;
    UPROPERTY()
    int32 DefenceKit = 0;
};

USTRUCT(BlueprintType)
struct SKALD_API FS_BattlePayload
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FSkaldExitRoute> Exits;
    UPROPERTY()
    FSkaldExitRoute Refuge;
    UPROPERTY()
    FString Settlement;
    UPROPERTY()
    int32 BattleFate = 0;
    UPROPERTY()
    TArray<FSkaldWarrior> Marching;
    UPROPERTY()
    bool bRevolt = false;
    UPROPERTY()
    ESkaldFaction CampaignFaction = ESkaldFaction::None;
    UPROPERTY()
    bool bNeutralDefence = false;
    UPROPERTY()
    int32 RevoltBoardDie = 0;
    /** Included in DefenderArmyCount. Zero outside a player capital uprising. */
    UPROPERTY()
    int32 RevoltGarrison = 0;
    UPROPERTY()
    int32 AttackingArtifacts = 0;
    UPROPERTY()
    int32 DefendingArtifacts = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AttackerPlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DefenderPlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 FromTerritoryID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TargetTerritoryID = 0;

    /** Display name for the territory the attacker is moving from. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString AttackerTerritoryName;

    /** Display name for the territory being defended. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString DefenderTerritoryName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ArmyCountSent = 0;

    /** Defending army’s budget for fighter selection. If zero, fall back to ArmyCountSent. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DefenderArmyCount = 0;

    /** Cached display name for the attacking player when streaming the battle map. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString AttackerDisplayName;

    /** Cached display name for the defending player when streaming the battle map. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString DefenderDisplayName;

    /** Faction the attacker was using on the world map. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESkaldFaction AttackerFaction = ESkaldFaction::None;

    /** Faction the defender was using on the world map. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESkaldFaction DefenderFaction = ESkaldFaction::None;

    /** Optional faction emblem representing the attacker. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TSoftObjectPtr<UTexture2D> AttackerFactionEmblem;

    /** Optional faction emblem representing the defender. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TSoftObjectPtr<UTexture2D> DefenderFactionEmblem;

    /** True when the attacking player was controlled by AI at the time of travel. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool bAttackerIsAI = false;

    /** True when the defending player was controlled by AI at the time of travel. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool bDefenderIsAI = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsCapitalAttack = false;
    UPROPERTY()
    bool bOceanLanding = false;
    // Reserved at origin until battle return. INDEX_NONE for legacy attacks and revolts.
    UPROPERTY()
    int32 AssaultLadderToken = INDEX_NONE;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TArray<int32> AssignedSiegeIDs;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool TreasureFlag = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TurnNumber = 0;

    /** Seed used for deterministic combat resolution. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 RandomSeed = 0;

    /** Overview map name associated with the streamed battle context. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString ReturnMap;
};

inline uint32 GetTypeHash(const FS_BattlePayload& Payload)
{
    uint32 Hash = 0;
    if (Payload.bRevolt || Payload.bNeutralDefence) {
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.bRevolt));
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.CampaignFaction));
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.RevoltBoardDie));
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.RevoltGarrison));
    }
    if (Payload.AttackingArtifacts || Payload.DefendingArtifacts) {
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.AttackingArtifacts));
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.DefendingArtifacts));
    }
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.AttackerPlayerID));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.DefenderPlayerID));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.FromTerritoryID));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.TargetTerritoryID));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.ArmyCountSent));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.DefenderArmyCount));
    Hash = HashCombine(Hash, FCrc::StrCrc32(*Payload.AttackerTerritoryName));
    Hash = HashCombine(Hash, FCrc::StrCrc32(*Payload.DefenderTerritoryName));
    Hash = HashCombine(Hash, FCrc::StrCrc32(*Payload.AttackerDisplayName));
    Hash = HashCombine(Hash, FCrc::StrCrc32(*Payload.DefenderDisplayName));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.AttackerFaction));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.DefenderFaction));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.bAttackerIsAI));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.bDefenderIsAI));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.IsCapitalAttack));
    if (Payload.bOceanLanding) Hash = HashCombine(Hash, ::GetTypeHash(Payload.bOceanLanding));
    if (Payload.AssaultLadderToken != INDEX_NONE)
        Hash = HashCombine(Hash, ::GetTypeHash(Payload.AssaultLadderToken));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.TreasureFlag));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.TurnNumber));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.RandomSeed));
    Hash = HashCombine(Hash, FCrc::StrCrc32(*Payload.ReturnMap));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.AttackerFactionEmblem));
    Hash = HashCombine(Hash, ::GetTypeHash(Payload.DefenderFactionEmblem));

    for (const int32 SiegeId : Payload.AssignedSiegeIDs)
    {
        Hash = HashCombine(Hash, ::GetTypeHash(SiegeId));
    }

    return Hash;
}

USTRUCT(BlueprintType)
struct SKALD_API FBattlePlayerEntry
{
    GENERATED_BODY()

    /** Stable PlayerId for this participant. */
    UPROPERTY(BlueprintReadOnly, EditAnywhere)
    int32 PlayerId = 0;

    /** Display name resolved on the server. */
    UPROPERTY(BlueprintReadOnly, EditAnywhere)
    FString DisplayName;

    /** Faction selected for the pending battle. */
    UPROPERTY(BlueprintReadOnly, EditAnywhere)
    ESkaldFaction Faction = ESkaldFaction::None;

    /** True if the participant is controlled by AI. */
    UPROPERTY(BlueprintReadOnly, EditAnywhere)
    bool bIsAI = false;

    /** Budget assigned for fighter selection. */
    UPROPERTY(BlueprintReadOnly, EditAnywhere)
    int32 PendingArmyBudget = 0;
};

/** Data broadcast to clients when prompting them to prepare for battle. */
USTRUCT(BlueprintType)
struct SKALD_API FPrepareForBattlePromptData {
  GENERATED_BODY()
  UPROPERTY()
  TArray<FSkaldExitRoute> Exits;


  /** Unique ID of the attacking player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 AttackerPlayerID = INDEX_NONE;

  /** Unique ID of the defending player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 DefenderPlayerID = INDEX_NONE;

  /** ID of the territory initiating the attack. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 AttackingTerritoryID = 0;

  /** ID of the territory being attacked. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 DefendingTerritoryID = 0;

  /** Localised display name for the attacking player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  FText AttackerDisplayName;

  /** Localised display name for the defending player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  FText DefenderDisplayName;

  /** Localised title for the attacking territory. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  FText AttackingTerritoryName;

  /** Localised title for the defending territory. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  FText DefendingTerritoryName;

  /** Faction used by the attacking player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  ESkaldFaction AttackerFaction = ESkaldFaction::None;

  /** Faction used by the defending player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  ESkaldFaction DefenderFaction = ESkaldFaction::None;

  /** Optional emblem for the attacking player's faction. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  TSoftObjectPtr<UTexture2D> AttackerFactionEmblem;

  /** Optional emblem for the defending player's faction. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  TSoftObjectPtr<UTexture2D> DefenderFactionEmblem;

  /** Total number of units the attacker committed to the engagement. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 AttackerCommittedArmy = 0;

  /** Number of defending units stationed in the territory when the attack began. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere)
  int32 DefenderArmyCount = 0;
};

/** Snapshot describing which participants have confirmed battle readiness. */
USTRUCT(BlueprintType)
struct SKALD_API FSkaldBattleReadyState {
  GENERATED_BODY()

  /** PlayerID of the attacking participant (INDEX_NONE when not required). */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  int32 AttackerPlayerID = INDEX_NONE;

  /** PlayerID of the defending participant (INDEX_NONE when not required). */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  int32 DefenderPlayerID = INDEX_NONE;

  /** True when the attacking participant has confirmed readiness. */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  bool bAttackerReady = false;

  /** True when the defending participant has confirmed readiness. */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  bool bDefenderReady = false;

  /** Indicates whether the attacking participant is controlled by AI. */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  bool bAttackerIsAI = false;

  /** Indicates whether the defending participant is controlled by AI. */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  bool bDefenderIsAI = false;

  /** Server timestamp (seconds) when this snapshot was last updated. */
  UPROPERTY(BlueprintReadOnly, VisibleAnywhere)
  double LastUpdatedTimeSeconds = 0.0;
};

/** Serialized outcome of a resolved grid battle. */
USTRUCT(BlueprintType)
struct SKALD_API FGridBattleResolution
{
    GENERATED_BODY();

    /** True when this structure holds valid resolution data. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool bValid = false;

    /** Faction that won the battle (None for stalemates). */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESkaldFaction WinningFaction = ESkaldFaction::None;

    /** Player ID of the winning side (-1 for stalemates). */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 WinningPlayerID = -1;

    /** Player ID that now owns the contested territory. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 NewOwnerPlayerID = -1;

    /** Total attacker casualties expressed in army-cost units. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AttackerCasualties = 0;

    /** Total defender casualties expressed in army-cost units. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DefenderCasualties = 0;

    UPROPERTY()
    FSkaldWithdrawals Withdrawals;
    UPROPERTY()
    TArray<FSkaldWarrior> CompanyReport;
    UPROPERTY()
    TArray<FSkaldWarrior> DefenceReport;

    /** Surviving attacker army cost that should garrison the captured territory. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AttackerSurvivorArmyCost = 0;

    /** Surviving defender army cost that remains in the territory. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DefenderSurvivorArmyCost = 0;

    /** Total army cost committed by the attacker when the battle began. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AttackerCommittedArmyCost = 0;

    /** Total army cost committed by the defender when the battle began. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DefenderCommittedArmyCost = 0;

    /** Remaining army at the source territory after casualties. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 SourceArmyRemaining = 0;

    /** Remaining army at the target territory after casualties/application. */
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TargetArmyRemaining = 0;
};

// Empty arrays are valid for pre-Engineering saves and untouched sites.
USTRUCT()
struct SKALD_API FSkaldStores
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    TArray<int32> Counts;
    // Only populated on a movement manifest. Stationary relics live on the site.
    UPROPERTY(SaveGame)
    int32 Artifacts = 0;

    SkaldWorks::Stock Read() const {
        SkaldWorks::Stock Result;
        if (!Counts.IsEmpty() && Counts.Num() != SkaldWorks::Count) {
            Result.Qty[0] = -1;
            return Result;
        }
        for (int32 I = 0; I < Counts.Num(); ++I) Result.Qty[I] = Counts[I];
        return Result;
    }
    void Write(const SkaldWorks::Stock& Value) {
        Counts.Reset();
        Counts.Append(Value.Qty, SkaldWorks::Count);
    }
};

USTRUCT()
struct SKALD_API FSkaldEndAction
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    int32 TerritoryID = 0;
    // Positive for Fortification arrivals, zero for Engineering or Search.
    UPROPERTY(SaveGame)
    int32 Points = 0;
    UPROPERTY(SaveGame)
    bool bEngineering = false;
    UPROPERTY(SaveGame)
    bool bFateBonus = false;
    UPROPERTY(SaveGame)
    bool bBuiltLadders = false;
    SkaldFate::Order FateKind() const {
        using Kind = SkaldFate::Order;
        return bEngineering ? (bBuiltLadders ? Kind::Ladders : Kind::Build) :
            SearchDie ? Kind::Search : Kind::Move;
    }
    UPROPERTY(SaveGame)
    bool bOcean = false;
    UPROPERTY(SaveGame)
    int32 BeforeArrival = INDEX_NONE;
    UPROPERTY(SaveGame)
    int32 SearchDie = 0;
    UPROPERTY(SaveGame)
    int32 RarityDie = 0;
    UPROPERTY(SaveGame)
    int32 TableDie = 0;
    UPROPERTY(SaveGame)
    int32 Rerolls = 0;
    UPROPERTY(SaveGame)
    int32 Discovery = 0;
    UPROPERTY(SaveGame)
    FSkaldStores Cargo;
};

USTRUCT()
struct SKALD_API FSkaldFleet
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    int32 From = 0;
    UPROPERTY(SaveGame)
    int32 To = 0;
    UPROPERTY(SaveGame)
    int32 Points = 0;
    UPROPERTY(SaveGame)
    int32 Die = 0;
    UPROPERTY(SaveGame)
    FSkaldStores Cargo;
};

USTRUCT()
struct SKALD_API FSkaldCampaignSeat
{
    GENERATED_BODY()
    // Zero is reserved for legacy saves. Each seat has its own first turn.
    UPROPERTY(SaveGame)
    int32 Version = 0;
    UPROPERTY(SaveGame)
    int32 Turn = 0;
    UPROPERTY(SaveGame)
    int32 Unplaced = 0;
    UPROPERTY(SaveGame)
    TArray<int32> AttackTargets;
    UPROPERTY(SaveGame)
    bool bOpensRound = false;
    UPROPERTY(SaveGame)
    TArray<FSkaldEndAction> EndActions;
    UPROPERTY(SaveGame)
    TArray<int32> FateHistory;
    UPROPERTY(SaveGame)
    TArray<FSkaldWarrior> Warband;
    UPROPERTY(SaveGame)
    TArray<FSkaldWarrior> LastBattle;
    // Separate from the turn-limited roster. Records never grant additional troops.
    UPROPERTY(SaveGame)
    TArray<FSkaldLegendRecord> Legends;
    UPROPERTY(SaveGame)
    FGuid RecoveryId;
    UPROPERTY(SaveGame)
    bool bPhysicians = false;

    // A server opens this window from settled rows only. Never reconstruct from
    // the last-battle HUD (a declined deed expires with the engagement).
    UPROPERTY(SaveGame)
    FGuid DeedWindow;
    UPROPERTY(SaveGame)
    TArray<FSkaldWarrior> DeedCandidates;

    void ArchiveLegendsOnElimination() {
        for (auto& Legend : Legends) Legend.bArchived=true;
        DeedWindow.Invalidate();
        DeedCandidates.Reset();
    }

    bool ResolveDeeds(const FGuid& Session, ESkaldFaction Side,
                      const TArray<FSkaldLegendChoice>& Choices) {
        if (!Session.IsValid() || Session!=DeedWindow || Choices.Num()>SkaldLegend::Limit ||
            DeedCandidates.IsEmpty()) return false;
        for (const auto& Choice:Choices) {
            const FString Name = Choice.WarriorName.TrimStartAndEnd();
            if (!Choice.Identity.IsValid() || Name.IsEmpty() || Name.Len() > 32) return false;
            for (TCHAR Character : Name)
                if (FChar::IsControl(Character)) return false;
        }
        for (const auto& Legend : Legends)
            if (Legend.History.ContainsByPredicate([&Session](const FSkaldLegendEngagement& Entry) {
                return Entry.Battle == Session;
            })) return false;
        if (!SkaldLegend::Settle(Legends,DeedCandidates,Choices,Session,Side)) return false;
        for (auto& Legend : Legends) {
            if (Legend.LastEngagement != Session) continue;
            const auto* Row = DeedCandidates.FindByPredicate([&Legend](const FSkaldWarrior& Candidate) {
                return Candidate.Identity == Legend.Identity;
            });
            if (!Row) continue;
            auto& Entry = Legend.History.Emplace_GetRef();
            Entry.Battle = Session;
            Entry.Site = Row->Site;
            Entry.PersonalKills = Row->PersonalKills;
            Entry.Deeds = Row->HP > 0 ? Row->Deeds : 0;
            Entry.bSurvived = Row->HP > 0;
        }
        for (auto& Row:Warband) {
            for (const auto& Legend:Legends)
                if (!Legend.bArchived && Legend.Identity==Row.Identity) Row.Marker=Legend.Marker;
        }
        DeedWindow.Invalidate();
        DeedCandidates.Reset();
        return true;
    }

    // These operations only affect markers. The strategic order remains
    // responsible for route, owner, pool, occupation and point transitions.
    bool TransferMarkers(int32 From, bool Embarked, int32 Available, int32 Amount,
                         int32 Mask, int32 Destination, bool Sailing) {
        if (From<=0 || Destination<=0 ||
            !SkaldLegend::CanSend(Legends,From,Embarked,Available,Amount,Mask)) return false;
        for (auto& Legend:Legends) {
            if (Legend.bArchived || !(Mask & (1<<(Legend.Marker-1)))) continue;
            Legend.Site=Destination;
            Legend.bAtSea=Sailing;
        }
        return true;
    }

    bool AssignLegendGuard(const FGuid& Member,int32 Capital,int32& GuardPoints) {
        const int32 Dedicated=SkaldLegend::Reserved(Legends,Capital,true,false);
        for (auto& Legend:Legends) {
            if (Legend.Identity!=Member || Legend.bArchived || Legend.Site!=Capital ||
                Legend.bGuard || Legend.bAtSea) continue;
            const int32 Shift=SkaldLegend::Displaced(GuardPoints,Dedicated,Legend.Cost);
            if (Shift<0) return false;
            GuardPoints+=Legend.Cost-Shift;
            Legend.bGuard=true;
            return true;
        }
        return false;
    }

    bool CompleteRecovery(FGuid Choice, int32 Face) {
        if (Choice.IsValid()) {
            if (!bPhysicians || Face<1 || Face>10) return false;
            auto* Pick=LastBattle.FindByPredicate([&](const FSkaldWarrior& R){return R.Identity==Choice;});
            if (!Pick || !Pick->FirstRoll || Pick->Replacement) return false;
            Pick->Replacement=Face;
        }
        for (const auto& Report : LastBattle) {
            if (!Report.FirstRoll) continue;
            auto* Live=Warband.FindByPredicate([&](const FSkaldWarrior& R){return R.Identity==Report.Identity;});
            if (Live) Live->HP=SkaldMarch::Recover(Report.HP,Report.Maximum,
                Report.Replacement ? Report.Replacement : Report.FirstRoll);
        }
        bPhysicians=false;
        return true;
    }
    bool HasCompany(int32 Location) const {
        for (const auto& Row : Warband) if (Row.Site==Location) return true;
        return false;
    }
    void ReleaseCompany() {
        // Ordinary survivors revert to full-health points already counted
        // at their holdings. Releasing a lock never credits points again.
        Warband.Reset();
        LastBattle.Reset();
        RecoveryId.Invalidate();
        bPhysicians=false;
    }
    void CommitMarch(const TArray<FSkaldWarrior>& Sent,int32 From,int32 To,bool Peaceful) {
        if (Sent.IsEmpty()) return;
        for (int32 I=Warband.Num()-1; I>=0; --I) {
            auto& Unit=Warband[I];
            if (Unit.Site!=From) continue;
            if (Sent.ContainsByPredicate([&](const FSkaldWarrior& M){ return M.Identity==Unit.Identity; })) {
                if (Peaceful) { Unit.Site=To; Unit.bWithdrew=false; }
                else Warband.RemoveAt(I);
            } else Unit.bHold=Unit.bStationed=true;
        }
    }
    UPROPERTY(SaveGame)
    int32 FateRound = 0;
    UPROPERTY(SaveGame)
    int32 GuildRecipient = 0;
    UPROPERTY(SaveGame)
    bool bUsedAmnesty = false;
    UPROPERTY(SaveGame)
    int32 AmnestySite = 0;

    int32 Fate() const { return FateHistory.IsEmpty() ? 0 : FateHistory.Last(); }
    // The second seat still has last turn's order log at round change.
    int32 OrderFate() const {
        if (FateRound<=0 || Turn<0 || Turn>FateRound) return 0;
        const int32 Index = FateHistory.Num()-1-(FateRound-Turn);
        return Turn<=FateRound && FateHistory.IsValidIndex(Index) ? FateHistory[Index] : 0;
    }
    int32 LeftFor(SkaldFate::Order Kind = SkaldFate::Order::Any) const {
        return SkaldFate::Remaining(OrderFate(), EndActions, Kind);
    }
    FSkaldEndAction& RecordOrder(SkaldFate::Order Kind) {
        bool Bonus = SkaldFate::Grants(OrderFate(),Kind);
        for (const auto& Prior : EndActions) if (Prior.bFateBonus) Bonus=false;
        auto& Entry = EndActions.AddDefaulted_GetRef();
        Entry.bFateBonus = Bonus;
        Entry.bBuiltLadders = Kind == SkaldFate::Order::Ladders;
        return Entry;
    }
    UPROPERTY(SaveGame)
    int32 EligibleRelics = 0;
    UPROPERTY(SaveGame)
    bool bChoosingRelics = false;
    UPROPERTY(SaveGame)
    FSkaldFleet Fleet;

    int32 Fortifiable(int32 Site, int32 Mobile) const
    {
        return Version == 1 ? SkaldRelics::Outgoing(EndActions, Site, Mobile) : Mobile;
    }
};

USTRUCT(BlueprintType)
struct SKALD_API FS_PlayerData
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FSkaldCampaignSeat Campaign;


    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 PlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString PlayerName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString DisplayName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DesiredControllerIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 DesiredTurnIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsAI = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsEliminated = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 CapitalsOwned = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ColorIndex = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TroopsCount = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 Resources = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TerritoriesOwned = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESkaldFaction Faction = ESkaldFaction::Human;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TArray<int32> CapitalTerritoryIDs;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsHuman = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsAlive = false;
};

USTRUCT(BlueprintType)
struct SKALD_API FS_Siege
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 SiegeID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESiegeWeapon Type = ESiegeWeapon::BatteringRam;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 BuiltAtTerritoryID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 AssignedToUnitID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TArray<int32> BattleStats;
};

USTRUCT()
struct SKALD_API FSkaldUnrest
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    int32 DueTurn = 0;
    UPROPERTY(SaveGame)
    bool bCleared = false;
    UPROPERTY(SaveGame)
    int32 ClearedOwner = 0;
    UPROPERTY(SaveGame)
    int32 ClearedTurn = 0;
    UPROPERTY(SaveGame)
    bool bNeutral = false;
    UPROPERTY(SaveGame)
    bool bNewNeutral = false;
    UPROPERTY(SaveGame)
    ESkaldFaction NeutralFaction = ESkaldFaction::None;
    // Persist the dice before asking the other seat to choose a faction.
    UPROPERTY(SaveGame)
    int32 Die = 0;
    UPROPERTY(SaveGame)
    int32 Adjustment = 0;
    UPROPERTY(SaveGame)
    int32 BoardDie = 0;
};

USTRUCT()
struct SKALD_API FSkaldRelics
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    int32 Held = 0;
    UPROPERTY(SaveGame)
    int32 Retired = 0;
    UPROPERTY(SaveGame)
    int32 Attempts = 0;
    UPROPERTY(SaveGame)
    bool bDiscovered = false;

    int32 Used() const { return bDiscovered ? 2 : Attempts; }
    void ChangeOwner() { Attempts = 0; bDiscovered = false; }
};

USTRUCT(BlueprintType)
struct SKALD_API FS_Territory
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TerritoryID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString TerritoryName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 OwnerPlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsCapital = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 CapitalOwner = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ArmyUnits = 0;

    UPROPERTY(BlueprintReadWrite, SaveGame)
    bool bAtlasRules = false;
    UPROPERTY(SaveGame)
    FSkaldUnrest Unrest;
    UPROPERTY(SaveGame)
    FSkaldStores Equipment;
    UPROPERTY(SaveGame)
    FSkaldRelics Relics;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TArray<int32> AdjacentIDs;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ContinentID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, SaveGame)
    FVector Location = FVector::ZeroVector;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool HasTreasure = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 TreasureAttachedUnitID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 FortificationLevel = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool Moat = false;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 WallHealth = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 BuiltSiegeID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 ConqueredTurn = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsNeutralSpawn = false;
};

USTRUCT(BlueprintType)
struct SKALD_API FPlayerSaveStruct
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FSkaldCampaignSeat Campaign;


    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 PlayerID = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    FString PlayerName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    ESkaldFaction Faction = ESkaldFaction::Human;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    int32 Resources = 0;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, SaveGame)
    int32 DeployableUnits = INDEX_NONE;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    TArray<int32> CapitalTerritoryIDs;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    bool IsEliminated = false;
};

