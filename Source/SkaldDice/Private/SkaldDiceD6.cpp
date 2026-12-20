#include "SkaldDiceD6.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "SkaldDiceModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "UObject/ConstructorHelpers.h"

ASkaldDiceD6::ASkaldDiceD6()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    DiceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DiceMesh"));
    RootComponent = DiceMesh;
    DiceMesh->SetSimulatePhysics(true);
    DiceMesh->SetNotifyRigidBodyCollision(true);
    DiceMesh->SetEnableGravity(true);
    DiceMesh->BodyInstance.bUseCCD = true;
    DiceMesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (DefaultMeshFinder.Succeeded())
    {
        DiceMesh->SetStaticMesh(DefaultMeshFinder.Object);
        DiceMesh->SetRelativeScale3D(FVector(0.35f));
    }

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultMaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (DefaultMaterialFinder.Succeeded())
    {
        DiceMesh->SetMaterial(0, DefaultMaterialFinder.Object);
    }

    ImpactAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ImpactAudio"));
    ImpactAudio->SetupAttachment(RootComponent);
    ImpactAudio->bAutoActivate = false;
}

void ASkaldDiceD6::BeginPlay()
{
    Super::BeginPlay();
    SettleTimer = 0.f;
    bSettled = false;
    ResolvedValue = 1;
}

void ASkaldDiceD6::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bPresentationOnly)
    {
        if (PresentationAlpha < 1.f)
        {
            PresentationAlpha = FMath::Min(1.f, PresentationAlpha + DeltaSeconds / 0.1f);
            FTransform Pose;
            Pose.Blend(PresentationFrom, PresentationTarget, PresentationAlpha);
            SetActorTransform(Pose);
        }
        return;
    }
    UpdateSettleState(DeltaSeconds);
}

void ASkaldDiceD6::InitialiseFromConfig(const UDiceRollConfig* InConfig)
{
    CachedConfig = InConfig;
    SettleTimer = 0.f;
    bSettled = false;
    ResolvedValue = 1;

    ValidateFaceMappings();
}

void ASkaldDiceD6::ApplyTint(const FLinearColor& Tint, FName TintParameterName)
{
    PresentationTint = Tint;
    if (!DiceMesh)
    {
        return;
    }

    if (!TintParameterName.IsNone())
    {
        EnsureDynamicMaterialsCreated();
        for (UMaterialInstanceDynamic* MaterialInstance : DynamicMaterials)
        {
            if (MaterialInstance)
            {
                MaterialInstance->SetVectorParameterValue(TintParameterName, Tint);
            }
        }
    }
    else
    {
        const FVector TintVector(Tint.R, Tint.G, Tint.B);
        DiceMesh->SetVectorParameterValueOnMaterials(TEXT("TintColor"), TintVector);
    }
}

void ASkaldDiceD6::LaunchDie(const FVector& Position, const FRotator& Rotation, const FVector& LinearImpulse, const FVector& AngularImpulse)
{
    if (!DiceMesh)
    {
        return;
    }

    SetActorLocationAndRotation(Position, Rotation, false, nullptr, ETeleportType::TeleportPhysics);

    DiceMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
    DiceMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    DiceMesh->SetSimulatePhysics(true);
    DiceMesh->WakeAllRigidBodies();

    if (!LinearImpulse.IsNearlyZero())
    {
        DiceMesh->AddImpulse(LinearImpulse);
    }

    if (!AngularImpulse.IsNearlyZero())
    {
        DiceMesh->AddAngularImpulseInDegrees(AngularImpulse);
    }

    bSettled = false;
    SettleTimer = 0.f;
}

void ASkaldDiceD6::PreparePresentation()
{
    bPresentationOnly = true;
    DiceMesh->SetSimulatePhysics(false);
    DiceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ASkaldDiceD6::SetPresentationPose(const FTransform& Pose, bool bImmediate)
{
    PresentationFrom = GetActorTransform();
    PresentationTarget = Pose;
    PresentationTarget.SetScale3D(GetActorScale3D());
    PresentationAlpha = bImmediate ? 1.f : 0.f;
    if (bImmediate)
    {
        SetActorTransform(PresentationTarget);
    }
}

bool ASkaldDiceD6::HasValidFaceMappings() const
{
    if (!CachedConfig || CachedConfig->FaceLookup.Num() != 6)
    {
        return false;
    }

    uint8 Faces = 0;
    TArray<FVector, TInlineAllocator<6>> Normals;
    for (const FSkaldDiceFaceMapping& Mapping : CachedConfig->FaceLookup)
    {
        const FVector Normal = GetFaceLocalNormal(Mapping);
        if (Mapping.FaceValue < 1 || Mapping.FaceValue > 6 ||
            Normal.ContainsNaN() || Normal.IsNearlyZero() ||
            Normals.ContainsByPredicate([&](const FVector& Other) {
                return FVector::DotProduct(Other, Normal) > 0.95f;
            }))
        {
            return false;
        }
        Faces |= 1 << (Mapping.FaceValue - 1);
        Normals.Add(Normal);
    }
    return Faces == 0x3f;
}

void ASkaldDiceD6::FinalizePhysicalFace(int32 FaceValue)
{
    ResolvedValue = FaceValue;
    StabiliseAfterSettlement();
    SetActorTickEnabled(false);
    if (FaceValue >= 1 && FaceValue <= 6)
    {
        OnDiceSettled.Broadcast(this, FaceValue);
    }
}

int32 ASkaldDiceD6::SampleFaceValue() const
{
    return ResolveFaceValue();
}

void ASkaldDiceD6::UpdateSettleState(float DeltaSeconds)
{
    if (!DiceMesh || !DiceMesh->IsSimulatingPhysics())
    {
        return;
    }

    const FVector LinearVelocity = DiceMesh->GetPhysicsLinearVelocity();
    const FVector AngularVelocity = DiceMesh->GetPhysicsAngularVelocityInDegrees();

    const float VelocityThreshold = CachedConfig ? CachedConfig->SettleVelocityThreshold : 2.5f;
    const float AngularThreshold = CachedConfig ? CachedConfig->SettleAngularThreshold : 10.f;
    const float HoldTime = CachedConfig ? CachedConfig->SettleHoldTime : 0.3f;

    if (LinearVelocity.Size() < VelocityThreshold && AngularVelocity.Size() < AngularThreshold)
    {
        SettleTimer += DeltaSeconds;
    }
    else
    {
        SettleTimer = 0.f;
    }

    const bool bResting = SettleTimer >= .10f && !DiceMesh->IsAnyRigidBodyAwake();
    bSettled = bResting || SettleTimer >= FMath::Max(HoldTime, 0.05f);
}

void ASkaldDiceD6::StabiliseAfterSettlement()
{
    if (!DiceMesh)
    {
        return;
    }

    DiceMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
    DiceMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    DiceMesh->PutRigidBodyToSleep();
    DiceMesh->SetSimulatePhysics(false);
}

int32 ASkaldDiceD6::FaceAlongAxis(const FVector& Axis) const
{
    if (CachedConfig)
    {
        for (const auto& Face : CachedConfig->FaceLookup)
            if (FVector::DotProduct(GetFaceLocalNormal(Face), Axis) > .95)
                return Face.FaceValue;
    }
    return INDEX_NONE;
}

int32 ASkaldDiceD6::ResolveFaceValue() const
{
    if (!DiceMesh || !CachedConfig)
    {
        return INDEX_NONE;
    }

    int32 BestValue = INDEX_NONE;
    float BestScore = FMath::Clamp(CachedConfig->MinimumFaceUpDot, 0.8f, 1.f);
    for (const FSkaldDiceFaceMapping& Mapping : CachedConfig->FaceLookup)
    {
        const float Score = FVector::DotProduct(GetFaceWorldNormal(Mapping), FVector::UpVector);
        if (Score >= BestScore)
        {
            BestScore = Score;
            BestValue = Mapping.FaceValue;
        }
    }
    return BestValue;
}

FVector ASkaldDiceD6::GetFaceLocalNormal(const FSkaldDiceFaceMapping& Mapping) const
{
    if (!DiceMesh)
    {
        return FVector::ZeroVector;
    }

    if (Mapping.SocketName != NAME_None && DiceMesh->DoesSocketExist(Mapping.SocketName))
    {
        const FTransform SocketTransform = DiceMesh->GetSocketTransform(Mapping.SocketName, ERelativeTransformSpace::RTS_Component);
        return SocketTransform.GetUnitAxis(EAxis::Z).GetSafeNormal();
    }

    const FVector LocalNormal = Mapping.LocalNormal;
    if (!LocalNormal.IsNearlyZero())
    {
        return LocalNormal.GetSafeNormal();
    }

    return FVector::ZeroVector;
}

FVector ASkaldDiceD6::GetFaceWorldNormal(const FSkaldDiceFaceMapping& Mapping) const
{
    if (!DiceMesh)
    {
        return FVector::ZeroVector;
    }

    const FVector LocalNormal = GetFaceLocalNormal(Mapping);
    if (!LocalNormal.IsNearlyZero())
    {
        return DiceMesh->GetComponentTransform().TransformVectorNoScale(LocalNormal).GetSafeNormal();
    }

    return FVector::ZeroVector;
}

void ASkaldDiceD6::EnsureDynamicMaterialsCreated()
{
    if (!DiceMesh)
    {
        return;
    }

    if (DynamicMaterials.Num() > 0)
    {
        return;
    }

    const int32 MaterialCount = DiceMesh->GetNumMaterials();
    for (int32 Index = 0; Index < MaterialCount; ++Index)
    {
        if (UMaterialInterface* Material = DiceMesh->GetMaterial(Index))
        {
            if (UMaterialInstanceDynamic* DynamicMaterial = DiceMesh->CreateDynamicMaterialInstance(Index, Material))
            {
                DynamicMaterials.Add(DynamicMaterial);
            }
        }
    }
}

void ASkaldDiceD6::ValidateFaceMappings()
{
    if (bHasValidatedFaceMappings)
    {
        return;
    }

    bHasValidatedFaceMappings = true;

    if (!DiceMesh || !CachedConfig)
    {
        return;
    }

    const UStaticMesh* StaticMesh = DiceMesh->GetStaticMesh();

    const TArray<FName> MeshSocketNames = DiceMesh->GetAllSocketNames();

    FString AvailableSockets;
    if (MeshSocketNames.Num() > 0)
    {
        TArray<FString> SocketStrings;
        SocketStrings.Reserve(MeshSocketNames.Num());
        for (const FName& SocketName : MeshSocketNames)
        {
            SocketStrings.Add(SocketName.ToString());
        }

        AvailableSockets = FString::Join(SocketStrings, TEXT(", "));
    }
    else
    {
        AvailableSockets = TEXT("<none>");
    }

    for (const FSkaldDiceFaceMapping& Mapping : CachedConfig->FaceLookup)
    {
        const bool bHasSocket = Mapping.SocketName != NAME_None;
        const bool bSocketValid = bHasSocket && DiceMesh->DoesSocketExist(Mapping.SocketName);
        const bool bHasLocalNormal = !Mapping.LocalNormal.IsNearlyZero();

        if (bHasSocket && !bSocketValid)
        {
            UE_LOG(LogSkaldDice, Warning, TEXT("Dice '%s' (mesh '%s') references missing socket '%s' for face value %d. Available sockets: %s"),
                *GetNameSafe(this),
                *GetNameSafe(StaticMesh),
                *Mapping.SocketName.ToString(),
                Mapping.FaceValue,
                *AvailableSockets);
        }

        if (!bSocketValid && !bHasLocalNormal)
        {
            UE_LOG(LogSkaldDice, Warning, TEXT("Dice '%s' (mesh '%s') face value %d has neither a valid socket nor a non-zero local normal; falling back to heuristics."),
                *GetNameSafe(this),
                *GetNameSafe(StaticMesh),
                Mapping.FaceValue);
        }
    }
}
