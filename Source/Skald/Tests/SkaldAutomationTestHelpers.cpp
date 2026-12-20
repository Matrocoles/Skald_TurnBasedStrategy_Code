#include "Tests/SkaldAutomationTestHelpers.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "CoreGlobals.h"
#include "TimerManager.h"
#include "Widgets/SOverlay.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "UObject/UnrealType.h"

namespace Skald::Tests
{
UWorld* CreateAutomationTestWorld()
{
    if (!GEngine)
    {
        return nullptr;
    }

    USkaldGameInstance* GameInstance = NewObject<USkaldGameInstance>(GEngine);
    const FName WorldName = MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("SkaldAutomationWorld"));
    GameInstance->InitializeStandalone(WorldName, GetTransientPackage());
    UWorld* World = GameInstance->GetWorld();
    FWorldContext& WorldContext = GEngine->GetWorldContextFromWorldChecked(World);
    UGameViewportClient* Viewport = NewObject<UGameViewportClient>(GEngine);
    WorldContext.GameViewport = Viewport;
    Viewport->Init(WorldContext, GameInstance, false);
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();

    return World;
}

void DestroyAutomationTestWorld(UWorld* World)
{
    if (!World)
    {
        return;
    }

    World->BeginTearingDown();
    if (UGameInstance* GameInstance = World->GetGameInstance())
    {
        GameInstance->Shutdown();
    }

    World->DestroyWorld(false);

    if (GEngine)
    {
        if (FWorldContext* WorldContext = GEngine->GetWorldContextFromWorld(World))
        {
            GEngine->DestroyWorldContext(World);
        }
    }

}

void AttachGameModeToWorld(UWorld* World, ASkaldGameMode* GameMode)
{
    if (!World || !GameMode)
    {
        return;
    }

    if (FObjectProperty* Prop =
            FindFProperty<FObjectProperty>(UWorld::StaticClass(), TEXT("AuthorityGameMode")))
    {
        Prop->SetObjectPropertyValue_InContainer(World, GameMode);
    }
}

void TickAutomationTimers(UWorld& World, int32 Frames, float DeltaSeconds)
{
    // The timer manager ignores repeated ticks within a single engine frame.
    // Advance only this fixture's timers, then restore the editor's frame counter.
    TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        ++GFrameCounter;
        World.GetTimerManager().Tick(DeltaSeconds);
    }
}

FScopedAutomationTestWorld::FScopedAutomationTestWorld()
    : World(CreateAutomationTestWorld())
{
    if (World)
    {
        if (UGameViewportClient* Viewport = World->GetGameViewport())
        {
            // Headless worlds still need a Slate overlay for AddToViewport.
            const TSharedRef<SOverlay> Overlay = SNew(SOverlay);
            ViewportOverlay = Overlay;
            Viewport->SetViewportOverlayWidget(nullptr, Overlay);
        }
    }
}

FScopedAutomationTestWorld::~FScopedAutomationTestWorld()
{
    DestroyAutomationTestWorld(World);
    World = nullptr;
}
} // namespace Skald::Tests

#endif  // WITH_AUTOMATION_TESTS
#endif  // defined(WITH_AUTOMATION_TESTS)

