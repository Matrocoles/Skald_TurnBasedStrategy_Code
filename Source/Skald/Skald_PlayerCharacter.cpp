#include "Skald_PlayerCharacter.h"
#include "ArtOfWar.h"
#include "BattlefieldGrade.h"
#include "Skald_BattleLevelManager.h"
#include "Skald_GameUserSettings.h"
#include "UI/BattleHUDWidget.h"
#include "Abilities/SkaldAbilityTypes.h"
#include "Skald.h"
#include "SkaldLogging.h"
#include "WorldMap.h"
#include "FighterPawn.h"
#include "FourArmies.h"
#include "Territory.h"
#include "Skald_PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_GameInstance.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"

// Sets default values
namespace {
float SkaldCameraFactor(float USkaldGameUserSettings::*Property, bool bPitch = false) {
    const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
    if (!Prefs) return 1.f;
    return FMath::Clamp(Prefs->*Property,.25f,2.5f) * (bPitch && Prefs->bInvertPitch ? -1.f : 1.f);
}
}

ASkald_PlayerCharacter::ASkald_PlayerCharacter()
{
        PrimaryActorTick.bCanEverTick = true;

        bReplicates = false;
        SetReplicateMovement(false);

        bUseControllerRotationYaw = true;
        bUseControllerRotationPitch = true;

        WorldMap = nullptr;
        CurrentSelection = nullptr;

        CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
        CameraBoom->SetupAttachment(RootComponent);
        CameraBoom->bUsePawnControlRotation = true;
        CameraBoom->bDoCollisionTest = false;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	CachedDefaultArmLength = CameraBoom->TargetArmLength;
	CachedDefaultBoomRotation = CameraBoom->GetRelativeRotation();
	bCachedUsePawnControlRotation = CameraBoom->bUsePawnControlRotation;
	bCachedInheritPitch = CameraBoom->bInheritPitch;
	bCachedInheritYaw = CameraBoom->bInheritYaw;
	bCachedInheritRoll = CameraBoom->bInheritRoll;
	bCachedCameraLag = CameraBoom->bEnableCameraLag;
	CachedCameraLagSpeed = CameraBoom->CameraLagSpeed;
	bCachedDoCollisionTest = CameraBoom->bDoCollisionTest;
	DesiredOverviewZoom = FMath::Clamp(OverviewSpawnZoom, OverviewMinZoom, GetOverviewZoomLimit());
        OverviewDefaultPitch = OverviewTopDownPitch;
        OverviewFocusLocation = GetActorLocation();
        OverviewWorldPivot = OverviewFocusLocation;
        DesiredOverviewRotation = FRotator(OverviewDefaultPitch, GetActorRotation().Yaw, 0.f);
        CurrentOverviewRotation = DesiredOverviewRotation;

        if (CameraBoom)
        {
                CameraBoom->TargetArmLength = DesiredOverviewZoom;
        }

        DesiredBattleZoom = FMath::Clamp(DefaultBattleZoom, MinBattleZoom, MaxBattleZoom);
        const float InitialYaw = GetActorRotation().Yaw;
        const float InitialPitch = FMath::Clamp(DefaultBattlePitch, MinBattlePitch, MaxBattlePitch);
        DesiredBattleRotation = FRotator(InitialPitch, InitialYaw, 0.f);
        CurrentBattleRotation = DesiredBattleRotation;

        if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
        {
                MovementComponent->SetMovementMode(MOVE_Flying);
                MovementComponent->bOrientRotationToMovement = false;
                MovementComponent->GravityScale = 0.0f;
                MovementComponent->BrakingDecelerationFlying = MovementComponent->BrakingDecelerationWalking;
        }
}

// Called when the game starts or when spawned
void ASkald_PlayerCharacter::BeginPlay()
{
        Super::BeginPlay();

        if (CameraBoom)
        {
                CachedDefaultArmLength = CameraBoom->TargetArmLength;
                CachedDefaultBoomRotation = CameraBoom->GetRelativeRotation();
                bCachedUsePawnControlRotation = CameraBoom->bUsePawnControlRotation;
                bCachedInheritPitch = CameraBoom->bInheritPitch;
                bCachedInheritYaw = CameraBoom->bInheritYaw;
                bCachedInheritRoll = CameraBoom->bInheritRoll;
                bCachedCameraLag = CameraBoom->bEnableCameraLag;
                CachedCameraLagSpeed = CameraBoom->CameraLagSpeed;
                bCachedDoCollisionTest = CameraBoom->bDoCollisionTest;
                DesiredOverviewZoom = FMath::Clamp(OverviewSpawnZoom, OverviewMinZoom, GetOverviewZoomLimit());
                CameraBoom->TargetArmLength = DesiredOverviewZoom;
                OverviewDefaultPitch = OverviewTopDownPitch;
                DesiredOverviewRotation = FRotator(OverviewDefaultPitch, GetActorRotation().Yaw, 0.f);
                DesiredOverviewRotation.Pitch = FMath::Clamp(DesiredOverviewRotation.Pitch, OverviewMinPitch, OverviewMaxPitch);
                DesiredOverviewRotation.Yaw = FRotator::NormalizeAxis(DesiredOverviewRotation.Yaw);
                DesiredOverviewRotation.Roll = 0.f;
                CurrentOverviewRotation = DesiredOverviewRotation;
        }

        RefreshOverviewPivot();
        InitializeOverviewCamera();

        TryCacheWorldMap();

        CachedGameMode = GetWorld()->GetAuthGameMode<ASkaldGameMode>();
        CachedGameState = GetWorld()->GetGameState<ASkaldGameState>();
        CachedGameInstance = GetGameInstance<USkaldGameInstance>();
}

void ASkald_PlayerCharacter::PossessedBy(AController* NewController)
{
        Super::PossessedBy(NewController);

        InitializeOverviewCamera();
}


void ASkald_PlayerCharacter::OnRep_Controller()
{
        Super::OnRep_Controller();

        UE_LOG(LogSkald, Log, TEXT("[Camera] %s received controller %s (role=%s)"),
               *GetName(), *GetNameSafe(Controller),
               *UEnum::GetValueAsString(GetLocalRole()));

        InitializeOverviewCamera();
}


void ASkald_PlayerCharacter::TryCacheWorldMap()
{
        if (!WorldMap)
        {
                if (AWorldMap* Found = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass())))
                {
                        WorldMap = Found;
                        RefreshOverviewPivot();
                        InitializeOverviewCamera();
                        WorldMap->OnTerritorySelected.AddUniqueDynamic(this, &ASkald_PlayerCharacter::HandleTerritorySelected);
                        GetWorldTimerManager().ClearTimer(WorldMapSearchHandle);
                        HandleTerritorySelected(WorldMap->GetLocalSelection());
                }
                else
                {
                        GetWorldTimerManager().SetTimer(WorldMapSearchHandle, this, &ASkald_PlayerCharacter::TryCacheWorldMap, 0.5f, false);
                }
        }
}

FVector ASkald_PlayerCharacter::ComputeOverviewPivotLocation() const
{
        FVector PivotLocation = GetActorLocation();

        if (WorldMap)
        {
                PivotLocation = WorldMap->GetActorLocation() + OverviewPivotOffset;
        }

        return PivotLocation;
}

void ASkald_PlayerCharacter::RefreshOverviewPivot()
{
        OverviewWorldPivot = ComputeOverviewPivotLocation();

        if (!bBattleCameraActive && !bOverviewCameraLocked && !OverviewDiceCameraState.bActive)
        {
                OverviewFocusLocation = OverviewWorldPivot;
        }
}


bool ASkald_PlayerCharacter::ShouldProcessBattleMouseInput() const
{
        if (!bBattleCameraActive)
        {
                return false;
        }

        if (const APlayerController* PlayerController = Cast<APlayerController>(Controller))
        {
                return PlayerController->IsInputKeyDown(EKeys::RightMouseButton);
        }

        return false;
}


void ASkald_PlayerCharacter::ApplyBattleMouseDragInput()
{
        APlayerController* PlayerController = Cast<APlayerController>(Controller);
        if (!bBattleCameraActive || !PlayerController || !PlayerController->IsInputKeyDown(EKeys::RightMouseButton))
        {
                bBattleRightMouseDragActive = false;
                return;
        }

        // The compact HUD handles the pointer in Slate, including release.
        if (const auto* PC = Cast<ASkaldPlayerController>(PlayerController))
        {
                const UBattleHUDWidget* HUD = PC->GetBattleInteractionHUD();
                if (HUD && HUD->IsVisible() && HUD->IsInViewport() && HUD->UsesBattlePointer())
                {
                        bBattleRightMouseDragActive = false;
                        return;
                }
        }
        float MouseX = 0.f;
        float MouseY = 0.f;
        if (!PlayerController->GetMousePosition(MouseX, MouseY))
        {
                bBattleRightMouseDragActive = false;
                return;
        }

        const FVector2D CurrentMousePosition(MouseX, MouseY);
        if (!bBattleRightMouseDragActive)
        {
                LastBattleRightMousePosition = CurrentMousePosition;
                bBattleRightMouseDragActive = true;
                return;
        }

        const FVector2D MouseDelta = CurrentMousePosition - LastBattleRightMousePosition;
        LastBattleRightMousePosition = CurrentMousePosition;

        OrbitBattleCamera(MouseDelta);
}

void ASkald_PlayerCharacter::OrbitBattleCamera(const FVector2D& MouseDelta)
{
        if (!bBattleCameraActive || MouseDelta.IsNearlyZero())
        {
                return;
        }

        if (bCameraTransitionActive) ClearBattleCameraLock();
        bManualOpeningView = true;
        bHasManuallyRotatedWhileLocked = true;
        DesiredBattleRotation.Yaw = FRotator::NormalizeAxis(
                DesiredBattleRotation.Yaw + (MouseDelta.X * BattleMouseYawSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraOrbit)));
        DesiredBattleRotation.Pitch = FMath::Clamp(
                DesiredBattleRotation.Pitch + (MouseDelta.Y * BattleMousePitchSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraOrbit, true)),
                MinBattlePitch, MaxBattlePitch);
}

bool ASkald_PlayerCharacter::ShouldProcessOverviewMouseInput() const
{
        const auto* PC = Cast<APlayerController>(Controller);
        return !bBattleCameraActive && !OverviewDiceCameraState.bActive && PC &&
                PC->IsLocalController() && !PC->IsLookInputIgnored() &&
                PC->IsInputKeyDown(EKeys::RightMouseButton) &&
                FSlateApplication::IsInitialized() && FSlateApplication::Get().IsActive() &&
                FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::RightMouseButton);
}

FVector2D ASkald_PlayerCharacter::GetLockedOverviewPitchRange() const
{
        const float SanitizedMin = FMath::Min(OverviewLockedMinPitch, OverviewLockedMaxPitch);
        const float SanitizedMax = FMath::Max(OverviewLockedMinPitch, OverviewLockedMaxPitch);
        const float ClampedMin = FMath::Clamp(SanitizedMin, OverviewMinPitch, OverviewMaxPitch);
        const float ClampedMax = FMath::Clamp(SanitizedMax, OverviewMinPitch, OverviewMaxPitch);
        return FVector2D(ClampedMin, ClampedMax);
}

float ASkald_PlayerCharacter::GetOverviewZoomLimit() const
{
        if (WorldMap && WorldMap->Territories.Num() == 42 &&
            IsValid(WorldMap->Territories[0].Get()) && WorldMap->Territories[0]->bPrintedAnchor)
        {
                return FMath::Max(OverviewMaxZoom, PrintedAtlasMaxZoom);
        }
        return OverviewMaxZoom;
}

void ASkald_PlayerCharacter::FacePrintedNorth(FVector Direction)
{
        if (!IsLocallyControlled() || bBattleCameraActive || OverviewDiceCameraState.bActive ||
            Direction.IsNearlyZero() || Direction.ContainsNaN()) return;
        DesiredOverviewRotation.Yaw = Direction.Rotation().Yaw;
}

void ASkald_PlayerCharacter::InitializeOverviewCamera()
{
        RefreshOverviewPivot();

        if (CameraBoom)
        {
                DesiredOverviewZoom = FMath::Clamp(OverviewSpawnZoom, OverviewMinZoom, GetOverviewZoomLimit());
                CameraBoom->TargetArmLength = DesiredOverviewZoom;
        }

        const float ClampedPitch = FMath::Clamp(OverviewTopDownPitch, OverviewMinPitch, OverviewMaxPitch);
        OverviewDefaultPitch = ClampedPitch;

        FRotator TargetRotation = FRotator(ClampedPitch, DesiredOverviewRotation.Yaw, 0.f);
        if (Controller)
        {
                FRotator ControlRotation = Controller->GetControlRotation();
                TargetRotation.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw);
                TargetRotation.Roll = 0.f;
                Controller->SetControlRotation(TargetRotation);
        }

        TargetRotation.Yaw = FRotator::NormalizeAxis(TargetRotation.Yaw);
        TargetRotation.Roll = 0.f;
        DesiredOverviewRotation = TargetRotation;
        CurrentOverviewRotation = TargetRotation;

        if (!bBattleCameraActive && !bOverviewCameraLocked && !OverviewDiceCameraState.bActive)
        {
                SetActorLocation(OverviewWorldPivot);
                OverviewFocusLocation = OverviewWorldPivot;

                if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
                {
                        MovementComponent->StopMovementImmediately();
                }
        }

        bHasInitializedOverviewCamera = true;
}


// Called every frame
void ASkald_PlayerCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
        Super::CalcCamera(DeltaTime, OutResult);
        // Lift shaded figures in the tactical view. Respect authored
        // camera grading, and never persist this on the shared overview rig.
        auto& Grade = OutResult.PostProcessSettings;
        if (bBattleCameraActive && SkaldWar::Enabled() && !Grade.bOverride_ColorGammaShadows &&
            OutResult.PostProcessBlendWeight > 0.f)
        {
                const auto* Game = GetGameInstance<USkaldGameInstance>();
                const auto* Levels = Game ? Game->GetBattleLevelManager() : nullptr;
                SkaldGrade::Apply(Grade, Levels && Levels->IsArenaBattlefield());
        }
}

void ASkald_PlayerCharacter::Tick(float DeltaTime)
{
        Super::Tick(DeltaTime);
        if (bRestoreOpeningLag && CameraBoom && bBattleCameraActive)
        {
                CameraBoom->bEnableCameraLag = true;
                bRestoreOpeningLag = false;
        }

        if (bBattleCameraActive)
        {
                if (bCameraTransitionActive)
                {
                        ApplyBattleMouseDragInput();
                        UpdateCameraTransition(DeltaTime);
                }
                else
                {
                        UpdateBattleCamera(DeltaTime);
                }
        }
        else
        {
                UpdateOverviewCamera(DeltaTime);
        }

        // Example tick behavior: keep track of selection validity
        if (!IsValid(CurrentSelection))
        {
                CurrentSelection = nullptr;
        }
}

// Called to bind functionality to input
void ASkald_PlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
        Super::SetupPlayerInputComponent(PlayerInputComponent);

        check(PlayerInputComponent);

        PlayerInputComponent->BindAxis("MoveForward", this, &ASkald_PlayerCharacter::MoveForward);
        PlayerInputComponent->BindAxis("MoveRight", this, &ASkald_PlayerCharacter::MoveRight);
        PlayerInputComponent->BindAxis("MoveUp", this, &ASkald_PlayerCharacter::MoveUp);
        PlayerInputComponent->BindAxis("BattleRotate", this, &ASkald_PlayerCharacter::BattleRotateCamera);
        PlayerInputComponent->BindAxis("BattleZoom", this, &ASkald_PlayerCharacter::AdjustZoom);

        PlayerInputComponent->BindAction("Ability1", IE_Pressed, this, &ASkald_PlayerCharacter::AbilityOne);
        PlayerInputComponent->BindAction("Ability2", IE_Pressed, this, &ASkald_PlayerCharacter::AbilityTwo);
        PlayerInputComponent->BindAction("Ability3", IE_Pressed, this, &ASkald_PlayerCharacter::AbilityThree);
}

void ASkald_PlayerCharacter::MoveForward(float Value)
{
	if (bBattleCameraActive)
        {
                if (bBattleCameraLocked && !FMath::IsNearlyZero(Value))
                {
                        ClearBattleCameraLock();
                }

                if (!FMath::IsNearlyZero(Value)) bManualOpeningView = true;
                BattleMoveInput.X = Value;
                return;
        }

        OverviewPanInput.X = Value;
}

void ASkald_PlayerCharacter::MoveRight(float Value)
{
	if (bBattleCameraActive)
        {
                if (bBattleCameraLocked && !FMath::IsNearlyZero(Value))
                {
                        ClearBattleCameraLock();
                }

                if (!FMath::IsNearlyZero(Value)) bManualOpeningView = true;
                BattleMoveInput.Y = Value;
                return;
        }

        OverviewPanInput.Y = Value;
}

void ASkald_PlayerCharacter::MoveUp(float Value)
{
	if (bBattleCameraActive)
	{
		return;
	}

	if (bOverviewCameraLocked)
	{
		return;
	}

        if (!FMath::IsNearlyZero(Value))
        {
                // Move strictly along world Z to ensure keyboard vertical inputs translate
                // along the global up axis regardless of character rotation
                AddMovementInput(FVector::UpVector, Value);
        }
}

void ASkald_PlayerCharacter::Turn(float Value)
{
	if (bBattleCameraActive)
        {
                // Battle RMB drag rotation is sampled in UpdateBattleCamera so it
                // still works while the battle HUD keeps the viewport in
                // NoCapture/Game+UI mode for clickable widgets.
                return;
        }

        if (FMath::IsNearlyZero(Value))
        {
                return;
        }

        if (!ShouldProcessOverviewMouseInput())
        {
                return;
        }

        const float YawDelta = Value * OverviewMouseYawSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraOrbit);
        const float NewYaw = FRotator::NormalizeAxis(DesiredOverviewRotation.Yaw + YawDelta);
        DesiredOverviewRotation.Yaw = NewYaw;
}

void ASkald_PlayerCharacter::LookUp(float Value)
{
	if (bBattleCameraActive)
        {
                // Battle RMB drag rotation is sampled in UpdateBattleCamera so it
                // still works while the battle HUD keeps the viewport in
                // NoCapture/Game+UI mode for clickable widgets.
                return;
        }

        if (FMath::IsNearlyZero(Value))
        {
                return;
        }

        if (!ShouldProcessOverviewMouseInput())
        {
                return;
        }

        const float PitchDelta = Value * OverviewMousePitchSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraOrbit, true);
        const FVector2D PitchBounds = bOverviewCameraLocked
                ? GetLockedOverviewPitchRange()
                : FVector2D(OverviewMinPitch, OverviewMaxPitch);
        const float NewPitch = FMath::Clamp(DesiredOverviewRotation.Pitch + PitchDelta, PitchBounds.X, PitchBounds.Y);
        DesiredOverviewRotation.Pitch = NewPitch;

        if (!bOverviewCameraLocked)
        {
                OverviewDefaultPitch = NewPitch;
        }
}


void ASkald_PlayerCharacter::BattleRotateCamera(float Value)
{
        if (FMath::IsNearlyZero(Value))
        {
                return;
        }

        const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
        if (DeltaTime <= 0.f)
        {
                return;
        }

        if (!bBattleCameraActive)
        {
                if (!OverviewDiceCameraState.bActive && Controller && !Controller->IsLookInputIgnored())
                {
                        DesiredOverviewRotation.Yaw = FRotator::NormalizeAxis(
                                DesiredOverviewRotation.Yaw + Value * OverviewKeyboardYawSpeed * DeltaTime);
                }
                return;
        }

        if (bCameraTransitionActive) ClearBattleCameraLock();
        bManualOpeningView = true;
        bHasManuallyRotatedWhileLocked = true;
        const float YawDelta = Value * BattleKeyboardYawSpeed * DeltaTime;
        DesiredBattleRotation.Yaw = FRotator::NormalizeAxis(DesiredBattleRotation.Yaw + YawDelta);
}

void ASkald_PlayerCharacter::Select()
{
        APlayerController* PlayerController = Cast<APlayerController>(Controller);
        if (!PlayerController)
        {
                return;
        }

        FHitResult Hit;
        if (PlayerController->GetHitResultUnderCursor(ECC_Visibility, false, Hit))
        {
                if (Cast<ATerritory>(Hit.GetActor()))
                {
                        // Overview presses are routed by the controller.
                        return;
                }
        }
}

void ASkald_PlayerCharacter::HandleTerritorySelected(ATerritory* Territory)
{
        const auto* PC = Cast<ASkaldPlayerController>(Controller);
        if (!PC || !PC->IsLocalController() || !PC->IsMyTurn() || bBattleCameraActive || OverviewDiceCameraState.bActive)
        {
                return;
        }
        ATerritory* LocalSelection = Territory;
        if (Territory && !Territory->IsSelectionVisibleToLocalPlayer())
        {
                LocalSelection = nullptr;
        }

        CurrentSelection = LocalSelection;

        // Replicated selection changes must never pull the camera to a site.
        if (LockedOverviewTerritory.Get()!=LocalSelection) ClearOverviewCameraFocus();
}

void ASkald_PlayerCharacter::AbilityOne()
{
        if (ASkaldPlayerController* PlayerController = Cast<ASkaldPlayerController>(Controller))
        {
                PlayerController->HandleAbilityInput(ESkaldAbilitySlot::Ability1);
        }
}

void ASkald_PlayerCharacter::AbilityTwo()
{
        if (ASkaldPlayerController* PlayerController = Cast<ASkaldPlayerController>(Controller))
        {
                PlayerController->HandleAbilityInput(ESkaldAbilitySlot::Ability2);
        }
}

void ASkald_PlayerCharacter::AbilityThree()
{
        if (ASkaldPlayerController* PlayerController = Cast<ASkaldPlayerController>(Controller))
        {
                PlayerController->HandleAbilityInput(ESkaldAbilitySlot::Ability3);
        }
}

void ASkald_PlayerCharacter::AdjustZoom(float Value)
{
	if (FMath::IsNearlyZero(Value))
	{
		return;
	}

	if (bBattleCameraActive)
{
		if (bCameraTransitionActive) ClearBattleCameraLock();
                bManualOpeningView = true;
                bManualBattleZoom = true;
                const float TargetZoom = DesiredBattleZoom - (Value * BattleZoomStep * SkaldCameraFactor(&USkaldGameUserSettings::CameraZoom));
		// Ease back from a wide deployment without snapping on the first wheel step.
		DesiredBattleZoom = FMath::Clamp(TargetZoom, MinBattleZoom, FMath::Max(MaxBattleZoom, DesiredBattleZoom));
	}
	else
{
		const float TargetZoom = DesiredOverviewZoom - (Value * OverviewZoomStep * SkaldCameraFactor(&USkaldGameUserSettings::CameraZoom));
		DesiredOverviewZoom = FMath::Clamp(TargetZoom, OverviewMinZoom, GetOverviewZoomLimit());
	        }
}

void ASkald_PlayerCharacter::FocusOverviewCameraOnTerritory(ATerritory* Territory)
{
        if (!Territory)
        {
                ClearOverviewCameraFocus();
                return;
        }

        LockedOverviewTerritory = Territory;
        bOverviewCameraLocked = true;
        OverviewFocusLocation = Territory->GetActorLocation() + (FVector::UpVector * OverviewFocusHeight);

        const FVector2D LockedPitchRange = GetLockedOverviewPitchRange();
        const float LockedPitch = FMath::Clamp(OverviewLockedPitch, LockedPitchRange.X, LockedPitchRange.Y);
        DesiredOverviewRotation.Pitch = LockedPitch;

        if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
        {
                MovementComponent->StopMovementImmediately();
        }
}


void ASkald_PlayerCharacter::ClearOverviewCameraFocus()
{
        bOverviewCameraLocked = false;
        LockedOverviewTerritory.Reset();
        // Deselect without jumping back to the original map centre.
        OverviewFocusLocation = GetActorLocation();
        OverviewDefaultPitch = DesiredOverviewRotation.Pitch;
}

bool ASkald_PlayerCharacter::BeginStrategicInitiativeCameraView()
{
        if (bBattleCameraActive || OverviewDiceCameraState.bActive)
        {
                return false;
        }

        OverviewDiceCameraState.bActive = true;
        OverviewDiceCameraState.bWasLocked = bOverviewCameraLocked;
        OverviewDiceCameraState.OriginalLocation = GetActorLocation();
        OverviewDiceCameraState.OriginalFocusLocation = OverviewFocusLocation;
        OverviewDiceCameraState.OriginalZoom = CameraBoom ? CameraBoom->TargetArmLength : DesiredOverviewZoom;
        OverviewDiceCameraState.OriginalControlRotation = Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator;
        OverviewDiceCameraState.OriginalLockedTerritory = LockedOverviewTerritory;

        bOverviewCameraLocked = false;

        RefreshOverviewPivot();
        const FVector ArenaFocus = OverviewWorldPivot + OverviewDiceCameraOffset;
        OverviewFocusLocation = ArenaFocus;
        SetActorLocation(ArenaFocus);

        if (CameraBoom)
        {
                DesiredOverviewZoom = FMath::Clamp(OverviewDiceCameraZoom, OverviewMinZoom, GetOverviewZoomLimit());
                CameraBoom->TargetArmLength = DesiredOverviewZoom;
        }

        if (Controller)
        {
                FRotator ControlRotation = OverviewDiceCameraState.OriginalControlRotation;
                ControlRotation.Pitch = OverviewDiceCameraPitch;
                ControlRotation.Roll = 0.f;
                ControlRotation.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw);
                Controller->SetControlRotation(ControlRotation);

                DesiredOverviewRotation = ControlRotation;
                DesiredOverviewRotation.Pitch = FMath::Clamp(DesiredOverviewRotation.Pitch, OverviewMinPitch, OverviewMaxPitch);
                DesiredOverviewRotation.Yaw = FRotator::NormalizeAxis(DesiredOverviewRotation.Yaw);
                DesiredOverviewRotation.Roll = 0.f;
                CurrentOverviewRotation = DesiredOverviewRotation;
        }

        if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
        {
                MovementComponent->StopMovementImmediately();
        }

        return true;
}

void ASkald_PlayerCharacter::EndStrategicInitiativeCameraView()
{
        if (!OverviewDiceCameraState.bActive)
        {
                return;
        }

        const FVector OriginalLocation = OverviewDiceCameraState.OriginalLocation;
        const FVector OriginalFocus = OverviewDiceCameraState.OriginalFocusLocation;

        if (CameraBoom)
        {
                DesiredOverviewZoom = FMath::Clamp(OverviewDiceCameraState.OriginalZoom, OverviewMinZoom, GetOverviewZoomLimit());
                CameraBoom->TargetArmLength = DesiredOverviewZoom;
        }

        if (Controller)
        {
                FRotator ControlRotation = OverviewDiceCameraState.OriginalControlRotation;
                ControlRotation.Pitch = FMath::Clamp(ControlRotation.Pitch, OverviewMinPitch, OverviewMaxPitch);
                ControlRotation.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw);
                ControlRotation.Roll = 0.f;
                Controller->SetControlRotation(ControlRotation);

                DesiredOverviewRotation = ControlRotation;
                CurrentOverviewRotation = ControlRotation;
                OverviewDefaultPitch = ControlRotation.Pitch;
        }

        SetActorLocation(OriginalLocation);
        OverviewFocusLocation = OriginalFocus;

        if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
        {
                MovementComponent->StopMovementImmediately();
        }

        if (OverviewDiceCameraState.bWasLocked && OverviewDiceCameraState.OriginalLockedTerritory.IsValid())
        {
                FocusOverviewCameraOnTerritory(OverviewDiceCameraState.OriginalLockedTerritory.Get());
        }
        else
        {
                bOverviewCameraLocked = false;
                LockedOverviewTerritory = OverviewDiceCameraState.OriginalLockedTerritory;
        }

        OverviewDiceCameraState = FOverviewDiceCameraState();
        RefreshOverviewPivot();
}

void ASkald_PlayerCharacter::UpdateOverviewCamera(float DeltaTime)
{
        if (!CameraBoom)
        {
                return;
        }

        const float CurrentArmLength = CameraBoom->TargetArmLength;
        const float InterpZoom = FMath::FInterpTo(CurrentArmLength, DesiredOverviewZoom, DeltaTime, OverviewZoomInterpSpeed);
        CameraBoom->TargetArmLength = FMath::Clamp(InterpZoom, OverviewMinZoom, GetOverviewZoomLimit());

        // Consume one frame of axes so a UI-only dialog cannot leave the camera drifting.
        const FVector2D Pan = OverviewPanInput.SizeSquared() > 1.0 ? OverviewPanInput.GetSafeNormal() : OverviewPanInput;
        OverviewPanInput = FVector2D::ZeroVector;
        auto* PC = Cast<APlayerController>(Controller);
        if (!PC || !PC->IsLocalController() || OverviewDiceCameraState.bActive)
        {
                bTrackingOverviewPointer = false;
                return;
        }

        // Sample the visible pointer once. Captured mouse axes may be absent in GameAndUI.
        float X = 0.f, Y = 0.f;
        if (ShouldProcessOverviewMouseInput() && PC->GetMousePosition(X, Y))
        {
                const FVector2D Pointer(X, Y);
                if (bTrackingOverviewPointer)
                {
                        const FVector2D Delta = Pointer - PreviousOverviewPointer;
                        Turn(Delta.X * 0.25f);
                        LookUp(-Delta.Y * 0.20f);
                }
                PreviousOverviewPointer = Pointer;
                bTrackingOverviewPointer = true;
        }
        else
        {
                bTrackingOverviewPointer = false;
        }

        if (!Pan.IsNearlyZero() && !PC->IsMoveInputIgnored())
        {
                // Release auto-focus in place and retain the selected territory.
                bOverviewCameraLocked = false;
                LockedOverviewTerritory.Reset();
                const FVector Direction = FRotator(0.f, CurrentOverviewRotation.Yaw, 0.f)
                        .RotateVector(FVector(Pan.X, Pan.Y, 0.f));
                const float ZoomAlpha = FMath::GetRangePct(OverviewMinZoom, GetOverviewZoomLimit(), CameraBoom->TargetArmLength);
                AddActorWorldOffset(Direction * OverviewPanSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraPan) * (1.f + ZoomAlpha) * DeltaTime);
        }

        if (bOverviewCameraLocked)
        {
                FVector DesiredLocation = OverviewFocusLocation;
                if (ATerritory* Territory = LockedOverviewTerritory.Get())
                {
                        // Project the elevated boom pivot back along the camera's view ray.
                        // This keeps the selected territory centred when rotating or tilting.
                        const FVector View = CurrentOverviewRotation.Vector();
                        DesiredLocation = Territory->GetActorLocation() -
                                View * (OverviewFocusHeight / FMath::Max(0.1, -double(View.Z)));
                }
                else
                {
                        ClearOverviewCameraFocus();
                        return;
                }

                OverviewFocusLocation = DesiredLocation;

                const FVector NewLocation = FMath::VInterpTo(GetActorLocation(), DesiredLocation, DeltaTime, OverviewPanInterpSpeed);
                SetActorLocation(NewLocation);

                const FVector2D LockedPitchRange = GetLockedOverviewPitchRange();
                DesiredOverviewRotation.Pitch = FMath::Clamp(DesiredOverviewRotation.Pitch, LockedPitchRange.X, LockedPitchRange.Y);
        }
        else
        {
                OverviewFocusLocation = GetActorLocation();
                DesiredOverviewRotation.Pitch = FMath::Clamp(DesiredOverviewRotation.Pitch, OverviewMinPitch, OverviewMaxPitch);
        }

        DesiredOverviewRotation.Yaw = FRotator::NormalizeAxis(DesiredOverviewRotation.Yaw);
        DesiredOverviewRotation.Roll = 0.f;

        CurrentOverviewRotation = FMath::RInterpTo(CurrentOverviewRotation, DesiredOverviewRotation, DeltaTime, OverviewRotationInterpSpeed);

        if (Controller)
        {
                Controller->SetControlRotation(CurrentOverviewRotation);
        }

        if (!bOverviewCameraLocked)
        {
                OverviewDefaultPitch = CurrentOverviewRotation.Pitch;
        }
}

void ASkald_PlayerCharacter::SetBattleCameraActive(bool bActive)
{
        if (bBattleCameraActive == bActive)
        {
                if (!bActive)
                {
                        bCameraTransitionActive = false;
                        ClearBattleCameraLock();
                }
                return;
        }
        bTrackingOverviewPointer = false;
        OverviewPanInput = FVector2D::ZeroVector;
        bManualOpeningView = false;
        bRestoreOpeningLag = false;

        if (!CameraBoom)
        {
                bCameraTransitionActive = false;
                bBattleCameraActive = bActive;
                return;
        }

        if (bActive)
        {
                ClearOverviewCameraFocus();
                bManualBattleZoom = false;
                bHasManuallyRotatedWhileLocked = false;

                CachedDefaultArmLength = CameraBoom->TargetArmLength;
                CachedDefaultBoomRotation = CameraBoom->GetRelativeRotation();
                bCachedUsePawnControlRotation = CameraBoom->bUsePawnControlRotation;
                bCachedInheritPitch = CameraBoom->bInheritPitch;
                bCachedInheritYaw = CameraBoom->bInheritYaw;
                bCachedInheritRoll = CameraBoom->bInheritRoll;
                bCachedCameraLag = CameraBoom->bEnableCameraLag;
                CachedCameraLagSpeed = CameraBoom->CameraLagSpeed;
                bCachedDoCollisionTest = CameraBoom->bDoCollisionTest;

                bUseControllerRotationYaw = false;
                bUseControllerRotationPitch = false;

                CameraBoom->bUsePawnControlRotation = false;
                CameraBoom->bInheritPitch = false;
                CameraBoom->bInheritYaw = false;
                CameraBoom->bInheritRoll = false;
                CameraBoom->SetUsingAbsoluteRotation(true);
                CameraBoom->bEnableCameraLag = true;
                CameraBoom->CameraLagSpeed = BattleCameraLagSpeed;
                CameraBoom->bDoCollisionTest = false;

                DesiredBattleZoom = FMath::Clamp(DefaultBattleZoom, MinBattleZoom, MaxBattleZoom);
                CameraBoom->TargetArmLength = DesiredBattleZoom;

                const float StartingYaw = CameraBoom->GetComponentRotation().Yaw;
                const float ClampedPitch = FMath::Clamp(DefaultBattlePitch, MinBattlePitch, MaxBattlePitch);
                DesiredBattleRotation = FRotator(ClampedPitch, StartingYaw, 0.f);
                CurrentBattleRotation = DesiredBattleRotation;
                CameraBoom->SetWorldRotation(CurrentBattleRotation);

                BattleMoveInput = FVector2D::ZeroVector;
                BattleCameraVelocity = FVector::ZeroVector;
                bBattleRightMouseDragActive = false;

                if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
                {
                        MovementComponent->StopMovementImmediately();
        }

                bBattleCameraActive = true;
        }
        else
        {
                bCameraTransitionActive = false;
                ClearBattleCameraLock();

                CameraBoom->SetUsingAbsoluteRotation(false);
                CameraBoom->bUsePawnControlRotation = bCachedUsePawnControlRotation;
                CameraBoom->bInheritPitch = bCachedInheritPitch;
                CameraBoom->bInheritYaw = bCachedInheritYaw;
                CameraBoom->bInheritRoll = bCachedInheritRoll;
                CameraBoom->bEnableCameraLag = bCachedCameraLag;
                CameraBoom->CameraLagSpeed = CachedCameraLagSpeed;
                CameraBoom->bDoCollisionTest = bCachedDoCollisionTest;
                CameraBoom->SetRelativeRotation(CachedDefaultBoomRotation);
                CameraBoom->TargetArmLength = CachedDefaultArmLength;
                DesiredOverviewZoom = CameraBoom->TargetArmLength;
                OverviewDefaultPitch = CameraBoom->GetRelativeRotation().Pitch;

                bUseControllerRotationYaw = true;
                bUseControllerRotationPitch = true;

                BattleMoveInput = FVector2D::ZeroVector;
                BattleCameraVelocity = FVector::ZeroVector;
                bBattleRightMouseDragActive = false;

                bBattleCameraActive = false;
        }
}

void ASkald_PlayerCharacter::FrameBattleOpening(const FVector& Pivot, float Distance)
{
        if (!bBattleCameraActive || !CameraBoom || !FollowCamera || bManualOpeningView) return;
        // Do not interpolate from the distant campaign table into the streamed battlefield.
        // Keep a real activation lock intact so normal tracking resumes on the next tick.
        bCameraTransitionActive = false;
        FocusLift = 0.f;
        BattleCameraVelocity = FVector::ZeroVector;
        DesiredBattleRotation = FRotator(FMath::Clamp(DefaultBattlePitch, MinBattlePitch, MaxBattlePitch),
                                          CurrentBattleRotation.Yaw, 0.f);
        CurrentBattleRotation = DesiredBattleRotation;
        // Leave room around edge deployments on measured boards. Keep custom rig limits.
        const float OpeningLimit = SkaldWar::Enabled() && MaxBattleZoom == 3200.f ? 3800.f : MaxBattleZoom;
        DesiredBattleZoom = FMath::Clamp(Distance, MinBattleZoom, OpeningLimit);
        bRestoreOpeningLag |= CameraBoom->bEnableCameraLag;
        CameraBoom->bEnableCameraLag = false;
        CameraBoom->TargetArmLength = DesiredBattleZoom;
        CameraBoom->SetWorldRotation(CurrentBattleRotation);
        FollowCamera->Activate();
        SetActorLocation(Pivot, false, nullptr, ETeleportType::TeleportPhysics);
}

void ASkald_PlayerCharacter::FocusCameraOnActor(AActor* FocusActor)
{
        if (!bBattleCameraActive || !FocusActor)
        {
                return;
        }

        // Reconciliation often re-sends the same focus. Respect manual orbit.
        if (bBattleCameraLocked && LockedBattleActor.Get() == FocusActor)
        {
                return;
        }
        const bool KeepOrbit = bHasManuallyRotatedWhileLocked;
        LockedBattleActor = FocusActor;
        bBattleCameraLocked = true;
        BattleCameraVelocity = FVector::ZeroVector;
        const FVector Target = FocusActor->GetActorLocation() + GetBattleLockWorldOffset(FocusActor);
        const float Distance = FVector::Dist2D(GetActorLocation(), Target);
        const float Zoom = FMath::Clamp(bManualBattleZoom ? DesiredBattleZoom : LockedBattleZoom,
                                          MinBattleZoom, MaxBattleZoom);
        FRotator Facing = CurrentBattleRotation;
        if (!KeepOrbit)
        {
                if (bAutoFaceLockTarget) Facing.Yaw = FocusActor->GetActorRotation().Yaw + LockedBattleYawOffset;
                Facing.Pitch = FMath::Clamp(LockedBattlePitch, MinBattlePitch, MaxBattlePitch);

                // Only explicit focus chooses a clearer orbit. The trace is
                // local presentation and leaves terrain and collision intact.
                if (const AFighterPawn* Fighter = Cast<AFighterPawn>(FocusActor);
                    Fighter && IsLocallyControlled() && SkaldArmies::Enabled())
                {
                        FVector Origin, Extent;
                        Fighter->GetActorBounds(true, Origin, Extent);
                        const FVector SightPoint = Origin + FVector(0.f, 0.f, Extent.Z * .5f);
                        FCollisionQueryParams Query(SCENE_QUERY_STAT(BattleFocusSight), false, this);
                        Query.AddIgnoredActor(FocusActor);
                        const auto IsClear = [&](const FRotator& Orbit)
                        {
                                return !GetWorld()->LineTraceTestByChannel(
                                    Target - Orbit.Vector() * Zoom, SightPoint, ECC_Visibility, Query);
                        };
                        if (!IsClear(Facing))
                        {
                                for (const float Offset : { 25.f, -25.f, 50.f, -50.f })
                                {
                                        FRotator Candidate = Facing;
                                        Candidate.Yaw += Offset;
                                        if (IsClear(Candidate))
                                        {
                                                Facing = Candidate;
                                                break;
                                        }
                                }
                        }
                }
        }
        Facing.Roll = 0.f;
        const float Duration = FMath::Clamp(.26f + Distance / 3600.f, .26f, .88f);
        StartCameraTransition(Target, Facing, Zoom, Duration);
        FocusLift = FMath::Min(FMath::Max(0.f, MaxBattleZoom - FMath::Max(CameraTransitionStartZoom, Zoom)),
                               FMath::Clamp((Distance - 325.f) * .48f, 0.f, 780.f));
}

void ASkald_PlayerCharacter::ClearCameraFocus()
{
        if (bBattleCameraLocked) ClearBattleCameraLock();
}

float ASkald_PlayerCharacter::GetCurrentBattleCameraZoom() const
{
        if (CameraBoom)
        {
                return CameraBoom->TargetArmLength;
        }

        return DesiredBattleZoom;
}

void ASkald_PlayerCharacter::StartCameraTransition(const FVector& TargetLocation, const FRotator& TargetRotation, float TargetZoom, float Duration)
{
        const float SanitisedDuration = FMath::Max(Duration, KINDA_SMALL_NUMBER);
        CameraTransitionStartLocation = GetActorLocation();
        CameraTransitionTargetLocation = TargetLocation;
        CameraTransitionStartRotation = CurrentBattleRotation;
        CameraTransitionTargetRotation = TargetRotation;
        CameraTransitionStartZoom = GetCurrentBattleCameraZoom();
        CameraTransitionTargetZoom = FMath::Clamp(TargetZoom, MinBattleZoom, MaxBattleZoom);
        FocusLift = 0.f;
        CameraTransitionElapsed = 0.f;
        CameraTransitionDuration = SanitisedDuration;
        bCameraTransitionActive = true;

        BattleCameraVelocity = FVector::ZeroVector;
        BattleMoveInput = FVector2D::ZeroVector;
}

void ASkald_PlayerCharacter::UpdateCameraTransition(float DeltaTime)
{
        if (!bCameraTransitionActive)
        {
                return;
        }

        CameraTransitionElapsed += DeltaTime;
        const float Duration = FMath::Max(CameraTransitionDuration, KINDA_SMALL_NUMBER);
        const float Alpha = FMath::Clamp(CameraTransitionElapsed / Duration, 0.f, 1.f);

        if (bBattleCameraLocked)
        {
                AActor* Target = LockedBattleActor.Get();
                if (!Target) { ClearBattleCameraLock(); return; }
                CameraTransitionTargetLocation = Target->GetActorLocation() + GetBattleLockWorldOffset(Target);
        }
        const float Delay = FocusLift > 0.f ? .18f : 0.f;
        const float Progress = FMath::SmoothStep(Delay, 1.f, Alpha);
        const FVector NewLocation = FMath::Lerp(CameraTransitionStartLocation, CameraTransitionTargetLocation, Progress);
        SetActorLocation(NewLocation);

        const FQuat StartQuat = CameraTransitionStartRotation.Quaternion();
        const FQuat TargetQuat = CameraTransitionTargetRotation.Quaternion();
        const FQuat BlendedQuat = FQuat::Slerp(StartQuat, TargetQuat, Progress).GetNormalized();
        const FRotator NewRotation = BlendedQuat.Rotator();

        DesiredBattleRotation = NewRotation;
        CurrentBattleRotation = NewRotation;

        const float Arc = FMath::SmoothStep(0.f, .36f, Alpha) * (1.f - FMath::SmoothStep(.48f, 1.f, Alpha));
        const float NewZoom = FMath::Lerp(CameraTransitionStartZoom, CameraTransitionTargetZoom, Progress)
                            + FocusLift * Arc;
        DesiredBattleZoom = CameraTransitionTargetZoom;

        if (CameraBoom)
        {
                CameraBoom->SetWorldRotation(NewRotation);
                CameraBoom->TargetArmLength = NewZoom;
        }

        if (Alpha >= 1.f - KINDA_SMALL_NUMBER)
        {
                bCameraTransitionActive = false;
                CameraTransitionElapsed = CameraTransitionDuration;
                DesiredBattleRotation = CameraTransitionTargetRotation;
                CurrentBattleRotation = CameraTransitionTargetRotation;

                if (CameraBoom)
                {
                        CameraBoom->SetWorldRotation(CameraTransitionTargetRotation);
                        CameraBoom->TargetArmLength = CameraTransitionTargetZoom;
                }
        }
}

void ASkald_PlayerCharacter::UpdateBattleCamera(float DeltaTime)
{
        if (!CameraBoom)
        {
                return;
        }

        if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
        {
                MovementComponent->Velocity = FVector::ZeroVector;
        }

        ApplyBattleMouseDragInput();

        CurrentBattleRotation = FMath::RInterpTo(CurrentBattleRotation, DesiredBattleRotation, DeltaTime, BattleRotationInterpSpeed);
        CameraBoom->SetWorldRotation(CurrentBattleRotation);

        const float CurrentArmLength = CameraBoom->TargetArmLength;
        const float TargetArmLength = FMath::FInterpTo(CurrentArmLength, DesiredBattleZoom, DeltaTime, BattleZoomInterpSpeed);
        CameraBoom->TargetArmLength = TargetArmLength;

        if (bBattleCameraLocked)
        {
                if (AActor* FocusActor = LockedBattleActor.Get())
                {
                        const FVector TargetLocation = FocusActor->GetActorLocation() + GetBattleLockWorldOffset(FocusActor);
                        const FVector NewLocation = FMath::VInterpTo(GetActorLocation(), TargetLocation, DeltaTime, BattleLockInterpSpeed);
                        SetActorLocation(NewLocation);

                        if (bAutoFaceLockTarget && !bHasManuallyRotatedWhileLocked)
                        {
                                DesiredBattleRotation.Yaw = FocusActor->GetActorRotation().Yaw + LockedBattleYawOffset;
                        }
                }
                else
                {
                        ClearBattleCameraLock();
                }

                BattleCameraVelocity = FVector::ZeroVector;
                return;
        }

        const FRotator YawRotation(0.f, CurrentBattleRotation.Yaw, 0.f);
        const FVector ForwardVector = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
        const FVector RightVector = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
        const FVector DesiredVelocity = (ForwardVector * BattleMoveInput.X + RightVector * BattleMoveInput.Y).GetClampedToMaxSize(1.f) * BattlePanSpeed * SkaldCameraFactor(&USkaldGameUserSettings::CameraPan);

        BattleCameraVelocity = FMath::VInterpTo(BattleCameraVelocity, DesiredVelocity, DeltaTime, BattlePanSmoothing);

        if (!BattleCameraVelocity.IsNearlyZero(1.f))
        {
                const FVector NewLocation = GetActorLocation() + BattleCameraVelocity * DeltaTime;
                SetActorLocation(NewLocation);
        }
	else
        {
                BattleCameraVelocity = FVector::ZeroVector;
        }
}

void ASkald_PlayerCharacter::ClearBattleCameraLock()
{
        bBattleCameraLocked = false;
        LockedBattleActor = nullptr;
        BattleCameraVelocity = FVector::ZeroVector;
        bCameraTransitionActive = false;
        FocusLift = 0.f;
        // Releasing a fighter must not pull the view back to its spawn pose.
        DesiredBattleZoom = GetCurrentBattleCameraZoom();
        DesiredBattleRotation = CurrentBattleRotation;
}

FVector ASkald_PlayerCharacter::GetBattleLockWorldOffset(const AActor* FocusActor) const
{
        if (!FocusActor)
        {
                return FVector::ZeroVector;
        }

        const FVector Up = FVector::UpVector;

        const FVector Forward = FocusActor->GetActorForwardVector();
        const FVector Right = FocusActor->GetActorRightVector();

        FVector Offset = Up * BattleLockRelativeOffset.Z;

        if (!FMath::IsNearlyZero(BattleLockRelativeOffset.X))
        {
                // Positive X offsets should position the camera behind the focus actor
                // so that the camera looks in the same direction as the fighter.
                Offset -= Forward * BattleLockRelativeOffset.X;
        }

        if (!FMath::IsNearlyZero(BattleLockRelativeOffset.Y))
        {
                Offset += Right * BattleLockRelativeOffset.Y;
        }

        return Offset;
}

