#include "Territory.h"
#include "TotalWarRules.h"
#include "InputCoreTypes.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Skald.h"
#include "SkaldLogging.h"
#include "SkaldTypes.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "UObject/ConstructorHelpers.h"
#include "WorldMap.h"

namespace {
FLinearColor ResolveFactionColor(const UObject *WorldContext,
                                 ESkaldFaction Faction) {
  if (const UWorld *World = WorldContext ? WorldContext->GetWorld() : nullptr) {
    if (const USkaldGameInstance *GI =
            World->GetGameInstance<USkaldGameInstance>()) {
      return GI->GetFactionColor(Faction);
    }
  }

  return USkaldGameInstance::GetDefaultFactionColor(Faction);
}
} // namespace

ATerritory::ATerritory() {
  PrimaryActorTick.bCanEverTick = true;
  PrimaryActorTick.bStartWithTickEnabled = false;
  bReplicates = true;
  MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
  MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  MeshComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
  // If you are using Visibility for clicks:
  MeshComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
  // If you switched to a custom click channel (ECC_GameTraceChannel1), use this
  // instead:
  // MeshComponent->SetCollisionResponseToChannel(ECC_GameTraceChannel1,
  // ECR_Block);
  RootComponent = MeshComponent;

  // Provide basic visuals so the world map can function even if assets
  // are missing in the editor. This avoids runtime errors about missing
  // meshes or materials when spawning territories.
  static UStaticMesh *DefaultMesh = LoadObject<UStaticMesh>(
      nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
  if (DefaultMesh) {
    MeshComponent->SetStaticMesh(DefaultMesh);
  }
  static UMaterialInterface *DefaultMat = LoadObject<UMaterialInterface>(
      nullptr,
      TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
  if (DefaultMat) {
    MeshComponent->SetMaterial(0, DefaultMat);
  }

  LabelComponent = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
  LabelComponent->SetupAttachment(RootComponent);
  LabelComponent->SetHorizontalAlignment(EHTA_Center);
  LabelComponent->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
  LabelComponent->SetText(FText::GetEmpty());

  DeploymentFloatComponent =
      CreateDefaultSubobject<UTextRenderComponent>(TEXT("DeploymentFloat"));
  DeploymentFloatComponent->SetupAttachment(RootComponent);
  DeploymentFloatComponent->SetHorizontalAlignment(EHTA_Center);
  DeploymentFloatComponent->SetVerticalAlignment(EVRTA_TextCenter);
  DeploymentFloatComponent->SetRelativeLocation(DeploymentFloatBaseOffset);
  DeploymentFloatComponent->SetWorldSize(24.f);
  DeploymentFloatComponent->SetText(FText::GetEmpty());
  DeploymentFloatComponent->SetTextRenderColor(FColor::Green);
  DeploymentFloatComponent->SetVisibility(false);
  DeploymentFloatComponent->SetHiddenInGame(true);

  SelectionDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("SelectionDecal"));
  if (SelectionDecal) {
    SelectionDecal->SetupAttachment(RootComponent);
    SelectionDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
    SelectionDecal->DecalSize = SelectionDecalSize;
    SelectionDecal->SetRelativeLocation(
        FVector(0.f, 0.f, SelectionDecalVerticalOffset));
    SelectionDecal->SetVisibility(false);
    SelectionDecal->SetHiddenInGame(true);
    SelectionDecal->SetCanEverAffectNavigation(false);
  }

  OwningPlayer = nullptr;
  Resources = 0;
  TerritoryID = 0;
  TerritoryName = TEXT("");
  bIsCapital = false;
  ContinentID = 0;
  ArmyUnits = 0;
}

void ATerritory::OnConstruction(const FTransform &Transform) {
  Super::OnConstruction(Transform);

  UpdateSelectionDecalTransform();
  ApplySelectionDecalMaterial();
}

void ATerritory::BeginPlay() {
  // Initial replication runs before BeginPlay on remote actors. The territory
  // Blueprint initializes its display fields in BeginPlay, so preserve the
  // server-assigned identity. The server can also re-enter BeginPlay when
  // the streamed strategic level becomes visible again.
  const int32 InitialTerritoryId = TerritoryID;
  const FString InitialTerritoryName = TerritoryName;
  Super::BeginPlay();
  if (InitialTerritoryId > 0) {
    TerritoryID = InitialTerritoryId;
    TerritoryName = InitialTerritoryName;
  }

  ApplySelectionDecalMaterial();
  if (DeploymentFloatComponent) {
    DeploymentFloatComponent->SetRelativeLocation(DeploymentFloatBaseOffset);
    DeploymentFloatComponent->SetVisibility(false);
    DeploymentFloatComponent->SetHiddenInGame(true);
  }

  if (!CapitalMesh) {
    CapitalMesh = NewObject<UStaticMeshComponent>(this, TEXT("CapitalMesh"));
    if (CapitalMesh) {
      CapitalMesh->SetupAttachment(RootComponent);
      if (CapitalMeshAsset) {
        CapitalMesh->SetStaticMesh(CapitalMeshAsset);
      }
      CapitalMesh->SetRelativeScale3D(FVector(2.f));
      CapitalMesh->SetVisibility(false);
      CapitalMesh->SetHiddenInGame(true);
      CapitalMesh->RegisterComponent();
    }
  }

  if (MeshComponent) {
    MeshComponent->OnBeginCursorOver.RemoveDynamic(
        this, &ATerritory::HandleMouseEnter);
    MeshComponent->OnEndCursorOver.RemoveDynamic(
        this, &ATerritory::HandleMouseLeave);
    MeshComponent->OnClicked.RemoveDynamic(this, &ATerritory::HandleClicked);

    MeshComponent->OnBeginCursorOver.AddDynamic(this,
                                                &ATerritory::HandleMouseEnter);
    MeshComponent->OnEndCursorOver.AddDynamic(this,
                                              &ATerritory::HandleMouseLeave);
    MeshComponent->OnClicked.AddDynamic(this, &ATerritory::HandleClicked);

    if (MeshComponent->GetNumMaterials() > 0) {
      DynamicMaterial = MeshComponent->CreateAndSetMaterialInstanceDynamic(0);
      if (DynamicMaterial) {
        DynamicMaterial->GetVectorParameterValue(FName("Color"), DefaultColor);
      }
    } else {
      UE_LOG(LogSkald, Warning, TEXT("Territory %s has no material at index 0"),
             *GetName());
    }

    // Ensure borders are not highlighted by default
    MeshComponent->SetRenderCustomDepth(false);
  }

  UpdateTerritoryColor();
  UpdateLabel();

  if (CapitalMesh) {
    CapitalMesh->SetVisibility(bIsCapital);
    CapitalMesh->SetHiddenInGame(!bIsCapital);
  }

  // Ensure this territory is registered with the world map. When territories
  // are placed manually in a level they may not have been added during map
  // initialization, so register here if needed.
  if (AWorldMap *WorldMap = Cast<AWorldMap>(
          UGameplayStatics::GetActorOfClass(this, AWorldMap::StaticClass()))) {
    if (!WorldMap->Territories.Contains(this)) {
      WorldMap->RegisterTerritory(this);
    }
  }
}

void ATerritory::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);

  if (!bDeploymentFloatActive || !DeploymentFloatComponent) {
    SetActorTickEnabled(false);
    return;
  }

  const float Duration = FMath::Max(DeploymentFloatDuration, KINDA_SMALL_NUMBER);
  DeploymentFloatElapsed += DeltaSeconds;
  const float Alpha = FMath::Clamp(DeploymentFloatElapsed / Duration, 0.f, 1.f);

  FVector FloatOffset = DeploymentFloatBaseOffset;
  FloatOffset.Z += DeploymentFloatRiseDistance * Alpha;
  DeploymentFloatComponent->SetRelativeLocation(FloatOffset);

  const uint8 TextAlpha =
      static_cast<uint8>(FMath::RoundToInt(255.f * (1.f - Alpha)));
  DeploymentFloatComponent->SetTextRenderColor(FColor(80, 255, 80, TextAlpha));

  if (DeploymentFloatElapsed >= Duration) {
    bDeploymentFloatActive = false;
    DeploymentFloatComponent->SetVisibility(false);
    DeploymentFloatComponent->SetHiddenInGame(true);
    SetActorTickEnabled(false);
  }
}

void ATerritory::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty> &OutLifetimeProps) const {
  Super::GetLifetimeReplicatedProps(OutLifetimeProps);

  DOREPLIFETIME(ATerritory, OwningPlayer);
  DOREPLIFETIME(ATerritory, Resources);
  DOREPLIFETIME(ATerritory, TerritoryID);
  DOREPLIFETIME(ATerritory, TerritoryName);
  DOREPLIFETIME(ATerritory, bIsCapital);
  DOREPLIFETIME(ATerritory, ContinentID);
  DOREPLIFETIME(ATerritory, AdjacentTerritories);
  DOREPLIFETIME(ATerritory, ArmyUnits);
  DOREPLIFETIME(ATerritory, bAtlasRules);
  DOREPLIFETIME(ATerritory, bPrintedAnchor);
  DOREPLIFETIME(ATerritory, Unrest);
  DOREPLIFETIME(ATerritory, Equipment);
  DOREPLIFETIME(ATerritory, Relics);
  DOREPLIFETIME(ATerritory, BuiltSiegeID);
  DOREPLIFETIME(ATerritory, bHasTreasure);
}

void ATerritory::Select(int32 SelectingPlayerId) {
  const bool bShouldShow = ShouldShowSelectionVisuals(SelectingPlayerId);
  LastSelectingPlayerId = SelectingPlayerId;

  if (!bIsSelected && bShouldShow && DynamicMaterial) {
    // Remember the existing color so it can be restored on deselect
    DynamicMaterial->GetVectorParameterValue(FName("Color"), DefaultColor);
  }

  bIsSelected = true;
  UpdateSelectionVisuals(bShouldShow || bLocalVisualSelectionActive);
}

void ATerritory::Deselect() {
  bIsSelected = false;
  LastSelectingPlayerId = INDEX_NONE;
  UpdateSelectionVisuals(bLocalVisualSelectionActive);
  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner())) {
    if (Map->SelectedTerritory == this) {
      Map->SelectedTerritory = nullptr;
    }
  }
}

void ATerritory::SetLocalVisualSelection(bool bEnabled) {
  if (bLocalVisualSelectionActive == bEnabled) {
    return;
  }

  bLocalVisualSelectionActive = bEnabled;
  const bool bReplicatedSelectionVisible =
      bIsSelected && ShouldShowSelectionVisuals(LastSelectingPlayerId);
  UpdateSelectionVisuals(bLocalVisualSelectionActive ||
                         bReplicatedSelectionVisible);
}

void ATerritory::EndPlay(const EEndPlayReason::Type Reason) {
  if (MeshComponent) {
    MeshComponent->OnBeginCursorOver.RemoveDynamic(
        this, &ATerritory::HandleMouseEnter);
    MeshComponent->OnEndCursorOver.RemoveDynamic(
        this, &ATerritory::HandleMouseLeave);
    MeshComponent->OnClicked.RemoveDynamic(this, &ATerritory::HandleClicked);
  }

  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner()); IsValid(Map)) {
    Map->UnregisterTerritory(this);
  }
  Super::EndPlay(Reason);
}

bool ATerritory::IsAdjacentTo(const ATerritory *Other) const {
  return AdjacentTerritories.Contains(Other);
}

// OT-3-2 requires immediate refill from regular points. Without named
// warrior reservations the first ten surviving points are always immobile.
int32 ATerritory::GarrisonPoints() const {
  return bAtlasRules && bIsCapital && !Unrest.bNeutral ? FMath::Clamp(ArmyUnits, 0, SkaldTotalWar::Garrison) : 0;
}

int32 ATerritory::MobilePoints() const {
  return Unrest.bNeutral ? 0 : SkaldTotalWar::Mobile(ArmyUnits, bAtlasRules && bIsCapital);
}

bool ATerritory::MoveTo(ATerritory *TargetTerritory, int32 Troops) {
  if (!TargetTerritory || Troops <= 0 || Troops > MobilePoints()) {
    return false;
  }

  if (!IsAdjacentTo(TargetTerritory) ||
      TargetTerritory->OwningPlayer != OwningPlayer) {
    return false;
  }

  ArmyUnits -= Troops;
  TargetTerritory->ArmyUnits += Troops;

  RefreshAppearance();
  TargetTerritory->RefreshAppearance();
  if (HasAuthority() && GetWorld()) {
    if (auto *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
      GS->MulticastOverviewMove(TerritoryName, TargetTerritory->TerritoryName, Troops);
    }
  }

  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner())) {
    Map->SelectTerritory(TargetTerritory);
  } else {
    Deselect();
    TargetTerritory->Select();
  }

  return true;
}

void ATerritory::HandleMouseEnter(UPrimitiveComponent *TouchedComponent) {
  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner())) {
    if (!Map->IsWorldActive()) {
      UE_LOG(LogSkald, VeryVerbose,
             TEXT("Territory %d mouse enter ignored because world map is inactive."),
             TerritoryID);
      return;
    }
  }

  if (!IsSelectionVisibleToLocalPlayer() && MeshComponent) {
    MeshComponent->SetRenderCustomDepth(true);
  }
}

void ATerritory::HandleMouseLeave(UPrimitiveComponent *TouchedComponent) {
  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner())) {
    if (!Map->IsWorldActive()) {
      UE_LOG(LogSkald, VeryVerbose,
             TEXT("Territory %d mouse leave ignored because world map is inactive."),
             TerritoryID);
      return;
    }
  }

  if (!IsSelectionVisibleToLocalPlayer() && MeshComponent) {
    MeshComponent->SetRenderCustomDepth(false);
  }
}

void ATerritory::HandleClicked(UPrimitiveComponent *TouchedComponent,
                               FKey ButtonPressed) {
  if (AWorldMap *Map = Cast<AWorldMap>(GetOwner())) {
    if (!Map->IsWorldActive()) {
      UE_LOG(LogSkald, Verbose,
             TEXT("Territory %d click ignored because world map is inactive."),
             TerritoryID);
      return;
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Territory %d clicked; currently %s"), TerritoryID,
         bIsSelected ? TEXT("selected") : TEXT("not selected"));

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  ASkaldPlayerController *LocalController = nullptr;
  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator();
       It; ++It) {
    if (ASkaldPlayerController *Candidate = Cast<ASkaldPlayerController>(*It)) {
      if (Candidate->IsLocalController()) {
        LocalController = Candidate;
        break;
      }
    }
  }

  if (!LocalController) {
    UE_LOG(LogSkald, Warning,
           TEXT("Territory %d clicked but no local SkaldPlayerController was "
                "found"),
           TerritoryID);
    return;
  }

  const int32 LocalPlayerId = LocalController->GetResolvedLocalPlayerId();
  if (LocalPlayerId == INDEX_NONE) {
    UE_LOG(LogSkald, Verbose,
           TEXT("Territory %d click ignored because %s does not have a resolved player id yet."),
           TerritoryID, *LocalController->GetName());
    return;
  }

  UE_LOG(LogSkald, Log,
         TEXT("Territory %d received click from player controller %s (StableId=%d)"),
         TerritoryID, *LocalController->GetName(), LocalPlayerId);

  if (ButtonPressed == EKeys::LeftMouseButton) {
    LocalController->HandleOverviewTerritoryPress(this);
  }
}

void ATerritory::SetSelectionDecalAdditionalHeightOffset(float AdditionalOffset) {
  SelectionDecalAdditionalHeightOffset = AdditionalOffset;
  UpdateSelectionDecalTransform();
}

float ATerritory::GetSelectionDecalEffectiveHeightOffset() const {
  return SelectionDecalVerticalOffset + SelectionDecalAdditionalHeightOffset;
}

void ATerritory::RefreshAppearance() {
  UpdateTerritoryColor();
  UpdateLabel();

  if (CapitalMesh) {
    CapitalMesh->SetVisibility(bIsCapital);
    CapitalMesh->SetHiddenInGame(!bIsCapital);
  }
}

void ATerritory::ShowDeploymentFloat(int32 UnitsAdded) {
  if (bUsingOverviewTag || UnitsAdded <= 0 || !DeploymentFloatComponent ||
      GetNetMode() == NM_DedicatedServer) {
    return;
  }

  DeploymentFloatElapsed = 0.f;
  bDeploymentFloatActive = true;

  DeploymentFloatComponent->SetText(
      FText::FromString(FString::Printf(TEXT("+%d"), UnitsAdded)));
  DeploymentFloatComponent->SetRelativeLocation(DeploymentFloatBaseOffset);
  DeploymentFloatComponent->SetTextRenderColor(FColor(80, 255, 80, 255));
  DeploymentFloatComponent->SetVisibility(true);
  DeploymentFloatComponent->SetHiddenInGame(false);
  SetActorTickEnabled(true);
}

void ATerritory::MulticastShowDeploymentFloat_Implementation(int32 UnitsAdded) {
  ShowDeploymentFloat(UnitsAdded);
}

void ATerritory::OnRep_OwningPlayer() { RefreshAppearance(); }

void ATerritory::OnRep_IsCapital() { RefreshAppearance(); }

void ATerritory::OnRep_ArmyUnits() { UpdateLabel(); }

void ATerritory::UpdateTerritoryColor() {
  if (!DynamicMaterial) {
    return;
  }

  FLinearColor NewColor = DefaultColor;
  if (IsValid(OwningPlayer)) {
    NewColor = ResolveFactionColor(this, OwningPlayer->Faction);
  }

  DefaultColor = NewColor;
  UpdateSelectionVisuals(IsSelectionVisibleToLocalPlayer());
}

void ATerritory::SetOverviewTagActive(bool bActive) {
  if (bUsingOverviewTag == bActive) return;
  bUsingOverviewTag = bActive;
  UpdateLabel();
}

void ATerritory::UpdateLabel() {
  if (!LabelComponent) {
    return;
  }

  const ASkaldPlayerState *OwnerPS = IsValid(OwningPlayer) ? OwningPlayer : nullptr;
  const FString OwnerName = OwnerPS
                                ? OwnerPS->GetResolvedPlayerName(
                                      TEXT("Territory::UpdateLabel"))
                                : TEXT("Neutral");
  const FString Text = FString::Printf(TEXT("%s\nOwner: %s\nUnits: %d"),
                                       *TerritoryName, *OwnerName, ArmyUnits);
  LabelComponent->SetText(bUsingOverviewTag ? FText::GetEmpty() : FText::FromString(Text));
}

void ATerritory::UpdateSelectionDecalTransform() {
  if (!SelectionDecal) {
    return;
  }

  SelectionDecal->DecalSize = SelectionDecalSize;
  SelectionDecal->SetRelativeLocation(
      FVector(0.f, 0.f, GetSelectionDecalEffectiveHeightOffset()));
}

void ATerritory::ApplySelectionDecalMaterial() {
  if (!SelectionDecal) {
    return;
  }

  if (SelectionDecalMaterial) {
    SelectionDecal->SetDecalMaterial(SelectionDecalMaterial);
  }
}

void ATerritory::SetSelectionDecalVisible(bool bVisible) {
  if (!SelectionDecal) {
    return;
  }

  SelectionDecal->SetVisibility(bVisible);
  SelectionDecal->SetHiddenInGame(!bVisible);
}

void ATerritory::UpdateSelectionVisuals(bool bVisible) {
  if (MeshComponent) {
    MeshComponent->SetRenderCustomDepth(bVisible);
  }

  if (DynamicMaterial) {
    if (bVisible) {
      DynamicMaterial->SetVectorParameterValue(FName("Color"),
                                               FLinearColor::White);
    } else {
      DynamicMaterial->SetVectorParameterValue(FName("Color"), DefaultColor);
    }
  }

  if (LabelComponent) {
    LabelComponent->SetTextRenderColor(bVisible ? FColor(255, 211, 112) : FColor::White);
  }
  SetSelectionDecalVisible(bVisible);
}

bool ATerritory::ShouldShowSelectionVisuals(int32 SelectingPlayerId) const {
  if (SelectingPlayerId == INDEX_NONE) {
    return true;
  }

  const UWorld *World = GetWorld();
  if (!World) {
    return false;
  }

  const ASkaldGameState *SkaldGameState = World->GetGameState<ASkaldGameState>();
  const bool bSelectingPlayerHasTurn =
      SkaldGameState && SkaldGameState->ActivePlayerId == SelectingPlayerId;

  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It;
       ++It) {
    const APlayerController *PC = It->Get();
    if (!PC || !PC->IsLocalController()) {
      continue;
    }

    const ASkaldPlayerState *PS = Cast<ASkaldPlayerState>(PC->PlayerState);
    if (!PS) {
      continue;
    }

    const int32 LocalStableId = PS->GetStablePlayerId();
    if (LocalStableId == SelectingPlayerId) {
      return true;
    }

    if (bSelectingPlayerHasTurn && LocalStableId != INDEX_NONE &&
        LocalStableId != SelectingPlayerId) {
      return true;
    }
  }

  return false;
}

bool ATerritory::IsSelectionVisibleToLocalPlayer() const {
  if (bLocalVisualSelectionActive) {
    return true;
  }

  if (!bIsSelected) {
    return false;
  }

  return ShouldShowSelectionVisuals(LastSelectingPlayerId);
}

bool ATerritory::ShouldAffectLocalSelection(int32 SelectingPlayerId) const {
  return ShouldShowSelectionVisuals(SelectingPlayerId);
}

USoundBase *ATerritory::GetSelectionSound() const { return SelectionSound; }

float ATerritory::GetSelectionSoundVolumeMultiplier() const {
  return FMath::Max(0.f, SelectionSoundVolumeMultiplier);
}
