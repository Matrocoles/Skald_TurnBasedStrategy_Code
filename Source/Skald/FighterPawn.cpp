#include "FighterPawn.h"
#include "LivingRoute.h"
#include "MarchField.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "Engine/StaticMesh.h"
#include "CampaignWithdrawal.h"
#include "TacticalArtifacts.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Abilities/SkaldAbilityComponent.h"
#include "Algo/Reverse.h"
#include "Algo/Sort.h"
#include "Blueprint/UserWidget.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Containers/Queue.h"
#include "Containers/Set.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Curves/CurveFloat.h"
#include "GridBattleManager.h"
#include "GridOverlayComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Skald_GameInstance.h"
#include "Skald_PlayerState.h"
#include "Skald_AIController.h"
#include "SkaldProjectileFXInterface.h"
#include "SkaldDiceManager.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/FighterActivationWidget.h"
#include "UI/FighterHealthWidget.h"
#include "UI/StatusEffectFloatingWidget.h"

using AEnemyAIController = ASkaldAIController;

namespace
{
int32 GetBaseHitThreshold(const FFighterStats& Attacker, const FFighterStats& Target) {
  return Attacker.Strength > Target.Defence ? 3 : (Attacker.Strength < Target.Defence ? 5 : 4);
}

FDiceRollOutcome InterpretAttackFace(int32 Face, int32 HitThreshold, int32 CriticalThreshold,
                                   int32 BaseDamage, int32 CriticalBonus) {
  FDiceRollOutcome Outcome;
  Outcome.RollValue = FMath::Clamp(Face, 1, 6);
  const bool bCriticalFace = Outcome.RollValue >= CriticalThreshold;
  Outcome.bHit = bCriticalFace || Outcome.RollValue >= HitThreshold;
  Outcome.Damage = Outcome.bHit ? BaseDamage + (bCriticalFace ? CriticalBonus : 0) : 0;
  Outcome.bCritical = bCriticalFace && Outcome.Damage > BaseDamage;
  return Outcome;
}
constexpr int32 ActionsPerActivation = 2;
constexpr float ActivationWidgetScale = 0.1f;
constexpr float WidgetMirrorSeparation = 0.5f;
constexpr float AutoHealthHoldFallbackDelay = 2.f;
// Delay applied before the first queued attack roll resolves so dice feedback
// appears just after the dice turn face up when the player
// commits to an attack.
constexpr float QueuedAttackFirstRollDelaySeconds = 0.32f;
// Consistent pacing between any additional dice in the same queued attack to
// mirror the UI reveal spacing.
constexpr float QueuedAttackAdditionalRollDelaySeconds = 0.28f;
constexpr float VisualAvoidanceFloorNormalThreshold = 0.65f;
constexpr float AIDiceRollOverviewDelaySeconds = 0.7f;
constexpr float AIDiceRollFallbackDelaySeconds = 2.5f;
}

AFighterPawn::AFighterPawn() : MaxHealth(0) {
  PrimaryActorTick.bCanEverTick = true;
  PrimaryActorTick.bStartWithTickEnabled = true;

  bReplicates = true;
  SetReplicateMovement(true);

  CollisionComponent =
      CreateDefaultSubobject<UCapsuleComponent>(TEXT("CollisionComponent"));
  CollisionComponent->InitCapsuleSize(40.f, 88.f);
  CollisionComponent->SetCollisionProfileName(
      UCollisionProfile::Pawn_ProfileName);
  // Battle selection uses visibility traces from the player controller. Make
  // fighter capsules explicit visibility blockers so clicking the displayed
  // pawn is not lost to the terrain/grid plane behind it on streamed sublevels.
  CollisionComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
  CollisionComponent->SetCanEverAffectNavigation(false);
  RootComponent = CollisionComponent;

  DisplayMesh =
      CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DisplayMesh"));
  DisplayMesh->SetupAttachment(CollisionComponent);
  DisplayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

  AbilityComponent = CreateDefaultSubobject<USkaldAbilityComponent>(TEXT("AbilityComponent"));

  HealthWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthWidget"));
  HealthWidget->SetupAttachment(DisplayMesh);
  HealthWidget->SetTwoSided(true);
  HealthWidget->SetRelativeLocation(
      FVector(0.f, WidgetMirrorSeparation, 250.f));
  HealthWidget->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
  HealthWidget->SetRelativeScale3D(FVector(0.2f, 1.f, 0.5f));
  HealthWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  HealthWidget->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
  HealthWidget->SetGenerateOverlapEvents(false);
  HealthWidget->SetCanEverAffectNavigation(false);
  HealthWidget->SetWidgetSpace(EWidgetSpace::World);
  HealthWidget->SetDrawAtDesiredSize(true);

  HealthWidgetBack =
      CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthWidgetBack"));
  HealthWidgetBack->SetupAttachment(DisplayMesh);
  HealthWidgetBack->SetTwoSided(true);
  HealthWidgetBack->SetRelativeLocation(
      FVector(0.f, -WidgetMirrorSeparation, 250.f));
  HealthWidgetBack->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
  HealthWidgetBack->SetRelativeScale3D(FVector(0.2f, 1.f, 0.5f));
  HealthWidgetBack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  HealthWidgetBack->SetCollisionProfileName(
      UCollisionProfile::NoCollision_ProfileName);
  HealthWidgetBack->SetGenerateOverlapEvents(false);
  HealthWidgetBack->SetCanEverAffectNavigation(false);
  HealthWidgetBack->SetWidgetSpace(EWidgetSpace::World);
  HealthWidgetBack->SetDrawAtDesiredSize(true);

  BuffStatusWidget =
      CreateDefaultSubobject<UWidgetComponent>(TEXT("BuffStatusWidget"));
  BuffStatusWidget->SetupAttachment(DisplayMesh);
  BuffStatusWidget->SetTwoSided(true);
  BuffStatusWidget->SetWidgetSpace(EWidgetSpace::World);
  BuffStatusWidget->SetDrawAtDesiredSize(true);
  BuffStatusWidget->SetRelativeLocation(
      FVector(0.f, WidgetMirrorSeparation, BuffStatusWidgetHeight));
  BuffStatusWidget->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
  BuffStatusWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  BuffStatusWidget->SetCollisionProfileName(
      UCollisionProfile::NoCollision_ProfileName);
  BuffStatusWidget->SetGenerateOverlapEvents(false);
  BuffStatusWidget->SetCanEverAffectNavigation(false);
  BuffStatusWidget->SetVisibility(false);
  BuffStatusWidget->SetHiddenInGame(true);

  DebuffStatusWidget =
      CreateDefaultSubobject<UWidgetComponent>(TEXT("DebuffStatusWidget"));
  DebuffStatusWidget->SetupAttachment(DisplayMesh);
  DebuffStatusWidget->SetTwoSided(true);
  DebuffStatusWidget->SetWidgetSpace(EWidgetSpace::World);
  DebuffStatusWidget->SetDrawAtDesiredSize(true);
  DebuffStatusWidget->SetRelativeLocation(
      FVector(0.f, WidgetMirrorSeparation, DebuffStatusWidgetHeight));
  DebuffStatusWidget->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
  DebuffStatusWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  DebuffStatusWidget->SetCollisionProfileName(
      UCollisionProfile::NoCollision_ProfileName);
  DebuffStatusWidget->SetGenerateOverlapEvents(false);
  DebuffStatusWidget->SetCanEverAffectNavigation(false);
  DebuffStatusWidget->SetVisibility(false);
  DebuffStatusWidget->SetHiddenInGame(true);

  ActivationWidget =
      CreateDefaultSubobject<UWidgetComponent>(TEXT("ActivationWidget"));
  ActivationWidget->SetupAttachment(DisplayMesh);
  ActivationWidget->SetTwoSided(true);
  ActivationWidget->SetWidgetSpace(EWidgetSpace::World);
  ActivationWidget->SetDrawAtDesiredSize(true);
  ActivationWidget->SetRelativeLocation(
      FVector(0.f, WidgetMirrorSeparation, 520.f));
  ActivationWidget->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
  ActivationWidget->SetRelativeScale3D(FVector(ActivationWidgetScale));
  ActivationWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  ActivationWidget->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
  ActivationWidget->SetGenerateOverlapEvents(false);
  ActivationWidget->SetCanEverAffectNavigation(false);
  ActivationWidget->SetVisibility(false);

  ActivationWidgetBack =
      CreateDefaultSubobject<UWidgetComponent>(TEXT("ActivationWidgetBack"));
  ActivationWidgetBack->SetupAttachment(DisplayMesh);
  ActivationWidgetBack->SetTwoSided(true);
  ActivationWidgetBack->SetWidgetSpace(EWidgetSpace::World);
  ActivationWidgetBack->SetDrawAtDesiredSize(true);
  ActivationWidgetBack->SetRelativeLocation(
      FVector(0.f, -WidgetMirrorSeparation, 520.f));
  ActivationWidgetBack->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
  ActivationWidgetBack->SetRelativeScale3D(FVector(ActivationWidgetScale));
  ActivationWidgetBack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  ActivationWidgetBack->SetCollisionProfileName(
      UCollisionProfile::NoCollision_ProfileName);
  ActivationWidgetBack->SetGenerateOverlapEvents(false);
  ActivationWidgetBack->SetCanEverAffectNavigation(false);
  ActivationWidgetBack->SetVisibility(false);

  SelectionDecal =
      CreateDefaultSubobject<UDecalComponent>(TEXT("SelectionDecal"));
  SelectionDecal->SetupAttachment(CollisionComponent);
  SelectionDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
  SelectionDecal->SetRelativeLocation(
      FVector(0.f, 0.f,
              -CollisionComponent->GetUnscaledCapsuleHalfHeight() +
                  SelectionDecalFloorOffset));
  SelectionDecal->DecalSize = SelectionDecalSizeSingleCell;
  SelectionDecal->SetHiddenInGame(true);
  SelectionDecal->SetVisibility(false);
  SelectionDecal->SetCanEverAffectNavigation(false);

  PassiveBuffDecal =
      CreateDefaultSubobject<UDecalComponent>(TEXT("PassiveBuffDecal"));
  PassiveBuffDecal->SetupAttachment(CollisionComponent);
  PassiveBuffDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
  PassiveBuffDecal->SetRelativeLocation(
      FVector(0.f, 0.f,
              -CollisionComponent->GetUnscaledCapsuleHalfHeight() +
                  PassiveBuffDecalFloorOffset));
  PassiveBuffDecal->DecalSize = PassiveBuffDecalSizeSingleCell;
  PassiveBuffDecal->SetHiddenInGame(true);
  PassiveBuffDecal->SetVisibility(false);
  PassiveBuffDecal->SetCanEverAffectNavigation(false);

  DebuffDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("DebuffDecal"));
  DebuffDecal->SetupAttachment(CollisionComponent);
  DebuffDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
  DebuffDecal->SetRelativeLocation(
      FVector(0.f, 0.f,
              -CollisionComponent->GetUnscaledCapsuleHalfHeight() +
                  DebuffDecalFloorOffset));
  DebuffDecal->DecalSize = DebuffDecalSizeSingleCell;
  DebuffDecal->SetHiddenInGame(true);
  DebuffDecal->SetVisibility(false);
  DebuffDecal->SetCanEverAffectNavigation(false);

  TargetedDecal =
      CreateDefaultSubobject<UDecalComponent>(TEXT("TargetedDecal"));
  TargetedDecal->SetupAttachment(CollisionComponent);
  TargetedDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
  TargetedDecal->SetRelativeLocation(
      FVector(0.f, 0.f,
              -CollisionComponent->GetUnscaledCapsuleHalfHeight() +
                  TargetedDecalFloorOffset));
  TargetedDecal->DecalSize = TargetedDecalSizeSingleCell;
  TargetedDecal->SetHiddenInGame(true);
  TargetedDecal->SetVisibility(false);
  TargetedDecal->SetCanEverAffectNavigation(false);

  MovementAudioComponent =
      CreateDefaultSubobject<UAudioComponent>(TEXT("MovementAudioComponent"));
  MovementAudioComponent->SetupAttachment(CollisionComponent);
  MovementAudioComponent->SetAutoActivate(false);
  MovementAudioComponent->bAutoActivate = false;
  MovementAudioComponent->bAutoDestroy = false;

  HealthWidgetTemplate = UFighterHealthWidget::StaticClass();

  ActivationWidgetTemplate = UFighterActivationWidget::StaticClass();

  BuffStatusWidgetTemplate = UBuffFloatingTextWidget::StaticClass();
  DebuffStatusWidgetTemplate = UDebuffFloatingTextWidget::StaticClass();

  ActionsRemaining = 0;
  bHasActivatedThisRound = false;
  bIsCurrentlyActive = false;
  CurrentCell = FIntPoint::ZeroValue;
  FighterId = NAME_None;

  ApplyFootprintScale();
  UpdateMeshOffset();
  UpdateSelectionIndicatorTransform();
  UpdateTargetedIndicatorTransform();
  RefreshSelectionIndicatorMaterial();
  RefreshTargetedIndicatorMaterial();
  UpdatePassiveBuffDecalTransform();
  RefreshPassiveBuffDecalMaterial();
}

void AFighterPawn::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty> &OutLifetimeProps) const {
  Super::GetLifetimeReplicatedProps(OutLifetimeProps);

  DOREPLIFETIME(AFighterPawn, Stats);
  DOREPLIFETIME(AFighterPawn, CarriedKit);
  DOREPLIFETIME(AFighterPawn, ActiveKit);
  DOREPLIFETIME(AFighterPawn, ReservedKit);
  DOREPLIFETIME(AFighterPawn, BattleSlot);
  DOREPLIFETIME(AFighterPawn, FighterId);
  DOREPLIFETIME(AFighterPawn, ChampionAwards);
  DOREPLIFETIME(AFighterPawn, LionFlags);
  DOREPLIFETIME(AFighterPawn, OrderStamp);
  DOREPLIFETIME(AFighterPawn, Faction);
  DOREPLIFETIME(AFighterPawn, FighterPortrait);
  DOREPLIFETIME(AFighterPawn, bIsAttacker);
  DOREPLIFETIME(AFighterPawn, bCapitalGarrison);
  DOREPLIFETIME(AFighterPawn, ActionsRemaining);
  DOREPLIFETIME(AFighterPawn, bHasActivatedThisRound);
  DOREPLIFETIME(AFighterPawn, bIsCurrentlyActive);
  DOREPLIFETIME(AFighterPawn, bIsMoving);
  DOREPLIFETIME(AFighterPawn, bIsEngaged);
  DOREPLIFETIME(AFighterPawn, GridFootprint);
  DOREPLIFETIME(AFighterPawn, CurrentCell);
  DOREPLIFETIME(AFighterPawn, MovementSourceCell);
  DOREPLIFETIME(AFighterPawn, SpawnFacingYawDelta);
  DOREPLIFETIME(AFighterPawn, MaxHealth);
  DOREPLIFETIME(AFighterPawn, AttackType);
  DOREPLIFETIME(AFighterPawn, AttackFX);
  DOREPLIFETIME(AFighterPawn, ActiveBuffs);
  DOREPLIFETIME(AFighterPawn, ActiveDebuffs);
}

void AFighterPawn::OnConstruction(const FTransform &Transform) {
  Super::OnConstruction(Transform);
  ApplyFootprintScale();
  UpdateMeshOffset();
  UpdateSelectionIndicatorSize();
  UpdateSelectionIndicatorTransform();
  RefreshSelectionIndicatorMaterial();
  UpdateTargetedIndicatorSize();
  UpdateTargetedIndicatorTransform();
  RefreshTargetedIndicatorMaterial();
  UpdatePassiveBuffDecalSize();
  UpdatePassiveBuffDecalTransform();
  RefreshPassiveBuffDecalMaterial();
  UpdateDebuffDecalSize();
  UpdateDebuffDecalTransform();
  RefreshDebuffDecalMaterial();
  SetPassiveBuffVisible(false);
  SetDebuffDecalVisible(false);
  SetTargetedIndicatorVisible(false);
  if (BuffStatusWidget) {
    BuffStatusWidget->SetRelativeLocation(
        FVector(0.f, WidgetMirrorSeparation, BuffStatusWidgetHeight));
  }
  if (DebuffStatusWidget) {
    DebuffStatusWidget->SetRelativeLocation(
        FVector(0.f, WidgetMirrorSeparation, DebuffStatusWidgetHeight));
  }
  RefreshDisplayMeshYawOffset();
  const float IncomingSpawnYaw = Transform.GetRotation().Rotator().Yaw;
  const bool bShouldOverride = ShouldOverrideSpawnFacingYaw();
  SpawnFacingYawDelta =
      bShouldOverride
          ? FRotator::NormalizeAxis(SpawnFacingYaw - IncomingSpawnYaw)
          : 0.f;
  const float DesiredYaw = bShouldOverride ? SpawnFacingYaw : IncomingSpawnYaw;
  ApplyFacingYaw(DesiredYaw);

  RefreshMovementAudioComponent();
}

void AFighterPawn::OnRep_FighterId() {
  if (!SkaldArmies::Enabled() || FighterId.IsNone() || !DisplayMesh ||
      GetNetMode() == NM_DedicatedServer) return;
  const FString Asset = SkaldArmies::MeshPath(FighterId);
  if (Asset.IsEmpty()) return;
  if (DisplayMesh->GetStaticMesh() && DisplayMesh->GetStaticMesh()->GetPathName() == Asset) return;
  UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Asset);
  if (!Model) {
    UE_LOG(LogTemp, Error, TEXT("Four Armies missing %s for %s"), *Asset, *FighterId.ToString());
    Model = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
  }
  if (!Model) return;
  CachedDisplayMeshMIDs.Reset();
  DisplayMesh->EmptyOverrideMaterials();
  DisplayMesh->SetStaticMesh(Model);
  DisplayMesh->SetCanEverAffectNavigation(false);
  DisplayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  UpdateMeshOffset();
  InitializeDisplayMeshMaterials();
  // A screen-space widget projects a single upright bar above the actual sculpt.
  if (HealthWidget) {
    HealthWidget->SetRelativeLocation(FVector(0, 0, Model->GetBoundingBox().Max.Z + 18.f));
  }
}

void AFighterPawn::BeginPlay() {
  Super::BeginPlay();
  OnRep_FighterPortrait();
  OnRep_FighterId();

  RefreshAbilityLoadout();

  InitializeDisplayMeshMaterials();
  ApplyHitFlash(0.f);
  LastKnownHealth = Stats.Health;
  bHasRecordedHealth = true;

  if (HasAuthority() && MaxHealth <= 0) {
    MaxHealth = FMath::Max(Stats.Health, 1);
  }

  const auto InitializeHealthWidgetComponent = [&](UWidgetComponent *Component) {
    if (!Component) {
      return;
    }

    if (HealthWidgetTemplate) {
      Component->SetWidgetClass(HealthWidgetTemplate);
    }
    Component->InitWidget();

    if (UUserWidget *HealthWidgetInstance =
            Cast<UUserWidget>(Component->GetUserWidgetObject())) {
      HealthWidgetInstance->SetVisibility(ESlateVisibility::HitTestInvisible);
      if (UFighterHealthWidget *FighterHealthWidget =
              Cast<UFighterHealthWidget>(HealthWidgetInstance)) {
        FighterHealthWidget->SetHealthValues(Stats.Health, MaxHealth);
      }
    }
  };

  if (SkaldArmies::Enabled()) {
    if (HealthWidget) {
      HealthWidget->SetWidgetSpace(EWidgetSpace::Screen);
      HealthWidget->SetRelativeScale3D(FVector::OneVector);
      HealthWidget->SetPivot(FVector2D(0.5f, 1.f));
    }
    if (HealthWidgetBack) {
      HealthWidgetBack->SetVisibility(false);
      HealthWidgetBack->SetHiddenInGame(true);
      HealthWidgetBack->SetComponentTickEnabled(false);
    }
  } else {
    InitializeHealthWidgetComponent(HealthWidgetBack);
  }
  InitializeHealthWidgetComponent(HealthWidget);

  const auto InitializeStatusWidgetComponent =
      [&](UWidgetComponent *Component,
          TSubclassOf<UStatusEffectFloatingWidget> Template) {
        if (!Component) {
          return;
        }

        if (Template) {
          Component->SetWidgetClass(Template);
        }
        Component->InitWidget();

        if (UUserWidget *StatusWidget = Component->GetUserWidgetObject()) {
          StatusWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
        }

        Component->SetVisibility(false);
        Component->SetHiddenInGame(true);
      };

  InitializeStatusWidgetComponent(BuffStatusWidget, BuffStatusWidgetTemplate);
  InitializeStatusWidgetComponent(DebuffStatusWidget,
                                  DebuffStatusWidgetTemplate);

  if (ActivationWidget) {
    if (ActivationWidgetTemplate) {
      ActivationWidget->SetWidgetClass(ActivationWidgetTemplate);
    }
    ActivationWidget->InitWidget();
  }

  if (ActivationWidgetBack) {
    if (ActivationWidgetTemplate) {
      ActivationWidgetBack->SetWidgetClass(ActivationWidgetTemplate);
    }
    ActivationWidgetBack->InitWidget();
  }

  OnHealthChanged.RemoveDynamic(this, &AFighterPawn::HandleHealthChanged);
  OnHealthChanged.AddDynamic(this, &AFighterPawn::HandleHealthChanged);
  OnHealthChanged.Broadcast(Stats.Health);

  BroadcastActionsRemaining();
  UpdateActivationIndicator();
  UpdateSelectionIndicatorSize();
  UpdateSelectionIndicatorTransform();
  RefreshSelectionIndicatorMaterial();
  UpdateTargetedIndicatorSize();
  UpdateTargetedIndicatorTransform();
  RefreshTargetedIndicatorMaterial();
  SetSelectionIndicatorVisible(false);
  SetDebuffDecalVisible(false);
  SetTargetedIndicatorVisible(false);

  RefreshMovementAudioComponent();

  UpdateMeshOffset();
  RefreshDisplayMeshYawOffset();

  if (UGridOverlayComponent *Grid = GetGrid()) {
    // A large base at the edge can have its center over the next logical cell.
    // Preserve the authority's replicated anchor on clients.
    if (!SkaldWar::Enabled() || HasAuthority())
      CurrentCell = Grid->WorldToGrid(GetActorLocation());
    AlignToCurrentCell();

    if (SkaldWar::Enabled() && GetNetMode()==NM_Client) {
      Grid->RefreshClientFighters();
    } else {
      for (const FIntPoint &Cell : GetOccupiedCells()) Grid->SetOccupied(Cell, true);
    }
  }

  MovementSourceCell = CurrentCell;

  MovementTargetLocation = GetActorLocation();

  // Ensure the configured spawn facing is applied on all clients while
  // respecting the display mesh's relative rotation.
  const bool bShouldOverride = ShouldOverrideSpawnFacingYaw();
  if (!bShouldOverride) {
    SpawnFacingYawDelta = 0.f;
  } else if (!HasAuthority() &&
             FMath::IsNearlyZero(SpawnFacingYawDelta, KINDA_SMALL_NUMBER)) {
    const float IncomingSpawnYaw = GetCurrentWorldFacingYaw();
    SpawnFacingYawDelta = FRotator::NormalizeAxis(SpawnFacingYaw - IncomingSpawnYaw);
  }
  const float DesiredYaw =
      bShouldOverride ? SpawnFacingYaw : GetCurrentWorldFacingYaw();
  ApplyFacingYaw(DesiredYaw);

  if (UWorld *World = GetWorld()) {
    if (USkaldGameInstance *GI =
            Cast<USkaldGameInstance>(World->GetGameInstance())) {
      if (GI->GridBattleManager) {
        GI->GridBattleManager->RegisterFighter(this, bIsAttacker);
      }
    }
  }

  RecalculateBattleEngagement();

  UpdateFloatingStatusText();

  EnsureDiceManagerBinding();
}

void AFighterPawn::EndPlay(const EEndPlayReason::Type EndPlayReason) {
  if (SkaldWar::Enabled() && GetNetMode()==NM_Client && IsValid(CachedGrid))
    CachedGrid->RefreshClientFighters(this);
  ClearClashOffer();
  ClearFloatingStatusEffects();
  CleanupDiceManagerBinding();
  PortraitRequest.Reset();
  PreparedPortrait = nullptr;
  Super::EndPlay(EndPlayReason);
}

void AFighterPawn::OnRep_FighterPortrait() {
  if (!SkaldArmies::Enabled() || GetNetMode()==NM_DedicatedServer) return;
  const FSoftObjectPath Path=FighterPortrait.ToSoftObjectPath();
  if (Path==PortraitRequest) return;
  PortraitRequest=Path;
  PreparedPortrait=FighterPortrait.Get();
  if (Path.IsNull()) return;
  auto Prepare=[this,Path]() {
    if (PortraitRequest!=Path || FighterPortrait.ToSoftObjectPath()!=Path) return;
    PreparedPortrait=FighterPortrait.Get();
    if (PreparedPortrait) PreparedPortrait->SetForceMipLevelsToBeResident(8.0f);
  };
  if (PreparedPortrait) Prepare();
  else UAssetManager::GetStreamableManager().RequestAsyncLoad(
      Path,FStreamableDelegate::CreateWeakLambda(this,Prepare));
}

UTexture2D *AFighterPawn::GetPortraitTexture() const {
  if (FighterPortrait.IsValid()) {
    return FighterPortrait.Get();
  }

  if (!FighterPortrait.IsNull()) {
    return FighterPortrait.LoadSynchronous();
  }

  return nullptr;
}

void AFighterPawn::InitializeMaxHealth(int32 InMaxHealth) {
  MaxHealth = FMath::Max(1, InMaxHealth);
  UpdateHealthDisplay(Stats.Health);
}

void AFighterPawn::SetAttackType(EFighterAttackType InAttackType) {
  if (AttackType == InAttackType) {
    return;
  }

  AttackType = InAttackType;
  OnRep_AttackType();
}

void AFighterPawn::OnRep_AttackType() {}

void AFighterPawn::OnRep_ActiveBuffs() { UpdateFloatingStatusText(); }

void AFighterPawn::OnRep_ActiveDebuffs() {
  UpdateFloatingStatusText();
  SetDebuffDecalVisible(ActiveDebuffs.Num() > 0);
}

void AFighterPawn::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);

  UpdateHitFlash(DeltaSeconds);
  TickActiveProjectileFX(DeltaSeconds);
  UpdateFloatingStatusWidgetFacing();

  const bool bShouldRunMovement =
      bIsMoving && (HasAuthority() || IsLocallyControlled());

  if (!bShouldRunMovement) {
    return;
  }

  const float EffectiveTolerance =
      FMath::Max(MovementStopTolerance, KINDA_SMALL_NUMBER);

  if (MovementStraightLineDistance <= KINDA_SMALL_NUMBER ||
      MovementSpeed <= KINDA_SMALL_NUMBER) {
    SetActorLocation(MovementTargetLocation);
    MovementProgress = 1.f;
    SetIsMoving(false);
    MovementTargetLocation = GetActorLocation();
    return;
  }

  const bool Measured=SkaldWar::Enabled();
  const float Seconds=Measured ? SkaldRoute::Seconds(VisualMovementPathLength,MovementSpeed)/MarchPace
                               : MovementStraightLineDistance/MovementSpeed;
  const float ProgressStep=DeltaSeconds/FMath::Max(Seconds,KINDA_SMALL_NUMBER);
  MovementProgress =
      FMath::Clamp(MovementProgress + ProgressStep, 0.f, 1.f);

  const FVector NextLocation = SampleVisualMovementPath(Measured ? SkaldRoute::Ease(MovementProgress) : MovementProgress);
  SetActorLocation(NextLocation);

  const bool bArrived =
      MovementProgress >= 1.f - KINDA_SMALL_NUMBER ||
      FVector::DistSquared(NextLocation, MovementTargetLocation) <=
          FMath::Square(EffectiveTolerance);

  if (bArrived) {
    SetActorLocation(MovementTargetLocation);
    MovementProgress = 1.f;
    SetIsMoving(false);
    MovementTargetLocation = GetActorLocation();
  }
}

void AFighterPawn::RebuildVisualMovementPath(const FVector &Destination) {
  VisualMovementPathPoints.Reset();
  VisualMovementCumulativeDistances.Reset();
  VisualMovementPathLength = 0.f;

  const FVector StartLocation = MovementStartLocation;
  VisualMovementPathPoints.Add(StartLocation);

  bool bConstructedFromGridPath = false;

  if (UGridOverlayComponent *Grid = GetGrid()) {
    if (Grid != nullptr && Grid->HasInitializedGrid()) {
      FIntPoint StartAnchor = MovementSourceCell;
      if (!Grid->IsCellInBounds(StartAnchor)) {
        StartAnchor = Grid->WorldToGrid(StartLocation);
      }

    FIntPoint TargetAnchor = CurrentCell;
    if (!Grid->IsCellInBounds(TargetAnchor)) {
      TargetAnchor = Grid->WorldToGrid(Destination);
    }

    if (ApprovedAnchors.Num()>1 && ApprovedAnchors[0]==StartAnchor && ApprovedAnchors.Last()==TargetAnchor) {
      for (int32 I=1; I+1<ApprovedAnchors.Num(); ++I)
        VisualMovementPathPoints.Add(GetAlignedWorldLocation(ApprovedAnchors[I]));
      bConstructedFromGridPath=true;
      ApprovedAnchors.Reset();
    } else if (Grid->IsCellInBounds(StartAnchor) && Grid->IsCellInBounds(TargetAnchor) &&
        StartAnchor != TargetAnchor) {
      const SkaldWar::FPlacement VisualField(Grid,FighterId,this);
      const TArray<FIntPoint> StartFootprint = GetOccupiedCells(StartAnchor);
      TSet<FIntPoint> IgnoredCells;
      IgnoredCells.Reserve(StartFootprint.Num());
      for (const FIntPoint &Cell : StartFootprint) {
        IgnoredCells.Add(Cell);
      }

      auto CanOccupyAnchor = [&](const FIntPoint &Anchor) {
        const bool bIsDestination = Anchor == TargetAnchor;
        const TArray<FIntPoint> CandidateCells = GetOccupiedCells(Anchor);
        if (CandidateCells.Num() == 0) {
          return false;
        }

        for (const FIntPoint &Cell : CandidateCells) {
          if (!Grid->IsCellInBounds(Cell) || Grid->IsObscured(Cell)) {
            return false;
          }

          const bool bIgnored = IgnoredCells.Contains(Cell);
          if (!bIgnored && !bIsDestination && Grid->IsOccupied(Cell) && !VisualField.Friendly(Cell)) {
            return false;
          }
        }

        return true;
      };

      auto IsDiagonalStepClear = [&](const FIntPoint &From, const FIntPoint &To) {
        if (From.X == To.X || From.Y == To.Y) {
          return true;
        }

        const TArray<FIntPoint> FromCells = GetOccupiedCells(From);
        const TArray<FIntPoint> NextCells = GetOccupiedCells(To);

        TSet<FIntPoint> NextCellSet;
        NextCellSet.Reserve(NextCells.Num());
        for (const FIntPoint &NextCell : NextCells) {
          NextCellSet.Add(NextCell);
        }

        auto IsBlocked = [&](const FIntPoint &CheckCell) {
          if (!Grid->IsCellInBounds(CheckCell) || Grid->IsObscured(CheckCell)) {
            return true;
          }

          if (NextCellSet.Contains(CheckCell) || IgnoredCells.Contains(CheckCell)) {
            return false;
          }

          return Grid->IsOccupied(CheckCell);
        };

        const int32 StepX = FMath::Clamp(To.X - From.X, -1, 1);
        const int32 StepY = FMath::Clamp(To.Y - From.Y, -1, 1);

        for (const FIntPoint &FromCell : FromCells) {
          if (IsBlocked(FromCell + FIntPoint(StepX, 0)) ||
              IsBlocked(FromCell + FIntPoint(0, StepY))) {
            return false;
          }
        }

        return true;
      };

      struct FVisualPathNode {
        FIntPoint Cell;
        int32 Cost;
      };

      auto FrontierComparator = [](const FVisualPathNode &A,
                                   const FVisualPathNode &B) {
        return A.Cost < B.Cost;
      };

      const int32 EstimatedDistance =
          FMath::Max(FMath::Abs(TargetAnchor.X - StartAnchor.X),
                     FMath::Abs(TargetAnchor.Y - StartAnchor.Y));
      const int32 SearchCostLimit =
          SkaldWar::Budget(FMath::Max3(NormalAllowance(), EstimatedDistance * 4, 32));

      TArray<FVisualPathNode> Frontier;
      Frontier.Reserve(32);
      Frontier.Add({StartAnchor, 0});

      TMap<FIntPoint, int32> BestCost;
      BestCost.Reserve(32);
      BestCost.Add(StartAnchor, 0);

      TMap<FIntPoint, FIntPoint> CameFrom;
      CameFrom.Reserve(32);
      CameFrom.Add(StartAnchor, StartAnchor);

      static const FIntPoint Directions[] = {
          FIntPoint(1, 0),  FIntPoint(-1, 0), FIntPoint(0, 1),  FIntPoint(0, -1),
          FIntPoint(1, 1),  FIntPoint(1, -1), FIntPoint(-1, 1), FIntPoint(-1, -1)};

      bool bFoundPath = false;

      while (Frontier.Num() > 0) {
        Frontier.Sort(FrontierComparator);

        const FVisualPathNode Node = Frontier[0];
        Frontier.RemoveAt(0, 1, EAllowShrinking::No);

        const FIntPoint Cell = Node.Cell;
        const int32 DistanceFromStart = Node.Cost;

        const int32 *RecordedCost = BestCost.Find(Cell);
        if (!RecordedCost || DistanceFromStart > *RecordedCost) {
          continue;
        }

        if (Cell == TargetAnchor) {
          bFoundPath = true;
          break;
        }

        for (const FIntPoint &Dir : Directions) {
          const FIntPoint Next = Cell + Dir;

          if (!CanOccupyAnchor(Next) || !VisualField.Clear(Cell,Next,true) ||
              (SkaldWar::Enabled() && !Grid->CanTraverseVertical(Cell,Next))) {
            continue;
          }

          if (!IsDiagonalStepClear(Cell, Next)) {
            continue;
          }

          const int32 StepCost =
              DistanceFromStart +
              SkaldWar::Step(this,Grid,Cell,Next,false);
          if (StepCost > SearchCostLimit) {
            continue;
          }

          const int32 *ExistingCost = BestCost.Find(Next);
          if (ExistingCost && StepCost >= *ExistingCost) {
            continue;
          }

          BestCost.Add(Next, StepCost);
          CameFrom.Add(Next, Cell);
          Frontier.Add({Next, StepCost});
        }
      }

      if (bFoundPath) {
        TArray<FIntPoint> PathAnchors;
        PathAnchors.Reserve(16);

        FIntPoint Step = TargetAnchor;
        PathAnchors.Add(Step);

        while (Step != StartAnchor) {
          const FIntPoint *Previous = CameFrom.Find(Step);
          if (!Previous || *Previous == Step) {
            bFoundPath = false;
            break;
          }

          Step = *Previous;
          PathAnchors.Add(Step);
        }

        if (bFoundPath && PathAnchors.Num() > 1) {
          Algo::Reverse(PathAnchors);

          for (int32 Index = 1; Index < PathAnchors.Num(); ++Index) {
            const bool bIsFinalAnchor = Index == PathAnchors.Num() - 1;
            const FVector AnchorLocation =
                GetAlignedWorldLocation(PathAnchors[Index]);

            if (bIsFinalAnchor) {
              if (!AnchorLocation.Equals(Destination, KINDA_SMALL_NUMBER)) {
                VisualMovementPathPoints.Add(AnchorLocation);
              }
            } else {
              VisualMovementPathPoints.Add(AnchorLocation);
            }
          }

          bConstructedFromGridPath = true;
        }
      }
    }
  }

  }
  const bool bCanAttemptAvoidance = !bConstructedFromGridPath &&
                                    bUseVisualObstacleAvoidance &&
                                    VisualAvoidanceProbeRadius > KINDA_SMALL_NUMBER &&
                                    MovementStraightLineDistance > KINDA_SMALL_NUMBER;

  if (bCanAttemptAvoidance) {
    if (UWorld *World = GetWorld()) {
      const FCollisionShape ProbeShape =
          FCollisionShape::MakeSphere(VisualAvoidanceProbeRadius);
      FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FighterVisualAvoidance),
                                        false, this);
      QueryParams.bTraceComplex = false;
      QueryParams.AddIgnoredActor(this);

      FHitResult BlockingHit;
      const bool bHit = World->SweepSingleByChannel(
          BlockingHit, StartLocation, Destination, FQuat::Identity,
          VisualAvoidanceTraceChannel, ProbeShape, QueryParams);

      if (bHit && ShouldUseAvoidanceHit(BlockingHit)) {
        const FVector TravelDirection =
            (Destination - StartLocation).GetSafeNormal();
        const FVector SurfaceNormal =
            BlockingHit.Normal.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::UpVector);

        const FVector UpBasis =
            FMath::Abs(FVector::DotProduct(TravelDirection, FVector::UpVector)) >=
                    (1.f - KINDA_SMALL_NUMBER)
                ? FVector(0.f, 1.f, 0.f)
                : FVector::UpVector;

        FVector AvoidanceDirection =
            FVector::CrossProduct(SurfaceNormal, UpBasis);

        if (AvoidanceDirection.IsNearlyZero()) {
          AvoidanceDirection = FVector::CrossProduct(SurfaceNormal, TravelDirection);
        }

        if (AvoidanceDirection.IsNearlyZero()) {
          AvoidanceDirection = FVector::CrossProduct(TravelDirection, UpBasis);
        }

        const bool bHasAvoidanceDirection = !AvoidanceDirection.IsNearlyZero();
        if (bHasAvoidanceDirection) {
          AvoidanceDirection = AvoidanceDirection.GetSafeNormal();
          if (FVector::DotProduct(AvoidanceDirection, TravelDirection) < 0.f) {
            AvoidanceDirection *= -1.f;
          }
        } else {
          AvoidanceDirection = FVector::ZeroVector;
        }

        const float PathLength = MovementStraightLineDistance;
        const float FirstDistance =
            FMath::Clamp(BlockingHit.Distance, 0.f, PathLength);
        const float SecondDistance =
            FMath::Clamp(BlockingHit.Distance + VisualAvoidanceRejoinDistance, 0.f,
                         PathLength);

        const float FirstAlpha =
            PathLength > KINDA_SMALL_NUMBER ? FirstDistance / PathLength : 0.f;
        const float SecondAlpha = PathLength > KINDA_SMALL_NUMBER
                                       ? SecondDistance / PathLength
                                       : 1.f;

        FVector FirstWaypoint =
            FMath::Lerp(StartLocation, Destination, FirstAlpha) +
            SurfaceNormal * VisualAvoidanceSurfacePush;
        if (bHasAvoidanceDirection) {
          FirstWaypoint += AvoidanceDirection * VisualAvoidanceSideStep;
        }
        FirstWaypoint.Z =
            FMath::Lerp(StartLocation.Z, Destination.Z, FirstAlpha);

        VisualMovementPathPoints.Add(FirstWaypoint);

        if (SecondAlpha < 1.f - KINDA_SMALL_NUMBER) {
          FVector SecondWaypoint =
              FMath::Lerp(StartLocation, Destination, SecondAlpha) +
              SurfaceNormal * (VisualAvoidanceSurfacePush * 0.5f);
          if (bHasAvoidanceDirection) {
            SecondWaypoint +=
                AvoidanceDirection *
                (VisualAvoidanceSideStep * VisualAvoidanceReturnRatio);
          }
          SecondWaypoint.Z =
              FMath::Lerp(StartLocation.Z, Destination.Z, SecondAlpha);

          VisualMovementPathPoints.Add(SecondWaypoint);
        }
      }
    }
  }

  VisualMovementPathPoints.Add(Destination);

  for (int32 Index = 1; Index < VisualMovementPathPoints.Num(); ++Index) {
    ConformPathPointToGround(VisualMovementPathPoints[Index]);
  }

  VisualMovementCumulativeDistances.Reserve(VisualMovementPathPoints.Num());
  VisualMovementCumulativeDistances.Add(0.f);
  float AccumulatedDistance = 0.f;

  for (int32 Index = 1; Index < VisualMovementPathPoints.Num(); ++Index) {
    AccumulatedDistance += FVector::Dist(VisualMovementPathPoints[Index - 1],
                                         VisualMovementPathPoints[Index]);
    VisualMovementCumulativeDistances.Add(AccumulatedDistance);
  }

  VisualMovementPathLength = AccumulatedDistance;

  if (VisualMovementPathLength <= KINDA_SMALL_NUMBER) {
    VisualMovementPathLength = MovementStraightLineDistance;
    if (VisualMovementCumulativeDistances.Num() > 0) {
      VisualMovementCumulativeDistances.Last() = VisualMovementPathLength;
    }
  }
}

bool AFighterPawn::ShouldUseAvoidanceHit(const FHitResult &Hit) const {
  if (!Hit.bBlockingHit) {
    return false;
  }

  if (Hit.Distance <= KINDA_SMALL_NUMBER) {
    return false;
  }

  const FVector SurfaceNormal = Hit.Normal.GetSafeNormal();
  if (SurfaceNormal.IsNearlyZero()) {
    return false;
  }

  const float UpDot = FVector::DotProduct(SurfaceNormal, FVector::UpVector);
  if (UpDot >= VisualAvoidanceFloorNormalThreshold - KINDA_SMALL_NUMBER) {
    return false;
  }

  return true;
}

FVector AFighterPawn::SampleVisualMovementPath(float NormalisedDistance) const {
  if (VisualMovementPathPoints.Num() <= 1) {
    return MovementTargetLocation;
  }

  if (VisualMovementPathLength <= KINDA_SMALL_NUMBER) {
    return VisualMovementPathPoints.Last();
  }

  const float ClampedAlpha = FMath::Clamp(NormalisedDistance, 0.f, 1.f);
  const float TargetDistance = VisualMovementPathLength * ClampedAlpha;

  for (int32 Index = 1; Index < VisualMovementPathPoints.Num(); ++Index) {
    const float SegmentStart =
        VisualMovementCumulativeDistances.IsValidIndex(Index - 1)
            ? VisualMovementCumulativeDistances[Index - 1]
            : 0.f;
    const float SegmentEnd =
        VisualMovementCumulativeDistances.IsValidIndex(Index)
            ? VisualMovementCumulativeDistances[Index]
            : SegmentStart;

    const float SegmentLength = SegmentEnd - SegmentStart;
    if (SegmentLength <= KINDA_SMALL_NUMBER) {
      continue;
    }

    const bool bWithinSegment = TargetDistance <= SegmentEnd ||
                                Index == VisualMovementPathPoints.Num() - 1;

    if (bWithinSegment) {
      const float LocalAlpha =
          (TargetDistance - SegmentStart) / FMath::Max(SegmentLength, KINDA_SMALL_NUMBER);
      return FMath::Lerp(VisualMovementPathPoints[Index - 1],
                         VisualMovementPathPoints[Index],
                         FMath::Clamp(LocalAlpha, 0.f, 1.f));
    }
  }

  return VisualMovementPathPoints.Last();
}

void AFighterPawn::ResetVisualMovementPath() {
  MovementProgress = 0.f;
  MovementStraightLineDistance = 0.f;
  VisualMovementPathPoints.Reset();
  VisualMovementCumulativeDistances.Reset();
  VisualMovementPathLength = 0.f;
}

void AFighterPawn::ConformPathPointToGround(FVector &Location) const {
  if (VisualGroundConformTraceHeight <= KINDA_SMALL_NUMBER) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  const FVector TraceStart =
      Location + FVector(0.f, 0.f, VisualGroundConformTraceHeight);
  const FVector TraceEnd =
      Location - FVector(0.f, 0.f, VisualGroundConformTraceHeight);

  FHitResult Hit;
  FCollisionQueryParams QueryParams(
      SCENE_QUERY_STAT(FighterMovementGroundConform), false, this);
  QueryParams.bTraceComplex = false;
  QueryParams.AddIgnoredActor(this);

  if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd,
                                      VisualGroundConformTraceChannel,
                                      QueryParams) &&
      Hit.bBlockingHit) {
    Location = Hit.Location;
    Location.Z += GetSimpleCollisionHalfHeight();
  }
}

void AFighterPawn::TickActiveProjectileFX(float DeltaSeconds) {
  if (ActiveProjectileFX.Num() <= 0) {
    return;
  }

  for (int32 Index = ActiveProjectileFX.Num() - 1; Index >= 0; --Index) {
    FActiveProjectileFX &Projectile = ActiveProjectileFX[Index];
    UNiagaraComponent *Component = Projectile.Component.Get();
    if (!Component) {
      ActiveProjectileFX.RemoveAtSwap(Index);
      continue;
    }

    const float TravelTime = Projectile.TravelTime;
    Projectile.ElapsedTime += DeltaSeconds;

    const float EffectiveTime =
        TravelTime > KINDA_SMALL_NUMBER ? TravelTime : KINDA_SMALL_NUMBER;
    const float Alpha =
        TravelTime > KINDA_SMALL_NUMBER
            ? FMath::Clamp(Projectile.ElapsedTime / EffectiveTime, 0.f, 1.f)
            : 1.f;
    const FVector NewLocation = FMath::Lerp(Projectile.StartLocation,
                                            Projectile.EndLocation, Alpha);
    Component->SetWorldLocation(NewLocation);
    Component->SetWorldRotation(
        (Projectile.EndLocation - Projectile.StartLocation).Rotation());

    if (Alpha >= 1.f) {
      Component->Deactivate();
      Component->SetAutoDestroy(true);
      ActiveProjectileFX.RemoveAtSwap(Index);
    }
  }
}

FVector AFighterPawn::ResolveFXOrigin(const FName &SocketName,
                                      const FVector &LocalOffset,
                                      FRotator *OutSocketRotation) const {
  const USceneComponent *SourceComponent =
      DisplayMesh ? static_cast<const USceneComponent *>(DisplayMesh)
                  : GetRootComponent();
  if (!SourceComponent) {
    if (OutSocketRotation) {
      *OutSocketRotation = GetActorRotation();
    }
    const FTransform ActorTransform = GetActorTransform();
    return ActorTransform.TransformPosition(LocalOffset);
  }

  FTransform SocketTransform = SourceComponent->GetComponentTransform();
  if (!SocketName.IsNone() && SourceComponent->DoesSocketExist(SocketName)) {
    SocketTransform = SourceComponent->GetSocketTransform(SocketName);
  }

  if (OutSocketRotation) {
    *OutSocketRotation = SocketTransform.Rotator();
  }

  return SocketTransform.TransformPosition(LocalOffset);
}

void AFighterPawn::SpawnPreAttackSoundAtLocation(
    const FVector &Location) const {
  if (AttackFX.PreAttackSound.IsNull()) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    if (USoundBase *SoundCue = AttackFX.PreAttackSound.LoadSynchronous()) {
      UGameplayStatics::SpawnSoundAtLocation(World, SoundCue, Location);
    }
  }
}

void AFighterPawn::PlayPreAttackFX(AFighterPawn *Target) {
  PlayMeleePreAttackFX(Target);

  if (AttackType == EFighterAttackType::Ranged && !SkaldWar::Resolve(this,Target).Weapon.IsSidearm) {
    PlayRangedPreAttackFX(Target);
  }
}

void AFighterPawn::TriggerAttackPresentationFX(AFighterPawn *Target) {
  if (HasAuthority()) {
    MulticastPlayPreAttackFX(Target);
    return;
  }

  PlayPreAttackFX(Target);
}

void AFighterPawn::PlayMeleePreAttackFX(AFighterPawn *Target) {
  if (AttackFX.PreAttackEffect.IsNull() && AttackFX.PreAttackSound.IsNull()) {
    return;
  }

  const float TargetHalfHeight =
      Target ? Target->GetSimpleCollisionHalfHeight() : GetSimpleCollisionHalfHeight();
  const FVector TargetLocation = (Target ? Target->GetActorLocation()
                                         : GetActorLocation()) +
                                 FVector(0.f, 0.f, TargetHalfHeight);
  FRotator SocketRotation;
  const FVector SpawnLocation =
      ResolveFXOrigin(AttackFX.PreAttackSocket, AttackFX.PreAttackOffset,
                      &SocketRotation);

  FVector Direction = (TargetLocation - SpawnLocation).GetSafeNormal();
  if (Direction.IsNearlyZero()) {
    Direction = SocketRotation.Vector();
  }
  FRotator SpawnRotation = Direction.Rotation();
  SpawnRotation += AttackFX.PreAttackAimOffset;

  if (!AttackFX.PreAttackEffect.IsNull()) {
    if (UWorld *World = GetWorld()) {
      if (UNiagaraSystem *Effect =
              AttackFX.PreAttackEffect.LoadSynchronous()) {
        UNiagaraComponent *NiagaraComponent =
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(
                World, Effect, SpawnLocation, SpawnRotation);
        if (NiagaraComponent) {
          NiagaraComponent->SetAutoDestroy(true);
        }
      }
    }
  }

  SpawnPreAttackSoundAtLocation(SpawnLocation);
}

void AFighterPawn::PlayRangedPreAttackFX(AFighterPawn *Target) {
  if (AttackType != EFighterAttackType::Ranged) {
    return;
  }

  if (!Target) {
    return;
  }

  const float TargetHalfHeight = Target->GetSimpleCollisionHalfHeight();
  const FVector TargetLocation =
      Target->GetActorLocation() + FVector(0.f, 0.f, TargetHalfHeight);
  FRotator SocketRotation;
  const FVector SpawnLocation =
      ResolveFXOrigin(AttackFX.ProjectileSocket, AttackFX.ProjectileOffset,
                      &SocketRotation);

  FVector Direction = (TargetLocation - SpawnLocation).GetSafeNormal();
  if (Direction.IsNearlyZero()) {
    Direction = SocketRotation.Vector();
  }
  const FRotator SpawnRotation = Direction.Rotation();

  SpawnProjectileFX(SpawnLocation, TargetLocation, SpawnRotation, Target);

  if (!AttackFX.ProjectileSound.IsNull()) {
    if (UWorld *World = GetWorld()) {
      if (USoundBase *SoundCue = AttackFX.ProjectileSound.LoadSynchronous()) {
        UGameplayStatics::SpawnSoundAtLocation(World, SoundCue, SpawnLocation);
      }
    }
  }
}

void AFighterPawn::SpawnProjectileFX(const FVector &SpawnLocation,
                                     const FVector &TargetLocation,
                                     const FRotator &SpawnRotation,
                                     AFighterPawn *Target) {
  if (AttackFX.bUseProjectileActor && AttackFX.ProjectileActorClass) {
    if (UWorld *World = GetWorld()) {
      const FTransform SpawnTransform(SpawnRotation, SpawnLocation);
      AActor *ProjectileActor = World->SpawnActorDeferred<AActor>(
          AttackFX.ProjectileActorClass, SpawnTransform, this, this,
          ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
      if (ProjectileActor) {
        ProjectileActor->FinishSpawning(SpawnTransform);

        if (ProjectileActor->GetClass()->ImplementsInterface(
                USkaldProjectileFXInterface::StaticClass())) {
          ISkaldProjectileFXInterface::Execute_InitializeProjectileFX(
              ProjectileActor, this, Target, SpawnLocation, TargetLocation);
        }
      }
    }
    return;
  }

  if (AttackFX.ProjectileEffect.IsNull()) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    if (UNiagaraSystem *Effect =
            AttackFX.ProjectileEffect.LoadSynchronous()) {
      UNiagaraComponent *ProjectileComponent =
          UNiagaraFunctionLibrary::SpawnSystemAtLocation(
              World, Effect, SpawnLocation, SpawnRotation);
      if (!ProjectileComponent) {
        return;
      }

      ProjectileComponent->SetAutoDestroy(false);

      const float Distance = FVector::Dist(SpawnLocation, TargetLocation);
      if (Distance > KINDA_SMALL_NUMBER &&
          !AttackFX.ProjectileDistanceParameter.IsNone()) {
        ProjectileComponent->SetVariableFloat(
            AttackFX.ProjectileDistanceParameter, Distance);
      }

      if (!AttackFX.ProjectileColorParameter.IsNone()) {
        ProjectileComponent->SetVariableLinearColor(
            AttackFX.ProjectileColorParameter, AttackFX.ProjectileColor);
      }

      const float Speed = FMath::Max(KINDA_SMALL_NUMBER, AttackFX.ProjectileSpeed);
      const float TravelTime =
          Distance > KINDA_SMALL_NUMBER ? Distance / Speed : 0.f;

      if (TravelTime <= 0.f) {
        ProjectileComponent->SetWorldLocation(TargetLocation);
        ProjectileComponent->Deactivate();
        ProjectileComponent->SetAutoDestroy(true);
        return;
      }

      FActiveProjectileFX Projectile;
      Projectile.Component = ProjectileComponent;
      Projectile.StartLocation = SpawnLocation;
      Projectile.EndLocation = TargetLocation;
      Projectile.TravelTime = TravelTime;
      Projectile.ElapsedTime = 0.f;
      ActiveProjectileFX.Add(MoveTemp(Projectile));
    }
  }
}

void AFighterPawn::MulticastPlayPreAttackFX_Implementation(AFighterPawn *Target) {
  PlayPreAttackFX(Target);
}

int32 AFighterPawn::LionId() const {
  return ChampionAwards && SkaldChampions::Enabled() ? SkaldWood::Profile(TCHAR_TO_UTF8(*FighterId.ToString())) : -1;
}

int32 AFighterPawn::WoodProfile() const {
  return SkaldChampions::Enabled() ? SkaldWood::Id(TCHAR_TO_UTF8(*FighterId.ToString())) : -1;
}

int32 AFighterPawn::NormalAllowance() const {
  return SkaldWood::Allowance(FateMovement(),LionFlags,true);
}

void AFighterPawn::RecordLionPath(const FSkaldMovePreview& Route,bool Normal) {
  if (!HasAuthority() || !SkaldChampions::Enabled() || Route.Path.Num()<2 || !GetGrid()) return;
  const int32 Id=LionId();
  double Inches=0.;
  for (int32 Index=1;Index<Route.Path.Num();++Index) {
    const FVector Delta=SkaldWar::CenterOf(GetGrid(),Route.Path[Index],FighterId)
                       -SkaldWar::CenterOf(GetGrid(),Route.Path[Index-1],FighterId);
    Inches+=(Id==9 ? Delta.Size2D() : Delta.Size())/101.6;
  }
  if (Id>0 && !(LionFlags&SkaldLion::Used)) LionTravel+=Inches;
  if (SkaldLion::Ready(Id,LionTravel) || ((Id==32 || Id==33) && LionTravel>=3.-1.e-6)) LionFlags|=SkaldLion::TravelReady;
  const int32 ProfileId=SkaldWood::Profile(TCHAR_TO_UTF8(*FighterId.ToString()));
  const bool Cavalry=ProfileId==8 || ProfileId==20 || ProfileId==32 || ProfileId==44;
  LionFlags=SkaldWood::Travel(Id,LionFlags,Normal,Inches,LionTravel,Cavalry);
  ForceNetUpdate();
}

void AFighterPawn::BeginActivation() {
  if (!IsAlive()) {
    return;
  }

  if (HasAuthority() && SkaldChampions::Enabled()) {
    ExpireRunes();
    LionFlags=SkaldWood::Start(LionFlags);
    OrderStamp=FGuid::NewGuid();
    LionFlags&=~SkaldOrders::Activation;
    ChampionState.Refresh(SkaldChampions::Window::Activation);
    LionTravel=0;
    LionFlags&=~(SkaldLion::TravelReady|SkaldClash::Moved|SkaldClash::NormalMove);
    if (SkaldLion::Regenerate(LionId(),LionFlags,Stats.Health,MaxHealth)) {
      const auto Previous=Stats;
      LionFlags|=SkaldLion::Used;
      ++Stats.Health;
      OnRep_Stats(Previous);
      ForceNetUpdate();
    }
  }
  ActionsRemaining = ActionsPerActivation;
  bIsCurrentlyActive = true;
  bHasActivatedThisRound = true;

  BroadcastActionsRemaining();
  UpdateActivationIndicator();

  if (AbilityComponent) {
    AbilityComponent->HandleActivationStarted();
  }

  if (UGridOverlayComponent *Grid = GetGrid()) {
    Grid->HighlightSelection(this);
  }
}

void AFighterPawn::ResetActivationState() {
  ActionsRemaining = ActionsPerActivation;
  bHasActivatedThisRound = false;
  bIsCurrentlyActive = false;

  BroadcastActionsRemaining();
  UpdateActivationIndicator();

  if (AbilityComponent) {
    AbilityComponent->HandleRoundStarted();
  }
}

void AFighterPawn::FinishActivation() {
  if (HasAuthority()) {
    if ((LionFlags&SkaldRune::Stationary) && !(LionFlags&SkaldClash::Moved) && IsAlive()) LionFlags|=SkaldRune::Stance;
    LionFlags=SkaldWood::Finish(LionFlags&~SkaldRune::Stationary);
    OrderStamp.Invalidate();
    LionFlags&=~SkaldOrders::Activation;
  }
  constexpr int32 ActivationFlags=SkaldLion::TravelReady|SkaldClash::NormalMove|SkaldClash::Moved;
  if (HasAuthority() && (LionFlags & ActivationFlags)) {
    LionFlags &= ~ActivationFlags;
    LionTravel = 0;
    ForceNetUpdate();
  }
  ActionsRemaining = 0;
  bIsCurrentlyActive = false;

  BroadcastActionsRemaining();
  UpdateActivationIndicator();

  if (AbilityComponent) {
    AbilityComponent->HandleActivationFinished();
  }

  if (UGridOverlayComponent *Grid = GetGrid()) {
    Grid->ClearSelectionHighlight();
  }
}

bool AFighterPawn::AtBattleEdge() const {
  auto* Board = GetGrid();
  if (!Board) return false;
  if (SkaldWar::Enabled()) return SkaldWar::AtEdge(Board,FighterId,CurrentCell);
  for (const auto& Cell : GetOccupiedCells())
    if (SkaldExit::Edge(Cell.X,Cell.Y,Board->GetWidth(),Board->GetLength())) return true;
  return false;
}

bool AFighterPawn::ConsumeAction() {
  if (!bIsCurrentlyActive || ActionsRemaining <= 0) {
    return false;
  }

  ActionsRemaining = FMath::Max(0, ActionsRemaining - 1);
  BroadcastActionsRemaining();
  return true;
}

bool AFighterPawn::TryRestoreAction() {
  if (!bIsCurrentlyActive || ActionsRemaining >= ActionsPerActivation) {
    return false;
  }

  ActionsRemaining = FMath::Clamp(ActionsRemaining + 1, 0, ActionsPerActivation);
  BroadcastActionsRemaining();
  return true;
}

bool AFighterPawn::TryRestoreReaction() {
  if (USkaldAbilityComponent *Ability = GetAbilityComponent()) {
    return Ability->TryRefreshReaction();
  }

  return false;
}

UGridOverlayComponent *AFighterPawn::GetGrid() const {
  if (IsValid(CachedGrid) &&
      Skald::GridOverlay::IsComponentFromVisibleLevel(CachedGrid)) {
    return CachedGrid;
  }

  CachedGrid = nullptr;

  if (UWorld *World = GetWorld()) {
    CachedGrid = Skald::GridOverlay::FindActiveGridOverlay(World);
  }

  return CachedGrid;
}

void AFighterPawn::SetSelectionIndicatorVisible(bool bVisible) {
  if (SkaldArmies::Enabled() && HealthWidget) {
    if (auto* Bar = Cast<UFighterHealthWidget>(HealthWidget->GetUserWidgetObject())) {
      Bar->SetHighlighted(bVisible);
    }
  }
  if (!SelectionDecal) {
    return;
  }

  SelectionDecal->SetVisibility(bVisible);
  SelectionDecal->SetHiddenInGame(!bVisible);
}

void AFighterPawn::SetTargetedIndicatorVisible(bool bVisible) {
  if (!TargetedDecal) {
    return;
  }

  TargetedDecal->SetVisibility(bVisible);
  TargetedDecal->SetHiddenInGame(!bVisible);
}

void AFighterPawn::NotifyPassiveBuffApplied(
    const FSkaldAbilityDefinition &Definition) {
  if (!Definition.IsValid()) {
    return;
  }

  int32 &Count = ActivePassiveBuffSources.FindOrAdd(Definition.AbilityId);
  ++Count;

  UpdatePassiveBuffDecalSize();
  UpdatePassiveBuffDecalTransform();
  RefreshPassiveBuffDecalMaterial();
  SetPassiveBuffVisible(true);
}

void AFighterPawn::NotifyPassiveBuffRemoved(FName AbilityId) {
  if (AbilityId.IsNone()) {
    return;
  }

  if (int32 *Count = ActivePassiveBuffSources.Find(AbilityId)) {
    *Count = FMath::Max(0, *Count - 1);
    if (*Count == 0) {
      ActivePassiveBuffSources.Remove(AbilityId);
    }
  }

  if (ActivePassiveBuffSources.Num() == 0) {
    SetPassiveBuffVisible(false);
  }
}

void AFighterPawn::ClearAllPassiveBuffIndicators() {
  ActivePassiveBuffSources.Empty();
  SetPassiveBuffVisible(false);
}

void AFighterPawn::NotifyStatusEffectApplied(
    FName AbilityId, const FText &AbilityName,
    const FSkaldAbilityStatDelta &Delta) {
  if (!HasAuthority()) {
    return;
  }

  if (!HasAnyDeltaMagnitude(Delta)) {
    return;
  }

  ApplyStatusEffectDelta(AbilityId, AbilityName, Delta, true);
}

void AFighterPawn::NotifyStatusEffectRemoved(
    FName AbilityId, const FText &AbilityName,
    const FSkaldAbilityStatDelta &Delta) {
  if (!HasAuthority()) {
    return;
  }

  if (!HasAnyDeltaMagnitude(Delta)) {
    return;
  }

  ApplyStatusEffectDelta(AbilityId, AbilityName, Delta, false);
}

void AFighterPawn::ClearFloatingStatusEffects() {
  ActiveStatusAggregates.Empty();
  ActiveBuffs.Reset();
  ActiveDebuffs.Reset();

  if (HasAuthority()) {
    OnRep_ActiveBuffs();
    OnRep_ActiveDebuffs();
  } else {
    UpdateFloatingStatusText();
    SetDebuffDecalVisible(false);
  }
}

void AFighterPawn::UpdateFloatingStatusText() {
  TArray<FText> BuffLines;
  BuildBuffStatusLines(BuffLines);
  ApplyStatusLinesToWidget(BuffStatusWidget, BuffLines);

  TArray<FText> DebuffLines;
  BuildDebuffStatusLines(DebuffLines);
  ApplyStatusLinesToWidget(DebuffStatusWidget, DebuffLines);
}

void AFighterPawn::UpdateFloatingStatusWidgetFacing() {
  const auto UpdateComponentFacing = [&](UWidgetComponent *Component) {
    if (!Component) {
      return;
    }

    const FRotator DesiredRotation =
        ResolveCameraFacingRotation(Component->GetComponentLocation());
    Component->SetWorldRotation(DesiredRotation);
  };

  UpdateComponentFacing(BuffStatusWidget);
  UpdateComponentFacing(DebuffStatusWidget);
}

void AFighterPawn::ApplyStatusLinesToWidget(UWidgetComponent *Component,
                                            const TArray<FText> &Lines) {
  if (!Component) {
    return;
  }

  const bool bShouldBeVisible = Lines.Num() > 0;
  Component->SetVisibility(bShouldBeVisible);
  Component->SetHiddenInGame(!bShouldBeVisible);

  if (UStatusEffectFloatingWidget *StatusWidget =
          Cast<UStatusEffectFloatingWidget>(Component->GetUserWidgetObject())) {
    StatusWidget->SetStatusLines(Lines);
  }
}

void AFighterPawn::BuildBuffStatusLines(TArray<FText> &OutLines) const {
  OutLines.Reset();
  OutLines.Reserve(ActiveBuffs.Num());

  for (const FActiveBuff &Buff : ActiveBuffs) {
    const FString Fragment = BuildDeltaFragment(Buff.Delta, true);
    if (Fragment.IsEmpty()) {
      continue;
    }

    const FText AbilityText = Buff.DisplayName.IsEmptyOrWhitespace()
                                 ? FText::FromName(Buff.SourceAbilityId)
                                 : Buff.DisplayName;

    FString Combined = AbilityText.ToString();
    if (!Fragment.IsEmpty()) {
      Combined = FString::Printf(TEXT("%s %s"), *Combined, *Fragment);
    }

    OutLines.Add(FText::FromString(Combined));
  }
}

void AFighterPawn::BuildDebuffStatusLines(TArray<FText> &OutLines) const {
  OutLines.Reset();
  OutLines.Reserve(ActiveDebuffs.Num());

  for (const FActiveDebuff &Debuff : ActiveDebuffs) {
    const FString Fragment = BuildDeltaFragment(Debuff.Delta, false);
    if (Fragment.IsEmpty()) {
      continue;
    }

    const FText AbilityText = Debuff.DisplayName.IsEmptyOrWhitespace()
                                 ? FText::FromName(Debuff.SourceAbilityId)
                                 : Debuff.DisplayName;

    FString Combined = AbilityText.ToString();
    if (!Fragment.IsEmpty()) {
      Combined = FString::Printf(TEXT("%s %s"), *Combined, *Fragment);
    }

    OutLines.Add(FText::FromString(Combined));
  }
}

void AFighterPawn::ApplyStatusEffectDelta(
    FName AbilityId, const FText &AbilityName,
    const FSkaldAbilityStatDelta &Delta, bool bIsApplying) {
  if (!HasAuthority()) {
    return;
  }

  if (!HasAnyDeltaMagnitude(Delta)) {
    return;
  }

  FName AggregatedKey = AbilityId;
  if (AggregatedKey.IsNone()) {
    const FString NameString = AbilityName.IsEmptyOrWhitespace()
                                   ? FString(TEXT("StatusEffect_None"))
                                   : AbilityName.ToString();
    AggregatedKey = FName(*NameString);
  }

  FStatusEffectAggregate &Aggregate =
      ActiveStatusAggregates.FindOrAdd(AggregatedKey);

  if (!AbilityName.IsEmptyOrWhitespace()) {
    Aggregate.DisplayName = AbilityName;
  }

  const int32 Direction = bIsApplying ? 1 : -1;
  AccumulateDelta(Aggregate.Delta, Delta, Direction);

  if (!HasAnyDeltaMagnitude(Aggregate.Delta)) {
    ActiveStatusAggregates.Remove(AggregatedKey);
  }

  RebuildActiveStatusArrays();
}

void AFighterPawn::RebuildActiveStatusArrays() {
  if (!HasAuthority()) {
    return;
  }

  ActiveBuffs.Reset();
  ActiveDebuffs.Reset();

  for (const TPair<FName, FStatusEffectAggregate> &Pair :
       ActiveStatusAggregates) {
    const FStatusEffectAggregate &Aggregate = Pair.Value;
    const FText AbilityText = Aggregate.DisplayName.IsEmptyOrWhitespace()
                                  ? FText::FromName(Pair.Key)
                                  : Aggregate.DisplayName;

    const FSkaldAbilityStatDelta PositiveDelta =
        ExtractPositiveDelta(Aggregate.Delta);
    const FSkaldAbilityStatDelta NegativeDelta =
        ExtractNegativeDelta(Aggregate.Delta);

    if (HasAnyDeltaMagnitude(PositiveDelta)) {
      FActiveBuff Buff;
      Buff.SourceAbilityId = Pair.Key;
      Buff.DisplayName = AbilityText;
      Buff.Delta = PositiveDelta;
      ActiveBuffs.Add(Buff);
    }

    if (HasAnyDeltaMagnitude(NegativeDelta)) {
      FActiveDebuff Debuff;
      Debuff.SourceAbilityId = Pair.Key;
      Debuff.DisplayName = AbilityText;
      Debuff.Delta = NegativeDelta;
      ActiveDebuffs.Add(Debuff);
    }
  }

  ActiveBuffs.Sort([](const FActiveBuff &A, const FActiveBuff &B) {
    return A.SourceAbilityId.LexicalLess(B.SourceAbilityId);
  });

  ActiveDebuffs.Sort([](const FActiveDebuff &A, const FActiveDebuff &B) {
    return A.SourceAbilityId.LexicalLess(B.SourceAbilityId);
  });

  OnRep_ActiveBuffs();
  OnRep_ActiveDebuffs();
}

FRotator AFighterPawn::ResolveCameraFacingRotation(
    const FVector &WidgetLocation) const {
  if (UWorld *World = GetWorld()) {
    if (APlayerCameraManager *Camera =
            UGameplayStatics::GetPlayerCameraManager(World, 0)) {
      const FVector CameraLocation = Camera->GetCameraLocation();
      const FVector DirectionToCamera = CameraLocation - WidgetLocation;

      if (!DirectionToCamera.IsNearlyZero()) {
        return DirectionToCamera.Rotation();
      }

      return (CameraLocation - GetActorLocation()).Rotation();
    }
  }

  return GetActorRotation();
}

bool AFighterPawn::HasAnyDeltaMagnitude(const FSkaldAbilityStatDelta &Delta) {
  return Delta.AttackDice != 0 || Delta.AttackDamage != 0 ||
         Delta.MeleeAttackDamage != 0 || Delta.RangedAttackDamage != 0 ||
         Delta.AttackRange != 0 || Delta.Movement != 0 ||
         Delta.Defence != 0 || Delta.Strength != 0 ||
         Delta.CriticalBonusDamage != 0;
}

FSkaldAbilityStatDelta AFighterPawn::ExtractPositiveDelta(
    const FSkaldAbilityStatDelta &Delta) {
  FSkaldAbilityStatDelta Result = Delta;
  Result.AttackDice = FMath::Max(0, Result.AttackDice);
  Result.AttackDamage = FMath::Max(0, Result.AttackDamage);
  Result.MeleeAttackDamage = FMath::Max(0, Result.MeleeAttackDamage);
  Result.RangedAttackDamage = FMath::Max(0, Result.RangedAttackDamage);
  Result.AttackRange = FMath::Max(0, Result.AttackRange);
  Result.Movement = FMath::Max(0, Result.Movement);
  Result.Defence = FMath::Max(0, Result.Defence);
  Result.Strength = FMath::Max(0, Result.Strength);
  Result.CriticalBonusDamage = FMath::Max(0, Result.CriticalBonusDamage);
  return Result;
}

FSkaldAbilityStatDelta AFighterPawn::ExtractNegativeDelta(
    const FSkaldAbilityStatDelta &Delta) {
  FSkaldAbilityStatDelta Result = Delta;
  Result.AttackDice = FMath::Min(0, Result.AttackDice);
  Result.AttackDamage = FMath::Min(0, Result.AttackDamage);
  Result.MeleeAttackDamage = FMath::Min(0, Result.MeleeAttackDamage);
  Result.RangedAttackDamage = FMath::Min(0, Result.RangedAttackDamage);
  Result.AttackRange = FMath::Min(0, Result.AttackRange);
  Result.Movement = FMath::Min(0, Result.Movement);
  Result.Defence = FMath::Min(0, Result.Defence);
  Result.Strength = FMath::Min(0, Result.Strength);
  Result.CriticalBonusDamage = FMath::Min(0, Result.CriticalBonusDamage);
  return Result;
}

void AFighterPawn::AccumulateDelta(FSkaldAbilityStatDelta &Target,
                                   const FSkaldAbilityStatDelta &Source,
                                   int32 Direction) {
  Target.AttackDice += Source.AttackDice * Direction;
  Target.AttackDamage += Source.AttackDamage * Direction;
  Target.MeleeAttackDamage += Source.MeleeAttackDamage * Direction;
  Target.RangedAttackDamage += Source.RangedAttackDamage * Direction;
  Target.AttackRange += Source.AttackRange * Direction;
  Target.Movement += Source.Movement * Direction;
  Target.Defence += Source.Defence * Direction;
  Target.Strength += Source.Strength * Direction;
  Target.CriticalBonusDamage += Source.CriticalBonusDamage * Direction;
}

FString AFighterPawn::BuildDeltaFragment(const FSkaldAbilityStatDelta &Delta,
                                         bool bPositive) {
  struct FStatusStatDescriptor {
    int32 FSkaldAbilityStatDelta::*Member;
    const TCHAR *Label;
  };

  static const FStatusStatDescriptor Descriptors[] = {
      {&FSkaldAbilityStatDelta::AttackDice, TEXT("ATK Dice")},
      {&FSkaldAbilityStatDelta::AttackDamage, TEXT("DMG")},
      {&FSkaldAbilityStatDelta::MeleeAttackDamage, TEXT("Melee DMG")},
      {&FSkaldAbilityStatDelta::RangedAttackDamage, TEXT("Ranged DMG")},
      {&FSkaldAbilityStatDelta::AttackRange, TEXT("RNG")},
      {&FSkaldAbilityStatDelta::Movement, TEXT("MOVE")},
      {&FSkaldAbilityStatDelta::Defence, TEXT("DEF")},
      {&FSkaldAbilityStatDelta::Strength, TEXT("STR")},
      {&FSkaldAbilityStatDelta::CriticalBonusDamage, TEXT("CRIT DMG")},
  };

  TArray<FString> Tokens;
  Tokens.Reserve(UE_ARRAY_COUNT(Descriptors));

  for (const FStatusStatDescriptor &Descriptor : Descriptors) {
    const int32 Value = Delta.*(Descriptor.Member);
    if (bPositive) {
      if (Value > 0) {
        Tokens.Add(FString::Printf(TEXT("+%d %s"), Value, Descriptor.Label));
      }
    } else {
      if (Value < 0) {
        Tokens.Add(FString::Printf(TEXT("%d %s"), Value, Descriptor.Label));
      }
    }
  }

  return Tokens.Num() > 0 ? FString::Join(Tokens, TEXT(" ")) : FString();
}

FString AFighterPawn::GetBattleEffectSummary() const {
  // These are the replicated lines used by the floating status widgets.
  TArray<FText> Buffs, Debuffs;
  BuildDebuffStatusLines(Debuffs);
  BuildBuffStatusLines(Buffs);
  TArray<FString> Effects;
  for (const auto &Line : Debuffs) Effects.Add(Line.ToString());
  for (const auto &Line : Buffs) Effects.Add(Line.ToString());
  if (Effects.IsEmpty()) return {};
  return Effects.Num() == 1 ? Effects[0] :
      FString::Printf(TEXT("%s    +%d more"), *Effects[0], Effects.Num()-1);
}

int32 AFighterPawn::HitTarget(const FFighterStats &Attack, const FFighterStats &Guard, int32 Critical) {
  const int32 Normal = GetBaseHitThreshold(Attack, Guard);
  return FMath::Min(Normal, Critical > 0 ? Critical : 6);
}

FIntPoint AFighterPawn::GetCurrentCell() const { return CurrentCell; }

int32 AFighterPawn::GetFootprintSideLength() const {
  return GridFootprint == EFighterPawnFootprint::FourCells ? 2 : 1;
}

TArray<FIntPoint> AFighterPawn::GetOccupiedCells(const FIntPoint &Anchor) const {
  const int32 SideLength = GetFootprintSideLength();
  TArray<FIntPoint> Cells;
  Cells.Reserve(SideLength * SideLength);

  for (int32 Y = 0; Y < SideLength; ++Y) {
    for (int32 X = 0; X < SideLength; ++X) {
      Cells.Add(Anchor + FIntPoint(X, Y));
    }
  }

  return Cells;
}

bool AFighterPawn::OccupiesCell(const FIntPoint &Cell) const {
  const TArray<FIntPoint> OccupiedCells = GetOccupiedCells();
  return OccupiedCells.Contains(Cell);
}

int32 AFighterPawn::GetFootprintDistanceToCell(const FIntPoint &Cell,
                                               FIntPoint *OutClosestCell) const {
  const TArray<FIntPoint> OccupiedCells = GetOccupiedCells();
  int32 BestDistance = TNumericLimits<int32>::Max();
  FIntPoint BestCell = CurrentCell;

  for (const FIntPoint &SelfCell : OccupiedCells) {
    const int32 Distance = FMath::Max(
        FMath::Abs(SelfCell.X - Cell.X), FMath::Abs(SelfCell.Y - Cell.Y));
    if (Distance < BestDistance) {
      BestDistance = Distance;
      BestCell = SelfCell;
      if (Distance == 0) {
        break;
      }
    }
  }

  if (OutClosestCell) {
    *OutClosestCell = BestCell;
  }

  return BestDistance;
}

int32 AFighterPawn::GetFootprintDistanceToFighter(
    const AFighterPawn *Other, FIntPoint *OutSelfCell,
    FIntPoint *OutOtherCell) const {
  if (!Other) {
    if (OutSelfCell) {
      *OutSelfCell = CurrentCell;
    }
    if (OutOtherCell) {
      *OutOtherCell = FIntPoint::ZeroValue;
    }
    return TNumericLimits<int32>::Max();
  }

  const TArray<FIntPoint> SelfCells = GetOccupiedCells();
  const TArray<FIntPoint> OtherCells = Other->GetOccupiedCells();

  int32 BestDistance = TNumericLimits<int32>::Max();
  FIntPoint BestSelf = CurrentCell;
  FIntPoint BestOther = Other->GetCurrentCell();

  for (const FIntPoint &SelfCell : SelfCells) {
    for (const FIntPoint &OtherCell : OtherCells) {
      const int32 Distance = FMath::Max(
          FMath::Abs(SelfCell.X - OtherCell.X),
          FMath::Abs(SelfCell.Y - OtherCell.Y));
      if (Distance < BestDistance) {
        BestDistance = Distance;
        BestSelf = SelfCell;
        BestOther = OtherCell;
        if (Distance == 0) {
          break;
        }
      }
    }
    if (BestDistance == 0) {
      break;
    }
  }

  if (OutSelfCell) {
    *OutSelfCell = BestSelf;
  }
  if (OutOtherCell) {
    *OutOtherCell = BestOther;
  }

  return BestDistance;
}

bool AFighterPawn::TreatsDifficultTerrainAsNormal() const {
  if (const USkaldAbilityComponent *Abilities = GetAbilityComponent()) {
    return Abilities->TreatsDifficultTerrainAsNormal();
  }

  return false;
}

bool AFighterPawn::CanIgnoreEngagementRestrictions() const {
  if (const USkaldAbilityComponent *Abilities = GetAbilityComponent()) {
    return Abilities->CanIgnoreEngagementRestrictions();
  }

  return false;
}

int32 AFighterPawn::GetCriticalHitThreshold() const {
  if (LionId()==14) return 5;
  if (const USkaldAbilityComponent *Abilities = GetAbilityComponent()) {
    return Abilities->GetCriticalHitThreshold();
  }

  return 6;
}

int32 AFighterPawn::GetMovementStepCost(const FIntPoint &From, const FIntPoint &To,
                                        const UGridOverlayComponent *Grid) const {
  if (From == To) {
    return 0;
  }

  const bool bTreatsTerrainAsNormal = TreatsDifficultTerrainAsNormal();
  const bool bDifficult = Grid && (Grid->IsDifficultTerrain(From) ||
                                   Grid->IsDifficultTerrain(To));
  if (!bDifficult || bTreatsTerrainAsNormal) {
    return 1;
  }

  return 2;
}

bool AFighterPawn::HasLineOfSightToFighter(
    const AFighterPawn *Other, int32 Range, UGridOverlayComponent *Grid,
    FIntPoint *OutSelfCell, FIntPoint *OutOtherCell) const {
  if (!Grid || !Other) {
    return false;
  }

  const TArray<FIntPoint> SelfCells = GetOccupiedCells();
  const TArray<FIntPoint> OtherCells = Other->GetOccupiedCells();

  bool bFoundLine = false;
  int32 BestDistance = TNumericLimits<int32>::Max();
  FIntPoint BestSelf = CurrentCell;
  FIntPoint BestOther = Other->GetCurrentCell();

  for (const FIntPoint &SelfCell : SelfCells) {
    for (const FIntPoint &OtherCell : OtherCells) {
      const int32 Distance = FMath::Max(
          FMath::Abs(SelfCell.X - OtherCell.X),
          FMath::Abs(SelfCell.Y - OtherCell.Y));
      if (Distance > Range) {
        continue;
      }
      if (!Grid->HasLineOfSight(SelfCell, OtherCell)) {
        continue;
      }

      if (!bFoundLine || Distance < BestDistance) {
        BestDistance = Distance;
        BestSelf = SelfCell;
        BestOther = OtherCell;
        bFoundLine = true;
        if (BestDistance == 0) {
          break;
        }
      }
    }
    if (BestDistance == 0) {
      break;
    }
  }

  if (!bFoundLine) {
    return false;
  }

  if (OutSelfCell) {
    *OutSelfCell = BestSelf;
  }
  if (OutOtherCell) {
    *OutOtherCell = BestOther;
  }

  return true;
}

void AFighterPawn::ApplyFootprintScale() {
  if (DisplayMesh) {
    const float Scale =
        GridFootprint == EFighterPawnFootprint::FourCells ? 2.f : 1.f;
    DisplayMesh->SetRelativeScale3D(FVector(Scale));
  }

  UpdateSelectionIndicatorSize();
  UpdateTargetedIndicatorSize();
  UpdatePassiveBuffDecalSize();
  UpdateDebuffDecalSize();
}

void AFighterPawn::UpdateSelectionIndicatorSize() {
  if (!SelectionDecal) {
    return;
  }

  const FVector DesiredSize =
      GridFootprint == EFighterPawnFootprint::FourCells
          ? SelectionDecalSizeFourCells
          : SelectionDecalSizeSingleCell;
  SelectionDecal->DecalSize = DesiredSize;
}

void AFighterPawn::UpdateSelectionIndicatorTransform() {
  if (!SelectionDecal || !CollisionComponent) {
    return;
  }

  const float CapsuleHalfHeight = CollisionComponent->GetScaledCapsuleHalfHeight();
  const float VerticalOffset = -CapsuleHalfHeight + SelectionDecalFloorOffset;
  SelectionDecal->SetRelativeLocation(FVector(0.f, 0.f, VerticalOffset));
}

void AFighterPawn::RefreshSelectionIndicatorMaterial() {
  if (!SelectionDecal) {
    return;
  }

  SelectionDecal->SetDecalMaterial(SelectionDecalMaterial);
}

void AFighterPawn::UpdateTargetedIndicatorSize() {
  if (!TargetedDecal) {
    return;
  }

  const FVector DesiredSize =
      GridFootprint == EFighterPawnFootprint::FourCells
          ? TargetedDecalSizeFourCells
          : TargetedDecalSizeSingleCell;
  TargetedDecal->DecalSize = DesiredSize;
}

void AFighterPawn::UpdateTargetedIndicatorTransform() {
  if (!TargetedDecal || !CollisionComponent) {
    return;
  }

  const float CapsuleHalfHeight = CollisionComponent->GetScaledCapsuleHalfHeight();
  const float VerticalOffset = -CapsuleHalfHeight + TargetedDecalFloorOffset;
  TargetedDecal->SetRelativeLocation(FVector(0.f, 0.f, VerticalOffset));
}

void AFighterPawn::RefreshTargetedIndicatorMaterial() {
  if (!TargetedDecal) {
    return;
  }

  TargetedDecal->SetDecalMaterial(TargetedDecalMaterial);
}

void AFighterPawn::SetPassiveBuffVisible(bool bVisible) {
  if (!PassiveBuffDecal) {
    return;
  }

  PassiveBuffDecal->SetVisibility(bVisible);
  PassiveBuffDecal->SetHiddenInGame(!bVisible);
}

void AFighterPawn::UpdatePassiveBuffDecalSize() {
  if (!PassiveBuffDecal) {
    return;
  }

  const FVector DesiredSize =
      GridFootprint == EFighterPawnFootprint::FourCells
          ? PassiveBuffDecalSizeFourCells
          : PassiveBuffDecalSizeSingleCell;
  PassiveBuffDecal->DecalSize = DesiredSize;
}

void AFighterPawn::UpdatePassiveBuffDecalTransform() {
  if (!PassiveBuffDecal || !CollisionComponent) {
    return;
  }

  const float CapsuleHalfHeight = CollisionComponent->GetScaledCapsuleHalfHeight();
  const float VerticalOffset =
      -CapsuleHalfHeight + PassiveBuffDecalFloorOffset;
  PassiveBuffDecal->SetRelativeLocation(FVector(0.f, 0.f, VerticalOffset));
}

void AFighterPawn::RefreshPassiveBuffDecalMaterial() {
  if (!PassiveBuffDecal) {
    return;
  }

  PassiveBuffDecal->SetDecalMaterial(PassiveBuffDecalMaterial);
}

void AFighterPawn::SetDebuffDecalVisible(bool bVisible) {
  if (!DebuffDecal) {
    return;
  }

  DebuffDecal->SetVisibility(bVisible);
  DebuffDecal->SetHiddenInGame(!bVisible);
}

void AFighterPawn::UpdateDebuffDecalSize() {
  if (!DebuffDecal) {
    return;
  }

  const FVector DesiredSize =
      GridFootprint == EFighterPawnFootprint::FourCells
          ? DebuffDecalSizeFourCells
          : DebuffDecalSizeSingleCell;
  DebuffDecal->DecalSize = DesiredSize;
}

void AFighterPawn::UpdateDebuffDecalTransform() {
  if (!DebuffDecal || !CollisionComponent) {
    return;
  }

  const float CapsuleHalfHeight =
      CollisionComponent->GetScaledCapsuleHalfHeight();
  const float VerticalOffset = -CapsuleHalfHeight + DebuffDecalFloorOffset;
  DebuffDecal->SetRelativeLocation(FVector(0.f, 0.f, VerticalOffset));
}

void AFighterPawn::RefreshDebuffDecalMaterial() {
  if (!DebuffDecal) {
    return;
  }

  DebuffDecal->SetDecalMaterial(DebuffDecalMaterial);
}

void AFighterPawn::RefreshDisplayMeshYawOffset() {
  if (DisplayMesh) {
    DisplayMeshYawOffset =
        FRotator::NormalizeAxis(DisplayMesh->GetRelativeRotation().Yaw);
  } else {
    DisplayMeshYawOffset = 0.f;
  }
}

FVector AFighterPawn::GetAlignedWorldLocation(const FIntPoint &Anchor) const {
  if (UGridOverlayComponent *Grid = GetGrid()) {
    const TArray<FIntPoint> Cells = GetOccupiedCells(Anchor);
    FVector AccumulatedLocation = FVector::ZeroVector;
    int32 CellCount = 0;

    for (const FIntPoint &Cell : Cells) {
      AccumulatedLocation += Grid->GridToWorld(Cell);
      ++CellCount;
    }

    if (CellCount > 0) {
      AccumulatedLocation /= static_cast<float>(CellCount);
      if (SkaldWar::Enabled()) AccumulatedLocation=SkaldWar::CenterOf(Grid,Anchor,FighterId);
      AccumulatedLocation.Z += GetSimpleCollisionHalfHeight();
      return AccumulatedLocation;
    }
  }

  return GetActorLocation();
}

void AFighterPawn::AlignToCurrentCell() {
  if (UGridOverlayComponent *Grid = GetGrid()) {
    const FIntPoint DerivedCell = Grid->WorldToGrid(GetActorLocation());
    if (DerivedCell != CurrentCell) {
      return;
    }

    const FVector AlignedLocation = GetAlignedWorldLocation(CurrentCell);
    SetActorLocation(AlignedLocation);
    MovementTargetLocation = AlignedLocation;
  }
}

int32 AFighterPawn::GetDisengageRange() const {
  return SkaldWood::Allowance(FateMovement(),LionFlags,false);
}

struct FSkaldMarchCache {
  struct FBody {
    FIntPoint Cell;
    FName Id;
    int32 Size;
    bool Attacker;
    bool operator==(const FBody& B) const {
      return Cell==B.Cell && Id==B.Id && Size==B.Size && Attacker==B.Attacker;
    }
  };
  TWeakObjectPtr<UGridOverlayComponent> Board;
  uint64 Revision=0;
  int32 Allowance=0;
  bool Pendant=false,IgnoreTerrain=false,Stop=false;
  TArray<FBody,TInlineAllocator<32>> Bodies;
  SkaldMarch::Options<FIntPoint> Paths;
  TArray<FIntPoint> Stops;
  TMap<FIntPoint,bool> Contacts;
};

static TAutoConsoleVariable<int32> CVarVerifyMarch(
    TEXT("skald.VerifyMarch"),0,TEXT("Compare normal Move hover against a fresh search. Disable before profiling."));

static TAutoConsoleVariable<float> CVarMarchPace(
    TEXT("skald.MarchPace"),1.f,TEXT("Server movement animation speed, 0.5 to 2.0. Applies on the next move."));

bool AFighterPawn::EnsureMarchField() const {
  TRACE_CPUPROFILER_EVENT_SCOPE(Skald_MarchSnapshot);
  auto* Board=GetGrid();
  if (!SkaldWar::Enabled() || !Board || !Board->GetWorld() ||
      !Board->IsCellInBounds(CurrentCell) || GetMoveRestriction()!=ESkaldTacticalBlock::None) {
    MarchCache.Reset();
    return false;
  }
  // Replicated bodies can change before the local occupancy mask catches up.
  // Compare the actual input set as well as the grid revision.
  TArray<FSkaldMarchCache::FBody,TInlineAllocator<32>> Bodies;
  Bodies.Add(FSkaldMarchCache::FBody{CurrentCell,FighterId,GetFootprintSideLength(),bIsAttacker});
  for (TActorIterator<AFighterPawn> It(Board->GetWorld());It;++It) {
    if (*It==this || !It->IsAlive() || It->IsActorBeingDestroyed() || It->GetGrid()!=Board) continue;
    Bodies.Add(FSkaldMarchCache::FBody{It->GetCurrentCell(),It->GetFighterId(),
        It->GetFootprintSideLength(),It->bIsAttacker});
  }
  const int32 Allowance=NormalAllowance();
  const bool Pendant=!!(ReadyKit() & SkaldKit::Pendant);
  const bool IgnoreTerrain=TreatsDifficultTerrainAsNormal();
  const bool Stop=MustStopOnNewContact();
  if (MarchCache && MarchCache->Board.Get()==Board && MarchCache->Revision==Board->GetMarchRevision() &&
      MarchCache->Allowance==Allowance && MarchCache->Pendant==Pendant &&
      MarchCache->IgnoreTerrain==IgnoreTerrain && MarchCache->Stop==Stop && MarchCache->Bodies==Bodies)
    return true;

  TRACE_CPUPROFILER_EVENT_SCOPE(Skald_MarchBuild);
  TSharedPtr<FSkaldMarchCache> Fresh=MakeShared<FSkaldMarchCache>();
  Fresh->Board=Board;
  Fresh->Revision=Board->GetMarchRevision();
  Fresh->Allowance=Allowance;
  Fresh->Pendant=Pendant;
  Fresh->IgnoreTerrain=IgnoreTerrain;
  Fresh->Stop=Stop;
  Fresh->Bodies=MoveTemp(Bodies);
  TArray<FIntPoint> From,To;
  ValidateMovementDestination(CurrentCell,Allowance,From,To,Board,nullptr,false,&Fresh->Stops,Fresh.Get());
  if (Pendant && !IgnoreTerrain) {
    // This superset supplies the highlights. Keep both trees so a shorter
    // pendant route never replaces a legal ordinary move.
    Fresh->Stops.Reset();
    ValidateMovementDestination(CurrentCell,Allowance,From,To,Board,nullptr,true,&Fresh->Stops,Fresh.Get());
  }
  MarchCache=MoveTemp(Fresh);
  return true;
}

void AFighterPawn::CollectMeasuredStops(TArray<FIntPoint>& Stops) const {
  Stops.Reset();
  if (EnsureMarchField()) Stops=MarchCache->Stops;
}

bool AFighterPawn::PreviewMarch(FIntPoint At,TArray<FIntPoint>& Path,int32& Ticks,bool& Pendant,bool& Contact) const {
  TRACE_CPUPROFILER_EVENT_SCOPE(Skald_MarchHover);
  Path.Reset();
  Ticks=0;
  Pendant=false;
  Contact=false;
  if (!EnsureMarchField()) return false;
  const auto* Tree=MarchCache->Paths.Select(At,Pendant);
  const bool Found=Tree && Tree->Trace(CurrentCell,At,[&](FIntPoint Step){ Path.Add(Step); });
  if (Found) {
    Ticks=Tree->Cost(At);
    if (!MarchCache->Contacts.Contains(At)) MarchCache->Contacts.Add(At,StopsAtContact(At));
    Contact=MarchCache->Contacts.FindChecked(At);
  }
#if !UE_BUILD_SHIPPING
  if (CVarVerifyMarch.GetValueOnGameThread()!=0) {
    bool Spent=false;
    const auto Check=MeasureMove(At,&Spent);
    const bool Legal=Check.Block==ESkaldTacticalBlock::None;
    int32 Total=0;
    for (int32 I=1;I<Check.Path.Num();++I)
      Total+=SkaldWar::Step(this,GetGrid(),Check.Path[I-1],Check.Path[I],Spent);
    if (Legal!=Found || (Legal && (Check.Path!=Path || Total!=Ticks || Spent!=Pendant ||
        Contact!=StopsAtContact(At)))) {
      UE_LOG(LogTemp,Error,TEXT("[MarchMismatch] %s Cell=%s Cached=%d Search=%d Cost=%d/%d"),
          *GetName(),*At.ToString(),int32(Found),int32(Legal),Ticks,Total);
      MarchCache.Reset();
      Path.Reset();
      return false;
    }
  }
#endif
  return Found;
}

bool AFighterPawn::ValidateMovementDestination(
    const FIntPoint &TargetCell, int32 MaxDistance,
    TArray<FIntPoint> &OutPreviousCells, TArray<FIntPoint> &OutTargetCells,
    UGridOverlayComponent *&OutGrid, FSkaldMovePreview* Preview, bool bPendantMove, TArray<FIntPoint>* Stops,
    FSkaldMarchCache* Capture) const {
  TRACE_CPUPROFILER_EVENT_SCOPE(Skald_MarchSearch);
  auto* Tree=Capture ? (bPendantMove ? &Capture->Paths.pendant : &Capture->Paths.ordinary) : nullptr;
  if (MaxDistance <= 0) {
    return false;
  }

  OutGrid = GetGrid();
  if (!OutGrid) {
    return false;
  }

  const FIntPoint StartCell = CurrentCell;
  if (!OutGrid->IsCellInBounds(TargetCell) || !OutGrid->IsCellInBounds(StartCell)) return false;
  const int32 Distance = FMath::Max(
      FMath::Abs(TargetCell.X - StartCell.X),
      FMath::Abs(TargetCell.Y - StartCell.Y));
  if (!SkaldWar::Enabled() && Distance > MaxDistance) {
    return false;
  }

  OutPreviousCells = GetOccupiedCells();
  OutTargetCells = GetOccupiedCells(TargetCell);
  if (OutTargetCells.Num() == 0) {
    return false;
  }

  const SkaldWar::FPlacement Field(OutGrid,FighterId,this);
  auto CanRest = [&](FIntPoint At,const TArray<FIntPoint>& Cells) {
    if (Cells.IsEmpty()) return false;
    for (const FIntPoint& Cell:Cells) {
      if (!OutGrid->IsCellInBounds(Cell) || OutGrid->IsObscured(Cell) ||
          (OutGrid->IsOccupied(Cell) && !OutPreviousCells.Contains(Cell))) return false;
    }
    return Field.Clear(At,At);
  };
  if (!Stops && !CanRest(TargetCell,OutTargetCells)) return false;
  MaxDistance=SkaldWar::Budget(MaxDistance);
  if (!Stops && StartCell==TargetCell) return true;

  TSet<FIntPoint> IgnoredCells;
  for (const FIntPoint &Cell : OutPreviousCells) {
    IgnoredCells.Add(Cell);
  }

  auto CanOccupyAnchor = [&](const FIntPoint &Anchor) {
    const TArray<FIntPoint> CandidateCells = GetOccupiedCells(Anchor);
    for (const FIntPoint &Cell : CandidateCells) {
      if (!OutGrid->IsCellInBounds(Cell) || OutGrid->IsObscured(Cell)) {
        return false;
      }
      if (OutGrid->IsOccupied(Cell) && !IgnoredCells.Contains(Cell) && !Field.Friendly(Cell)) {
        return false;
      }
    }
    return true;
  };

  static const FIntPoint Directions[8] = {
      FIntPoint(1, 0),  FIntPoint(-1, 0), FIntPoint(0, 1),  FIntPoint(0, -1),
      FIntPoint(1, 1),  FIntPoint(1, -1), FIntPoint(-1, 1), FIntPoint(-1, -1)};

  TMap<FIntPoint, FIntPoint> PreviousAnchor;
  int32 Cost=0;
  // One synchronous search sees one board. Gather opponents once instead
  // of iterating every pawn in the world at each expanded anchor.
  TArray<AFighterPawn*,TInlineAllocator<16>> Opponents;
  if (MustStopOnNewContact() && GetWorld()) {
    for (TActorIterator<AFighterPawn> It(GetWorld());It;++It)
      if (It->bIsAttacker!=bIsAttacker && It->IsAlive() && It->GetGrid()==OutGrid)
        Opponents.Add(*It);
  }
  auto Expand = [&](FIntPoint Cell,auto Candidate,auto Relax) {
    if (Cell!=StartCell && !Opponents.IsEmpty()) {
      const bool* Known=Capture ? Capture->Contacts.Find(Cell) : nullptr;
      const bool Contact=Known ? *Known : Opponents.ContainsByPredicate(
          [&](const AFighterPawn* Enemy){return SkaldWar::InContact(this,Enemy,Cell);});
      if (Capture && !Known) Capture->Contacts.Add(Cell,Contact);
      if (Contact) return;
    }
    for (const FIntPoint &Dir : Directions) {
      const FIntPoint Next = Cell + Dir;
      if (!Candidate(Next) || !OutGrid->IsCellInBounds(Next) ||
          !OutGrid->CanTraverseVertical(Cell, Next) || !Field.Clear(Cell,Next,true)) {
        continue;
      }

      if (!CanOccupyAnchor(Next)) {
        continue;
      }

      if (Dir.X != 0 && Dir.Y != 0) {
        const FIntPoint StepX(Dir.X, 0);
        const FIntPoint StepY(0, Dir.Y);
        const TArray<FIntPoint> FromCells = GetOccupiedCells(Cell);
        const TArray<FIntPoint> NextCells = GetOccupiedCells(Next);
        TSet<FIntPoint> NextCellSet;
        NextCellSet.Reserve(NextCells.Num());
        for (const FIntPoint &NextCell : NextCells) {
          NextCellSet.Add(NextCell);
        }

        auto IsBlocked = [&](const FIntPoint &CheckCell) {
          if (!OutGrid->IsCellInBounds(CheckCell) ||
              OutGrid->IsObscured(CheckCell)) {
            return true;
          }
          if (OutGrid->IsOccupied(CheckCell) && !IgnoredCells.Contains(CheckCell) &&
              !NextCellSet.Contains(CheckCell)) {
            return true;
          }
          return false;
        };

        bool bDiagonalClear = true;
        for (const FIntPoint &FromCell : FromCells) {
          if (IsBlocked(FromCell + StepX) || IsBlocked(FromCell + StepY)) {
            bDiagonalClear = false;
            break;
          }
        }

        if (!bDiagonalClear) {
          continue;
        }
      }

      const int32 StepCost =
          SkaldWar::Step(this, OutGrid, Cell, Next, bPendantMove);
      if (Relax(Next, StepCost)) {
        if (Preview) PreviousAnchor.Add(Next,Cell);
        if (Tree) Tree->Improve(Next,Cell);
      }
    }
  };
  const bool bTargetReachable=SkaldRoute::Search(StartCell,MaxDistance,Expand,
      [&](FIntPoint At,int32 Spent) {
        if (Stops) {
          if (At!=StartCell && CanRest(At,GetOccupiedCells(At))) {
            Stops->Add(At);
            if (Tree) Tree->Allow(At,Spent);
          }
          return false;
        }
        if (At!=TargetCell) return false;
        Cost=Spent;
        return true;
      });
  if (Preview && bTargetReachable) {
    Preview->PathCost = SkaldWar::Enabled() ? FMath::DivideAndRoundUp(Cost,SkaldWar::Precision) : Cost;
    Preview->Footprint = OutTargetCells;
    for (FIntPoint Cell = TargetCell; Cell != StartCell; Cell = PreviousAnchor.FindChecked(Cell)) {
      Preview->Path.Add(Cell);
    }
    Preview->Path.Add(StartCell);
    Algo::Reverse(Preview->Path);
  }
  return bTargetReachable;
}

bool AFighterPawn::CommitMovementToCell(
    const FIntPoint &PreviousCell, const FIntPoint &TargetCell,
    UGridOverlayComponent *Grid, const TArray<FIntPoint> &PreviousCells,
    const TArray<FIntPoint> &TargetCells, int32 Distance, bool bSpendAction,
    bool bNotifyAbilityComponent, bool bVoluntaryBonus, bool* bEntryStarted, const FSkaldMovePreview* Approved) {
  if (FollowKind!=SkaldReact::Kind::Idle) return false;
  if ((bSpendAction || bVoluntaryBonus) && HasAuthority() && SkaldChampions::Enabled() && IsCurrentlyActive())
    CheckSpearEntry(PreviousCell,TargetCell);
  if (Grid) {
    for (const FIntPoint &Cell : PreviousCells) {
      Grid->SetOccupied(Cell, false);
    }
  }

  if (SkaldChampions::Enabled() && IsCurrentlyActive() && TargetCell!=PreviousCell) LionFlags|=SkaldClash::Moved;
  MarchPace=FMath::Clamp(CVarMarchPace.GetValueOnGameThread(),.5f,2.f);
  ApprovedAnchors.Reset();
  if (SkaldWar::Enabled() && Approved && Approved->Path.Num()>1 &&
      Approved->Path[0]==PreviousCell && Approved->Path.Last()==TargetCell)
    ApprovedAnchors=Approved->Path;
  MovementSourceCell = PreviousCell;
  CurrentCell = TargetCell;

  const FVector NewLocation =
      Grid ? GetAlignedWorldLocation(TargetCell) : GetActorLocation();
  MovementTargetLocation = NewLocation;
  RefreshDisplayMeshYawOffset();
  FaceTowardsCells(PreviousCell, TargetCell);
  FaceTowardsLocation(NewLocation);

  ResolveTrapsAtDestination(TargetCells);

  if (!IsAlive()) {
    ResetFollow();
    if (Grid) {
      Grid->ClearHighlights();
    }
    SetIsMoving(false);
    return false;
  }

  const float EffectiveTolerance =
      FMath::Max(MovementStopTolerance, KINDA_SMALL_NUMBER);
  const bool bAlreadyAtTarget =
      GetActorLocation().Equals(MovementTargetLocation, EffectiveTolerance);

  if (MovementSpeed <= KINDA_SMALL_NUMBER || bAlreadyAtTarget) {
    SetActorLocation(MovementTargetLocation);
    MovementTargetLocation = GetActorLocation();
    SetIsMoving(false);
  } else {
    SetIsMoving(true);
  }

  if (bSpendAction) {
    ConsumeAction();
  }

  if (bNotifyAbilityComponent && AbilityComponent) {
    AbilityComponent->NotifyOwnerMoved(Distance);
  }

  if (Grid) {
    for (const FIntPoint &Cell : TargetCells) {
      Grid->SetOccupied(Cell, true);
    }
    Grid->ClearHighlights();
  }

  if (PreviousCell != TargetCell) {
    BroadcastMovementEvent(PreviousCells, TargetCells);
  }
  if (FollowKind==SkaldReact::Kind::Entry) {
    if (bEntryStarted) *bEntryStarted=true;
    NextFollow();
  }

  return true;
}

void AFighterPawn::BroadcastMovementEvent(
    const TArray<FIntPoint> &PreviousCells,
    const TArray<FIntPoint> &TargetCells) {
  if (!HasAuthority() || PreviousCells.Num() == 0 || TargetCells.Num() == 0) {
    return;
  }

  USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance());
  if (!GI) {
    return;
  }

  UGridBattleManager *BattleManager = GI->GridBattleManager;
  if (!BattleManager) {
    return;
  }

  const TArray<AFighterPawn *> Fighters =
      BattleManager->GetInitiativeOrderSnapshot();
  for (AFighterPawn *Fighter : Fighters) {
    if (!Fighter || Fighter == this) {
      continue;
    }

    if (USkaldAbilityComponent *Ability = Fighter->GetAbilityComponent()) {
      Ability->NotifyOtherFighterMoved(this, PreviousCells, TargetCells);
    }
  }
}

bool AFighterPawn::HasAdjacentEnemyAtAnchor(
    const FIntPoint &Anchor,
    const TArray<AFighterPawn *> &FighterSnapshot) const {
  if (!IsAlive()) {
    return false;
  }

  const TArray<FIntPoint> CandidateCells = GetOccupiedCells(Anchor);
  if (CandidateCells.Num() == 0) {
    return false;
  }

  for (AFighterPawn *Fighter : FighterSnapshot) {
    if (!Fighter || Fighter == this) {
      continue;
    }
    if (!Fighter->IsAlive() || (SkaldWar::Enabled() ? Fighter->bIsAttacker==bIsAttacker : Fighter->Faction == Faction) ||
        Fighter->IsActorBeingDestroyed()) {
      continue;
    }

    if (SkaldWar::Enabled()) {
      if (SkaldWar::InContact(this,Fighter,Anchor)) return true;
      continue;
    }
    const TArray<FIntPoint> OtherCells = Fighter->GetOccupiedCells();
    for (const FIntPoint &SelfCell : CandidateCells) {
      for (const FIntPoint &OtherCell : OtherCells) {
        const int32 Distance = FMath::Max(
            FMath::Abs(SelfCell.X - OtherCell.X),
            FMath::Abs(SelfCell.Y - OtherCell.Y));
        if (Distance <= 1) {
          return true;
        }
      }
    }
  }

  return false;
}

bool AFighterPawn::MustStopOnNewContact() const {
  return SkaldWar::Enabled() && !IsEngaged() && !CanIgnoreEngagementRestrictions();
}

bool AFighterPawn::StopsAtContact(const FIntPoint& Anchor) const {
  return Anchor!=CurrentCell && MustStopOnNewContact() && EngagedAt(Anchor);
}

bool AFighterPawn::HasAdjacentEnemyAtAnchor(const FIntPoint &Anchor) const {
  if (SkaldWar::Enabled() && GetWorld()) {
    for (TActorIterator<AFighterPawn> It(GetWorld()); It; ++It)
      if (It->bIsAttacker!=bIsAttacker && It->IsAlive() && It->GetGrid()==GetGrid() &&
          SkaldWar::InContact(this,*It,Anchor)) return true;
    return false;
  }
  if (const USkaldGameInstance *GI =
          Cast<USkaldGameInstance>(GetGameInstance())) {
    if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
      const TArray<AFighterPawn *> Fighters =
          BattleManager->GetInitiativeOrderSnapshot();
      return HasAdjacentEnemyAtAnchor(Anchor, Fighters);
    }
  }
  return false;
}

ESkaldTacticalBlock AFighterPawn::GetMoveRestriction() const {
  if (!bIsCurrentlyActive) {
    return ESkaldTacticalBlock::Inactive;
  }
  if (IsMoving() || IsResolvingQueuedAttack()) {
    return ESkaldTacticalBlock::Busy;
  }
  if (ActionsRemaining <= 0) {
    return ESkaldTacticalBlock::NoActions;
  }
  if (bIsEngaged && !CanIgnoreEngagementRestrictions()) {
    return ESkaldTacticalBlock::Engaged;
  }
  return NormalAllowance() > 0 ? ESkaldTacticalBlock::None : ESkaldTacticalBlock::NoMovement;
}

FSkaldMovePreview AFighterPawn::PreviewMove(FIntPoint TargetCell) const {
  return MeasureMove(TargetCell,nullptr);
}

FSkaldMovePreview AFighterPawn::MeasureMove(FIntPoint TargetCell,bool* UsedPendant) const {
  if (UsedPendant) *UsedPendant=false;
  FSkaldMovePreview Result;
  Result.MovementBudget = NormalAllowance();
  Result.Block = GetMoveRestriction();
  if (Result.Block != ESkaldTacticalBlock::None) {
    return Result;
  }
  if (TargetCell == CurrentCell) {
    Result.Block = ESkaldTacticalBlock::SameCell;
    return Result;
  }
  UGridOverlayComponent* Grid = nullptr;
  TArray<FIntPoint> PreviousCells;
  TArray<FIntPoint> TargetCells;
  const bool Pendant=!!(ReadyKit() & SkaldKit::Pendant);
  if (ValidateMovementDestination(TargetCell,NormalAllowance(),PreviousCells,TargetCells,Grid,&Result,!SkaldWar::Enabled() && Pendant))
    return Result;
  if (SkaldWar::Enabled() && Pendant &&
      ValidateMovementDestination(TargetCell,NormalAllowance(),PreviousCells,TargetCells,Grid,&Result,true)) {
    if (UsedPendant) *UsedPendant=true;
    return Result;
  }
  Result.Block = Grid ? ESkaldTacticalBlock::Unreachable : ESkaldTacticalBlock::NoGrid;
  return Result;
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
bool AFighterPawn::CanPreviewAutomationMove(FIntPoint TargetCell) const {
  if (GetMoveRestriction() != ESkaldTacticalBlock::None || TargetCell == CurrentCell) {
    return false;
  }
  UGridOverlayComponent* Grid = nullptr;
  TArray<FIntPoint> PreviousCells;
  TArray<FIntPoint> TargetCells;
  if (SkaldWar::Enabled() && (ReadyKit() & SkaldKit::Pendant))
    return MeasureMove(TargetCell,nullptr).Block==ESkaldTacticalBlock::None;
  return ValidateMovementDestination(TargetCell, NormalAllowance(), PreviousCells,
                                     TargetCells, Grid);
}
#endif

void AFighterPawn::MoveToCell(FIntPoint TargetCell) {
  if (TargetCell==CurrentCell || GetMoveRestriction() != ESkaldTacticalBlock::None) {
    return;
  }

  UGridOverlayComponent *Grid = nullptr;
  TArray<FIntPoint> PreviousCells;
  TArray<FIntPoint> TargetCells;
  FSkaldMovePreview Route;
  auto* PathOut=SkaldWar::Enabled() ? &Route : nullptr;
  // Try the normal path first. Spend the pendant only when it makes
  // the requested move possible. Never relax a charge or disengage.
  if (!ValidateMovementDestination(TargetCell, NormalAllowance(), PreviousCells,
                                   TargetCells, Grid, PathOut)) {
    if (!(ReadyKit() & SkaldKit::Pendant)) return;
    PreviousCells.Reset();
    TargetCells.Reset();
    if (!ValidateMovementDestination(TargetCell, NormalAllowance(), PreviousCells, TargetCells, Grid, PathOut, true)) return;
    SpendKit(SkaldKit::Pendant,TEXT("Difficult terrain ignored"));
  }
  if (!Grid) {
    return;
  }

  const FIntPoint PreviousCell = CurrentCell;
  const int32 Distance = FMath::Max(
      FMath::Abs(TargetCell.X - PreviousCell.X),
      FMath::Abs(TargetCell.Y - PreviousCell.Y));

  if (HasAuthority() && SkaldChampions::Enabled() && PreviousCell!=TargetCell) {
    LionFlags|=SkaldClash::Moved;
    if (LionId()==17) LionFlags|=SkaldClash::NormalMove;
  }
  bHedgeNormal=true;
  if (PathOut && TryHedge(Route,false)) return;
  if (PathOut) RecordLionPath(Route,true);
  CommitMovementToCell(PreviousCell, TargetCell, Grid, PreviousCells,
                       TargetCells, Distance, true,true,false,nullptr,&Route);
  RecalculateBattleEngagement();
}

bool AFighterPawn::TryDisengageToCell(FIntPoint TargetCell) {
  if (!bIsCurrentlyActive || ActionsRemaining <= 0 || IsResolvingQueuedAttack()) {
    return false;
  }
  if (!bIsEngaged) {
    return false;
  }

  const int32 DisengageRange = GetDisengageRange();
  if (DisengageRange <= 0) {
    return false;
  }

  if (TargetCell == CurrentCell) {
    return false;
  }

  UGridOverlayComponent *Grid = nullptr;
  TArray<FIntPoint> PreviousCells;
  TArray<FIntPoint> TargetCells;
  FSkaldMovePreview Route;
  if (!ValidateMovementDestination(TargetCell, DisengageRange, PreviousCells,
                                   TargetCells, Grid, SkaldWar::Enabled() ? &Route : nullptr)) {
    return false;
  }

  TArray<AFighterPawn *> FighterSnapshot;
  if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
    if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
      FighterSnapshot = BattleManager->GetInitiativeOrderSnapshot();
    }
  }

  if (HasAdjacentEnemyAtAnchor(TargetCell, FighterSnapshot)) {
    return false;
  }

  if (!HasAuthority() || IsMoving() || IsResolvingQueuedAttack()) return false;
  int32 Checks = 0;
  for (AFighterPawn* Enemy : FighterSnapshot) {
    if (!IsValid(Enemy) || Enemy==this || (SkaldWar::Enabled() ? Enemy->bIsAttacker==bIsAttacker : Enemy->Faction==Faction) || !Enemy->IsAlive() || Enemy->IsActorBeingDestroyed()) continue;
    if (SkaldWar::Enabled() ? SkaldWar::InContact(this,Enemy,CurrentCell)
                            : SkaldKit::Contact(GetFootprintDistanceToFighter(Enemy))) ++Checks;
  }
  auto* Game = GetGameInstance<USkaldGameInstance>();
  if (!Game || !Checks) return false;
  const FString Key = FighterId.ToString();
  const bool Agile = SkaldChampions::Enabled() ? SkaldWood::Agile(WoodProfile()) :
      Faction == ESkaldFaction::Elf && Key != TEXT("OME-09") && !Key.EndsWith(TEXT("Ent"),ESearchCase::IgnoreCase);
  bool UsedBoots = false;
  const bool Passed = SkaldKit::CheckExit(Checks,Agile ? 3 : 4,!!(ReadyKit() & SkaldKit::Boots),
      UsedBoots,[Game]() { return Game->CombatRandomStream.RandRange(1,6); });
  const FString CheckResult = FString::Printf(TEXT("%s   /   %d checks   /   %d+"),
      Passed ? TEXT("Disengaged") : TEXT("Still engaged"),Checks,Agile ? 3 : 4);
  if (UsedBoots) SpendKit(SkaldKit::Boots,CheckResult);
  else if (auto* BoardState = GetWorld()->GetGameState<ASkaldGameState>()) {
    BoardState->ArtifactNotice = CheckResult;
    BoardState->ForceNetUpdate();
  }
  if (!Passed) {
    ConsumeAction();
    if (!ActionsRemaining && Game->GridBattleManager && Game->GridBattleManager->GetActiveFighter()==this)
      Game->GridBattleManager->FinishActivation(this);
    return false;
  }

  const FIntPoint PreviousCell = CurrentCell;
  const int32 Distance = FMath::Max(
      FMath::Abs(TargetCell.X - PreviousCell.X),
      FMath::Abs(TargetCell.Y - PreviousCell.Y));

  if (SkaldChampions::Enabled()) LionFlags|=SkaldClash::Moved;
  bHedgeNormal=false;
  if (TryHedge(Route,false)) return true;
  RecordLionPath(Route);
  const bool bCompletedMovement =
      CommitMovementToCell(PreviousCell, TargetCell, Grid, PreviousCells,
                           TargetCells, Distance, true,true,false,nullptr,&Route);
  RecalculateBattleEngagement();
  return bCompletedMovement || !IsAlive();
}

bool AFighterPawn::TryTeleportToCell(FIntPoint TargetCell, int32 MaxDistance,
                                     bool bRequireLineOfSight) {
  UGridOverlayComponent *Grid = GetGrid();
  if (!Grid) {
    return false;
  }

  const FIntPoint StartCell = CurrentCell;
  const int32 Distance = FMath::Max(FMath::Abs(TargetCell.X - StartCell.X),
                                    FMath::Abs(TargetCell.Y - StartCell.Y));
  if (MaxDistance > 0 && Distance > MaxDistance) {
    return false;
  }

  const TArray<FIntPoint> PreviousCells = GetOccupiedCells(StartCell);
  const TArray<FIntPoint> TargetCells = GetOccupiedCells(TargetCell);
  if (TargetCells.Num() == 0 || (SkaldWar::Enabled() && !SkaldWar::FPlacement(Grid,FighterId,this).Clear(TargetCell,TargetCell))) {
    return false;
  }

  bool bHasLineOfSight = !bRequireLineOfSight;

  for (const FIntPoint &Cell : TargetCells) {
    if (!Grid->IsCellInBounds(Cell) || Grid->IsObscured(Cell)) {
      return false;
    }

    const bool bPreviouslyOccupied = PreviousCells.Contains(Cell);
    if (!bPreviouslyOccupied && Grid->IsOccupied(Cell)) {
      return false;
    }
  }

  if (bRequireLineOfSight) {
    for (const FIntPoint &FromCell : PreviousCells) {
      for (const FIntPoint &ToCell : TargetCells) {
        if (Grid->HasLineOfSight(FromCell, ToCell)) {
          bHasLineOfSight = true;
          break;
        }
      }

      if (bHasLineOfSight) {
        break;
      }
    }

    if (!bHasLineOfSight) {
      return false;
    }
  }

  for (const FIntPoint &Cell : PreviousCells) {
    if (!TargetCells.Contains(Cell)) {
      Grid->SetOccupied(Cell, false);
    }
  }

  if (IsCurrentlyActive() && SkaldChampions::Enabled() && CurrentCell!=TargetCell) LionFlags|=SkaldClash::Moved;
  CurrentCell = TargetCell;
  MovementSourceCell = TargetCell;
  const FVector NewLocation = GetAlignedWorldLocation(TargetCell);
  MovementTargetLocation = NewLocation;
  SetActorLocation(NewLocation);
  SetIsMoving(false);
  RefreshDisplayMeshYawOffset();
  FaceTowardsCells(StartCell, TargetCell);
  FaceTowardsLocation(NewLocation);

  ResolveTrapsAtDestination(TargetCells);

  if (!IsAlive()) {
    for (const FIntPoint &Cell : PreviousCells) {
      Grid->SetOccupied(Cell, false);
    }
    for (const FIntPoint &Cell : TargetCells) {
      Grid->SetOccupied(Cell, false);
    }
    return true;
  }

  for (const FIntPoint &Cell : TargetCells) {
    Grid->SetOccupied(Cell, true);
  }

  const int32 NotifiedDistance = MaxDistance > 0 ? FMath::Min(Distance, MaxDistance)
                                                 : Distance;
  if (AbilityComponent) {
    AbilityComponent->NotifyOwnerMoved(NotifiedDistance);
  }

  RecalculateBattleEngagement();

  return true;
}

bool AFighterPawn::TryForceMoveToCell(FIntPoint TargetCell,
                                      TArray<FIntPoint> AdditionalIgnoredCells,
                                      bool bRequireLineOfSight,
                                      bool bNotifyAbilityComponent) {
  UGridOverlayComponent *Grid = GetGrid();
  if (!Grid) {
    return false;
  }

  const FIntPoint PreviousCell = CurrentCell;
  const TArray<FIntPoint> PreviousCells = GetOccupiedCells(PreviousCell);
  const TArray<FIntPoint> TargetCells = GetOccupiedCells(TargetCell);
  if (TargetCells.Num() == 0 || (SkaldWar::Enabled() && !SkaldWar::FPlacement(Grid,FighterId,this).Clear(TargetCell,TargetCell))) {
    return false;
  }

  auto IsIgnoredCell = [&PreviousCells, &AdditionalIgnoredCells](
                            const FIntPoint &Cell) {
    return PreviousCells.Contains(Cell) ||
           AdditionalIgnoredCells.Contains(Cell);
  };

  for (const FIntPoint &Cell : TargetCells) {
    if (!Grid->IsCellInBounds(Cell) || Grid->IsObscured(Cell)) {
      return false;
    }

    if (!IsIgnoredCell(Cell) && Grid->IsOccupied(Cell)) {
      return false;
    }
  }

  if (bRequireLineOfSight) {
    bool bHasLineOfSight = false;
    for (const FIntPoint &FromCell : PreviousCells) {
      for (const FIntPoint &ToCell : TargetCells) {
        if (Grid->HasLineOfSight(FromCell, ToCell)) {
          bHasLineOfSight = true;
          break;
        }
      }
      if (bHasLineOfSight) {
        break;
      }
    }

    if (!bHasLineOfSight) {
      return false;
    }
  }

  const int32 Distance = FMath::Max(
      FMath::Abs(TargetCell.X - PreviousCell.X),
      FMath::Abs(TargetCell.Y - PreviousCell.Y));

  return CommitMovementToCell(PreviousCell, TargetCell, Grid, PreviousCells,
                              TargetCells, Distance, false,
                              bNotifyAbilityComponent);
}

void AFighterPawn::RecalculateBattleEngagement() const {
  if (!HasAuthority()) {
    return;
  }

  const USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance());
  if (!GI) {
    return;
  }

  if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
    const TArray<AFighterPawn *> Fighters =
        BattleManager->GetInitiativeOrderSnapshot();
    for (AFighterPawn *Fighter : Fighters) {
      if (Fighter && Fighter->HasAuthority()) {
        Fighter->RefreshEngagementStatusFromSnapshot(Fighters);
      }
    }
  }
}

void AFighterPawn::RefreshEngagementStatusFromSnapshot(
    const TArray<AFighterPawn *> &Fighters) {
  if (!HasAuthority()) {
    return;
  }

  if (!IsAlive()) {
    SetEngaged(false);
    return;
  }

  const bool bShouldEngage = HasAdjacentEnemyAtAnchor(CurrentCell, Fighters);
  SetEngaged(bShouldEngage);
}

void AFighterPawn::SetEngaged(bool bNewEngaged) {
  if (bIsEngaged == bNewEngaged) {
    return;
  }

  bIsEngaged = bNewEngaged;
  OnEngagementChanged.Broadcast(bIsEngaged);
}

void AFighterPawn::OnRep_IsEngaged() {
  OnEngagementChanged.Broadcast(bIsEngaged);
}

USkaldDiceManager *AFighterPawn::GetDiceManager() const {
  if (CachedDiceManager.IsValid()) {
    return CachedDiceManager.Get();
  }

  if (UWorld *World = GetWorld()) {
    if (USkaldGameInstance *GameInstance =
            Cast<USkaldGameInstance>(World->GetGameInstance())) {
      if (USkaldDiceManager *Manager =
              GameInstance->GetSubsystem<USkaldDiceManager>()) {
        return Manager;
      }
    }
  }

  return nullptr;
}

void AFighterPawn::EnsureDiceManagerBinding() {
  if (USkaldDiceManager *Manager = GetDiceManager()) {
    CachedDiceManager = Manager;
    if (!Manager->OnDiceRollCompleted.IsAlreadyBound(
            this, &AFighterPawn::HandleDiceRollCompleted)) {
      Manager->OnDiceRollCompleted.AddDynamic(
          this, &AFighterPawn::HandleDiceRollCompleted);
    }
  }
}

void AFighterPawn::CleanupDiceManagerBinding() {
  if (USkaldDiceManager *Manager = CachedDiceManager.Get()) {
    Manager->OnDiceRollCompleted.RemoveDynamic(
        this, &AFighterPawn::HandleDiceRollCompleted);
  }
  CachedDiceManager.Reset();
}

bool AFighterPawn::AttemptPhysicalAttackRoll(AFighterPawn *Target) {
  if (!Target) {
    return false;
  }

  // Only use the manual physical roll flow if we actually have dice.
  if (PendingAttackAttackerSnapshot.AttackDice <= 0) {
    return false; // fall back to normal auto-resolution path
  }

  bAIManualRollHasPresenter = false;

  // Store context so we know what to resolve when the player hits Roll.
  PendingPhysicalAttackTarget = Target;

  PendingPhysicalRollValues.Reset();
  bPendingPhysicalRollValuesApplied = false;
  bAwaitingPhysicalAttackRoll = true;

  CancelAIDiceRollDelay();
  bAIManualRollAwaitingCamera = false;
  bAIManualRollPresentationReady = false;
  bAIManualRollPendingTrigger = false;
  bAIManualRollLoggedPanning = false;
  bAIManualRollLoggedOverview = false;
  bAIManualRollLoggedReady = false;
  bAIManualRollLoggedCameraTimeout = false;
  RemainingAICameraAckRetries = 0;

  if (HasAuthority() && IsAIControlledParticipant()) {
    UE_LOG(LogTemp, Log, TEXT("AI Attack: Camera panning..."));
    bAIManualRollLoggedPanning = true;
  }

  UE_LOG(LogTemp, Log,
         TEXT("AttemptPhysicalAttackRoll: awaiting physical roll... (Attacker=%s, Target=%s, Dice=%d)"),
         *GetName(), *GetNameSafe(Target), FMath::Max(0, PendingAttackAttackerSnapshot.AttackDice));

  // Ask the battle manager / HUD to show the Roll button for this pawn when a
  // human-controlled fighter attacks. AI-controlled fighters bypass the UI and
  // immediately follow their autonomous dice flow.
  const bool bIsAIControlled = IsAIControlledParticipant();
  if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
    if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
      UE_LOG(LogTemp, Log,
             TEXT("AttemptPhysicalAttackRoll: AwaitingPhysicalRoll=true, prompting dice arena for %s"),
             *GetName());

      if (HasAuthority()) {
        ShowAttackRollButtonForPlayer();
      } else {
        ServerShowAttackRollButtonForPlayer();
      }
    }
  }

  if (HasAuthority() && bIsAIControlled) {
    if (!bAIManualRollHasPresenter && !bAIManualRollPendingTrigger) {
      RequestAIAutoManualAttackRoll();
    }
  }

  return true;
}

void AFighterPawn::RequestAIAutoManualAttackRoll() {
  if (!bAwaitingPhysicalAttackRoll || !PendingPhysicalAttackTarget.IsValid()) {
    return;
  }

  if (PendingAttackAttackerSnapshot.AttackDice <= 0) {
    return;
  }

  if (PendingAttackRollId.IsValid()) {
    return;
  }

  const bool bIsAIControlled = IsAIControlledParticipant();
  if (!bIsAIControlled) {
    TriggerManualAttackRoll();
    return;
  }

  bAIManualRollPendingTrigger = true;

  const bool bShouldWaitForCamera = ShouldWaitForCameraBeforeAIRoll();
  if (bShouldWaitForCamera && !bAIManualRollLoggedPanning && HasAuthority()) {
    UE_LOG(LogTemp, Log,
           TEXT("AI Attack: Waiting for camera overview before rolling."));
    bAIManualRollLoggedPanning = true;
  }

  bAIManualRollAwaitingCamera = bShouldWaitForCamera;
  RemainingAICameraAckRetries =
      bShouldWaitForCamera ? MaxAICameraAckRetries : 0;
  bAIManualRollLoggedCameraTimeout = false;

  if (bAIManualRollPresentationReady) {
    TriggerManualAttackRoll();
    return;
  }

  if (bPendingAIDiceRollDelay) {
    return;
  }

  bPendingAIDiceRollDelay = true;

  if (UWorld *World = GetWorld()) {
    const float DelaySeconds =
        bShouldWaitForCamera ? AIDiceRollFallbackDelaySeconds
                             : AIDiceRollOverviewDelaySeconds;
    World->GetTimerManager().SetTimer(
        AIDiceRollDelayHandle, this,
        &AFighterPawn::HandleAIDiceRollDelayComplete, DelaySeconds, false);
  } else {
    HandleAIDiceRollDelayComplete();
  }
}

void AFighterPawn::TriggerManualAttackRoll() {
  if (HasAuthority() && bAwaitingPhysicalAttackRoll && !PendingAttackRollId.IsValid() &&
      (!PendingPhysicalAttackTarget.IsValid() || !PendingPhysicalAttackTarget->IsAlive())) {
    ClearQueuedAttackState(true);
    return;
  }
  if (!bAwaitingPhysicalAttackRoll || !PendingPhysicalAttackTarget.IsValid()) {
    return;
  }

  if (PendingAttackAttackerSnapshot.AttackDice <= 0) {
    return;
  }

  if (PendingAttackRollId.IsValid()) {
    UE_LOG(LogTemp, Verbose,
           TEXT("TriggerManualAttackRoll: roll already active for %s (RollId=%s)."),
           *GetName(), *PendingAttackRollId.ToString());
    return;
  }

  if (ShouldDelayAIAttackRoll()) {
    return;
  }

  ExecuteManualAttackRoll();
}

void AFighterPawn::ExecuteManualAttackRoll() {
  if (!bAwaitingPhysicalAttackRoll || !PendingPhysicalAttackTarget.IsValid()) {
    return;
  }

  AFighterPawn *Target = PendingPhysicalAttackTarget.Get();
  if (!Target || PendingAttackAttackerSnapshot.AttackDice <= 0) {
    return;
  }

  CancelAIDiceRollDelay();

  EnsureDiceManagerBinding();
  const int32 DiceToRoll = FMath::Max(PendingAttackAttackerSnapshot.AttackDice, 0);
  FLinearColor FactionColor = FLinearColor::Transparent;
  if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
    FactionColor = GI->GetFactionColor(Faction);
  } else {
    FactionColor = USkaldGameInstance::GetDefaultFactionColor(Faction);
  }
  const FGuid RollId = FGuid::NewGuid();

  PendingAttackRollId = RollId;
  if (!ASkaldPlayerController::BroadcastPhysicalDiceRoll(
          GetWorld(), RollId, DiceToRoll, 0, false, FactionColor,
          FLinearColor::Transparent, HitTarget(bHasPendingAttackSnapshot ? PendingAttackAttackerSnapshot : Stats,
              bHasPendingAttackSnapshot ? PendingAttackDefenderSnapshot : Target->Stats, GetCriticalHitThreshold()))) {
    TArray<int32> Results;
    Results.Reserve(DiceToRoll);
    for (int32 Index = 0; Index < DiceToRoll; ++Index) {
      Results.Add(FMath::RandRange(1, 6));
    }
    HandleDiceRollCompleted(RollId, Results);
    return;
  }
  UE_LOG(LogTemp, Log,
         TEXT("TriggerManualAttackRoll: Awaiting dice arena completion (RollId=%s, Attacker=%s, Target=%s)"),
         *RollId.ToString(), *GetName(), *GetNameSafe(Target));

  if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
    if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
      BattleManager->HideAttackRollButtonForFighter(this);
    }
  }
}

bool AFighterPawn::ShouldDelayAIAttackRoll() {
  const bool bIsAIControlled = IsAIControlledParticipant();
  if (!bIsAIControlled) {
    CancelAIDiceRollDelay();
    return false;
  }

  if (PendingAttackRollId.IsValid()) {
    return true;
  }

  if (!bAIManualRollPresentationReady) {
    if (!bAIManualRollLoggedPanning) {
      const TCHAR *LogMessage =
          bAIManualRollAwaitingCamera
              ? TEXT("AI Attack: Waiting for camera overview before rolling.")
              : TEXT("AI Attack: Camera panning...");
      UE_LOG(LogTemp, Log, TEXT("%s"), LogMessage);
      bAIManualRollLoggedPanning = true;
    }

    bAIManualRollPendingTrigger = true;

    if (bPendingAIDiceRollDelay) {
      return true;
    }

    bPendingAIDiceRollDelay = true;

    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().SetTimer(
          AIDiceRollDelayHandle, this,
          &AFighterPawn::HandleAIDiceRollDelayComplete,
          AIDiceRollOverviewDelaySeconds, false);
    } else {
      HandleAIDiceRollDelayComplete();
    }

    return true;
  }

  bAIManualRollPendingTrigger = false;

  if (!bAIManualRollLoggedReady) {
    UE_LOG(LogTemp, Log, TEXT("AI Attack: Arena ready, rolling dice."));
    bAIManualRollLoggedReady = true;
  }

  return false;
}

void AFighterPawn::NotifyAIAttackPresentationReady() {
  const bool bIsAIControlled = IsAIControlledParticipant();
  if (!bIsAIControlled) {
    CancelAIDiceRollDelay();
    return;
  }

  const bool bWasAwaitingCamera = bAIManualRollAwaitingCamera;
  CancelAIDiceRollDelay();
  bAIManualRollAwaitingCamera = false;
  RemainingAICameraAckRetries = 0;
  bAIManualRollLoggedCameraTimeout = false;

  if (!bAwaitingPhysicalAttackRoll) {
    return;
  }

  if (bAIManualRollPresentationReady) {
    return;
  }

  bAIManualRollPresentationReady = true;

  if (bWasAwaitingCamera && !bAIManualRollLoggedOverview && HasAuthority()) {
    UE_LOG(LogTemp, Log,
           TEXT("AI Attack: Camera pan complete, spawning arena."));
    bAIManualRollLoggedOverview = true;
  }

  if (bAIManualRollPendingTrigger && !PendingAttackRollId.IsValid()) {
    bAIManualRollPendingTrigger = false;
    TriggerManualAttackRoll();
  }
}

void AFighterPawn::SetAIManualRollHasPresenter(bool bHasPresenter) {
  if (!HasAuthority()) {
    return;
  }

  bAIManualRollHasPresenter = bHasPresenter;
}

void AFighterPawn::HandleAIDiceRollDelayComplete() {
  if (!bPendingAIDiceRollDelay) {
    return;
  }

  const bool bTimedOutAwaitingCamera =
      bAIManualRollAwaitingCamera && bAwaitingPhysicalAttackRoll;
  const int32 RetriesRemaining = RemainingAICameraAckRetries;
  CancelAIDiceRollDelay();
  RemainingAICameraAckRetries = RetriesRemaining;

  if (bTimedOutAwaitingCamera && bAwaitingPhysicalAttackRoll) {
    if (RemainingAICameraAckRetries > 0) {
      --RemainingAICameraAckRetries;

      if (!bAIManualRollLoggedCameraTimeout && HasAuthority()) {
        UE_LOG(LogTemp, Warning,
               TEXT("AI Attack: Camera overview acknowledgement still pending; deferring dice roll."));
        bAIManualRollLoggedCameraTimeout = true;
      }

      if (UWorld *World = GetWorld()) {
        bPendingAIDiceRollDelay = true;
        bAIManualRollAwaitingCamera = true;
        World->GetTimerManager().SetTimer(
            AIDiceRollDelayHandle, this,
            &AFighterPawn::HandleAIDiceRollDelayComplete,
            AIDiceRollFallbackDelaySeconds, false);
        return;
      }
    }

    if (HasAuthority()) {
      UE_LOG(LogTemp, Warning,
             TEXT("AI Attack: Camera overview acknowledgement timed out; forcing dice roll."));
    }
  }

  NotifyAIAttackPresentationReady();
}

void AFighterPawn::CancelAIDiceRollDelay() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AIDiceRollDelayHandle);
  }

  bPendingAIDiceRollDelay = false;
  bAIManualRollAwaitingCamera = false;
}

bool AFighterPawn::ShouldWaitForCameraBeforeAIRoll() const {
  if (!HasAuthority()) {
    return false;
  }

  if (!bAIManualRollHasPresenter) {
    return false;
  }

  if (UWorld *World = GetWorld()) {
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator();
         It; ++It) {
      ASkaldPlayerController *SkaldPlayerController =
          Cast<ASkaldPlayerController>(*It);
      if (!SkaldPlayerController) {
        continue;
      }

      const ASkaldPlayerState *SkaldPlayerState =
          SkaldPlayerController->GetPlayerState<ASkaldPlayerState>();
      if (!SkaldPlayerState || !SkaldPlayerState->bIsAI) {
        return true;
      }
    }
  }

  // When no human controllers are present we still want the AI dice flow to
  // mirror the physical presentation so the arena can resolve the attack.
  // AFighterPawn::RequestAIAutoManualAttackRoll arms a fallback timer, so it
  // will eventually force the roll if the presentation never arrives.
  return true;
}

bool AFighterPawn::IsAIControlledParticipant() const {
  if (Controller) {
    if (Controller->IsA(AEnemyAIController::StaticClass())) {
      return true;
    }

    if (Controller->IsPlayerController()) {
      return false;
    }
  }

  if (UWorld *World = GetWorld()) {
    if (USkaldGameInstance *GameInstance =
            Cast<USkaldGameInstance>(World->GetGameInstance())) {
      if (UGridBattleManager *BattleManager = GameInstance->GridBattleManager) {
        return BattleManager->IsSideControlledByAI(bIsAttacker);
      }
    }
  }

  return true;
}

// Server RPC Implementation  runs on the server
void AFighterPawn::ServerShowAttackRollButtonForPlayer_Implementation()
{
    ShowAttackRollButtonForPlayer();
}

AFighterPawn *AFighterPawn::GetPendingPhysicalAttackTarget() const {
  return PendingPhysicalAttackTarget.Get();
}

// Core function  actually shows the roll button
void AFighterPawn::ShowAttackRollButtonForPlayer()
{
    // Ensure this runs on the server only
    if (!HasAuthority())
    {
        UE_LOG(LogTemp, Warning, TEXT("ShowAttackRollButtonForPlayer called on client, skipping (no authority)."));
        return;
    }

    // Attempt to forward to the GridBattleManager via GameInstance
    if (UWorld* World = GetWorld())
    {
        if (USkaldGameInstance* GI = Cast<USkaldGameInstance>(World->GetGameInstance()))
        {
            if (UGridBattleManager* Manager = GI->GridBattleManager)
            {
                UE_LOG(LogTemp, Warning, TEXT("AFighterPawn forwarding to GridBattleManager->ShowAttackRollButtonForPlayer (%s)"), *GetName());
                Manager->ShowAttackRollButtonForPlayer(this);
                return;
            }
        }
    }

    // Fallback path: try directly via PlayerController RPC
    ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(GetController());
    if (!PC)
    {
        UE_LOG(LogTemp, Warning, TEXT("ShowAttackRollButtonForPlayer: No valid controller for %s"), *GetName());
        return;
    }

    UE_LOG(LogTemp, Warning, TEXT("ShowAttackRollButtonForPlayer: Fallback path calling ClientShowAttackRollButton for %s"), *PC->GetName());
    PC->ClientShowAttackRollButton(this, IsAIControlledParticipant());
}

void AFighterPawn::HandleDiceRollCompleted(const FGuid &RollId,
                                           const TArray<int32> &Results) {
  if (HasAuthority()) {
    ProcessPhysicalDiceRollResults(RollId, Results);
  }
}

void AFighterPawn::ProcessPhysicalDiceRollResults(
    const FGuid &RollId, const TArray<int32> &Results) {
  if (!bAwaitingPhysicalAttackRoll || RollId != PendingAttackRollId) {
    return;
  }

  CancelAIDiceRollDelay();

  FString ResultValuesString;
  for (int32 Index = 0; Index < Results.Num(); ++Index) {
    if (Index > 0) {
      ResultValuesString.Append(TEXT(","));
    }
    ResultValuesString.AppendInt(Results[Index]);
  }
  if (ResultValuesString.IsEmpty()) {
    ResultValuesString = TEXT("<empty>");
  }

  UE_LOG(LogTemp, Log,
         TEXT("ProcessPhysicalDiceRollResults: real physical roll received (RollId=%s, Values=[%s]) for %s."),
         *RollId.ToString(), *ResultValuesString, *GetName());

  if (!bAwaitingPhysicalAttackRoll) {
    UE_LOG(LogTemp, Warning,
           TEXT("ProcessPhysicalDiceRollResults: received physical roll while not awaiting one (Attacker=%s)."),
           *GetName());
  }

  bAwaitingPhysicalAttackRoll = false;
  PendingAttackRollId.Invalidate();

  AFighterPawn *Target = PendingPhysicalAttackTarget.Get();
  PendingPhysicalAttackTarget.Reset();

  if (!IsValid(Target) || !Target->IsAlive()) {
    ClearQueuedAttackState(true);
    return;
  }

  USkaldGameInstance *GameInstance = nullptr;
  if (UWorld *World = GetWorld()) {
    GameInstance = Cast<USkaldGameInstance>(World->GetGameInstance());
  }

  FRandomStream *RandomStream = GameInstance ? &GameInstance->CombatRandomStream
                                             : nullptr;
  FRandomStream TempStream;
  if (!RandomStream) {
    TempStream.Initialize(FMath::Rand());
    RandomStream = &TempStream;
  }

  const FFighterStats &AttackerStats =
      bHasPendingAttackSnapshot ? PendingAttackAttackerSnapshot : Stats;

  FFighterStats DefenderStatsSnapshot =
      bHasPendingAttackSnapshot
          ? PendingAttackDefenderSnapshot
          : (Target ? Target->Stats : FFighterStats());

  FDiceRollResult DiceResult =
      UGridBattleManager::ResolveAttackDice(AttackerStats, DefenderStatsSnapshot,
                                            *RandomStream, Results);
  DiceResult.bResolvedFromPhysicalRoll = true;

  TArray<int32> SanitizedResults = Results;
  if (SanitizedResults.Num() > DiceResult.DiceOutcomes.Num()) {
    SanitizedResults.SetNum(DiceResult.DiceOutcomes.Num());
  }
  for (int32 &Value : SanitizedResults) {
    Value = FMath::Clamp(Value, 1, 6);
  }
  if (SanitizedResults.Num() < DiceResult.DiceOutcomes.Num()) {
    const int32 ExistingCount = SanitizedResults.Num();
    SanitizedResults.Reserve(DiceResult.DiceOutcomes.Num());
    for (int32 Index = ExistingCount; Index < DiceResult.DiceOutcomes.Num(); ++Index) {
      SanitizedResults.Add(DiceResult.DiceOutcomes[Index].RollValue);
    }
  }

  const bool bHasExistingQueuedAttack =
      bHasPendingDiceResult && PendingAttackTarget.IsValid() &&
      PendingAttackTarget.Get() == Target;

  if (bHasExistingQueuedAttack) {
    PendingPhysicalRollValues = SanitizedResults;

    FFighterStats DefenderStatsSnapshotForResolution =
        bHasPendingAttackSnapshot
            ? PendingAttackDefenderSnapshot
            : (Target ? Target->Stats : FFighterStats());

    PendingAttackDiceResult.HighStakesFaction = Faction;
    PendingAttackDiceResult.bResolvedFromPhysicalRoll = true;
    bPendingPhysicalRollValuesApplied = false;
    ApplyPendingPhysicalRollValues();
    PrepareKitDamage();

    const int32 StartingHealth =
        PendingAttackDiceResult.StartingHealth > 0
            ? PendingAttackDiceResult.StartingHealth
            : FMath::Max(0, DefenderStatsSnapshotForResolution.Health);
    const int32 ClampedEndingHealth =
        FMath::Clamp(PendingAttackDiceResult.EndingHealth, 0, StartingHealth);

    PendingAttackDiceResult.EndingHealth = ClampedEndingHealth;
    PendingAttackDiceResult.TotalDamage =
        FMath::Clamp(StartingHealth - ClampedEndingHealth, 0, StartingHealth);

    if (Target) {
      const bool bHealthChanged = Target->Stats.Health != ClampedEndingHealth;
      Target->Stats.Health = ClampedEndingHealth;
      if (bHealthChanged) {
        Target->OnHealthChanged.Broadcast(Target->Stats.Health);
      }
      bPendingAttackTargetDied = Target->Stats.Health <= 0;
    }

    RefreshPendingAttackResultStats(Target);
    return;
  }

  PendingPhysicalRollValues = MoveTemp(SanitizedResults);
  DiceResult.HighStakesFaction = Faction;

  if (IsAIControlledParticipant()) {
    UE_LOG(LogTemp, Log, TEXT("AI Attack: Applying roll result."));
  }

  StartQueuedAttack(Target, MoveTemp(DiceResult));
}

ESkaldTacticalBlock AFighterPawn::CheckAttackGeometry(
    AFighterPawn* Target, int32 Range, FIntPoint& SelfCell, FIntPoint& TargetCell,
    int32& Distance) const {
  if (!IsValid(Target) || !Target->IsAlive() || Target->GetWorld() != GetWorld()) {
    return ESkaldTacticalBlock::InvalidTarget;
  }
  Distance = GetFootprintDistanceToFighter(Target, &SelfCell, &TargetCell);
  if (Distance > Range) {
    return ESkaldTacticalBlock::OutOfRange;
  }
  if (UGridOverlayComponent* Grid = GetGrid();
      Grid && !HasLineOfSightToFighter(Target, Range, Grid, &SelfCell, &TargetCell)) {
    return ESkaldTacticalBlock::BlockedLineOfSight;
  }
  return ESkaldTacticalBlock::None;
}

FSkaldBaseAttackOdds AFighterPawn::PreviewBaseAttackOdds(AFighterPawn* Target) const {
  FSkaldBaseAttackOdds Odds;
  if (PreviewBasicAttack(Target).Block != ESkaldTacticalBlock::None ||
      Stats.AttackDice <= 0 || Stats.AttackDice > 64) {
    return Odds;
  }

  Odds.bAvailable = true;
  const auto Order=SkaldWar::Resolve(this,Target);
  auto Offence = Order.Apply(KitDisplayStats(),FighterId);
  if (Order.Effects.Power < 0) Offence.Strength = FMath::Max(1, Offence.Strength);
  const auto Guard = Order.Guard(Target->KitDisplayStats(Order.Measured ? Order.Melee() : AttackType==EFighterAttackType::Melee));
  Odds.DiceCount = Offence.AttackDice;
  Odds.HitThreshold = Order.Measured ? HitTarget(Offence,Guard,GetCriticalHitThreshold())
                                     : GetBaseHitThreshold(Offence, Guard);
  int32 HitFaces = 0;
  int32 CriticalFaces = 0;
  double FaceDamageSum = 0;
  int32 PeakDamage = 0;
  int32 PeakNormalDamage = 0;
  for (int32 Face = 1; Face <= 6; ++Face) {
    const FDiceRollOutcome Outcome = InterpretAttackFace(Face, Odds.HitThreshold, Order.Measured ? GetCriticalHitThreshold() : 6,
        FMath::Max(0, Offence.AttackDamage), FMath::Max(0, Offence.CriticalBonusDamage));
    HitFaces += Outcome.bHit;
    CriticalFaces += Outcome.bCritical;
    FaceDamageSum += Outcome.Damage;
    PeakDamage = FMath::Max(PeakDamage, Outcome.Damage);
    if (Outcome.bHit && !Outcome.bCritical)
      PeakNormalDamage = FMath::Max(PeakNormalDamage, Outcome.Damage);
  }

  const double Hit = Odds.HitChancePerDie = HitFaces / 6.0;
  Odds.DamagingCriticalChancePerDie = CriticalFaces / 6.0;
  Odds.ExpectedHits = Hit * Odds.DiceCount;
  Odds.ExpectedRawDamage = FaceDamageSum * Odds.DiceCount / 6.0;
  const bool RhythmReady=Order.Measured && Order.Melee() && (LionFlags & SkaldOrders::Rhythm);
  int64 MaximumDamage = static_cast<int64>(PeakDamage) * Odds.DiceCount;
  if ((Order.Effects.FirstNormal || RhythmReady) && HitFaces>CriticalFaces && Odds.DiceCount>0) {
    const double P=(HitFaces-CriticalFaces)/6.;
    const double OneOrMore=1.-std::pow(1.-P,Odds.DiceCount);
    if (Order.Effects.FirstNormal) Odds.ExpectedRawDamage+=OneOrMore;
    if (RhythmReady)
      Odds.ExpectedRawDamage+=2.*OneOrMore-Odds.DiceCount*P*std::pow(1.-P,Odds.DiceCount-1);
    for (int32 Hits=1; Hits<=FMath::Min(2,Odds.DiceCount); ++Hits)
      MaximumDamage=FMath::Max(MaximumDamage,static_cast<int64>(PeakDamage)*(Odds.DiceCount-Hits)
          + PeakNormalDamage*Hits + int32(Order.Effects.FirstNormal) + (RhythmReady ? Hits : 0));
  }
  Odds.MaximumRawDamage = static_cast<int32>(FMath::Min<int64>(MaximumDamage, MAX_int32));
  Odds.HitCountProbabilities.Init(0, Odds.DiceCount + 1);
  Odds.HitCountProbabilities[0] = 1;
  for (int32 Die = 1; Die <= Odds.DiceCount; ++Die) {
    for (int32 Hits = Die; Hits > 0; --Hits) {
      Odds.HitCountProbabilities[Hits] = Odds.HitCountProbabilities[Hits] * (1 - Hit) +
          Odds.HitCountProbabilities[Hits - 1] * Hit;
    }
    Odds.HitCountProbabilities[0] *= 1 - Hit;
  }
  // One gate for the whole pool. Per-die values describe rolls that reach the target.
  const double Chance=Order.TargetChance();
  Odds.ExpectedHits*=Chance;
  Odds.ExpectedRawDamage*=Chance;
  for (auto& Probability:Odds.HitCountProbabilities) Probability*=Chance;
  Odds.HitCountProbabilities[0]+=1.-Chance;
  Odds.AtLeastOneHitChance = 1 - Odds.HitCountProbabilities[0];
  return Odds;
}

FSkaldAttackPreview AFighterPawn::PreviewBasicAttack(AFighterPawn* Target) const {
  FSkaldAttackPreview Result;
  Result.Range = FateRange();
  FIntPoint SelfCell = CurrentCell;
  FIntPoint TargetCell = FIntPoint::ZeroValue;
  if (SkaldWar::Enabled()) {
    const auto Order=SkaldWar::Resolve(this,Target);
    if (!IsValid(Target) || !Target->IsAlive() || Target->GetWorld()!=GetWorld())
      Result.Block=ESkaldTacticalBlock::InvalidTarget;
    else if (!Order.Measured) Result.Block=ESkaldTacticalBlock::NoGrid;
    else {
      Result.Range=Order.Weapon.Profile.Reach;
      Result.Distance=FMath::CeilToInt(Order.Inches);
      Result.Block=Order.Legal() ? ESkaldTacticalBlock::None :
          Order.Weapon.Reason==SkaldPrint::Status::Blocked ? ESkaldTacticalBlock::BlockedLineOfSight :
          ESkaldTacticalBlock::OutOfRange;
    }
  } else {
    Result.Block = CheckAttackGeometry(Target, Result.Range, SelfCell, TargetCell, Result.Distance);
  }
  if (Result.Block != ESkaldTacticalBlock::None) {
    return Result;
  }
  if (Target == this || Target->bIsAttacker == bIsAttacker) {
    Result.Block = ESkaldTacticalBlock::FriendlyTarget;
  } else if (!IsAlive() || !IsCurrentlyActive()) {
    Result.Block = ESkaldTacticalBlock::Inactive;
  } else if (ActionsRemaining <= 0 && !bOrderingFury) {
    Result.Block = ESkaldTacticalBlock::NoActions;
  } else if (const USkaldGameInstance* Game = GetGameInstance<USkaldGameInstance>()) {
    if (IsResolvingQueuedAttack() ||
        (Game->GridBattleManager && Game->GridBattleManager->IsAwaitingAttackPresentation())) {
      Result.Block = ESkaldTacticalBlock::Busy;
    }
  } else {
    Result.Block = ESkaldTacticalBlock::NoBattleContext;
  }
  return Result;
}

bool AFighterPawn::CanStartAbilityAttack(AFighterPawn *Target,
                                         int32 RangeOverride) const {
  if (!IsAlive() || !IsCurrentlyActive() || IsResolvingQueuedAttack() ||
      !IsValid(Target) || !Target->IsAlive() || Target->GetWorld() != GetWorld()) {
    return false;
  }

  const USkaldGameInstance *GameInstance = GetGameInstance<USkaldGameInstance>();
  if (!GameInstance || (GameInstance->GridBattleManager &&
      GameInstance->GridBattleManager->IsAwaitingAttackPresentation())) {
    return false;
  }

  const int32 Range = RangeOverride == INDEX_NONE ? FateRange() : RangeOverride;
  FIntPoint SelfCell = CurrentCell;
  FIntPoint TargetCell = Target->GetCurrentCell();
  int32 Distance = INDEX_NONE;
  return CheckAttackGeometry(Target, Range, SelfCell, TargetCell, Distance) == ESkaldTacticalBlock::None;
}

void AFighterPawn::PerformAttack(AFighterPawn *Target) {
  PerformAbilityAttack(Target, INDEX_NONE, false);
}

void AFighterPawn::PerformAbilityAttack(AFighterPawn *Target, int32 RangeOverride,
                                        bool bActionAlreadyPaid) {
  if (!bIsCurrentlyActive || (!bActionAlreadyPaid && !bOrderingFury && ActionsRemaining <= 0) || !Target ||
      !Target->IsAlive()) {
    return;
  }

  if (IsResolvingQueuedAttack()) {
    if (UWorld *World = GetWorld()) {
      if (USkaldGameInstance *GameInstance =
              Cast<USkaldGameInstance>(World->GetGameInstance())) {
        if (UGridBattleManager *BattleManager =
                GameInstance->GridBattleManager) {
          BattleManager->ReportAttackRejected(
              this, Target,
              NSLOCTEXT("SkaldBattle", "AttackInProgress", "Attack in progress."));
        }
      }
    }
    return;
  }

  FIntPoint ClosestSelfCell = CurrentCell;
  FIntPoint ClosestTargetCell = Target->GetCurrentCell();
  const int32 Range = RangeOverride == INDEX_NONE ? FateRange() : RangeOverride;
  int32 Distance = INDEX_NONE;
  const bool MeasuredBasic = SkaldWar::Enabled() && RangeOverride==INDEX_NONE && !bActionAlreadyPaid;
  if (MeasuredBasic ? (!HasAuthority() || PreviewBasicAttack(Target).Block != ESkaldTacticalBlock::None)
                    : CheckAttackGeometry(Target, Range, ClosestSelfCell, ClosestTargetCell, Distance) != ESkaldTacticalBlock::None) {
    return;
  }

  USkaldGameInstance *GameInstance = nullptr;
  if (UWorld *World = GetWorld()) {
    GameInstance = Cast<USkaldGameInstance>(World->GetGameInstance());
  }

  if (GameInstance) {
    if (UGridBattleManager *BattleManager = GameInstance->GridBattleManager) {
      if (BattleManager->IsAwaitingAttackPresentation()) {
        BattleManager->ReportAttackRejected(
            this, Target,
            NSLOCTEXT("SkaldBattle", "AttackPresentationPending",
                      "Attack results are still playing."));
        return;
      }
    }
  }

  FRandomStream *RandomStream = nullptr;
  if (GameInstance) {
    RandomStream = &GameInstance->CombatRandomStream;
  }

  if (!RandomStream) {
    return;
  }

  if (AbilityComponent) {
    AbilityComponent->NotifyAttackCommitted();
  }

  if (bOrderingFury) {
    if (!(LionFlags & SkaldOrders::FuryReady)) return;
    LionFlags=(LionFlags & ~SkaldOrders::FuryReady)|SkaldOrders::FurySpent;
    ForceNetUpdate();
  } else if (!bActionAlreadyPaid) {
    ConsumeAction();
  }

  RefreshDisplayMeshYawOffset();
  FaceTowardsCells(CurrentCell, Target->CurrentCell);
  FaceTowardsLocation(Target->GetActorLocation());

  if (UGridOverlayComponent* Grid = GetGrid()) {
    Grid->ClearHighlights();
  }

  bKitFullAttack = !bActionAlreadyPaid && RangeOverride==INDEX_NONE;
  bKitDamageReady = false;
  DeclareKitAttack(Target);
  if (MeasuredBasic && SkaldChampions::Enabled()) {
    if (SkaldWood::Aim(LionId(),LionFlags,bDeclaredMelee)) {
      OfferClash(SkaldClash::Choice::Aim,Target,TEXT("Patient Aim   /   Add 1 POW to this shot?"));
      return;
    }
    if (SkaldRune::Anchor(LionId(),LionFlags,bDeclaredMelee)) {
      OfferClash(SkaldClash::Choice::Anchor,Target,TEXT("Anchored Shot   /   +1 damage on one normal hit"));
      return;
    }
    if (LionId()==33 && bDeclaredMelee && (LionFlags&SkaldLion::TravelReady) && !(LionFlags&SkaldLion::Used)) {
      RuneDamage=2;
      LionFlags|=SkaldLion::Used;
      ForceNetUpdate();
    }
    const auto Choice=SkaldClash::Declare(LionId(),LionFlags,bDeclaredMelee);
    if (Choice!=SkaldClash::Choice::None) {
      OfferClash(Choice,Target,Choice==SkaldClash::Choice::Volley ?
        TEXT("Volley Shot   /   Add one bow die?") : TEXT("Brutal Momentum   /   +1 damage on one normal hit?"));
      return;
    }
  }
  ResumeDeclaration(Target,MeasuredBasic);
}

void AFighterPawn::ResumeDeclaration(AFighterPawn* Target,bool MeasuredBasic) {
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!Game || !IsValid(Target)) { ClearQueuedAttackState(true); return; }
  FRandomStream* RandomStream=&Game->CombatRandomStream;
  PendingFriendlyFireFace=PendingCoverFace=0;
  if (MeasuredBasic) {
    const auto Order=SkaldWar::Resolve(this,Target);
    if (SkaldChampions::Enabled()) {
      ChampionState.Refresh(SkaldChampions::Window::Action);
      bChampionSpell=!Order.Melee() && SkaldChampions::Mage(TCHAR_TO_UTF8(*FighterId.ToString()));
      ChampionRange=Order.Inches;
      if (bKitFullAttack && Target->bIsAttacker!=bIsAttacker) {
        bSongAttack=!!(LionFlags&SkaldWood::Song);
        LionFlags&=~SkaldWood::Song;
        if (Order.Melee()) {
          LionFlags=SkaldWood::SpendMomentum(LionFlags);
          if (SkaldWood::Ready(LionId(),LionFlags)) {
            if (LionId()==41) RuneDamage=1;
            LionFlags|=SkaldLion::Used;
          }
        }
        ForceNetUpdate();
      }
      const int32 Committed=SkaldOrders::Commit(LionFlags,Order.Melee());
      bRhythmAttack=!!(Committed & SkaldOrders::Rhythm);
      LionFlags&=~Committed;
      if (Committed) ForceNetUpdate();
      bValiantHit|=Order.Effects.FirstNormal;
      if (Order.Effects.Travel) LionFlags|=SkaldLion::Used;
      if (Order.Effects.Challenge) Target->LionFlags|=SkaldLion::Used;
    }
    const auto Checks=SkaldPrint::ResolveChecks(Order.Blockers.Num(),
        [RandomStream](int Sides){return RandomStream->RandRange(1,Sides);},
        [&](int Index){
          return Index<0 ? (Order.Cover ? SkaldPrint::Sight::Cover : SkaldPrint::Sight::Open)
                         : SkaldWar::RedirectSight(this,Order.Blockers[Index]);
        });
    PendingFriendlyFireFace=Checks.Friendly;
    PendingCoverFace=Checks.Cover;
    if (Checks.Index>=0) {
      Target=Order.Blockers[Checks.Index];
      // Keep the declared weapon, offensive bonuses and once-only expenditure.
      PendingAttackDefenderSnapshot=Target->Stats;
      PendingAttackDefenderSnapshot.Defence+=SkaldKit::Defence(Target->EffectiveKit(),false);
      const auto Actual=SkaldWar::Modifiers(this,Target,false,CurrentCell);
      PendingAttackAttackerSnapshot.Strength+=Actual.Power-Order.Effects.Power;
      PendingAttackDefenderSnapshot.Defence=FMath::Max(Actual.Armour < 0 ? 1 : 0,
          PendingAttackDefenderSnapshot.Defence+Actual.Armour);
      FaceTowardsLocation(Target->GetActorLocation());
    }
    if (SkaldChampions::Enabled() && bKitFullAttack) {
      Target->LionFlags&=~(bDeclaredMelee ? SkaldWood::Guard : SkaldWood::Veil);
      Target->LionFlags=SkaldRune::Spend(Target->LionFlags,bIsAttacker!=Target->bIsAttacker);
      Target->ForceNetUpdate();
    }
    if (Checks.Friendly || Checks.Cover) {
      FString Notice;
      if (Checks.Friendly) Notice=FString::Printf(TEXT("Friendly fire %d   %s"),Checks.Friendly,
          Checks.Index>=0 ? TEXT("Redirected to ally") : TEXT("On target"));
      if (Checks.Cover) Notice+=FString::Printf(TEXT("   Cover %d   %s"),Checks.Cover,
          Checks.Cover<4 ? TEXT("Blocked") : TEXT("Passed"));
      if (Checks.Concealed) Notice+=TEXT("   Ally concealed");
      UE_LOG(LogTemp,Display,TEXT("[MeasuredField] %s target=%s"),*Notice,*Target->GetName());
      if (auto* BoardState=GetWorld()->GetGameState<ASkaldGameState>()) {
        BoardState->ArtifactNotice=Notice;
        BoardState->ForceNetUpdate();
      }
    }
    if (Checks.StopsAttack()) {
      FDiceRollResult Blocked;
      Blocked.StartingHealth=Blocked.EndingHealth=Target->Stats.Health;
      Blocked.HighStakesFaction=Faction;
      bKitDamageReady=true;
      StartQueuedAttack(Target,MoveTemp(Blocked));
      return;
    }
  }
  if (AttemptPhysicalAttackRoll(Target)) {
    return;
  }

  FDiceRollResult DiceResult =
      UGridBattleManager::ResolveAttackDice(PendingAttackAttackerSnapshot, PendingAttackDefenderSnapshot, *RandomStream);
  DiceResult.HighStakesFaction = Faction;

  StartQueuedAttack(Target, MoveTemp(DiceResult));
}

bool AFighterPawn::IsResolvingQueuedAttack() const {
  return FollowKind!=SkaldReact::Kind::Idle || ClashToken.IsValid() || PendingAttackTarget.IsValid() || bHasPendingDiceResult ||
         bAwaitingPhysicalAttackRoll;
}

void AFighterPawn::StartQueuedAttack(AFighterPawn *Target,
                                     FDiceRollResult &&DiceResult) {
  if (bAwaitingPhysicalAttackRoll) {
    UE_LOG(LogTemp, Warning,
           TEXT("StartQueuedAttack called while AwaitingPhysicalRoll=true for %s. Deferring until physical roll completes."),
           *GetName());
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AttackRollTimerHandle);
  }

  if (!bHasPendingAttackSnapshot && Target) DeclareKitAttack(Target);

  PendingAttackDiceResult = MoveTemp(DiceResult);
  PendingAttackDiceResult.FriendlyFireFace=PendingFriendlyFireFace;
  PendingAttackDiceResult.CoverFace=PendingCoverFace;
  PendingAttackOutcomeIndex = 0;
  PendingAttackTarget = Target;
  bPendingAttackTargetDied = false;
  bHasProcessedPendingRoll = false;
  bHasPendingDiceResult = true;

  bPendingPhysicalRollValuesApplied = false;
  ApplyPendingPhysicalRollValues();
  if (HasAuthority() && SkaldChampions::Enabled() && bKitFullAttack && !bKitDamageReady &&
      !PendingAttackDiceResult.DiceOutcomes.IsEmpty()) {
    if (auto* Recipient=PendingAttackTarget.Get()) Recipient->HandleIncomingAttackStarted();
    ApplyClashGloves();
    ContinueClash();
    return;
  }
  PrepareKitDamage();
  if (auto* Recipient=PendingAttackTarget.Get()) Recipient->HandleIncomingAttackStarted();
  StartDamagePlayback();
}

void AFighterPawn::StartDamagePlayback() {

  if (!PendingAttackDiceResult.DiceOutcomes.IsValidIndex(0)) {
    FinalizeQueuedAttack();
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().SetTimer(
        AttackRollTimerHandle, this, &AFighterPawn::ResolveNextAttackRoll,
        QueuedAttackFirstRollDelaySeconds, false);
  } else {
    ResolveNextAttackRoll();
  }
}

void AFighterPawn::ResolveNextAttackRoll() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AttackRollTimerHandle);
  }

  if (!PendingAttackDiceResult.DiceOutcomes.IsValidIndex(
          PendingAttackOutcomeIndex)) {
    FinalizeQueuedAttack();
    return;
  }

  AFighterPawn *Target = PendingAttackTarget.Get();
  if (!Target) {
    FinalizeQueuedAttack();
    return;
  }

  FDiceRollOutcome &Outcome =
      PendingAttackDiceResult.DiceOutcomes[PendingAttackOutcomeIndex];
  bHasProcessedPendingRoll = true;

  if (Outcome.bHit) {
    const FFighterStats &DamageStats =
        bHasPendingAttackSnapshot ? PendingAttackAttackerSnapshot : Stats;
    const int32 BaseDamage = FMath::Max(0, DamageStats.AttackDamage);
    const int32 CriticalBonus =
        FMath::Max(0, DamageStats.CriticalBonusDamage);
    const bool bCriticalRoll = Outcome.RollValue >= GetCriticalHitThreshold();

    int32 CalculatedDamage = Outcome.bHit ? BaseDamage : 0;
    if (Outcome.bHit && bCriticalRoll) {
      CalculatedDamage += CriticalBonus;
    }

    Outcome.bCritical =
        Outcome.bHit && bCriticalRoll && CalculatedDamage > BaseDamage;
    if (bKitDamageReady) CalculatedDamage = Outcome.Damage;
    Outcome.Damage = CalculatedDamage;

    const int32 HealthBefore = Target->Stats.Health;
    const int32 DamageToApply =
        FMath::Min(CalculatedDamage, HealthBefore);
    Target->Stats.Health =
        FMath::Max(0, HealthBefore - DamageToApply);
    if (Target->Stats.Health <= 0) {
      bPendingAttackTargetDied = true;
    }
  } else {
    Outcome.Damage = 0;
    Outcome.bCritical = false;
  }

  Target->OnHealthChanged.Broadcast(Target->Stats.Health);

  ++PendingAttackOutcomeIndex;

  const bool bHasMoreRolls =
      PendingAttackDiceResult.DiceOutcomes.IsValidIndex(
          PendingAttackOutcomeIndex);
  const bool bTargetAlive = Target->IsAlive();

  if (bHasMoreRolls && bTargetAlive) {
    if (UWorld *WorldPtr = GetWorld()) {
      const float NextDelay = QueuedAttackAdditionalRollDelaySeconds;
      WorldPtr->GetTimerManager().SetTimer(
          AttackRollTimerHandle, this, &AFighterPawn::ResolveNextAttackRoll,
          NextDelay, false);
    } else {
      ResolveNextAttackRoll();
    }
  } else {
    FinalizeQueuedAttack();
  }
}

void AFighterPawn::ApplyPendingPhysicalRollValues() {
  if (!bHasPendingDiceResult || PendingPhysicalRollValues.Num() == 0 ||
      bPendingPhysicalRollValuesApplied) {
    return;
  }

  const FFighterStats &AttackerStats =
      bHasPendingAttackSnapshot ? PendingAttackAttackerSnapshot : Stats;

  FFighterStats DefenderStatsSnapshot = bHasPendingAttackSnapshot
                                            ? PendingAttackDefenderSnapshot
                                            : (PendingAttackTarget.IsValid()
                                                   ? PendingAttackTarget->Stats
                                                   : FFighterStats());

  FString PendingRollsString;
  for (int32 Index = 0; Index < PendingPhysicalRollValues.Num(); ++Index) {
    if (Index > 0) {
      PendingRollsString.Append(TEXT(","));
    }
    PendingRollsString.AppendInt(PendingPhysicalRollValues[Index]);
  }
  if (PendingRollsString.IsEmpty()) {
    PendingRollsString = TEXT("<empty>");
  }

  UE_LOG(LogTemp, Log,
         TEXT("ApplyPendingPhysicalRollValues: applying stored rolls [%s] for attacker %s (target=%s)."),
         *PendingRollsString, *GetName(),
         *GetNameSafe(PendingAttackTarget.Get()));

  const int32 CriticalHitThreshold = GetCriticalHitThreshold();
  ApplyPhysicalRollResults(PendingAttackDiceResult, PendingPhysicalRollValues,
                           AttackerStats, DefenderStatsSnapshot,
                           CriticalHitThreshold);
  bPendingPhysicalRollValuesApplied = true;
}

void AFighterPawn::ApplyPhysicalRollResults(
    FDiceRollResult &Result, const TArray<int32> &RollValues,
    const FFighterStats &AttackerStats,
    const FFighterStats &DefenderStats,
    int32 CriticalHitThreshold) {
  FString RollValuesString;
  const int32 EffectiveCriticalThreshold =
      FMath::Clamp(CriticalHitThreshold > 0 ? CriticalHitThreshold : 6, 1, 6);
  for (int32 Index = 0; Index < RollValues.Num(); ++Index) {
    if (Index > 0) {
      RollValuesString.Append(TEXT(","));
    }
    RollValuesString.AppendInt(RollValues[Index]);
  }
  if (RollValuesString.IsEmpty()) {
    RollValuesString = TEXT("<empty>");
  }

  UE_LOG(LogTemp, Warning,
         TEXT("ApplyPhysicalRollResults: IncomingRolls=[%s] RollCount=%d OutcomeCount=%d"),
         *RollValuesString, RollValues.Num(), Result.DiceOutcomes.Num());

  if (RollValues.Num() == 0 || Result.DiceOutcomes.Num() == 0) {
    return;
  }

  const int32 ExpectedDice = FMath::Max(0, Result.DiceOutcomes.Num());
  if (ExpectedDice <= 0) {
    return;
  }

  TArray<int32> SanitizedValues = RollValues;
  if (SanitizedValues.Num() > ExpectedDice) {
    SanitizedValues.SetNum(ExpectedDice);
  }

  const int32 StartingHealth = Result.StartingHealth > 0
                                   ? Result.StartingHealth
                                   : FMath::Max(0, DefenderStats.Health);

  const int32 RequiredRoll = GetBaseHitThreshold(AttackerStats, DefenderStats);

  const int32 DiceCount = Result.DiceOutcomes.Num();
  const int32 ValuesToApply =
      FMath::Min(DiceCount, SanitizedValues.Num());

  const int32 BaseDamage = FMath::Max(0, AttackerStats.AttackDamage);
  const int32 CriticalBonus =
      FMath::Max(0, AttackerStats.CriticalBonusDamage);

  for (int32 Index = 0; Index < ValuesToApply; ++Index) {
    Result.DiceOutcomes[Index] = InterpretAttackFace(SanitizedValues[Index], RequiredRoll,
        EffectiveCriticalThreshold, BaseDamage, CriticalBonus);
  }

  int32 HitCount = 0;
  int32 MissCount = 0;
  int32 CriticalCount = 0;
  int32 HighestCriticalDamage = 0;
  int32 SimulatedHealth = StartingHealth;

  for (FDiceRollOutcome &Outcome : Result.DiceOutcomes) {
    if (Outcome.bHit) {
      ++HitCount;

      const int32 AppliedDamage =
          FMath::Min(FMath::Max(0, Outcome.Damage), SimulatedHealth);
      SimulatedHealth = FMath::Max(0, SimulatedHealth - AppliedDamage);

      if (Outcome.bCritical) {
        ++CriticalCount;
        HighestCriticalDamage =
            FMath::Max(HighestCriticalDamage, Outcome.Damage);
      }
    } else {
      ++MissCount;
      Outcome.Damage = 0;
      Outcome.bCritical = false;
    }
  }

  const int32 ClampedEndingHealth =
      FMath::Clamp(SimulatedHealth, 0, StartingHealth);

  Result.HitCount = HitCount;
  Result.MissCount = MissCount;
  Result.CriticalHitCount = CriticalCount;
  Result.HighestCriticalDamage = HighestCriticalDamage;
  Result.EndingHealth = ClampedEndingHealth;
  Result.TotalDamage =
      FMath::Clamp(StartingHealth - ClampedEndingHealth, 0, StartingHealth);
  Result.bHighStakesCritical =
      CriticalCount > 0 && ClampedEndingHealth <= 0 && StartingHealth > 0;
}

void AFighterPawn::RefreshPendingAttackResultStats(AFighterPawn *Target) {
  if (!bHasPendingDiceResult) {
    return;
  }

  const int32 StartingHealth = PendingAttackDiceResult.StartingHealth;

  int32 HitCount = 0;
  int32 MissCount = 0;
  int32 CriticalCount = 0;
  int32 HighestCriticalDamage = 0;
  int32 SimulatedHealth = StartingHealth;

  for (const FDiceRollOutcome &Outcome : PendingAttackDiceResult.DiceOutcomes) {
    if (Outcome.bHit) {
      ++HitCount;

      const int32 ClampedDamage = FMath::Max(0, Outcome.Damage);
      if (SimulatedHealth > 0) {
        const int32 AppliedDamage = FMath::Min(ClampedDamage, SimulatedHealth);
        SimulatedHealth = FMath::Max(0, SimulatedHealth - AppliedDamage);
      }

      if (Outcome.bCritical) {
        ++CriticalCount;
        HighestCriticalDamage = FMath::Max(HighestCriticalDamage, ClampedDamage);
      }
    } else {
      ++MissCount;
    }
  }

  int32 ActualEndingHealth = SimulatedHealth;
  if (Target) {
    ActualEndingHealth = Target->Stats.Health;
  } else if (bPendingAttackTargetDied) {
    ActualEndingHealth = 0;
  }

  const int32 ClampedEndingHealth =
      FMath::Clamp(ActualEndingHealth, 0, StartingHealth);

  PendingAttackDiceResult.HitCount = HitCount;
  PendingAttackDiceResult.MissCount = MissCount;
  PendingAttackDiceResult.CriticalHitCount = CriticalCount;
  PendingAttackDiceResult.HighestCriticalDamage = HighestCriticalDamage;
  PendingAttackDiceResult.EndingHealth = ClampedEndingHealth;
  PendingAttackDiceResult.TotalDamage =
      FMath::Clamp(StartingHealth - ClampedEndingHealth, 0, StartingHealth);
  PendingAttackDiceResult.bHighStakesCritical =
      CriticalCount > 0 && ClampedEndingHealth <= 0 && StartingHealth > 0;
}

void AFighterPawn::FinalizeQueuedAttack() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AttackRollTimerHandle);
  }

  AFighterPawn *Target = PendingAttackTarget.Get();
  if (Target) {
    if (!bPendingAttackTargetDied && !bHasProcessedPendingRoll) {
      Target->OnHealthChanged.Broadcast(Target->Stats.Health);
    }
  }

  if (bHasPendingDiceResult) {
    ApplyPendingPhysicalRollValues();
    RefreshPendingAttackResultStats(Target);

    if (USkaldGameInstance *GI =
            Cast<USkaldGameInstance>(GetGameInstance())) {
      if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
        // Attribute the final authoritative outcome once, after physical dice correction
        // and before unregistering the casualty or dropping its artifacts.
        if (Target && Target->bIsAttacker!=bIsAttacker && !Target->IsAlive() && PendingAttackDiceResult.StartingHealth>0 &&
            PendingAttackDiceResult.EndingHealth==0 && PendingAttackDiceResult.TotalDamage>0)
          BattleManager->RecordPersonalKill(this,Target,SkaldLegend::Cause::Attack);
        const bool Track=SkaldChampions::Enabled() && bKitFullAttack && HasAuthority() && IsValid(Target);
        if (Track) {
          const bool EnemyKill=Target->bIsAttacker!=bIsAttacker && !Target->IsAlive() &&
              PendingAttackDiceResult.StartingHealth>0 && PendingAttackDiceResult.TotalDamage>0;
          LionFlags=SkaldOrders::EarnFury(LionFlags,FighterId.ToString().StartsWith(TEXT("IRN-")),
              EnemyKill,IsCurrentlyActive() && IsAlive());
          LionFlags=SkaldOrders::EarnPursuit(LionFlags,LionId(),EnemyKill,IsCurrentlyActive() && IsAlive());
          if (EnemyKill) ForceNetUpdate();
          BattleManager->StageChampionAttack(this,Target,PendingAttackDiceResult,bChampionSpell,ChampionRange);
          int32 Hits=0;
          for (const auto& Face:PendingAttackDiceResult.DiceOutcomes) Hits+=int32(Face.bHit);
          const int32 Penalty=SkaldRune::Debuff(LionId(),LionFlags,Hits,bDeclaredMelee,Target->bIsAttacker!=bIsAttacker,Target->IsAlive());
          if (Penalty) {
            Target->LionFlags|=Penalty;
            Target->ForceNetUpdate();
            if (Penalty==SkaldRune::Tusk) { LionFlags|=SkaldLion::Used; ForceNetUpdate(); }
          }
          if (SkaldLion::Breaks(LionId(),bDeclaredMelee,Target->bIsAttacker!=bIsAttacker,Hits,Target->Stats.Health)) {
            Target->LionFlags|=SkaldLion::Broken;
            Target->ForceNetUpdate();
          }
        }
        if (Track && (BeginFollow(Target) || TryCounter(Target))) return;
      }
    }
  }
  CompletePrimary();
}

// Resume after the last optional choice without applying physical dice or staging deeds twice.
void AFighterPawn::CompletePrimary() {
  AFighterPawn* Target=PendingAttackTarget.Get();
  if (bHasPendingDiceResult) {
    if (auto* GI=GetGameInstance<USkaldGameInstance>()) {
      if (UGridBattleManager* BattleManager=GI->GridBattleManager) {
        const bool Track=SkaldChampions::Enabled() && bKitFullAttack && HasAuthority() && IsValid(Target);
        BattleManager->ReportAttackResolution(this, Target, PendingAttackDiceResult);
        for (const auto& Fallen:FollowCasualties)
          if (Fallen.IsValid()) BattleManager->RegisterPendingFighterDeath(Fallen.Get());
        // Outcome delegates see only previously earned abilities. Commit before
        // OnQueuedAttackFinalized can release the next activation.
        if (Track) {
          FinishChampionInteraction();
          if (IsValid(Target)) Target->FinishChampionInteraction();
          for (const auto& Recipient : FollowFeatRecipients)
            if (Recipient.IsValid()) Recipient->FinishChampionInteraction();
        }
      }
    }
  }

  const bool bTargetShouldBeDestroyed =
      Target && !Target->IsAlive() && !Target->IsActorBeingDestroyed();

  ClearQueuedAttackState(true);

  if (bTargetShouldBeDestroyed) {
    bool bHandledByBattleManager = false;

    if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
      if (UGridBattleManager *BattleManager = GI->GridBattleManager) {
        bHandledByBattleManager =
            BattleManager->RegisterPendingFighterDeath(Target);
      }
    }

    if (!bHandledByBattleManager) {
      if (UWorld *WorldPtr = GetWorld()) {
        const TWeakObjectPtr<AFighterPawn> TargetPtr = Target;
        WorldPtr->GetTimerManager().SetTimerForNextTick(
            FTimerDelegate::CreateLambda([TargetPtr]() {
              if (AFighterPawn *TargetPawn = TargetPtr.Get()) {
                if (!TargetPawn->IsActorBeingDestroyed()) {
                  TargetPawn->Destroy();
                }
              }
            }));
      } else {
        Target->Destroy();
      }
    }
  }
}

void AFighterPawn::CancelQueuedAttack() {
  if (!IsResolvingQueuedAttack()) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AttackRollTimerHandle);
  }

  ClearQueuedAttackState(true);
}

void AFighterPawn::ClearQueuedAttackState(bool bBroadcastFinalized) {
  CancelAIDiceRollDelay();
  RuneDamage=0;
  bSongAttack=false;
  SongPool={};
  HedgeRoute.Reset();
  HedgePassed.Reset();
  ResetFollow();
  ClearClashOffer();
  ClashPool={};
  bGlovesChecked=false;
  if (AFighterPawn *TargetPawn = PendingAttackTarget.Get()) {
    TargetPawn->HandleIncomingAttackFinished();
  }

  bHasPendingDiceResult = false;
  PendingAttackDiceResult = FDiceRollResult();

  PendingAttackOutcomeIndex = 0;
  PendingAttackTarget.Reset();
  PendingPhysicalAttackTarget.Reset();
  bPendingAttackTargetDied = false;
  bHasProcessedPendingRoll = false;
  bAwaitingPhysicalAttackRoll = false;
  PendingAttackRollId.Invalidate();
  PendingAttackAttackerSnapshot = FFighterStats();
  PendingAttackDefenderSnapshot = FFighterStats();
  bHasPendingAttackSnapshot = false;
  PendingFriendlyFireFace=PendingCoverFace=0;
  bChampionSpell=false;
  bValiantHit=false;
  bRhythmAttack=false;
  ChampionRange=0;
  bKitDamageReady = bKitFullAttack = false;
  PendingPhysicalRollValues.Reset();
  bPendingPhysicalRollValuesApplied = false;

  if (bBroadcastFinalized) {
    OnQueuedAttackFinalized.Broadcast();
  }
}

void AFighterPawn::HandleIncomingAttackStarted() {
  ++ActiveIncomingAttackCount;
  SetTargetedIndicatorVisible(true);
  if (AbilityComponent) {
    AbilityComponent->HandleIncomingAttackStarted();
  }
}

void AFighterPawn::HandleIncomingAttackFinished() {
  if (ActiveIncomingAttackCount > 0) {
    --ActiveIncomingAttackCount;
  }

  if (ActiveIncomingAttackCount <= 0) {
    ActiveIncomingAttackCount = 0;
    SetTargetedIndicatorVisible(false);
  }
  if (AbilityComponent) {
    AbilityComponent->HandleIncomingAttackFinished();
  }
}

void AFighterPawn::InitializeDisplayMeshMaterials() {
  if (!DisplayMesh) {
    return;
  }

  bool bHasValidMIDs = CachedDisplayMeshMIDs.Num() > 0;
  if (bHasValidMIDs) {
    for (UMaterialInstanceDynamic *MID : CachedDisplayMeshMIDs) {
      if (!MID) {
        bHasValidMIDs = false;
        break;
      }
    }
  }

  if (bHasValidMIDs) {
    return;
  }

  CachedDisplayMeshMIDs.Reset();
  const int32 MaterialCount = DisplayMesh->GetNumMaterials();
  CachedDisplayMeshMIDs.Reserve(MaterialCount);

  for (int32 Index = 0; Index < MaterialCount; ++Index) {
    if (UMaterialInterface *Material = DisplayMesh->GetMaterial(Index)) {
      if (UMaterialInstanceDynamic *MID =
              DisplayMesh->CreateDynamicMaterialInstance(Index, Material)) {
        CachedDisplayMeshMIDs.Add(MID);
        if (MID) {
          MID->SetScalarParameterValue(HitFlashParameterName, 0.f);
        }
      }
    }
  }
}

void AFighterPawn::TriggerHitFlash(float DamageRatio) {
  InitializeDisplayMeshMaterials();

  if (CachedDisplayMeshMIDs.Num() == 0) {
    return;
  }

  const float ClampedRatio = FMath::Clamp(DamageRatio, 0.f, 1.f);
  HitFlashStrength = FMath::GetMappedRangeValueClamped(FVector2D(0.f, 1.f),
                                                       FVector2D(0.45f, 1.f),
                                                       ClampedRatio);
  HitFlashElapsed = 0.f;
  bHitFlashActive = true;

  const float InitialValue = HitFlashCurve ? HitFlashCurve->GetFloatValue(0.f)
                                           : 1.f;
  ApplyHitFlash(InitialValue * HitFlashStrength);
}

void AFighterPawn::PlayImpactFlashForDamage(int32 DamageAmount) {
  const int32 ClampedDamage = FMath::Max(DamageAmount, 0);
  const int32 EffectiveMaxHealth = FMath::Max(MaxHealth, 1);
  const float DamageRatio = static_cast<float>(ClampedDamage) /
                            static_cast<float>(EffectiveMaxHealth);
  TriggerHitFlash(DamageRatio);
}

void AFighterPawn::UpdateHitFlash(float DeltaSeconds) {
  if (!bHitFlashActive) {
    return;
  }

  const float SafeDelta = FMath::Max(DeltaSeconds, 0.f);
  HitFlashElapsed += SafeDelta;

  float EffectiveDuration = HitFlashDuration;
  if (HitFlashCurve) {
    float MinTime = 0.f;
    float MaxTime = 0.f;
    HitFlashCurve->GetTimeRange(MinTime, MaxTime);
    EffectiveDuration = FMath::Max(MaxTime, KINDA_SMALL_NUMBER);
  }

  EffectiveDuration = FMath::Max(EffectiveDuration, KINDA_SMALL_NUMBER);
  const float Normalised = FMath::Clamp(HitFlashElapsed / EffectiveDuration,
                                        0.f, 1.f);

  const float CurveValue = HitFlashCurve
                               ? HitFlashCurve->GetFloatValue(HitFlashElapsed)
                               : 1.f - Normalised;
  ApplyHitFlash(FMath::Max(0.f, CurveValue) * HitFlashStrength);

  if (HitFlashElapsed >= EffectiveDuration) {
    bHitFlashActive = false;
    ApplyHitFlash(0.f);
  }
}

void AFighterPawn::ApplyHitFlash(float NormalisedValue) {
  if (CachedDisplayMeshMIDs.Num() == 0) {
    return;
  }

  const float ClampedValue = FMath::Clamp(NormalisedValue, 0.f, 1.5f);
  for (UMaterialInstanceDynamic *MID : CachedDisplayMeshMIDs) {
    if (MID) {
      MID->SetScalarParameterValue(HitFlashParameterName, ClampedValue);
    }
  }
}

void AFighterPawn::UpdateMeshOffset() {
  if (DisplayMesh && CollisionComponent) {
    const float HalfHeight = CollisionComponent->GetUnscaledCapsuleHalfHeight();
    float Offset = -HalfHeight;
    if (SkaldArmies::Enabled() && DisplayMesh->GetStaticMesh() && !SkaldArmies::MeshPath(FighterId).IsEmpty()) {
      Offset -= DisplayMesh->GetStaticMesh()->GetBoundingBox().Min.Z * DisplayMesh->GetRelativeScale3D().Z;
      // Correct small ground differences without moving the authoritative capsule.
      if (GetWorld() && GetWorld()->IsGameWorld()) {
        FVector Point = GetActorLocation();
        ConformPathPointToGround(Point);
        const double Delta = Point.Z - GetActorLocation().Z;
        if (FMath::Abs(Delta) <= HalfHeight * 0.25f)
          Offset += GetActorTransform().InverseTransformVector(FVector(0, 0, Delta)).Z;
      }
    }
    DisplayMesh->SetRelativeLocation(FVector(0.f, 0.f, Offset));
  }
}

bool AFighterPawn::IsAlive() const { return Stats.Health > 0; }

bool AFighterPawn::IsMoving() const { return bIsMoving; }

void AFighterPawn::UpdateHealthDisplay(int32 NewHealth) {
  const int32 SafeMax = MaxHealth > 0 ? MaxHealth : FMath::Max(1, NewHealth);

  if (!bHasRecordedHealth) {
    LastKnownHealth = NewHealth;
    bHasRecordedHealth = true;
  } else if (NewHealth < LastKnownHealth) {
    if (HasAuthority()) bCampaignDamage = true;
    const int32 Damage = LastKnownHealth - NewHealth;
    const int32 EffectiveMax = FMath::Max(SafeMax, 1);
    const float DamageRatio = static_cast<float>(Damage) /
                              static_cast<float>(EffectiveMax);
    TriggerHitFlash(DamageRatio);
  }

  const auto ApplyHealthToComponent = [&](UWidgetComponent *Component) {
    if (!Component) {
      return;
    }

    if (UFighterHealthWidget *Widget =
            Cast<UFighterHealthWidget>(Component->GetUserWidgetObject())) {
      Widget->SetHealthValues(NewHealth, SafeMax);
    }
  };

  ApplyHealthToComponent(HealthWidget);
  ApplyHealthToComponent(HealthWidgetBack);

  LastKnownHealth = NewHealth;
  OnHealthDisplayUpdated.Broadcast(NewHealth);
}

void AFighterPawn::HandleHealthChanged(int32 NewHealth) {
  PendingHealthDisplayValue = NewHealth;
  bHasPendingHealthDisplay = true;

  const bool bHasPreviousHealth = bHasRecordedHealth;
  const bool bDamageTaken = bHasPreviousHealth && NewHealth < LastKnownHealth;
  if (HasAuthority() && bDamageTaken) bCampaignDamage=true;

  if (bDamageTaken && !bHoldHealthDisplay) {
    bHoldHealthDisplay = true;
    bAutoHealthDisplayHoldActive = true;
    bHealthDisplayHoldClaimed = false;

    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(AutoHealthHoldTimerHandle);
      World->GetTimerManager().SetTimer(
          AutoHealthHoldTimerHandle, this,
          &AFighterPawn::HandleAutoHealthHoldExpired,
          AutoHealthHoldFallbackDelay, false);
    }

    return;
  }

  if (!bHoldHealthDisplay) {
    bHasPendingHealthDisplay = false;
    UpdateHealthDisplay(NewHealth);
  }
}

void AFighterPawn::HoldHealthDisplay(int32 DisplayHealth) {
  bHoldHealthDisplay = true;
  bHealthDisplayHoldClaimed = true;
  bAutoHealthDisplayHoldActive = false;

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AutoHealthHoldTimerHandle);
  }

  UpdateHealthDisplay(FMath::Max(0, DisplayHealth));
}

void AFighterPawn::ReleaseHealthDisplayHold() {
  const bool bWasHeld = bHoldHealthDisplay;
  bHoldHealthDisplay = false;
  bAutoHealthDisplayHoldActive = false;
  bHealthDisplayHoldClaimed = false;

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(AutoHealthHoldTimerHandle);
  }

  if (!bHasPendingHealthDisplay) {
    if (bWasHeld) {
      UpdateHealthDisplay(Stats.Health);
    }
    return;
  }

  const int32 HealthToDisplay = PendingHealthDisplayValue;
  bHasPendingHealthDisplay = false;
  UpdateHealthDisplay(HealthToDisplay);
}

void AFighterPawn::HandleAutoHealthHoldExpired() {
  if (!bAutoHealthDisplayHoldActive || bHealthDisplayHoldClaimed) {
    return;
  }

  bAutoHealthDisplayHoldActive = false;
  ReleaseHealthDisplayHold();
}

void AFighterPawn::Destroyed() {
  if (HasAuthority() && CarriedKit && !IsAlive() && GetWorld() && !GetWorld()->bIsTearingDown)
    if (auto* BoardState = GetWorld()->GetGameState<ASkaldGameState>()) BoardState->DropArtifacts(this);
  for (FActiveProjectileFX &Projectile : ActiveProjectileFX) {
    if (UNiagaraComponent *Component = Projectile.Component.Get()) {
      Component->Deactivate();
      Component->SetAutoDestroy(true);
    }
  }
  ActiveProjectileFX.Empty();

  CancelQueuedAttack();
  FinishActivation();
  if (UGridOverlayComponent *Grid = GetGrid()) {
    if (SkaldWar::Enabled() && GetNetMode()==NM_Client) {
      Grid->RefreshClientFighters(this);
    } else {
      for (const FIntPoint &Cell : GetOccupiedCells()) Grid->SetOccupied(Cell, false);
    }
  }
  if (UWorld *World = GetWorld()) {
    if (USkaldGameInstance *GI =
            Cast<USkaldGameInstance>(World->GetGameInstance())) {
      if (GI->GridBattleManager) {
        GI->GridBattleManager->UnregisterFighter(this);
      }
    }
  }

  RecalculateBattleEngagement();
  CurrentCell = FIntPoint::ZeroValue;
  MovementSourceCell = FIntPoint::ZeroValue;
  Super::Destroyed();
}

void AFighterPawn::OnRep_Stats(const FFighterStats &OldStats) {
  if ((Stats.Health>0)!=(OldStats.Health>0)) OnRep_CurrentCell();
  if (!bHasRecordedHealth) {
    LastKnownHealth = OldStats.Health > 0 ? OldStats.Health : Stats.Health;
    bHasRecordedHealth = true;
  }

  if (Stats.Health != OldStats.Health) {
    const bool bHadListeners = OnHealthChanged.IsBound();
    OnHealthChanged.Broadcast(Stats.Health);
    if (!bHadListeners) {
      UpdateHealthDisplay(Stats.Health);
    }
  } else if (!OnHealthChanged.IsBound()) {
    UpdateHealthDisplay(Stats.Health);
  }

}

void AFighterPawn::OnRep_Faction() {
  // Ability state is replicated directly; clients avoid rebuilding their loadout.
}

void AFighterPawn::OnRep_MaxHealth() { UpdateHealthDisplay(Stats.Health); }

void AFighterPawn::OnRep_ActionsRemaining() { BroadcastActionsRemaining(); }

void AFighterPawn::OnRep_CurrentCell() {
  if (SkaldWar::Enabled() && GetNetMode()==NM_Client && HasActorBegunPlay())
    if (auto* Grid=GetGrid()) Grid->RefreshClientFighters();
}

void AFighterPawn::OnRep_GridFootprint() {
  OnRep_CurrentCell();
  ApplyFootprintScale();
  UpdateMeshOffset();
  UpdateSelectionIndicatorTransform();
  UpdateTargetedIndicatorTransform();
  AlignToCurrentCell();
}

void AFighterPawn::OnRep_HasActivatedThisRound() { UpdateActivationIndicator(); }

void AFighterPawn::OnRep_IsCurrentlyActive() { UpdateActivationIndicator(); }
void AFighterPawn::OnRep_IsMoving() {
  if (bIsMoving) {
    MovementTargetLocation = GetAlignedWorldLocation(CurrentCell);
    MovementStartLocation = GetActorLocation();
    MovementStraightLineDistance =
        FVector::Dist(MovementStartLocation, MovementTargetLocation);
    MovementProgress = 0.f;
    RebuildVisualMovementPath(MovementTargetLocation);
  } else {
    ResetVisualMovementPath();
  }

  RefreshMovementAudioComponent();
}

void AFighterPawn::BroadcastActionsRemaining() {
  OnActionsChanged.Broadcast(ActionsRemaining);
  UpdateActivationIndicator();
}

void AFighterPawn::UpdateAbilityLoadout() { RefreshAbilityLoadout(); }

void AFighterPawn::RefreshAbilityLoadout() {
  if (!AbilityComponent || !HasAuthority()) {
    return;
  }

  AbilityComponent->RefreshAbilityLoadout(Stats, Faction);
}

void AFighterPawn::EnsureActivationWidget() {
  auto PrepareWidget = [this](UWidgetComponent *WidgetComponent,
                              TWeakObjectPtr<UFighterActivationWidget>
                                  &CachedWidget) {
    if (!WidgetComponent) {
      CachedWidget = nullptr;
      return;
    }

    if (!WidgetComponent->GetWidgetClass()) {
      if (ActivationWidgetTemplate) {
        WidgetComponent->SetWidgetClass(ActivationWidgetTemplate);
      } else {
        WidgetComponent->SetWidgetClass(
            UFighterActivationWidget::StaticClass());
      }
    }

    if (!WidgetComponent->GetUserWidgetObject()) {
      WidgetComponent->InitWidget();
    }

    if (!CachedWidget.IsValid()) {
      CachedWidget = Cast<UFighterActivationWidget>(
          WidgetComponent->GetUserWidgetObject());
    }

    if (!CachedWidget.IsValid()) {
      return;
    }

    WidgetComponent->SetRelativeScale3D(FVector(ActivationWidgetScale));
    CachedWidget->SetIconTextures(
        ResolveActivationIcon(ActivationReadyIcon, ActivationReadyTexture),
        ResolveActivationIcon(ActivationSpentIcon, ActivationSpentTexture));
  };

  PrepareWidget(ActivationWidget, CachedActivationWidget);
  PrepareWidget(ActivationWidgetBack, CachedActivationWidgetBack);
}

void AFighterPawn::UpdateActivationIndicator() {
  EnsureActivationWidget();

  const bool bHasFrontWidget =
      ActivationWidget && CachedActivationWidget.IsValid();
  const bool bHasBackWidget =
      ActivationWidgetBack && CachedActivationWidgetBack.IsValid();

  if (!bHasFrontWidget && !bHasBackWidget) {
    return;
  }

  EFighterActivationIndicatorState DesiredState =
      EFighterActivationIndicatorState::Hidden;

  if (IsAlive()) {
    if (bIsCurrentlyActive) {
      DesiredState = EFighterActivationIndicatorState::Active;
    } else if (bHasActivatedThisRound && ActionsRemaining <= 0) {
      DesiredState = EFighterActivationIndicatorState::Spent;
    }
  }

  if (bHasFrontWidget) {
    CachedActivationWidget->SetActivationState(DesiredState);
  }
  if (bHasBackWidget) {
    CachedActivationWidgetBack->SetActivationState(DesiredState);
  }

  const bool bShouldShow =
      DesiredState != EFighterActivationIndicatorState::Hidden;
  if (ActivationWidget) {
    ActivationWidget->SetVisibility(bShouldShow);
    ActivationWidget->SetHiddenInGame(!bShouldShow);
  }
  if (ActivationWidgetBack) {
    ActivationWidgetBack->SetVisibility(bShouldShow);
    ActivationWidgetBack->SetHiddenInGame(!bShouldShow);
  }
}

UTexture2D *AFighterPawn::ResolveActivationIcon(
    TSoftObjectPtr<UTexture2D> &IconSource, UTexture2D *&CachedTexture) {
  if (CachedTexture) {
    return CachedTexture;
  }

  if (IconSource.IsValid()) {
    CachedTexture = IconSource.Get();
  } else if (!IconSource.IsNull()) {
    CachedTexture = IconSource.LoadSynchronous();
  }

  return CachedTexture;
}

bool AFighterPawn::ShouldOverrideSpawnFacingYaw() const {
  const AFighterPawn *NativeDefaults =
      AFighterPawn::StaticClass()->GetDefaultObject<AFighterPawn>();
  return bOverrideSpawnFacingYaw ||
         !FMath::IsNearlyEqual(SpawnFacingYaw, NativeDefaults->SpawnFacingYaw,
                               KINDA_SMALL_NUMBER);
}

float AFighterPawn::GetCurrentWorldFacingYaw() const {
  return FRotator::NormalizeAxis(GetActorRotation().Yaw + DisplayMeshYawOffset);
}

void AFighterPawn::ApplyFacingYaw(float TargetYaw) {
  const float AdjustedYaw =
      FRotator::NormalizeAxis(TargetYaw - DisplayMeshYawOffset);
  SetActorRotation(FRotator(0.f, AdjustedYaw, 0.f));
}

void AFighterPawn::FaceTowardsLocation(const FVector &TargetLocation) {
  FVector Direction = TargetLocation - GetActorLocation();
  Direction.Z = 0.f;
  if (!Direction.IsNearlyZero()) {
    const FRotator LookRotation = Direction.Rotation();
    ApplyFacingYaw(LookRotation.Yaw + SpawnFacingYawDelta);
  }
}

void AFighterPawn::FaceTowardsCells(const FIntPoint &FromCell,
                                    const FIntPoint &ToCell) {
  if (FromCell == ToCell) {
    return;
  }

  FVector FromLocation = GetAlignedWorldLocation(FromCell);
  FVector TargetLocation = GetAlignedWorldLocation(ToCell);

  FVector Direction = TargetLocation - FromLocation;
  Direction.Z = 0.f;
  if (!Direction.IsNearlyZero()) {
    const FRotator LookRotation = Direction.Rotation();
    ApplyFacingYaw(LookRotation.Yaw + SpawnFacingYawDelta);
  }
}

void AFighterPawn::ResolveTrapsAtDestination(
    const TArray<FIntPoint> &DestinationCells) {
  if (GetLocalRole() != ROLE_Authority || DestinationCells.Num() == 0) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  USkaldGameInstance *GameInstance =
      Cast<USkaldGameInstance>(World->GetGameInstance());
  if (!GameInstance) {
    return;
  }

  UGridBattleManager *BattleManager = GameInstance->GridBattleManager;
  if (!BattleManager) {
    return;
  }

  const TArray<AFighterPawn *> Fighters =
      BattleManager->GetInitiativeOrderSnapshot();

  for (const FIntPoint &Cell : DestinationCells) {
    for (AFighterPawn *Fighter : Fighters) {
      if (!Fighter || Fighter == this || Fighter->Faction == Faction) {
        continue;
      }

      if (USkaldAbilityComponent *OtherAbilityComponent =
              Fighter->GetAbilityComponent()) {
        while (OtherAbilityComponent->TryResolveTrapAtCell(Cell, this)) {
          // Continue triggering traps anchored to this cell.
        }
      }
    }
  }
}

void AFighterPawn::RefreshMovementAudioComponent() {
  if (!MovementAudioComponent) {
    return;
  }

  MovementAudioComponent->SetSound(MovementSound);

  const bool bShouldPlay = bIsMoving && MovementSound;
  if (bShouldPlay) {
    if (!MovementAudioComponent->IsPlaying()) {
      MovementAudioComponent->Play();
    }
  } else {
    MovementAudioComponent->Stop();
  }
}

void AFighterPawn::SetIsMoving(bool bNewIsMoving) {
  if (bIsMoving == bNewIsMoving) {
    if (bIsMoving && bNewIsMoving) {
      MovementStartLocation = GetActorLocation();
      MovementStraightLineDistance =
          FVector::Dist(MovementStartLocation, MovementTargetLocation);
      MovementProgress = 0.f;
      RebuildVisualMovementPath(MovementTargetLocation);
      RefreshMovementAudioComponent();
    }
    return;
  }

  bIsMoving = bNewIsMoving;

  if (bIsMoving) {
    MovementStartLocation = GetActorLocation();
    MovementStraightLineDistance =
        FVector::Dist(MovementStartLocation, MovementTargetLocation);
    MovementProgress = 0.f;
    RebuildVisualMovementPath(MovementTargetLocation);
  } else {
    ResetVisualMovementPath();
  }

  RefreshMovementAudioComponent();
}

void AFighterPawn::DeclareKitAttack(AFighterPawn* Target) {
  const auto Order = bKitFullAttack ? SkaldWar::Resolve(this,Target) : SkaldWar::FOrder{};
  bDeclaredMelee = Order.Measured ? Order.Melee() : AttackType==EFighterAttackType::Melee;
  PendingAttackAttackerSnapshot = Order.Apply(Stats,FighterId);
  if (Order.Measured && HasAuthority()) {
    UE_LOG(LogTemp, Display, TEXT("[ArtOfWar] Attack %s -> %s gap=%.5f weapon=%s sidearm=%d"),
        *FighterId.ToString(), *Target->GetFighterId().ToString(), Order.Inches,
        UTF8_TO_TCHAR(Order.Weapon.Profile.Label), int32(Order.Weapon.IsSidearm));
  }
  PendingAttackDefenderSnapshot = Target->Stats;
  bHasPendingAttackSnapshot = true;
  PendingAttackAttackerSnapshot.Strength += SkaldKit::Strength(EffectiveKit());
  if (Order.Effects.Power < 0)
    PendingAttackAttackerSnapshot.Strength = FMath::Max(1, PendingAttackAttackerSnapshot.Strength);
  PendingAttackDefenderSnapshot.Defence += SkaldKit::Defence(Target->EffectiveKit(),bDeclaredMelee);
  if (Order.Measured) PendingAttackDefenderSnapshot=Order.Guard(PendingAttackDefenderSnapshot);
  if (!bKitFullAttack) return;
  PendingAttackAttackerSnapshot.AttackDice += SkaldKit::Dice(EffectiveKit());
  if (EffectiveKit() & SkaldKit::Attack) return;
  auto* GI = GetGameInstance<USkaldGameInstance>();
  if (!GI || !GI->GridBattleManager) return;
  for (auto* Ally : GI->GridBattleManager->GetInitiativeOrderSnapshot()) {
    if (Ally==this || Ally->bIsAttacker!=bIsAttacker || !Ally->IsAlive() ||
        !(Ally->ReadyKit() & SkaldKit::Crown)) continue;
    const int32 Steps = GetFootprintDistanceToFighter(Ally);
    if (Steps<0 || Steps>3) continue;
    ++PendingAttackAttackerSnapshot.AttackDice;
    Ally->SpendKit(SkaldKit::Crown,TEXT("Dominion   +1 die"));
    break;
  }
}

void AFighterPawn::ClearClashOffer() {
  if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ClashTimer);
  const FGuid Old=ClashToken;
  auto* PC=ClashOwner.Get();
  ClashToken.Invalidate();
  ClashChoice=SkaldClash::Choice::None;
  ClashOwner.Reset();
  ClashVictim.Reset();
  if (IsValid(PC) && Old.IsValid() && GetWorld() && !GetWorld()->bIsTearingDown)
    PC->ClientClashOffer(this,Old,FString());
}

void AFighterPawn::ExpireClash() {
  if (ClashToken.IsValid()) UE_LOG(LogTemp,Display,TEXT("[Clash] Expired Choice=%d"),int32(ClashChoice));
  AnswerClash(nullptr,ClashToken,false);
}

void AFighterPawn::OfferClash(SkaldClash::Choice Choice,AFighterPawn* Victim,const FString& Prompt) {
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!HasAuthority() || !Game || !Game->GridBattleManager || !IsValid(Victim)) {
    ClearQueuedAttackState(true);
    return;
  }
  auto* Decider=(Choice==SkaldClash::Choice::Ward || Choice==SkaldClash::Choice::Reduce || Choice==SkaldClash::Choice::Hedge || FollowKind!=SkaldReact::Kind::Idle) ? Victim : this;
  ClashToken=FGuid::NewGuid();
  ClashChoice=Choice;
  ClashVictim=Victim;
  if (Game->GridBattleManager->IsSideControlledByAI(Decider->bIsAttacker)) {
    AnswerClash(nullptr,ClashToken,true);
    return;
  }
  for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It) {
    auto* PC=Cast<ASkaldPlayerController>(It->Get());
    if (!PC || !PC->ControlsClashSide(Decider)) continue;
    ClashOwner=PC;
#if WITH_DEV_AUTOMATION_TESTS
    FString TestRole;
    if (FParse::Value(FCommandLine::Get(), TEXT("SkaldNetworkMatch="), TestRole)) {
      for (FConstPlayerControllerIterator Peer=GetWorld()->GetPlayerControllerIterator(); Peer; ++Peer) {
        auto* Other=Cast<ASkaldPlayerController>(Peer->Get());
        if (!Other || Other==PC) continue;
        const FGuid Token=ClashToken;
        AnswerClash(Other,Token,true);
        UE_LOG(LogTemp,Display,TEXT("[Clash] Wrong side probe rejected=%d"),int32(Token==ClashToken));
        break;
      }
    }
#endif
    GetWorld()->GetTimerManager().SetTimer(ClashTimer,this,&AFighterPawn::ExpireClash,45.f,false);
    PC->ClientClashOffer(this,ClashToken,Prompt);
    return;
  }
  ExpireClash();
}

void AFighterPawn::AnswerClash(ASkaldPlayerController* Sender,FGuid Token,bool Accept) {
  using SkaldClash::Choice;
  if (!HasAuthority() || !Token.IsValid()) return;
  if (Token!=ClashToken || (Sender && Sender!=ClashOwner.Get())) {
    UE_LOG(LogTemp,Verbose,TEXT("[Clash] Ignored stale or unauthorized answer"));
    return;
  }
  auto* Victim=ClashVictim.Get();
  auto* Game=GetGameInstance<USkaldGameInstance>();
  const auto ChoiceMade=ClashChoice;
  if (!IsAlive() || !Victim || !Victim->IsAlive() || !Game || !Game->GridBattleManager ||
      Game->GridBattleManager->HasBroadcastBattleConclusion() || Game->GridBattleManager->GetActiveFighter()!=this) {
    ClearQueuedAttackState(true);
    return;
  }
  if (Sender && !Sender->ControlsClashSide((ChoiceMade==Choice::Ward || ChoiceMade==Choice::Reduce || ChoiceMade==Choice::Hedge || FollowKind!=SkaldReact::Kind::Idle) ? Victim : this)) return;
  ClearClashOffer();
  UE_LOG(LogTemp,Display,TEXT("[Clash] Source=%s Victim=%s Choice=%d Accept=%d"),
      *GetName(),*Victim->GetName(),int32(ChoiceMade),int32(Accept));
  if (FollowKind!=SkaldReact::Kind::Idle) { AnswerFollow(ChoiceMade,Accept); return; }
  if (ChoiceMade==Choice::Hedge) { ResumeHedge(Accept,Victim); return; }
  if (ChoiceMade==Choice::Stone) {
    if (Accept) {
      Victim->GrantRune(this,SkaldRune::Stone);
      LionFlags|=SkaldLion::Used;
      ForceNetUpdate();
      SendBattlePulse(TEXT("Wardstone   /   Next weapon hit reduced"),0);
    }
    OnQueuedAttackFinalized.Broadcast();
    return;
  }
  if (ChoiceMade==Choice::Aim) {
    if (Accept) {
      ++PendingAttackAttackerSnapshot.Strength;
      LionFlags|=SkaldLion::Used;
      ForceNetUpdate();
    }
    ResumeDeclaration(Victim,true);
    return;
  }
  if (ChoiceMade==Choice::Roots) {
    if (Accept && Victim->bIsAttacker!=bIsAttacker && LionId()==45 && !(LionFlags&SkaldLion::Used)) {
      Victim->LionFlags=(Victim->LionFlags&~SkaldWood::ExpireRoots)|SkaldWood::Roots;
      LionFlags|=SkaldLion::Used;
      Victim->ForceNetUpdate();
      ForceNetUpdate();
      SendBattlePulse(TEXT("Grasping Roots   /   -2 MOV"),0);
    }
    CompletePrimary();
    return;
  }
  if (ChoiceMade==Choice::Anchor) {
    if (Accept) { RuneDamage=1; LionFlags|=SkaldLion::Used; ForceNetUpdate(); }
    ResumeDeclaration(Victim,true);
    return;
  }
  if (ChoiceMade==Choice::Volley || ChoiceMade==Choice::Momentum) {
    if (Accept) {
      LionFlags|=SkaldLion::Used;
      if (ChoiceMade==Choice::Volley) ++PendingAttackAttackerSnapshot.AttackDice;
      else bValiantHit=true;
      ForceNetUpdate();
    }
    ResumeDeclaration(Victim,true);
    return;
  }
  auto& Result=PendingAttackDiceResult;
  if (ChoiceMade==Choice::Ward || ChoiceMade==Choice::Reduce) {
    if (Accept && SkaldClash::Ward(Result.DiceOutcomes)) {
      Victim->LionFlags|=(ChoiceMade==Choice::Reduce ? int(SkaldRune::Fortitude) : int(SkaldLion::Used));
      Victim->ForceNetUpdate();
      --Result.TotalDamage;
      Result.EndingHealth=FMath::Max(0,Result.StartingHealth-Result.TotalDamage);
    }
    StartDamagePlayback();
    return;
  }
  if (Accept) {
    const auto& Attack=PendingAttackAttackerSnapshot;
    const int32 Roll=Game->CombatRandomStream.RandRange(1,6);
    const auto Die=InterpretAttackFace(Roll,GetBaseHitThreshold(Attack,PendingAttackDefenderSnapshot),
        GetCriticalHitThreshold(),Attack.AttackDamage,Attack.CriticalBonusDamage);
    if (ChoiceMade==Choice::Discipline || ChoiceMade==Choice::Song) {
      const int32 Index=ChoiceMade==Choice::Song ? SongPool.OfferedFailure : ClashPool.OfferedFailure;
      if (Result.DiceOutcomes.IsValidIndex(Index)) {
        Result.DiceOutcomes[Index]=Die;
        if (ChoiceMade==Choice::Song) {
          bSongAttack=false;
          ClashPool.SecondReroll=Index;
        } else {
          LionFlags|=SkaldClash::DisciplineSpent;
          SongPool.SecondReroll=Index;
        }
        ForceNetUpdate();
      }
    } else if (ChoiceMade==Choice::Flow) {
      Result.DiceOutcomes.Add(Die);
      ++ClashPool.Added;
    }
    UE_LOG(LogTemp,Display,TEXT("[Clash] Bonus or replacement face=%d"),Roll);
  }
  ContinueClash();
}

void AFighterPawn::ContinueClash() {
  auto* Victim=PendingAttackTarget.Get();
  if (!Victim) { ClearQueuedAttackState(true); return; }
  auto& Dice=PendingAttackDiceResult.DiceOutcomes;
  if (WoodProfile()>0 && !(LionFlags&SkaldClash::DisciplineSpent)) {
    const int32 Fail=ClashPool.NextFailure(Dice);
    if (Fail>=0) {
      OfferClash(SkaldClash::Choice::Discipline,Victim,FString::Printf(
          TEXT("Elven Precision   /   Reroll missed %d?"),Dice[Fail].RollValue));
      return;
    }
  }
  if (bSongAttack) {
    SongPool.Rerolled=ClashPool.Rerolled;
    const int32 Fail=SongPool.NextFailure(Dice);
    if (Fail>=0) {
      OfferClash(SkaldClash::Choice::Song,Victim,FString::Printf(
          TEXT("Song of the Hunt   /   Reroll missed %d?"),Dice[Fail].RollValue));
      return;
    }
  }
  if (bDeclaredMelee && FighterId.ToString().StartsWith(TEXT("KIN-"))) {
    const int32 Miss=(LionFlags & SkaldClash::DisciplineSpent) ? INDEX_NONE : ClashPool.NextFailure(Dice);
    if (Miss>=0) {
      OfferClash(SkaldClash::Choice::Discipline,Victim,
          FString::Printf(TEXT("Steadfast Discipline   /   Reroll missed %d?"),Dice[Miss].RollValue));
      return;
    }
    if (LionId()==2 && ClashPool.NextCritical(Dice)) {
      OfferClash(SkaldClash::Choice::Flow,Victim,FString::Printf(
          TEXT("Battle Flow   /   Roll bonus die %d of 2?"),ClashPool.Added+1));
      return;
    }
  }
  PrepareKitDamage();
  if (SkaldRune::CanReduce(Victim->RuneProfile(),Victim->LionFlags,bIsAttacker!=Victim->bIsAttacker,PendingAttackDiceResult.TotalDamage)) {
    OfferClash(SkaldClash::Choice::Reduce,Victim,FString::Printf(TEXT("Ancestral Fortitude   /   Reduce %d damage by 1?"),PendingAttackDiceResult.TotalDamage));
    return;
  }
  if (Victim->LionId()==7 && !(Victim->LionFlags & SkaldLion::Used) && PendingAttackDiceResult.TotalDamage>0) {
    OfferClash(SkaldClash::Choice::Ward,Victim,FString::Printf(
        TEXT("Arcane Ward   /   Reduce %d damage by 1?"),PendingAttackDiceResult.TotalDamage));
    return;
  }
  StartDamagePlayback();
}

void AFighterPawn::PrepareKitDamage() {
  auto* Victim = PendingAttackTarget.Get();
  if (bKitDamageReady || !HasAuthority() || !Victim || (Victim->bIsAttacker==bIsAttacker && !(SkaldWar::Enabled() && bKitFullAttack)) ||
      (!SkaldChampions::Enabled() && !(EffectiveKit() | Victim->EffectiveKit()) && !bValiantHit && !(bKitFullAttack && LionId()==14))) return;
  if (!bGlovesChecked) ApplyClashGloves();
  auto& Result = PendingAttackDiceResult;
  const bool Melee = bDeclaredMelee;
  SkaldOrders::EnhanceHits(Result.DiceOutcomes,bValiantHit,bRhythmAttack);
  if (bKitFullAttack) SkaldRune::Improve(Result.DiceOutcomes,LionId(),Victim->bIsAttacker!=bIsAttacker,RuneDamage);
  const int32 OffenceUsed=SkaldKit::ApplyHitBonuses(Result.DiceOutcomes,ReadyKit(),bKitFullAttack);
  if ((Victim->LionFlags&SkaldRune::Stone) && SkaldRune::Wardstone(Result.DiceOutcomes)) {
    Victim->LionFlags&=~SkaldRune::Stone;
    Victim->ForceNetUpdate();
  }
  const int32 Used = OffenceUsed | SkaldKit::ResolveWounds(Result.DiceOutcomes,0,Victim->ReadyKit(),Melee,bKitFullAttack);
  if (Used & SkaldKit::Ring) SpendKit(SkaldKit::Ring,TEXT("+2 damage"));
  if (Used & SkaldKit::Heart) Victim->SpendKit(SkaldKit::Heart,TEXT("Unbreakable Heart"));
  if (Used & SkaldKit::Plate) Victim->SpendKit(SkaldKit::Plate,TEXT("Blocked 1 damage"));
  Result.TotalDamage = 0;
  for (const auto& Face : Result.DiceOutcomes) Result.TotalDamage += Face.Damage;
  Result.EndingHealth = FMath::Max(0,Result.StartingHealth-Result.TotalDamage);
  bKitDamageReady = true;
}

void AFighterPawn::ApplyClashGloves() {
  bGlovesChecked=true;
  auto& Result=PendingAttackDiceResult;
  const bool Melee=bDeclaredMelee;

  const bool Savage=Melee && bKitFullAttack && LionId()==14;
  if (Savage)
    SkaldLion::FinalFaces(Result.DiceOutcomes,true,false,
        PendingAttackAttackerSnapshot.AttackDamage+PendingAttackAttackerSnapshot.CriticalBonusDamage);
  if (Melee && (ReadyKit() & SkaldKit::Gloves)) {
    for (auto& Face : Result.DiceOutcomes) {
      if (Face.bHit) continue;
      ClashPool.Rerolled=int32(&Face-Result.DiceOutcomes.GetData());
      const int32 Roll = GetGameInstance<USkaldGameInstance>()->CombatRandomStream.RandRange(1,6);
      const auto& Snapshot = PendingAttackAttackerSnapshot;
      Face = InterpretAttackFace(Roll,GetBaseHitThreshold(Snapshot,PendingAttackDefenderSnapshot),
          GetCriticalHitThreshold(),Snapshot.AttackDamage,Snapshot.CriticalBonusDamage);
      SpendKit(SkaldKit::Gloves,FString::Printf(TEXT("Reroll   %d"),Roll));
      break;
    }
  }
 }

SkaldOrders::Kind AFighterPawn::SupportOrder() const {
  using namespace SkaldOrders;
  if (!SkaldChampions::Enabled() || !IsCurrentlyActive() || !IsAlive() || IsMoving() ||
      IsResolvingQueuedAttack() || !OrderStamp.IsValid() || ActorHasTag(TEXT("KnockedDown")) ||
      ActorHasTag(TEXT("CarryingLadder")) || ActorHasTag(TEXT("ClimbingLadder")) ||
      ActorHasTag(TEXT("OperatingSiegeMachine"))) return Kind::None;
  if (ActionsRemaining<=0 || IsEngaged() || (LionFlags & SupportSpent)) return Kind::None;
  return SkaldOrders::Role(TCHAR_TO_UTF8(*FighterId.ToString()));
}

bool AFighterPawn::CanOrder(AFighterPawn* Recipient,bool Fury) const {
  if (!SkaldChampions::Enabled() || !IsValid(Recipient) || Recipient==this || !Recipient->IsAlive() ||
      !IsAlive() || !IsCurrentlyActive() || !OrderStamp.IsValid() || IsResolvingQueuedAttack() || IsMoving() ||
      !GetGrid() || Recipient->GetGrid()!=GetGrid() || Recipient->GetWorld()!=GetWorld() ||
      Recipient->IsActorBeingDestroyed() || ActorHasTag(TEXT("KnockedDown"))) return false;
  if (Fury) return (LionFlags & SkaldOrders::FuryReady) && Recipient->bIsAttacker!=bIsAttacker &&
      SkaldWar::Resolve(this,Recipient).Legal();
  const auto OrderKind=SupportOrder();
  return OrderKind!=SkaldOrders::Kind::None && Recipient->bIsAttacker==bIsAttacker &&
         SkaldWar::SupportReach(this,Recipient,OrderKind);
}

bool AFighterPawn::IssueOrder(FGuid Stamp, AFighterPawn* First, AFighterPawn* Second, bool Enhance, bool Fury) {
  using namespace SkaldOrders;
  if (!HasAuthority() || Stamp!=OrderStamp || !CanOrder(First,Fury)) return false;
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!Game || !Game->GridBattleManager) return false;
  auto* Manager=Game->GridBattleManager;
  if (Manager->GetActiveFighter()!=this || Manager->IsAwaitingAttackPresentation() || Manager->HasBroadcastBattleConclusion()) return false;
  const auto Participants=Manager->GetInitiativeOrderSnapshot();
  if (!Participants.Contains(this) || !Participants.Contains(First) ||
      (Second && (!Participants.Contains(Second) || First==Second || !CanOrder(Second,false)))) return false;
  if (Fury) {
    if (Second || Enhance) return false;
    TGuardValue<bool> Bonus(bOrderingFury,true);
    PerformAttack(First);
    return !!(LionFlags & FurySpent);
  }
  const auto RoleNow=SupportOrder();
  const int32 Id=LionId();
  const int32 Modifier=Enhance ? Enhancement(Id,Stats.Health) : 0;
  if ((Enhance && !Modifier) || (Second && RoleNow!=Kind::Inspire)) return false;
  if (!ConsumeAction()) return false;
  LionFlags|=SupportSpent;
  FString Note;
  if (RoleNow==Kind::Mend) {
    const auto Previous=First->Stats;
    if (Id==10 && Previous.Health<=First->GetMaxHealth()/2) LionFlags|=SkaldLion::Used;
    if (Enhance) {
      const auto Before=Stats;
      Stats.Health-=2;
      OnRep_Stats(Before);
    }
    const int32 Die=Game->CombatRandomStream.RandRange(1,6);
    const int32 Restored=Heal(Id,Enhance,Die,First->Stats.Health,First->GetMaxHealth());
    First->LionFlags|=Mended;
    First->Stats.Health+=Restored;
    First->OnRep_Stats(Previous);
    Note=FString::Printf(TEXT("Mend   /   D6 rolled %d   /   %s   +%d HP"), Die,
        *SkaldArmies::Name(First->FighterId).ToString(),Restored);
    SendBattlePulse(FString::Printf(TEXT("Mend   /   %s   +%d HP"),*SkaldArmies::Name(First->FighterId).ToString(),Restored),Die);
  } else {
    First->LionFlags|=Inspired|ExtraDie|Modifier;
    if (Second) {
      Second->LionFlags|=Inspired|ExtraDie;
      Second->ForceNetUpdate();
    }
    Note=FString::Printf(TEXT("Inspire   /   %d recipient%s   /   +1 attack die"),Second?2:1,Second?TEXT("s"):TEXT(""));
  }
  if (Id==46 && !(LionFlags&SkaldLion::Used)) {
    First->LionFlags=(First->LionFlags&~SkaldWood::ExpireWind)|SkaldWood::Wind;
    LionFlags|=SkaldLion::Used;
    SendBattlePulse(TEXT("Lifewind   /   +2 MOV on next normal Move"),0);
  }
  if (Id==34 && !(LionFlags&SkaldLion::Used))
    OfferClash(SkaldClash::Choice::Stone,First,TEXT("Wardstone   /   Protect this ally's next weapon hit?"));
  if (Enhance) LionFlags|=SkaldLion::Used;
  First->ForceNetUpdate();
  ForceNetUpdate();
  UE_LOG(LogTemp,Display,TEXT("[BattleOrders] %s Source=%s First=%s Second=%s Enhanced=%d"),
      *Note,*GetName(),*First->GetName(),*GetNameSafe(Second),int32(Enhance));
  if (auto* State=GetWorld()->GetGameState<ASkaldGameState>()) {
    State->ArtifactNotice=Note;
    State->ForceNetUpdate();
  }
  return true;
}

bool AFighterPawn::TryPursuit(FIntPoint Cell,bool Execute) {
  if (!(LionFlags & SkaldOrders::Pursuit) || LionId()!=20 || !IsCurrentlyActive() || !IsAlive() ||
      IsMoving() || IsResolvingQueuedAttack() || IsEngaged() || Cell==CurrentCell ||
      ActorHasTag(TEXT("KnockedDown")) || !GetGrid() || !GetGrid()->IsCellInBounds(Cell)) return false;
  UGridOverlayComponent* Board=nullptr;
  TArray<FIntPoint> From,To;
  bool Pendant=false;
  FSkaldMovePreview Route;
  if (!ValidateMovementDestination(Cell,SkaldWood::Allowance(3,LionFlags,false),From,To,Board,&Route)) {
    if (!(ReadyKit() & SkaldKit::Pendant)) return false;
    From.Reset();
    To.Reset();
    if (!ValidateMovementDestination(Cell,SkaldWood::Allowance(3,LionFlags,false),From,To,Board,&Route,true)) return false;
    Pendant=true;
  }
  if (!Execute) return true;
  if (!HasAuthority()) return false;
  LionFlags=(LionFlags & ~SkaldOrders::Pursuit)|SkaldClash::Moved;
  if (Pendant) SpendKit(SkaldKit::Pendant,TEXT("Difficult terrain ignored"));
  const FIntPoint Start=CurrentCell;
  bHedgeNormal=false;
  if (TryHedge(Route,true)) return true;
  RecordLionPath(Route);
  CommitMovementToCell(Start,Cell,Board,From,To,FMath::Max(FMath::Abs(Start.X-Cell.X),FMath::Abs(Start.Y-Cell.Y)),false,true,true,nullptr,&Route);
  RecalculateBattleEngagement();
  ForceNetUpdate();
  return true;
}

// The active fighter owns the continuation even when the other side makes the choice.
void AFighterPawn::ResetFollow() {
  FollowKind=SkaldReact::Kind::Idle;
  FollowCandidates.Reset();
  FollowCasualties.Reset();
  FollowFeatRecipients.Reset();
  FollowOther.Reset();
  FollowSkips=FollowDamage=FollowFace=0;
}

void AFighterPawn::CheckSpearEntry(FIntPoint From,FIntPoint To) {
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!Game || !Game->GridBattleManager || From==To) return;
  // Snapshot before occupancy and engagement are changed.
  for (auto* Other:Game->GridBattleManager->GetInitiativeOrderSnapshot()) {
    if (!IsValid(Other) || !Other->IsAlive() || Other->bIsAttacker==bIsAttacker ||
        !SkaldWar::InContact(this,Other,To)) continue;
    if (SkaldReact::Entry(Other->LionId(),Other->LionFlags,!Other->ActorHasTag(TEXT("KnockedDown")),
        Other->CanBreakAway(),SkaldWar::InContact(this,Other,From),true))
      FollowCandidates.Add(Other);
  }
  if (FollowCandidates.Num()) FollowKind=SkaldReact::Kind::Entry;
}

bool AFighterPawn::TryCounter(AFighterPawn* Defender) {
  if (!bKitFullAttack || !IsAlive() || !IsValid(Defender) || !Defender->IsAlive() ||
      Defender->bIsAttacker==bIsAttacker || !SkaldWood::Counter(Defender->LionId(),Defender->LionFlags,
      bDeclaredMelee,PendingAttackDiceResult.DiceOutcomes.Num(),PendingAttackDiceResult.HitCount,
      !Defender->ActorHasTag(TEXT("KnockedDown")))) return false;
  const auto Order=SkaldWar::Resolve(Defender,this);
  if (!Order.Legal() || !Order.Melee()) return false;
  FollowKind=SkaldReact::Kind::Counter;
  FollowOther=Defender;
  FollowCandidates.Reset();
  OfferClash(SkaldClash::Choice::Trigger,Defender,FString::Printf(
      TEXT("Counterthrust   /   Strike %s?"),*SkaldArmies::Name(FighterId).ToString()));
  return true;
}

bool AFighterPawn::BeginFollow(AFighterPawn* Primary) {
  using SkaldReact::Kind;
  auto Effect=SkaldReact::Follow(LionId(),bDeclaredMelee,Primary->bIsAttacker!=bIsAttacker,
      bChampionSpell,PendingAttackDiceResult.CriticalHitCount);
  if (LionId()==29 && bDeclaredMelee && bIsAttacker!=Primary->bIsAttacker && PendingAttackDiceResult.HitCount>=2)
    Effect=Kind::Sweep;
  if (LionId()==31 && bChampionSpell && PendingAttackDiceResult.HitCount>0 && !(LionFlags&SkaldLion::Used))
    Effect=Kind::Aegis;
  if (!(LionFlags&SkaldLion::Used)) {
    if (LionId()==42 && bDeclaredMelee && bIsAttacker!=Primary->bIsAttacker) Effect=Kind::Sweep;
    if (LionId()==43 && bChampionSpell && PendingAttackDiceResult.HitCount>0) Effect=Kind::Aegis;
    if (LionId()==45 && bDeclaredMelee && bIsAttacker!=Primary->bIsAttacker &&
        PendingAttackDiceResult.HitCount>0 && Primary->IsAlive()) {
      OfferClash(SkaldClash::Choice::Roots,Primary,TEXT("Grasping Roots   /   Slow this enemy's next move?"));
      return true;
    }
  }
  if (Effect==Kind::Idle) return false;
  auto* Center=(Effect==Kind::Splash || LionId()==29 || LionId()==42) ? Primary : this;
  const int32 WardFlag=LionId()==43 ? int(SkaldWood::Veil) : int(SkaldRune::Aegis);
  for (auto* Other:GetGameInstance<USkaldGameInstance>()->GridBattleManager->GetInitiativeOrderSnapshot()) {
    if (Effect==Kind::Aegis) {
      if (IsValid(Other) && Other!=this && Other->IsAlive() && Other->bIsAttacker==bIsAttacker) {
        const double Gap=SkaldWar::RuneGap(this,Other,CurrentCell);
        if (Gap>=0 && Gap<=3.000001) FollowCandidates.Add(Other);
      }
      continue;
    }
    if (!IsValid(Other) || Other==Primary || !Other->IsAlive() || Other->bIsAttacker==bIsAttacker) continue;
    if (LionId()==42) {
      const double Gap=SkaldWar::RuneGap(Primary,Other,Primary->CurrentCell);
      if (Gap<0 || Gap>2.000001) continue;
    } else if (!SkaldWar::InContact(Center,Other,Center->CurrentCell)) continue;
    if (Effect==Kind::Sweep) {
      const auto Order=SkaldWar::Resolve(this,Other);
      if (!Order.Legal() || !Order.Melee()) continue;
    }
    FollowCandidates.Add(Other);
  }
  if (!FollowCandidates.Num()) return false;
  if (Effect==Kind::Aegis && GetGameInstance<USkaldGameInstance>()->GridBattleManager->IsSideControlledByAI(bIsAttacker)) {
    FollowCandidates.StableSort([WardFlag](const TWeakObjectPtr<AFighterPawn>& Left,const TWeakObjectPtr<AFighterPawn>& Right) {
      if (bool(Left->LionFlags&WardFlag)!=bool(Right->LionFlags&WardFlag))
        return !(Left->LionFlags&WardFlag);
      if (Left->IsEngaged()!=Right->IsEngaged()) return Left->IsEngaged();
      return Left->Stats.Health<Right->Stats.Health;
    });
  }
  FollowKind=Effect;
  NextFollow();
  return true;
}

void AFighterPawn::NextFollow() {
  using SkaldReact::Kind;
  using SkaldClash::Choice;
  const bool Entry=FollowKind==Kind::Entry;
  while (IsAlive() && FollowCandidates.Num()) {
    FollowOther=FollowCandidates[0];
    FollowCandidates.RemoveAt(0);
    auto* Other=FollowOther.Get();
    if (!Other || !Other->IsAlive() || (Other->bIsAttacker==bIsAttacker)!=(FollowKind==Kind::Aegis)) continue;
    FollowFace=FollowDamage=0;
    if (FollowKind==Kind::Splash) {
      FollowDamage=PendingAttackDiceResult.CriticalHitCount;
      GuardFollow();
      return;
    }
    if (Entry && ((Other->LionFlags&SkaldLion::Used) || Other->ActorHasTag(TEXT("KnockedDown")) ||
        !SkaldWar::InContact(this,Other,CurrentCell))) continue;
    const FString Who=FString::Printf(TEXT("%s [%d,%d]"),*SkaldArmies::Name(Other->FighterId).ToString(),
        Other->CurrentCell.X,Other->CurrentCell.Y);
    if (Entry && FollowCandidates.Num()>FollowSkips) {
      OfferClash(Choice::OrderFirst,Other,TEXT("Resolve first?   ")+Who+TEXT("   /   Pass to cycle"));
      return;
    }
    FollowSkips=0;
    const FString Title=Entry ? (Other->LionId()==6 ? TEXT("Brace") : TEXT("Skwer")) : FollowKind==Kind::Aegis ?
        (LionId()==43 ? TEXT("Veil of Stars") : TEXT("Rune of Aegis")) :
        LionId()==42 ? TEXT("Reaping Arc") : LionId()==29 ? TEXT("Cleave the Line") : TEXT("Sweeping Cut");
    OfferClash(Choice::Trigger,Entry ? Other : this,Title+TEXT("   /   ")+Who);
    return;
  }
  if (!Entry) {
    if (FollowKind!=Kind::Counter && TryCounter(PendingAttackTarget.Get())) return;
    CompletePrimary();
    return;
  }
  ResetFollow();
  if (!IsAlive()) {
    SetIsMoving(false);
    if (UGridBattleManager* Manager=GetGameInstance<USkaldGameInstance>()->GridBattleManager)
      Manager->RegisterPendingFighterDeath(this);
  }
  OnQueuedAttackFinalized.Broadcast();
}

void AFighterPawn::AnswerFollow(SkaldClash::Choice Step,bool Accept) {
  using SkaldClash::Choice;
  const bool Entry=FollowKind==SkaldReact::Kind::Entry || FollowKind==SkaldReact::Kind::Counter;
  auto* Other=FollowOther.Get();
  if (!Other || !Other->IsAlive()) { NextFollow(); return; }
  auto* Source=Entry ? Other : this;
  auto* Victim=Entry ? this : Other;
  if (Step==Choice::OrderFirst) {
    if (!Accept) { ++FollowSkips; FollowCandidates.Add(Other); NextFollow(); return; }
    FollowSkips=0;
    OfferClash(Choice::Trigger,Other,FString::Printf(TEXT("%s   /   [%d,%d]"),
        Other->LionId()==6 ? TEXT("Brace") : TEXT("Skwer"),Other->CurrentCell.X,Other->CurrentCell.Y));
    return;
  }
  if (FollowKind==SkaldReact::Kind::Aegis) {
    if (Accept && Other!=this && Other->bIsAttacker==bIsAttacker && !(LionFlags&SkaldLion::Used)) {
      Other->GrantRune(this,LionId()==43 ? int(SkaldWood::Veil) : int(SkaldRune::Aegis));
      LionFlags|=SkaldLion::Used;
      ForceNetUpdate();
      FollowCandidates.Reset();
      SendBattlePulse(FString::Printf(TEXT("%s   /   %s"),LionId()==43 ? TEXT("Veil of Stars") : TEXT("Rune of Aegis   +1 ARM"),*SkaldArmies::Name(Other->FighterId).ToString()),0);
    }
    NextFollow();
    return;
  }
  if (Step==Choice::Reduce) {
    if (Accept && SkaldRune::CanReduce(Victim->RuneProfile(),Victim->LionFlags,true,FollowDamage)) {
      Victim->LionFlags|=SkaldRune::Fortitude;
      --FollowDamage;
    }
    ApplyFollow();
    return;
  }
  if (Step==Choice::Protect) {
    if (Accept && Victim->LionId()==7 && !(Victim->LionFlags&SkaldLion::Used)) {
      Victim->LionFlags|=SkaldLion::Used;
      FollowDamage=SkaldReact::Mitigate(FollowDamage,true);
    }
    ApplyFollow();
    return;
  }
  if (Step==Choice::Retry) {
    if (!Accept) { ApplyFollow(); return; }
    Source->LionFlags|=SkaldClash::DisciplineSpent;
    Source->ForceNetUpdate();
    RollFollow(true);
    return;
  }
  if (FollowKind==SkaldReact::Kind::Counter) {
    const auto Order=SkaldWar::Resolve(Source,this);
    if (!Accept || !Order.Legal() || !Order.Melee() || Source->ActorHasTag(TEXT("KnockedDown")) ||
        (Source->LionFlags&SkaldLion::Used)) { NextFollow(); return; }
    Source->LionFlags|=SkaldLion::Used;
    Source->ForceNetUpdate();
    if (Order.Cover) {
      const int32 Check=GetGameInstance<USkaldGameInstance>()->CombatRandomStream.RandRange(1,6);
      SendBattlePulse(Check<4 ? TEXT("Counterthrust blocked") : TEXT("Counterthrust passed cover"),Check);
      if (Check<4) { NextFollow(); return; }
    }
    RollFollow(false);
    return;
  }
  if (!Accept || (LionId()!=29 && LionId()!=42 && !SkaldWar::InContact(this,Other,CurrentCell))) { NextFollow(); return; }
  if (Entry) {
    if ((Source->LionFlags&SkaldLion::Used) || Source->ActorHasTag(TEXT("KnockedDown"))) { NextFollow(); return; }
    Source->LionFlags|=SkaldLion::Used;
    Source->ForceNetUpdate();
  } else {
    const auto Order=SkaldWar::Resolve(this,Other);
    if (!Order.Legal() || !Order.Melee()) { NextFollow(); return; }
    FollowCandidates.Reset();
    if (LionId()==42) { LionFlags|=SkaldLion::Used; ForceNetUpdate(); }
    if (Order.Cover) {
      const int32 CoverFace=GetGameInstance<USkaldGameInstance>()->CombatRandomStream.RandRange(1,6);
      SendBattlePulse(CoverFace<4 ? TEXT("Secondary attack   /   Blocked by cover") : TEXT("Secondary attack   /   Cover passed"),CoverFace);
      if (CoverFace<4) { NextFollow(); return; }
    }
  }
  RollFollow(false);
}

void AFighterPawn::RollFollow(bool Retry) {
  const bool Entry=FollowKind==SkaldReact::Kind::Entry || FollowKind==SkaldReact::Kind::Counter;
  auto* Source=Entry ? FollowOther.Get() : this;
  auto* Victim=Entry ? this : FollowOther.Get();
  const auto Weapon=SkaldReact::Weapon(Source->LionId(),FMath::Max(1,Source->Stats.Strength+SkaldKit::Strength(Source->EffectiveKit())-int32(bool(Source->LionFlags&SkaldRune::Hammer))));
  const int32 Bonus=SkaldWar::Modifiers(Source,Victim,true,Source->CurrentCell).Armour-SkaldRune::Defence(Victim->LionFlags,true)-int32(bool(Victim->LionFlags&SkaldWood::Guard));
  const int32 Armour=FMath::Max(Bonus<0 ? 1 : 0,Victim->Stats.Defence+SkaldKit::Defence(Victim->EffectiveKit(),true)+Bonus);
  FollowFace=GetGameInstance<USkaldGameInstance>()->CombatRandomStream.RandRange(1,6);
  FollowDamage=Weapon.Wounds(FollowFace,Armour);
  if (!Retry && !FollowDamage) {
    if (Source->ReadyKit()&SkaldKit::Gloves) {
      Source->SpendKit(SkaldKit::Gloves,TEXT("Gauntlets   /   Reroll"));
      RollFollow(true);
      return;
    }
    if ((Source->LionId()==5 || Source->LionId()==6 || Source->WoodProfile()>0) && !(Source->LionFlags&SkaldClash::DisciplineSpent)) {
      OfferClash(SkaldClash::Choice::Retry,Source,FString::Printf(
          TEXT("%s   /   Reroll %d?   Need %d+"),Source->WoodProfile()>0 ? TEXT("Elven Precision") : TEXT("Steadfast Discipline"),FollowFace,Weapon.Required(Armour)));
      return;
    }
  }
  GuardFollow();
}

void AFighterPawn::GuardFollow() {
  auto* Victim=(FollowKind==SkaldReact::Kind::Entry || FollowKind==SkaldReact::Kind::Counter) ? this : FollowOther.Get();
  if (FollowKind!=SkaldReact::Kind::Splash && FollowDamage && (Victim->LionFlags&SkaldRune::Stone)) {
    Victim->LionFlags&=~SkaldRune::Stone;
    FollowDamage=FMath::Max(1,FollowDamage-1);
  }
  if (FollowKind!=SkaldReact::Kind::Splash && SkaldKit::Guard(Victim->ReadyKit()&SkaldKit::Plate,true,FollowDamage)) {
    --FollowDamage;
    Victim->SpendKit(SkaldKit::Plate,TEXT("Plate   /   Prevented 1 damage"));
  }
  if (FollowKind!=SkaldReact::Kind::Splash && SkaldRune::CanReduce(Victim->RuneProfile(),Victim->LionFlags,true,FollowDamage)) {
    OfferClash(SkaldClash::Choice::Reduce,Victim,FString::Printf(TEXT("Ancestral Fortitude   /   Reduce %d damage by 1?"),FollowDamage));
    return;
  }
  if (FollowDamage>0 && Victim->LionId()==7 && !(Victim->LionFlags&SkaldLion::Used)) {
    OfferClash(SkaldClash::Choice::Protect,Victim,FString::Printf(TEXT("Arcane Ward   /   Reduce %d damage to %d?"),
        FollowDamage,FollowDamage-1));
    return;
  }
  ApplyFollow();
}

void AFighterPawn::ApplyFollow() {
  using SkaldReact::Kind;
  const bool Counter=FollowKind==Kind::Counter;
  const bool Entry=FollowKind==Kind::Entry || Counter, Splash=FollowKind==Kind::Splash;
  auto* Source=Entry ? FollowOther.Get() : this;
  auto* Victim=Entry ? this : FollowOther.Get();
  UGridBattleManager* Manager=GetGameInstance<USkaldGameInstance>()->GridBattleManager;
  const auto Previous=Victim->Stats;
  Victim->Stats.Health=FMath::Max(0,Previous.Health-FollowDamage);
  SkaldChampions::Allocation Hit;
  Hit.Kind=Entry ? SkaldChampions::Origin::Reaction : Splash ? SkaldChampions::Origin::AbilityDamage : SkaldChampions::Origin::Secondary;
  Hit.Before=Previous.Health;
  Hit.After=Victim->Stats.Health;
  Hit.Dice=Splash ? 0 : 1;
  Hit.Hits=int32(!Splash && FollowDamage>0);
  Hit.NaturalSix=FollowFace==6;
  SkaldChampions::Action Event;
  Event.Record(Manager->ChampionBattle,Source->ChampionState,Victim->ChampionState,TCHAR_TO_UTF8(*Source->FighterId.ToString()),Hit);
  if (!Hit.After) {
    Manager->RecordPersonalKill(Source,Victim,Entry ? SkaldLegend::Cause::Reaction :
        Splash ? SkaldLegend::Cause::Ability : SkaldLegend::Cause::Secondary);
    if (Splash) {
      LionFlags=SkaldOrders::EarnFury(LionFlags,true,true,IsCurrentlyActive() && IsAlive());
      ForceNetUpdate();
    }
    if (!Entry || Counter) FollowCasualties.Add(Victim);
  }
  const TCHAR* Title=Counter ? TEXT("Counterthrust") : (!Entry && LionId()==42) ? TEXT("Reaping Arc") : Splash ? TEXT("Wild Magic") : !Entry ? (LionId()==29 ? TEXT("Cleave the Line") : TEXT("Sweeping Cut")) :
      Source->LionId()==6 ? TEXT("Brace") : TEXT("Skwer");
  SendBattlePulse(FString::Printf(TEXT("%s   /   %s   /   %s%d HP"),Title,
      *SkaldArmies::Name(Victim->FighterId).ToString(),FollowFace==6 ? TEXT("Critical  -") :
      FollowDamage ? TEXT("-") : TEXT("No damage  "),Hit.Before-Hit.After),FollowFace);
  Victim->OnRep_Stats(Previous);
  Victim->ForceNetUpdate();
  if (Entry && !Counter) {
    Source->FinishChampionInteraction();
    Victim->FinishChampionInteraction();
  } else {
    FollowFeatRecipients.AddUnique(Victim);
  }
  NextFollow();
}

void AFighterPawn::SendBattlePulse(const FString& Label,int32 Face) {
  const auto Token=GetGameInstance<USkaldGameInstance>()->GetTravelSessionToken();
  for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
    if (auto* PC=Cast<ASkaldPlayerController>(It->Get())) PC->ClientBattlePulse(Token,Label,Face);
}

int32 AFighterPawn::RuneProfile() const {
  return SkaldChampions::Enabled() ? SkaldRune::Id(TCHAR_TO_UTF8(*FighterId.ToString())) : -1;
}

void AFighterPawn::GrantRune(AFighterPawn* Source,int32 Bit) {
  const int32 Index=Bit==SkaldWood::Veil ? 2 : Bit==SkaldRune::Aegis ? 0 : 1;
  RuneSources[Index]=Source;
  RuneOrphan[Index]=false;
  LionFlags|=Bit;
  ForceNetUpdate();
}

void AFighterPawn::RefreshRuneRound(bool Fresh) {
  LionFlags=Fresh ? 0 : LionFlags&(SkaldRune::Persistent|SkaldWood::Persistent);
  for (int32 I=0;I<3;++I) {
    const int32 Bit=I==2 ? int(SkaldWood::Veil) : int(I ? SkaldRune::Stone : SkaldRune::Aegis);
    if (RuneOrphan[I]) LionFlags&=~Bit;
    if (!(LionFlags&Bit)) RuneSources[I].Reset();
    RuneOrphan[I]=(LionFlags&Bit) && (!RuneSources[I].IsValid() || !RuneSources[I]->IsAlive());
  }
  ForceNetUpdate();
}

void AFighterPawn::ExpireRunes() {
  LionFlags&=~(SkaldRune::Stance|SkaldRune::Stationary);
  if (LionId()==25) LionFlags|=SkaldRune::Stationary;
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!Game || !Game->GridBattleManager) return;
  for (auto* Ally:Game->GridBattleManager->GetInitiativeOrderSnapshot()) {
    if (!IsValid(Ally)) continue;
    for (int32 I=0;I<3;++I) if (Ally->RuneSources[I].Get()==this) {
      Ally->LionFlags&=~(I==2 ? int(SkaldWood::Veil) : int(I ? SkaldRune::Stone : SkaldRune::Aegis));
      Ally->RuneSources[I].Reset();
      Ally->ForceNetUpdate();
    }
  }
}

// Hold the validated path before committing occupancy or spending the action.
// A declined offer resumes scanning without rolling Disengage a second time.
bool AFighterPawn::TryHedge(const FSkaldMovePreview& Route,bool FreeMove) {
  if (!HasAuthority() || !SkaldChampions::Enabled() || Route.Path.Num()<2 || !IsCurrentlyActive()) return false;
  HedgeRoute=Route.Path;
  HedgeFree=FreeMove;
  HedgePassed.Reset();
  HedgeIndex=1;
  if (OfferHedge()) return true;
  HedgeRoute.Reset();
  return false;
}

bool AFighterPawn::OfferHedge() {
  auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!Game || !Game->GridBattleManager || !GetGrid()) return false;
  const auto Fighters=Game->GridBattleManager->GetInitiativeOrderSnapshot();
  for (;HedgeIndex<HedgeRoute.Num();++HedgeIndex) {
    const auto Cell=HedgeRoute[HedgeIndex];
    for (auto* Spear:Fighters) {
      if (!IsValid(Spear) || Spear->LionId()!=28 || !Spear->IsAlive() || Spear->bIsAttacker==bIsAttacker ||
          (Spear->LionFlags&SkaldLion::Used) || HedgePassed.Contains(Spear) ||
          Spear->ActorHasTag(TEXT("KnockedDown")) || !Spear->CanBreakAway()) continue;
      if (!SkaldRune::Enter(SkaldWar::RuneGap(this,Spear,HedgeRoute[HedgeIndex-1]),SkaldWar::RuneGap(this,Spear,Cell)) ||
          !GetGrid()->HasLineOfSight(Cell,Spear->CurrentCell) ||
          !SkaldWar::FPlacement(GetGrid(),FighterId,this).Clear(Cell,Cell)) continue;
      HedgePassed.Add(Spear);
      OfferClash(SkaldClash::Choice::Hedge,Spear,FString::Printf(TEXT("Iron Hedge [%d,%d]   /   Stop %s at [%d,%d]?"),
          Spear->CurrentCell.X,Spear->CurrentCell.Y,*SkaldArmies::Name(FighterId).ToString(),Cell.X,Cell.Y));
      return true;
    }
  }
  return false;
}

void AFighterPawn::ResumeHedge(bool Accept,AFighterPawn* Spear) {
  if (HedgeRoute.Num()<2 || !GetGrid() || CurrentCell!=HedgeRoute[0]) { ClearQueuedAttackState(true); return; }
  if (Accept && Spear->CanBreakAway() && !(Spear->LionFlags&SkaldLion::Used) &&
      !Spear->ActorHasTag(TEXT("KnockedDown"))) {
    Spear->LionFlags|=SkaldLion::Used;
    Spear->ForceNetUpdate();
    HedgeRoute.SetNum(HedgeIndex+1);
    SendBattlePulse(TEXT("Iron Hedge   /   Movement stopped"),0);
  } else if (OfferHedge()) return;
  FSkaldMovePreview Route;
  Route.Path=MoveTemp(HedgeRoute);
  HedgePassed.Reset();
  const FIntPoint From=CurrentCell,To=Route.Path.Last();
  RecordLionPath(Route,bHedgeNormal);
  bool bEntryStarted=false;
  {
    CommitMovementToCell(From,To,GetGrid(),GetOccupiedCells(From),GetOccupiedCells(To),
        FMath::Max(FMath::Abs(From.X-To.X),FMath::Abs(From.Y-To.Y)),!HedgeFree,true,HedgeFree,&bEntryStarted,&Route);
    RecalculateBattleEngagement();
  }
  if (!bEntryStarted && !IsResolvingQueuedAttack()) OnQueuedAttackFinalized.Broadcast();
}
