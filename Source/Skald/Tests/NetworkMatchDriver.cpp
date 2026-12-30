#include "CoreMinimal.h"
#include "ArtOfWar.h"
#include "TacticalArtifacts.h"
#include "FourArmies.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Maritime.h"
#include "CampaignWarband.h"
#include "CampaignWithdrawal.h"

#include "Containers/Ticker.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "EngineUtils.h"
#include "FighterDataLibrary.h"
#include "FighterPawn.h"
#include "GridOverlayComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SkaldDiceManager.h"
#include "Tests/NetworkMatchDiceProbe.h"
#include "UObject/StrongObjectPtr.h"
#include "LobbyGameState.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Public/LobbyPlayerController.h"
#include "Skald_BattleLevelManager.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "SkaldSaveGame.h"
#include "SkaldSaveGameLibrary.h"
#include "ArtifactCatalogue.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "UI/BattleResultWidget.h"
#include "UI/BattleHUDWidget.h"
#include "UI/PhysicalDiceView.h"
#include "SettingsWidget.h"
#include "UI/AttackFeedback.h"
#include "UI/PrepareForBattleWidget.h"
#include "UI/SkaldMainHUDWidget.h"
#include "UObject/UnrealType.h"
#include "WorldMap.h"
#include "UI/OpeningChoiceWidget.h"
#include "UI/RevoltChoiceWidget.h"
#include "CampaignRevolt.h"
#include "CampaignDeployment.h"
#include "TotalWarRules.h"
#include "PrintedAtlas.h"
#include "Skald_PlayerCharacter.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerInput.h"
#include "LobbyMenuWidget.h"
#include "LobbySessionWidget.h"
#include "StartGameWidget.h"
#include "UI/TitleScreenWidget.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/SpinBox.h"
#include "Tests/MarchProbe.h"

namespace
{
struct FNetworkMatchDriver
{
    bool bHost = false;
    FSkaldMarchProbe MarchProbe;

    ESkaldFaction ExpectedFaction() const
    {
        int32 Seat = 0;
        if (SkaldChampions::Enabled() && FParse::Value(FCommandLine::Get(),
            bHost ? TEXT("SkaldTrialHost=") : TEXT("SkaldTrialGuest="), Seat)
            && Seat>=1 && Seat<=4) return static_cast<ESkaldFaction>(Seat);
        if (SkaldArmies::Enabled() && FParse::Param(FCommandLine::Get(), TEXT("SkaldRuneboundOmenwood")))
            return bHost ? ESkaldFaction::Dwarf : ESkaldFaction::Elf;
        if (SkaldChampions::Enabled() && FParse::Param(FCommandLine::Get(), TEXT("SkaldClashGuest")))
            return bHost ? ESkaldFaction::Orc : ESkaldFaction::Human;
        return bHost ? ESkaldFaction::Human : ESkaldFaction::Orc;
    }
    FString TrialProfile(bool HostSeat) const
    {
        FString Profile;
        if (bCameraCheck && SkaldChampions::Enabled())
            FParse::Value(FCommandLine::Get(),HostSeat ? TEXT("SkaldTrialA=") : TEXT("SkaldTrialB="),Profile);
        return Profile;
    }

    bool bComplete = false;
    bool bRetreatOnly = false;
    bool bObserveSync = false;
    bool bCampaignTurns = false;
    bool bEngineeringRun = false;
    bool bArtifactRun = false;
    bool bTacticalArtifacts = false;
    bool bKitObserved = false;
    FString TacticalCapturePrefix;
    bool bKitInspectionCaptured = false;
    bool bKitInspectionRequested = false;
    double KitPlanningVisibleAt = 0.0;
    TSet<int32> StockedSeats;
    bool bArtifactSeeded = false;
    int32 SearchSite = 0;
    FString ArtifactFixtureSlot;
    FString ArtifactStandaloneMode;
    bool bArtifactTravelRequested = false;
    int32 ArtifactFrom = 0, ArtifactTo = 0, ArtifactMask = 0;
    int32 ArtifactBeforeFrom = 0, ArtifactBeforeTo = 0;
    int32 ArtifactStandaloneStep = 0;
    bool bArtifactCouncilReady = false;
    bool bWarbandEndTurnValidated = false, bWarbandEndPhaseSent = false, bWarbandEndTurnSent = false;
    TStrongObjectPtr<USkaldSaveGame> ArtifactExpectedSave;
    int32 ArtifactFixtureTurn = 0;
    int32 WorksStep = 0;
    int32 WorksFrom = 0, WorksTo = 0, WorksOther = 0;
    int32 WorksStart = 0, WorksEnd = 0, WorksResources = 0;
    FString CouncilCapturePrefix;
    int32 DispatchDismissals = 0;
    FString MenuAddress;
    double NextSeatDiagnostic = 0;
    int32 MenuStep = 0;
    int32 MenuConfigStep = 0;
    bool bMenuDeparture = false;
    bool bLeftMenuLobby = false;
    bool bReturnedMenuLobby = false;
    int32 CouncilCaptureStep = 0, BaggageCaptureStep = 0, VoyageCaptureStep = 0;
    TSet<FString> CouncilShots;
    bool bRevoltScenario = false;
    FString ContinuityGate;
    bool bNaturalRevolts = false;
    bool bMaritimeRun = false;
    bool bAtlasRun = false, bAtlasOpeningLogged = false, bAtlasReturnLogged = false;
    TWeakObjectPtr<USkaldGameInstance> RestartGameInstance;
    int32 RestartRun = 0, RestartMenuStep = 0, RestartManualSite = 0, RestartBefore = 0;
    bool bRestartQuit = false, bRestartAutoSent = false, bRestartManualSent = false;
    double RestartManualAt = 0.;
    int32 AtlasUIStep = -3;
    double AtlasUIAt = 0.;
    FVector AtlasCameraLocation = FVector::ZeroVector, AtlasPanOrigin = FVector::ZeroVector, AtlasForwardPan = FVector::ZeroVector;
    float AtlasYaw = 0.f, AtlasZoom = 0.f, AtlasInitialZoom = 0.f;

    bool bWarbandChain = false;
    bool bWithdrawalRun = false;
    bool bPreferMultipleExits = false;
    bool bWithdrawalProbe = false, bWithdrawalIssued = false, bRefugeChosen = false;
    TWeakObjectPtr<AFighterPawn> WithdrawalPawn;
    int32 ExpectedRefuge = 0;
    int32 ChainSite = 0, ChainTarget = 0, ChainPoints = 0;
    FGuid ChainHeld;
    double ChainStableAt = 0.;
    bool bChainHoldSent = false, bChainOrderLogged = false, bChainAttackSent = false, bChainFinished = false;
    int32 CompanyCaptureStep = 0;
    FGuid RecoveryRequested;
    bool bNeutralSent = false;
    bool bNeutralLogged = false;
    int32 NaturalReturns = 0;
    double NeutralStableAt = 0.;
    bool bRevoltSeeded = false;
    bool bRevoltFinalLogged = false;
    bool bRevoltReturned = false;
    bool bCapitalWithdrawalRequested = false;
    double RevoltFinalAt = 0.0;
    double NextRevoltDiagnostic = 0.0;
    int32 RevoltRegularSite = INDEX_NONE;
    int32 RevoltCapitalSite = INDEX_NONE;
    int32 RevoltLoyalSite = INDEX_NONE;
    int32 CampaignFinishedRound = 0;
    int32 FortifyStep = 0;
    int32 FortifySource = INDEX_NONE;
    int32 FortifyTarget = INDEX_NONE;
    int32 FortifySourceStart = 0;
    int32 FortifyTargetStart = 0;
    double FortifyCheckAt = 0.0;
    double CampaignFinalAt = 0.0;
    int32 FateUIRound = 0;
    int32 FateUIStep = 0;
    double FateUIAt = 0.0;
    bool bCampaignCompleteLogged = false;
    bool bCampaignOutOfTurnProbed = false;
    TSet<FString> ObservedCampaignTurns;
    int32 ReturnSamples = 0;
    double NextReturnSample = 0.0;
    bool bSawEndScreen = false;
    double EndScreenObservedAt = 0.0;
    bool bLoggedMenuReturn = false;
    bool bLoggedElimination = false;
    bool bRequestedRetreat = false;
    bool bVerifiedRetreat = false;
    bool bRequestedMenuReturn = false;
    int32 RetreatTargetId = INDEX_NONE;
    int32 RetreatAttackerId = INDEX_NONE;
    int32 RetreatDestinationId = INDEX_NONE;
    int32 ExpectedRetreatDestinationArmy = INDEX_NONE;
    int32 BattleCount = 0;
    int32 TurnCount = 0;
    int32 AttacksThisTurn = 0;
    int32 LastActivePlayer = INDEX_NONE;
    int32 LastReturnedAttacker = INDEX_NONE;
    int32 TacticalAttackerId = INDEX_NONE;
    int32 RequestedPhase = INDEX_NONE;
    double NextAttackRequest = 0.0;
    double NextStrategicDiagnostic = 0.0;
    FString DisconnectAt;
    bool bDisconnectRequested = false;
    bool bConfiguredLobby = false;
    bool bLaunchRequested = false;
    bool bPlayerValidated = false;
    int32 DeploymentTerritoryId = 0;
    int32 ExpectedDeployableUnits = INDEX_NONE;
    int32 ExpectedGarrison = 0;
    bool bFinishedPlacement = false;
    bool bAutoRequested = false;
    int32 LastChoice = 0;
    double NextRevoltInput = 0.0;
    int32 LastBatchReserve = INDEX_NONE;
    double LastBatchRequestAt = 0.0;
    int32 BatchAttempts = 0;
    int32 LastGrant = INDEX_NONE;
    int32 LastGrantTurn = INDEX_NONE;
    double NextGrantAttempt = 0;
    FString OverviewCapturePath;
    FString DiceCapturePrefix;
    bool bSupportOpened = false;
    bool bSupportSubmitted = false;
    bool bSupportConfirmed = false;
    bool bSupportAgreement = false;
    bool bCameraCheck = false;
    bool bMiniaturePreview = false;
    bool bMiniaturePreviewReady = false;
    int32 ChampionSheetStep = 0;
    bool bChampionSheetOpened = false;
    bool bCheckedInvalidPrintedAttack = false;
    TOptional<int32> RejectedAttackActions;
    int32 RejectedAttackKit = 0;
    int32 RejectedAttackReadyKit = 0;
    int32 RejectedAttackRolls = 0;
    double MiniatureFocusAt = 0.0;
    bool bLegendHallCheck = false;
    int32 LegendHallStep = 0;
    bool bCameraFixtureReady = false;
    double CameraDeploymentAt = 0.0;
    TOptional<bool> CameraFirstSide;
    bool CameraCapture(const TCHAR* Stage)
    {
        if (!bCameraCheck) return true;
        const FString Suffix = FString::Printf(TEXT("-Camera-%s.png"), Stage);
        const FString Local = DiceCapturePrefix + Suffix;
        const FString Peer = FPaths::GetPath(DiceCapturePrefix) / (bHost ? TEXT("Client-Dice") : TEXT("Host-Dice"));
        if (!IFileManager::Get().FileExists(*Local) && !FScreenshotRequest::IsScreenshotRequested())
            FScreenshotRequest::RequestScreenshot(Local, true, false);
        return IFileManager::Get().FileExists(*Local) && IFileManager::Get().FileExists(*(Peer + Suffix));
    }
    TWeakObjectPtr<USettingsWidget> SettingsCaptureWidget;
    double SettingsCaptureOpenedAt = 0.0;
    bool bSettingsCaptureRequested = false;
    bool bSettingsCaptureComplete = false;
    TSet<FString> RequestedDiceCaptures;
    TMap<FString, double> DiceCaptureObservedAt;
    double OverviewCaptureRequestedAt = 0.0;
    bool bOverviewScreenshotRequested = false;
    bool bValidatedTerritoryIds = false;
    bool bRequestedAttack = false;
    bool bEndedReinforcement = false;
    bool bSawPreparation = false;
    double PreparationObservedAt = 0.0;
    bool bLockedFighters = false;
    bool bSawBattle = false;
    bool bLoggedRound = false;
    bool bIssuedTacticalAttack = false;
    int32 SmokeRollBaseline = 0;
    int32 CompletedSmokeAttacks = 0;
    double NextTacticalRequest = 0.0;
    bool bReturned = false;
    double NextReturnDiagnostic = 0.0;
    bool bAcknowledged = false;
    double NextResumeRequest = 0.0;
    double PlacementStarted = 0.0;
    bool bReportedPlacementWait = false;
    bool bLoggedResume = false;
    int32 SourceTerritoryId = 0;
    int32 TargetTerritoryId = 0;
    double EarliestBattleConclusion = 0.0;
    TWeakObjectPtr<AFighterPawn> TacticalAttacker;
    TWeakObjectPtr<AFighterPawn> LastMovingFighter;
    FIntPoint LastMoveOrigin = FIntPoint(-1, -1);
    TOptional<FIntPoint> LastMoveTarget;
    TSet<FIntPoint> RejectedMoveTargets;
    TStrongObjectPtr<UNetworkMatchDiceProbe> DiceProbe;
    FString WatchedBattle;
    TSet<FString> SeenTacticalPositions;
    int32 LastTotalHealth = INDEX_NONE;
    int32 LastCompletedRollCount = 0;
    int32 LastObservedTacticalRound = 0;
    int32 LastCombatProgressRound = 0;
    bool bReportedTacticalStall = false;
    double LastTacticalProgress = 0.0;
    double TacticalStartedAt = 0.0;
    double AttackObservationDeadline = 0.0;
    uint32 ObservedAttackRequest = 0;
    FGuid ObservedActivation;
    TWeakObjectPtr<AFighterPawn> PendingRollPrompt;
    FString TacticalDecision;
    FString LastConfirmedAction;
    FString LastUnconfirmedAction;
    TWeakObjectPtr<AFighterPawn> ObservedFighter;
    FIntPoint ObservedCell;
    int32 ObservedActions = INDEX_NONE;
    FString ObservedAction;

    TOptional<TArray<FBattleMapDescriptor>> PreviousBoards;
    double LastDriverTick=0., NextSample=0.;
    bool Tick(float)
    {
        const double SampleTime=FPlatformTime::Seconds();
        const double TickGap=LastDriverTick>0. ? SampleTime-LastDriverTick : 0.;
        LastDriverTick=SampleTime;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || World->WorldType != EWorldType::Game || World->bIsTearingDown)
            {
                continue;
            }
            if (bNaturalRevolts && (SampleTime>=NextSample || TickGap>1.5)) {
                NextSample=SampleTime+2.;
                const auto* Instance=World->GetGameInstance<USkaldGameInstance>();
                const auto* Net=World->GetNetDriver();
                UE_LOG(LogTemp,Display,TEXT("[CampaignPulse] UTC=%s Time=%.3f Gap=%.3f Returns=%d Battle=%d Pending=%d Driver=%d In=%u Out=%u"),
                    *FDateTime::UtcNow().ToIso8601(),SampleTime,TickGap,NaturalReturns,
                    int32(Instance && Instance->bIsInBattleMap),int32(Instance && Instance->IsTravelPending()),
                    int32(Net!=nullptr),Net ? uint32(Net->InTotalBytes) : 0u,Net ? uint32(Net->OutTotalBytes) : 0u);
            }
            APlayerController* PC = World->GetFirstPlayerController();
            if (!PC || !PC->IsLocalController())
            {
                continue;
            }
            if (auto* Player = Cast<ASkaldPlayerController>(PC)) {
                if (auto* HUD = Player->GetHUDWidget(); HUD && HUD->DispatchBlocks()) {
                    // Discovery cards are deliberately persistent. Wait for the actual
                    // Close control, then dismiss through its normal widget delegate.
                    TArray<UWidget*> Widgets;
                    HUD->WidgetTree->GetAllWidgets(Widgets);
                    for (UWidget* Widget : Widgets) {
                        auto* Button = Cast<USkaldCouncilButton>(Widget);
                        if (!Button || Button->Command != -201 || !Button->GetIsEnabled()) continue;
                        bool bVisible = true;
                        for (UWidget* Parent = Button; Parent; Parent = Parent->GetParent()) {
                            if (!Parent->IsVisible()) { bVisible = false; break; }
                        }
                        if (!bVisible) continue;
                        if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(*FString::Printf(TEXT("Dispatch-%d"), DispatchDismissals))) return true;
                        Button->OnClicked.Broadcast();
                        ++DispatchDismissals;
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] DispatchDismissed Count=%d"), DispatchDismissals);
                        break;
                    }
                    return true;
                }
            }
            if (!ArtifactStandaloneMode.IsEmpty()) {
                if (ArtifactStandaloneMode == TEXT("AtlasRestart")) TickAtlasRestart(*World,*PC);
                else TickArtifactStandalone(*World, *PC);
                continue;
            }
            if (bHost && !DiceCapturePrefix.IsEmpty() && !bSettingsCaptureComplete)
            {
                if (!SettingsCaptureWidget.IsValid()) {
                    UClass* Class = LoadClass<USettingsWidget>(nullptr,
                        TEXT("/Game/Blueprints/UI/Skald_SettingsWidget.Skald_SettingsWidget_C"));
                    if (Class && PC->GetLocalPlayer()) {
                        auto* Menu = CreateWidget<USettingsWidget>(PC, Class);
                        if (Menu) {
                            Menu->AddToViewport(150);
                            SettingsCaptureWidget = Menu;
                            SettingsCaptureOpenedAt = FPlatformTime::Seconds();
                        }
                    }
                    if (!SettingsCaptureWidget.IsValid()) bSettingsCaptureComplete = true;
                    else return true;
                } else if (!bSettingsCaptureRequested) {
                    if (FPlatformTime::Seconds() - SettingsCaptureOpenedAt < .5 || FScreenshotRequest::IsScreenshotRequested()) return true;
                    FScreenshotRequest::RequestScreenshot(DiceCapturePrefix + TEXT("-Settings.png"), true, false);
                    bSettingsCaptureRequested = true;
                    return true;
                } else {
                    if (FScreenshotRequest::IsScreenshotRequested()) return true;
                    SettingsCaptureWidget->RemoveFromParent();
                    SettingsCaptureWidget.Reset();
                    bSettingsCaptureComplete = true;
                }
            }
            if (!DiceCapturePrefix.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested())
            {
                TArray<UUserWidget*> Views;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Views, UPhysicalDiceView::StaticClass(), true);
                for (UUserWidget* View : Views)
                {
                    if (!View || !View->IsVisible() || View->GetOwningPlayer() != PC) continue;
                    const auto* HeadingProperty = FindFProperty<FObjectProperty>(UPhysicalDiceView::StaticClass(), TEXT("Heading"));
                    const auto* Heading = HeadingProperty ? Cast<UTextBlock>(HeadingProperty->GetObjectPropertyValue_InContainer(View)) : nullptr;
                    if (!Heading) continue;
                    const FString HeadingText = Heading->GetText().ToString();
                    if (HeadingText.StartsWith(TEXT("TURN ORDER")) && !RequestedDiceCaptures.Contains(TEXT("Grouped"))) {
                        const auto* Property = FindFProperty<FObjectProperty>(UPhysicalDiceView::StaticClass(), TEXT("Contest"));
                        const auto* Row = Property ? Cast<UHorizontalBox>(Property->GetObjectPropertyValue_InContainer(View)) : nullptr;
                        if (Row && Row->GetChildrenCount() >= 2) {
                            RequestedDiceCaptures.Add(TEXT("Grouped"));
                            FScreenshotRequest::RequestScreenshot(DiceCapturePrefix + TEXT("-Grouped.png"), true, false);
                            break;
                        }
                    }
                    const bool bLive = CastChecked<UPhysicalDiceView>(View)->IsLivePresentation();
                    const auto* Game = World->GetGameInstance<USkaldGameInstance>();
                    const FString Kind = !Game || !Game->bIsInBattleMap ? TEXT("Strategic") :
                        HeadingText.StartsWith(TEXT("INITIATIVE")) || HeadingText.StartsWith(TEXT("TIE"))
                        ? TEXT("Initiative") : TEXT("Attack");
                    const double Now = FPlatformTime::Seconds();
                    const double& FirstSeen = DiceCaptureObservedAt.FindOrAdd(Kind, Now);
                    if (bLive && Kind != TEXT("Initiative") && Now - FirstSeen < .5) continue;
                    FString CaptureKind = Kind;
                    if (RequestedDiceCaptures.Contains(Kind)) {
                        if (Now - FirstSeen < 1.25) continue;
                        CaptureKind += TEXT("-Late");
                        if (RequestedDiceCaptures.Contains(CaptureKind)) continue;
                    }
                    RequestedDiceCaptures.Add(CaptureKind);
                    FScreenshotRequest::RequestScreenshot(DiceCapturePrefix + TEXT("-") + CaptureKind + TEXT(".png"), true, false);
                    break;
                }
            }
            if (!DiceCapturePrefix.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested())
            {
                auto CaptureVisible = [&](UClass* Class, const FString& Kind) {
                    if (RequestedDiceCaptures.Contains(Kind) || FScreenshotRequest::IsScreenshotRequested()) return;
                    if (Class == UAttackFeedback::StaticClass()) {
                        const auto* BattlePC = Cast<ASkaldPlayerController>(PC);
                        if (BattlePC && BattlePC->IsRollOnScreen()) return;
                    }
                    TArray<UUserWidget*> Widgets;
                    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Widgets, Class, true);
                    for (UUserWidget* Widget : Widgets) {
                        if (!IsValid(Widget) || !Widget->IsVisible() || Widget->GetOwningPlayer() != PC) continue;
                        RequestedDiceCaptures.Add(Kind);
                        FScreenshotRequest::RequestScreenshot(DiceCapturePrefix + TEXT("-") + Kind + TEXT(".png"), true, false);
                        break;
                    }
                };
                CaptureVisible(UPrepareForBattleWidget::StaticClass(), TEXT("Preparation"));
                CaptureVisible(UAttackFeedback::StaticClass(), TEXT("Feedback"));
                if (!FScreenshotRequest::IsScreenshotRequested()) {
                    const auto* BattlePC = Cast<ASkaldPlayerController>(PC);
                    if (BattlePC && !BattlePC->IsRollOnScreen()) {
                        TArray<UUserWidget*> Feedback;
                        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Feedback, UAttackFeedback::StaticClass(), true);
                        for (auto* View : Feedback) {
                            if (!View || !View->IsVisible() || !View->WidgetTree) continue;
                            TArray<UWidget*> Widgets;
                            View->WidgetTree->GetAllWidgets(Widgets);
                            for (auto* Widget : Widgets) if (auto* Label = Cast<UTextBlock>(Widget)) {
                                const FString Caption = Label->GetText().ToString();
                                const FString Kind = Caption.StartsWith(TEXT("CRITICAL HIT")) ? TEXT("Critical") :
                                    Caption.StartsWith(TEXT("HIT")) ? TEXT("Hit") : Caption == TEXT("MISS") ? TEXT("Miss") : TEXT("");
                                if (Kind.IsEmpty() || RequestedDiceCaptures.Contains(Kind)) continue;
                                RequestedDiceCaptures.Add(Kind);
                                FScreenshotRequest::RequestScreenshot(DiceCapturePrefix + TEXT("-") + Kind + TEXT(".png"), true, false);
                                break;
                            }
                            if (FScreenshotRequest::IsScreenshotRequested()) break;
                        }
                    }
                }
            }
            if ((bComplete || (bHost && !DisconnectAt.IsEmpty())) &&
                UGameplayStatics::GetCurrentLevelName(World, true) == TEXT("EndScreen"))
            {
                if (!bSawEndScreen)
                {
                    bSawEndScreen = true;
                    EndScreenObservedAt = FPlatformTime::Seconds();
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] EndScreen"));
                    if (const auto* Game = World->GetGameInstance<USkaldGameInstance>();
                        Game && Game->HasTerminalMatchResult())
                    {
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TerminalResult Winner=%d Outcome=%s"),
                            Game->GetFinalMatchWinnerId(), Game->IsFinalMatchDraw() ? TEXT("Draw") :
                            (Game->DidLocalPlayerWinMatch() ? TEXT("Victory") : TEXT("Defeat")));
                    }
                }
                else if (!bRequestedMenuReturn && FPlatformTime::Seconds() - EndScreenObservedAt >= 2.0)
                {
                    if (auto* Game = World->GetGameInstance<USkaldGameInstance>())
                    {
                        bRequestedMenuReturn = true;
                        Game->ReturnToMainMenu();
                    }
                }
                continue;
            }
            if (ALobbyPlayerController* Lobby = Cast<ALobbyPlayerController>(PC))
            {
                TickLobby(*Lobby);
            }
            else if (ASkaldPlayerController* Player = Cast<ASkaldPlayerController>(PC))
            {
                TickMatch(*Player);
            }
        }
        return true;
    }

    void TickLobby(ALobbyPlayerController& PC)
    {
        if (bSawEndScreen)
        {
            if (!bLoggedMenuReturn)
            {
                bLoggedMenuReturn = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MenuReturned"));
            }
            return;
        }
        const ALobbyGameState* State = PC.GetWorld()->GetGameState<ALobbyGameState>();
        const APlayerState* Player = PC.PlayerState;
        if (!State || !Player)
        {
            return;
        }
        if (!MenuAddress.IsEmpty() && PC.GetNetMode() == NM_Standalone) {
            if (bLeftMenuLobby && !bReturnedMenuLobby) {
                bReturnedMenuLobby = true;
                MenuStep = 0;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] GuestLobbyReturned"));
            }
            TArray<UUserWidget*> Widgets;
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Widgets, UTitleScreenWidget::StaticClass(), true);
            for (auto* Widget : Widgets) if (Widget->IsInViewport()) {
                CastChecked<UTitleScreenWidget>(Widget)->NativeOnKeyDown(FGeometry(), FKeyEvent());
                return;
            }
            if (MenuStep == 0) {
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Widgets, ULobbyMenuWidget::StaticClass(), true);
                for (auto* Widget : Widgets) if (auto* Menu = Cast<ULobbyMenuWidget>(Widget); Menu && Menu->StartButton && Menu->IsVisible()) {
                    Menu->StartButton->OnClicked.Broadcast(); ++MenuStep; return;
                }
            }
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Widgets, UStartGameWidget::StaticClass(), true);
            for (auto* Widget : Widgets) if (auto* Menu = Cast<UStartGameWidget>(Widget); Menu && Menu->IsInViewport()) {
                if (MenuStep == 1 && Menu->MultiplayerButton) {
                    Menu->MultiplayerButton->OnClicked.Broadcast(); ++MenuStep; return;
                }
                if (MenuStep == 2 && !CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("NetworkMenu"))) return;
                if (MenuStep == 2 && !bHost && Menu->JoinAddressBox && Menu->JoinButton) {
                    Menu->JoinAddressBox->SetText(FText::FromString(TEXT("invalid?host")));
                    Menu->JoinButton->OnClicked.Broadcast(); ++MenuStep; return;
                }
                if (MenuStep == 3 && !bHost && Menu->JoinAddressBox && Menu->JoinButton) {
                    if (!Menu->NetworkHint.IsValid() || !Menu->NetworkHint->GetText().ToString().Contains(TEXT("IPv4"))) return;
                    if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("InvalidAddress"))) return;
                    ++MenuStep;
                    Menu->JoinAddressBox->SetText(FText::FromString(MenuAddress));
                    Menu->JoinButton->OnClicked.Broadcast();
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] JoinMenuSubmitted"));
                    return;
                }
                if (MenuStep == 2 && bHost && Menu->HostButton) {
                    ++MenuStep; Menu->HostButton->OnClicked.Broadcast(); return;
                }
            }
            return;
        }
        const FLobbyPlayerSlot* Slot = State->GetSlot(State->FindSlotIndexForPlayer(Player->GetPlayerId()));
        if (!Slot)
        {
            return;
        }
        const ESkaldFaction Faction = ExpectedFaction();
        if (!MenuAddress.IsEmpty()) {
            TArray<UUserWidget*> Views;
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Views, ULobbySessionWidget::StaticClass(), true);
            if (Views.IsEmpty() || !Views[0]->WidgetTree) return;
            if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("LobbyArrival"))) return;
            TArray<UWidget*> Widgets;
            Views[0]->WidgetTree->GetAllWidgets(Widgets);
            TArray<USpinBox*> Counts;
            UComboBoxString* Factions = nullptr;
            UEditableTextBox* Name = nullptr;
            UButton* Ready = nullptr;
            UButton* Launch = nullptr;
            UButton* Leave = nullptr;
            for (auto* Widget : Widgets) {
                if (auto* Count = Cast<USpinBox>(Widget)) Counts.Add(Count);
                if (!Widget->IsVisible() || !Widget->GetIsEnabled()) continue;
                if (auto* Combo = Cast<UComboBoxString>(Widget)) Factions = Combo;
                if (auto* Edit = Cast<UEditableTextBox>(Widget)) Name = Edit;
                if (auto* Button = Cast<UButton>(Widget)) if (auto* Caption = Cast<UTextBlock>(Button->GetContent())) {
                    if (Caption->GetText().ToString() == TEXT("Lock In")) Ready = Button;
                    if (Caption->GetText().ToString().Contains(TEXT("Launch"))) Launch = Button;
                    if (Caption->GetText().ToString() == TEXT("Leave lobby")) Leave = Button;
                }
            }
            if (!bHost && bMenuDeparture && !bLeftMenuLobby && Leave) {
                bLeftMenuLobby = true;
                Leave->OnClicked.Broadcast();
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] GuestLobbyLeaveClicked"));
                return;
            }
            if (bHost && MenuConfigStep < 5) {
                if (Counts.Num() != 2) return;
                auto Change = [](USpinBox* Box, float Value) { Box->OnValueCommitted.Broadcast(Value,ETextCommit::OnEnter); };
                if (MenuConfigStep == 0 && State->TotalSlots == 2) { Change(Counts[0],4); ++MenuConfigStep; }
                else if (MenuConfigStep == 1 && State->TotalSlots == 4) { Change(Counts[1],2); ++MenuConfigStep; }
                else if (MenuConfigStep == 2 && State->ReservedAISlots == 2) {
                    if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("LobbyAI"))) return;
                    Change(Counts[1],0); ++MenuConfigStep;
                } else if (MenuConfigStep == 3 && State->ReservedAISlots == 0) { Change(Counts[0],2); ++MenuConfigStep; }
                else if (MenuConfigStep == 4 && State->TotalSlots == 2) {
                    ++MenuConfigStep; UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MenuConfigured"));
                }
                return;
            }
            if (FPlatformTime::Seconds() >= NextSeatDiagnostic) {
                NextSeatDiagnostic = FPlatformTime::Seconds() + 10.0;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] LobbySeat Player=%d Local=%d Name=%d Combo=%d Faction=%d Expected=%d Lock=%d Ready=%d All=%d Launch=%d"),
                    Player->GetPlayerId(), State->FindSlotIndexForPlayer(Player->GetPlayerId()), Name != nullptr,
                    Factions != nullptr, int32(Slot->Faction), int32(Faction), Ready != nullptr, Slot->bIsReady,
                    State->AreAllSlotsReady(), Launch != nullptr);
            }
            if (!bConfiguredLobby && Factions && Name) {
                Name->SetText(FText::FromString(bHost ? TEXT("Loopback Host") : TEXT("Loopback Client")));
                Name->OnTextCommitted.Broadcast(Name->GetText(), ETextCommit::OnEnter);
                Factions->SetSelectedOption(SkaldArmies::Label(Faction, StaticEnum<ESkaldFaction>()->GetNameStringByValue(int64(Faction))));
                bConfiguredLobby = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] LobbyJoined PlayerId=%d"), Player->GetPlayerId());
                return;
            }
            if (Slot->Faction == Faction && !Slot->bIsReady && Ready) {
                if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("LobbySelection"))) return;
                Ready->OnClicked.Broadcast(); return;
            }
            if (State->AreAllSlotsReady() && !bLaunchRequested) {
                if (!CouncilCapturePrefix.IsEmpty() && !CouncilScreenshot(TEXT("LobbyReady"))) return;
                if (bHost && !Launch) return;
                bLaunchRequested = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] LobbyReady"));
                if (bHost) Launch->OnClicked.Broadcast();
            }
            return;
        }
        if (!bConfiguredLobby)
        {
            PC.RequestDisplayNameUpdate(bHost ? TEXT("Loopback Host") : TEXT("Loopback Client"));
            PC.RequestFactionSelection(Faction);
            bConfiguredLobby = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] LobbyJoined PlayerId=%d"), Player->GetPlayerId());
            return;
        }
        if (Slot->Faction == Faction && !Slot->bIsReady)
        {
            PC.RequestLockIn();
        }
        if (State->AreAllSlotsReady() && !bLaunchRequested)
        {
            bLaunchRequested = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] LobbyReady"));
            if (bHost)
            {
                PC.RequestLaunch();
            }
        }
    }

    void TickTacticalBattle(ASkaldPlayerController& PC, ASkaldGameState& State, USkaldGameInstance& Game)
    {
        UGridBattleManager* Battle = Game.GridBattleManager;
        if (!bSawBattle)
        {
            const USkaldBattleLevelManager* Levels = Game.GetBattleLevelManager();
            const FS_BattlePayload& Payload = State.GetActiveBattlePayload();
            if (!Levels || !Levels->IsBattleLevelFullyReady() ||
                Payload.FromTerritoryID <= 0 || Payload.TargetTerritoryID <= 0)
            {
                return;
            }
            if (PreviousBoards.IsSet()) {
                if (auto* Manager=PC.GetTurnManager()) {
                    Manager->BattleMapEntries=PreviousBoards.GetValue();
                    PreviousBoards.Reset();
                    Manager->ForceNetUpdate();
                }
            }
            bSawBattle = true;
            UE_CLOG(bNaturalRevolts, LogTemp, Display,
                TEXT("[NetworkMatch] NaturalStart Revolt=%d Neutral=%d From=%d To=%d Sent=%d Defence=%d"),
                Payload.bRevolt, Payload.bNeutralDefence, Payload.FromTerritoryID, Payload.TargetTerritoryID,
                Payload.ArmyCountSent, Payload.DefenderArmyCount);
            if (bWarbandChain && !Payload.Marching.IsEmpty())
                for (const auto& Row : Payload.Marching)
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ChainMarch Id=%s Profile=%s HP=%d Cost=%d Kit=%d"),
                        *Row.Identity.ToString(), *Row.Profile.ToString(), Row.HP, Row.Cost, Row.Kit);
            LogTraffic(TEXT("BattleLoaded"), *PC.GetWorld());
            SourceTerritoryId = Payload.FromTerritoryID;
            TargetTerritoryId = Payload.TargetTerritoryID;
            TacticalAttackerId = Payload.AttackerPlayerID;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleLoaded From=%d To=%d"),
                SourceTerritoryId, TargetTerritoryId);
            UE_CLOG(bComplete, LogTemp, Display, TEXT("[NetworkMatch] BattleOpened Id=%s"),
                *Game.GetTravelSessionToken());
        }
        if (bTacticalArtifacts && State.GetActiveBattlePayload().bNeutralDefence && !bKitObserved) {
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It) {
                if (It->bIsAttacker || It->CarriedKit!=32 || It->ActiveKit!=32 || !It->BattleSlot) continue;
                const bool bDefender = PC.GetPlayerState<ASkaldPlayerState>() &&
                    PC.GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId()==State.GetActiveBattlePayload().DefenderPlayerID;
                if (bDefender && !TacticalCapturePrefix.IsEmpty() && (State.ArtifactPlanning & 2)) {
                    auto* HUD = PC.GetBattleHUD();
                    if (!HUD || !HUD->WidgetTree) return;
                    TArray<UWidget*> Widgets;
                    HUD->WidgetTree->GetAllWidgets(Widgets);
                    for (UWidget* Widget : Widgets) {
                        auto* Button = Cast<UButton>(Widget);
                        auto* Caption = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
                        if (!Caption || Caption->GetText().ToString()!=TEXT("Lock in") || !Button->IsVisible() || !Button->GetIsEnabled()) continue;
                        if (!KitPlanningVisibleAt) KitPlanningVisibleAt = FPlatformTime::Seconds();
                        if (FPlatformTime::Seconds() - KitPlanningVisibleAt < 2.0) return;
                        const FString Path = TacticalCapturePrefix + TEXT("-Planning.png");
                        if (!IFileManager::Get().FileExists(*Path)) {
                            if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path,true,false);
                            return;
                        }
                        Button->OnClicked.Broadcast();
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ArtifactUI PlanningConfirmed"));
                        break;
                    }
                    if (!IFileManager::Get().FileExists(*(TacticalCapturePrefix + TEXT("-Planning.png")))) return;
                } else if (bDefender) PC.ServerBattleArtifact(*It,5,0);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Carrier Site=%d Slot=%d Mask=%d"),
                    TargetTerritoryId,It->BattleSlot,It->CarriedKit);
                bKitObserved = true;
                break;
            }
        }
        if (bKitObserved && !TacticalCapturePrefix.IsEmpty() && !bKitInspectionCaptured &&
            !State.ArtifactPlanning && State.GetReplicatedBattleRound()>0 && State.GetBattleInitiativeWinner()!=ESkaldFaction::None) {
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It) {
                if (It->bIsAttacker || !(It->CarriedKit & 32) || !It->IsAlive()) continue;
                if (!bKitInspectionRequested) {
                    if (PC.IsFriendlyFighter(*It)) PC.RequestLockedInEntrySelection(*It);
                    else PC.RequestEnemyLockedInEntrySelection(*It);
                    bKitInspectionRequested = true;
                }
                auto* HUD = PC.GetBattleHUD();
                if (!HUD || !HUD->WidgetTree) return;
                TArray<UWidget*> Widgets;
                HUD->WidgetTree->GetAllWidgets(Widgets);
                const FString Path = TacticalCapturePrefix + TEXT("-Inspection.png");
                if (IFileManager::Get().FileExists(*Path)) bKitInspectionCaptured = true;
                else for (UWidget* Widget : Widgets) {
                    auto* Label = Cast<UTextBlock>(Widget);
                    if (Label && Label->IsVisible() && Label->GetText().ToString().StartsWith(TEXT("Fallbrink Pendant"))) {
                        if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path,true,false);
                        break;
                    }
                }
                // Capture must not indefinitely prevent the initiative/activation driver.
                break;
            }
        }
        if (bWarbandChain && !State.GetActiveBattlePayload().Marching.IsEmpty() && State.ArtifactPlanning) {
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It) {
                if (!It->CarriedKit || !PC.IsFriendlyFighter(*It) ||
                    !(State.ArtifactPlanning & (It->bIsAttacker ? 1 : 2))) continue;
                for (int Index=0; Index<10; ++Index) if (It->CarriedKit & (1<<Index)) {
                    PC.ServerBattleArtifact(*It,Index,0);
                    break;
                }
                break;
            }
            return;
        }
        if (bMiniaturePreview && !bMiniaturePreviewReady && SkaldArmies::Enabled())
        {
            int32 Seen = 0;
            TSet<ESkaldFaction> Sides;
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
            {
                if (!It->IsAlive()) continue;
                const FString Asset = SkaldArmies::MeshPath(It->GetFighterId());
                if (Asset.IsEmpty() || !It->DisplayMesh || !It->DisplayMesh->GetStaticMesh() ||
                    It->DisplayMesh->GetStaticMesh()->GetPathName() != Asset) return;
                if (!It->HealthWidget || It->HealthWidget->GetWidgetSpace() != EWidgetSpace::Screen ||
                    !It->HealthWidget->GetUserWidgetObject() ||
                    (It->HealthWidgetBack && It->HealthWidgetBack->IsVisible())) return;
                Sides.Add(It->Faction);
                ++Seen;
            }
            if (Seen < 2 || Sides.Num() != 2 || !Sides.Contains(ExpectedFaction())) return;
            if (FParse::Param(FCommandLine::Get(), TEXT("SkaldRuneboundOmenwood")) &&
                (!Sides.Contains(ESkaldFaction::Dwarf) || !Sides.Contains(ESkaldFaction::Elf))) return;
            int32 OtherSeat=0;
            if (SkaldChampions::Enabled() && FParse::Value(FCommandLine::Get(),
                bHost ? TEXT("SkaldTrialGuest=") : TEXT("SkaldTrialHost="), OtherSeat) &&
                !Sides.Contains(static_cast<ESkaldFaction>(OtherSeat))) return;
            bMiniaturePreviewReady = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Verified %d native tabletop bindings"), Seen);
            if (SkaldWar::Enabled())
            {
                for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
                {
                    const auto* Grid=It->GetGrid();
                    const auto Cell=It->GetCurrentCell();
                    if (!It->IsAlive() || !Grid || !Grid->IsCellInBounds(Cell)) continue;
                    const FVector Center=SkaldWar::CenterOf(Grid,Cell,It->GetFighterId());
                    const SkaldWar::FPlacement Placement(Grid,It->GetFighterId(),*It);
                    UE_LOG(LogTemp, Display, TEXT("[MeasuredField] Deployed %s side=%d anchor=%s center=%s poseXYError=%.3f clear=%d"),
                        *It->GetFighterId().ToString(), It->bIsAttacker, *Cell.ToString(), *Center.ToString(),
                        FVector::Dist2D(Center,It->GetActorLocation()), Placement.Clear(Cell,Cell));
                }
            }
        }
        if (bMiniaturePreview && !bMiniaturePreviewReady)
        {
            TArray<AFighterPawn*> Models;
            TArray<UStaticMesh*> Meshes;
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
            {
                if (!It->IsAlive() || !It->CollisionComponent) continue;
                const FName Profile=It->GetFighterId();
                const TCHAR* Path=Profile==TEXT("Human Archer") ?
                    TEXT("/Game/Skald/Fighters/Tabletop/SM_KIN_03.SM_KIN_03") :
                    Profile==TEXT("Orc Archer") ? TEXT("/Game/Skald/Fighters/Tabletop/SM_IRN_03.SM_IRN_03") : nullptr;
                if (!Path) continue;
                auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path);
                if (!Mesh) return;
                Models.Add(*It);
                Meshes.Add(Mesh);
            }
            if (Models.Num()!=2) return;
            for (int32 Index=0; Index<Models.Num(); ++Index)
            {
                auto* Fighter=Models[Index];
                for (auto* Component : TInlineComponentArray<USkeletalMeshComponent*>(Fighter))
                    Component->SetVisibility(false,false);
                if (Fighter->DisplayMesh) Fighter->DisplayMesh->SetVisibility(false,false);
                auto* Miniature=NewObject<UStaticMeshComponent>(Fighter);
                Fighter->AddInstanceComponent(Miniature);
                Miniature->SetupAttachment(Fighter->CollisionComponent);
                Miniature->SetRelativeLocation(FVector(0,0,-Fighter->CollisionComponent->GetUnscaledCapsuleHalfHeight()));
                Miniature->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Miniature->SetStaticMesh(Meshes[Index]);
                Miniature->RegisterComponent();
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TabletopMiniature Profile=%s Mesh=%s"),
                    *Fighter->GetFighterId().ToString(),*Meshes[Index]->GetName());
            }
            bMiniaturePreviewReady=true;
        }
        if (bCameraCheck && !bLoggedRound)
        {
            bool bDeployed = false;
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
                if (It->IsAlive()) { bDeployed = true; break; }
            if (!bDeployed) return;
            if (!CameraDeploymentAt) CameraDeploymentAt = FPlatformTime::Seconds();
            if (FPlatformTime::Seconds() - CameraDeploymentAt < 2.0 || !CameraCapture(TEXT("Deployment"))) return;
        }
        if (State.GetReplicatedBattleRound() < 1 || State.GetBattleInitiativeWinner() == ESkaldFaction::None)
        {
            if (bLoggedRound && (bComplete || bNaturalRevolts) && State.GetReplicatedBattleRound()>0)
                ObserveTacticalProgress(PC, State, Game, nullptr);
            if (State.BattlePhase == EBattlePhase::Deploy)
            {
                PC.ServerRequestBattleInitiative();
            }
            return;
        }
        if (!bLoggedRound)
        {
            bLoggedRound = true;
            if (bNaturalRevolts && FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchTerrain")))
                PC.ConsoleCommand(TEXT("Skald.ValidateBattlefield"),true);
            LogTraffic(TEXT("BattleRound"), *PC.GetWorld());
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleRound Round=%d Winner=%d"),
                State.GetReplicatedBattleRound(), static_cast<int32>(State.GetBattleInitiativeWinner()));
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleFate Card=%d Suppressed=%d"),
                State.BattleFate,int32(State.bSuppressArtifacts));
            if (USkaldDiceManager* Dice = Game.GetSubsystem<USkaldDiceManager>())
            {
                DiceProbe.Reset(NewObject<UNetworkMatchDiceProbe>());
                Dice->OnDiceRollCompleted.AddDynamic(DiceProbe.Get(), &UNetworkMatchDiceProbe::RecordRoll);
            }
        }
        const FS_BattlePayload& Payload = State.GetActiveBattlePayload();
        if (bCameraCheck)
        {
            if (!CameraFirstSide.IsSet()) CameraFirstSide = State.IsBattleAttackerTurn();
            if (!IFileManager::Get().FileExists(*(DiceCapturePrefix + TEXT("-Camera-Waiting.png"))))
            {
                TArray<UUserWidget*> Views;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Views, UPhysicalDiceView::StaticClass(), true);
                for (auto* View : Views)
                    if (View && View->IsVisible() && View->GetOwningPlayer() == &PC) return;
            }
            if (!CameraCapture(TEXT("Waiting"))) return;
            if (SkaldChampions::Enabled() && ChampionSheetStep < 2)
            {
                auto* HUD = PC.GetBattleHUD();
                if (!HUD) return;
                const bool bFriendlySheet = ChampionSheetStep == 0;
                const TCHAR* Stage = bFriendlySheet ? TEXT("ChampionFriendly") : TEXT("ChampionEnemy");
                if (!bChampionSheetOpened)
                {
                    for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
                    {
                        if (!It->IsAlive() || PC.IsFriendlyFighter(*It) != bFriendlySheet) continue;
                        const FString Expected=TrialProfile(bFriendlySheet ? bHost : !bHost);
                        if (!Expected.IsEmpty()) {
                            if (It->GetFighterId().ToString()!=Expected) continue;
                            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] TrialPawn Friendly=%d Profile=%s"),int32(bFriendlySheet),*Expected);
                        }
                        if (bFriendlySheet) PC.RequestLockedInEntrySelection(*It);
                        else PC.RequestEnemyLockedInEntrySelection(*It);
                        const FName Toggle(bFriendlySheet ? TEXT("ToggleFriendlySheet") : TEXT("ToggleEnemySheet"));
                        if (UFunction* Function = HUD->FindFunction(Toggle)) HUD->ProcessEvent(Function, nullptr);
                        bChampionSheetOpened = true;
                        break;
                    }
                }
                if (!bChampionSheetOpened) return;
                if (!CameraCapture(Stage)) return;
                if (UFunction* Close = HUD->FindFunction(FName(TEXT("CloseCompactSheet")))) HUD->ProcessEvent(Close, nullptr);
                bChampionSheetOpened = false;
                ++ChampionSheetStep;
                return;
            }
            if (bMiniaturePreview && !IFileManager::Get().FileExists(
                *(DiceCapturePrefix + TEXT("-Camera-MiniatureCloseup.png"))))
            {
                if (!MiniatureFocusAt)
                {
                    auto* Camera = Cast<ASkald_PlayerCharacter>(PC.GetPawn());
                    if (!Camera) return;
                    for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
                        if (It->IsAlive() && PC.IsFriendlyFighter(*It))
                        {
                            Camera->FocusCameraOnActor(*It);
                            MiniatureFocusAt = FPlatformTime::Seconds();
                            break;
                        }
                }
                if (!MiniatureFocusAt || FPlatformTime::Seconds() - MiniatureFocusAt < 2.75 ||
                    !CameraCapture(TEXT("MiniatureCloseup"))) return;
            }
            if (State.IsBattleAttackerTurn() != CameraFirstSide.GetValue())
            {
                if (!CameraCapture(TEXT("Handoff"))) return;
            }
        }
        const bool bAttacks = Payload.AttackerPlayerID ==
            PC.GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId();
        FString SupportMode;
        if (FParse::Value(FCommandLine::Get(),TEXT("SkaldSupportHUD="),SupportMode))
        {
            const bool bInspire=SupportMode==TEXT("inspire");
            AFighterPawn* Source=nullptr;
            // Explicit editor-only fixture. Seed the unlock on authority, then require
            // the real recipient flags to replicate before either seat can report success.
            const bool bWood=FParse::Param(FCommandLine::Get(),TEXT("SkaldOmenwoodSupport"));
            int32 WoodRecipients=0;
            int32 UsedSupport=0;
            int32 Recipients[2]={};
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
            {
                if (bWood && It->WoodProfile()>0) {
                    const int32 Blessing=bInspire ? SkaldWood::Song : SkaldWood::Wind;
                    const int32 Received=bInspire ? SkaldOrders::Inspired : SkaldOrders::Mended;
                    if ((It->LionFlags&Blessing) && (It->LionFlags&Received)) ++WoodRecipients;
                    if (It->HasAuthority() && It->WoodProfile()==(bInspire ? 47 : 46) && !It->ChampionAwards) {
                        It->ChampionState.Earned|=SkaldChampions::FirstBlood;
                        It->ChampionAwards=It->ChampionState.Earned;
                        It->ForceNetUpdate();
                    }
                }
                if (It->LionFlags & (bInspire ? SkaldOrders::Inspired : SkaldOrders::Mended))
                    ++Recipients[It->bIsAttacker ? 1 : 0];
                if (SkaldOrders::Role(TCHAR_TO_UTF8(*It->GetFighterId().ToString()))!=
                    (bInspire ? SkaldOrders::Kind::Inspire : SkaldOrders::Kind::Mend)) continue;
                if (It->bIsAttacker==bAttacks) Source=*It;
                UsedSupport+=int32(bool(It->LionFlags&SkaldOrders::SupportSpent));
            }
            if ((!bWood || WoodRecipients==1) && UsedSupport==2 && Recipients[0]==(bInspire ? 2 : 1) &&
                Recipients[1]==(bInspire ? 2 : 1) && !bSupportAgreement)
            {
                bSupportAgreement=true;
                if (bWood) UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] OmenwoodSupport Mode=%s Recipients=%d"),*SupportMode,WoodRecipients);
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] SupportHUDReplicated Mode=%s"),*SupportMode);
            }
            const bool bWoodSource=bWood && Source && Source->WoodProfile()>0;
            if (bWoodSource && !Source->ChampionAwards) return;
            if (!Source || bSupportConfirmed || State.IsBattleAttackerTurn()!=bAttacks ||
                FPlatformTime::Seconds()<NextTacticalRequest) return;
            NextTacticalRequest=FPlatformTime::Seconds()+.35;
            if (!Source->IsCurrentlyActive())
            {
                PC.ServerSetTacticalActivation(Source,true);
                return;
            }
            if (Source->LionFlags&SkaldOrders::SupportSpent)
            {
                bSupportConfirmed=true;
                PC.ServerSetTacticalActivation(Source,false);
                return;
            }
            auto* HUD=PC.GetBattleHUD();
            if (!HUD || bSupportSubmitted || !Source->OrderStamp.IsValid()) return;
            if (!bSupportOpened)
            {
                PC.RequestLockedInEntrySelection(Source);
                if (auto* Open=HUD->FindFunction(FName(TEXT("OpenSupportOrders")))) HUD->ProcessEvent(Open,nullptr);
                if (!HUD->IsBattleOrderPickerOpen()) return;
                if (bInspire)
                    if (auto* Second=HUD->FindFunction(FName(TEXT("NextOrderSecond")))) HUD->ProcessEvent(Second,nullptr);
                if (auto* EndTurn=HUD->FindFunction(FName(TEXT("HandleEndTurnPressed"))))
                    HUD->ProcessEvent(EndTurn,nullptr);
                bSupportOpened=true;
                return;
            }
            const FString Screenshot=DiceCapturePrefix+TEXT("-Support.png");
            if (!IFileManager::Get().FileExists(*Screenshot))
            {
                if (!FScreenshotRequest::IsScreenshotRequested())
                    FScreenshotRequest::RequestScreenshot(Screenshot,true,false);
                return;
            }
            const FName Submit(bWoodSource && bInspire ? TEXT("EnhanceOrder") : TEXT("ConfirmOrder"));
            if (auto* Confirm=HUD->FindFunction(Submit))
            {
                HUD->ProcessEvent(Confirm,nullptr);
                bSupportSubmitted=true;
            }
            return;
        }
        const bool bPlayToConclusion = bComplete || bNaturalRevolts || !MarchProbe.Prefix.IsEmpty();
        AFighterPawn* LocalFighter = nullptr;
        for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
        {
            if (It->IsAlive() && It->bIsAttacker == bAttacks &&
                (!bPlayToConclusion || It->IsCurrentlyActive() || !It->HasActivatedThisRound()))
            {
                LocalFighter = *It;
                if (!bPlayToConclusion || It->IsCurrentlyActive())
                {
                    break;
                }
            }
        }

        if (bWithdrawalRun && NaturalReturns==2 && !bWithdrawalIssued && LocalFighter &&
            !LocalFighter->IsCurrentlyActive() && !WithdrawalPawn.IsValid()) {
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It) {
                if (!It->IsAlive() || It->bIsAttacker!=bAttacks || It->HasActivatedThisRound()) continue;
                if (!bAttacks && It->Stats.ArmyCost<LocalFighter->Stats.ArmyCost) LocalFighter=*It;
                if (bAttacks && It->Stats.Health<It->GetMaxHealth() &&
                    LocalFighter->Stats.Health>=LocalFighter->GetMaxHealth()) LocalFighter=*It;
            }
        }
        if (bPlayToConclusion)
        {
            ObserveTacticalProgress(PC, State, Game, LocalFighter);
            if (!bReportedTacticalStall && LocalFighter && State.IsBattleAttackerTurn() == bAttacks &&
                FPlatformTime::Seconds() >= NextTacticalRequest)
            {
                // The remote pawn does not replicate bAwaitingPhysicalAttackRoll.
                // An AP decrement confirms submission, not completion. Don't issue
                // another order (including withdrawal) during the live dice view.
                // Progress observation and the existing watchdog still run above.
                if (PC.IsRollOnScreen())
                {
                    TacticalDecision = TEXT("wait for displayed roll to finish");
                    return;
                }
                NextTacticalRequest = FPlatformTime::Seconds() + 0.75;
                // The local prompt precedes the replicated dice scene. Answer
                // the current fighter's prompt instead of spending another AP.
                // The HUD retains its attacker during the results presentation.
                // Only one prompt response belongs to each submitted attack.
                if (const auto* HUD = PC.GetBattleHUD(); PendingRollPrompt.Get() == LocalFighter &&
                    HUD && HUD->IsManualAttackRollPromptActive() &&
                    HUD->GetManualAttackRollAttacker() == LocalFighter)
                {
                    PendingRollPrompt.Reset();
                    TacticalDecision = TEXT("answer active fighter's manual roll prompt");
                    PC.ServerTriggerManualAttackRoll(LocalFighter);
                    return;
                }
                if (!TickWithdrawal(PC,*LocalFighter)) TickCompleteTactical(PC, *LocalFighter);
            }
            return;
        }

        const bool bClashProbe = FParse::Param(FCommandLine::Get(), TEXT("SkaldCaptureClash")) ||
            FParse::Param(FCommandLine::Get(), TEXT("SkaldDeclineClash")) ||
            FParse::Param(FCommandLine::Get(), TEXT("SkaldTimeoutClash"));
        if (LocalFighter && State.IsBattleAttackerTurn() == bAttacks &&
            FPlatformTime::Seconds() >= NextTacticalRequest)
        {
            NextTacticalRequest = FPlatformTime::Seconds() + 1.0;
            if (!LocalFighter->IsCurrentlyActive() && !LocalFighter->HasActivatedThisRound())
            {
                PC.ServerSetTacticalActivation(LocalFighter, true);
            }
            else if ((bClashProbe || DisconnectAt==TEXT("clash")) && LocalFighter->IsAwaitingPhysicalAttackRoll())
            {
                PC.ServerTriggerManualAttackRoll(LocalFighter);
            }
            else if ((bCameraCheck || DisconnectAt==TEXT("clash")) && LocalFighter->IsCurrentlyActive() &&
                     LocalFighter->GetActionsRemaining() == 0 && !LocalFighter->IsResolvingQueuedAttack())
            {
                PC.ServerSetTacticalActivation(LocalFighter, false);
            }
            else if (LocalFighter->IsCurrentlyActive() &&
                     LocalFighter->GetActionsRemaining() > 0 &&
                     (bObserveSync || DisconnectAt==TEXT("clash") || LocalFighter->GetActionsRemaining() == 2) &&
                     !LocalFighter->IsResolvingQueuedAttack())
            {
                if (SkaldWar::Enabled() && !bCheckedInvalidPrintedAttack)
                {
                    if (!RejectedAttackActions.IsSet())
                    {
                        RejectedAttackActions = LocalFighter->GetActionsRemaining();
                        RejectedAttackKit = LocalFighter->CarriedKit;
                        RejectedAttackReadyKit = LocalFighter->ReadyKit();
                        RejectedAttackRolls = DiceProbe.IsValid() ? DiceProbe->GetCompletedRollCount() : 0;
                        PC.ServerExecuteTacticalCommand(LocalFighter, EBattleCommandMode::Attack,
                                                        LocalFighter->GetCurrentCell(), LocalFighter);
                        return;
                    }
                    const int32 Rolls = DiceProbe.IsValid() ? DiceProbe->GetCompletedRollCount() : 0;
                    if (LocalFighter->GetActionsRemaining() != RejectedAttackActions.GetValue() ||
                        LocalFighter->CarriedKit != RejectedAttackKit || LocalFighter->ReadyKit() != RejectedAttackReadyKit ||
                        Rolls != RejectedAttackRolls)
                    {
                        UE_LOG(LogTemp, Error, TEXT("[ArtOfWar] Invalid attack changed action, roll, or kit state"));
                        return;
                    }
                    bCheckedInvalidPrintedAttack = true;
                    UE_LOG(LogTemp, Display, TEXT("[ArtOfWar] Invalid self attack preserved actions, rolls and kit"));
                }
                for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
                {
                    if (It->bIsAttacker != bAttacks &&
                        LocalFighter->PreviewBasicAttack(*It).Block == ESkaldTacticalBlock::None)
                    {
                        PC.ServerExecuteTacticalCommand(LocalFighter, EBattleCommandMode::Attack,
                                                        It->GetCurrentCell(), *It);
                        break;
                    }
                }
            }
        }

        if (bPlayToConclusion || !bHost || !Battle || Battle->HasBroadcastBattleConclusion())
        {
            return;
        }
        if (bIssuedTacticalAttack)
        {
            if (bClashProbe || DisconnectAt==TEXT("clash"))
            {
                if (auto* Active = Battle->GetActiveFighter(); Active && Active->IsResolvingQueuedAttack())
                {
                    if (Active->IsAwaitingPhysicalAttackRoll())
                        Active->TriggerManualAttackRoll();
                    return;
                }
            }
            if (AFighterPawn* Attacker = TacticalAttacker.Get())
            {
                if (Attacker->IsResolvingQueuedAttack())
                {
                    Attacker->TriggerManualAttackRoll();
                    return;
                }
                if (Battle->IsAwaitingAttackPresentation()) return;
                const int32 ResolvedAttacks = DiceProbe.IsValid() ? DiceProbe->GetCompletedRollCount() - SmokeRollBaseline : 0;
                if (ResolvedAttacks > CompletedSmokeAttacks)
                {
                    CompletedSmokeAttacks = ResolvedAttacks;
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AttackPresentationCompleted Count=%d Actions=%d"),
                        CompletedSmokeAttacks, Attacker->GetActionsRemaining());
                }
                if (DisconnectAt==TEXT("clash")) return;
                const int32 RequiredAttacks = bClashProbe ? 4 : bObserveSync ? 2 : 1;
                if (CompletedSmokeAttacks >= RequiredAttacks && FPlatformTime::Seconds() >= EarliestBattleConclusion)
                {
                    if (bCameraCheck && State.IsBattleAttackerTurn() == CameraFirstSide.GetValue()) return;
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ForcedBattleEnd"));
                    Battle->EndBattle();
                }
            }
            return;
        }

        AFighterPawn* Attacker = Battle->GetActiveFighter();
        if (!Attacker)
        {
            return;
        }
        if (Attacker->IsResolvingQueuedAttack())
        {
            bIssuedTacticalAttack = true;
            SmokeRollBaseline = DiceProbe.IsValid() ? DiceProbe->GetCompletedRollCount() : 0;
            TacticalAttacker = Attacker;
            EarliestBattleConclusion = FPlatformTime::Seconds() + 6.0;
            Attacker->TriggerManualAttackRoll();
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TacticalAttackStarted Side=%s"),
                Attacker->bIsAttacker ? TEXT("attacker") : TEXT("defender"));
            if (const auto* Grid = Attacker->GetGrid(); SkaldWar::Enabled() && Grid)
            {
                const FVector Dimensions = Attacker->DisplayMesh ? Attacker->DisplayMesh->Bounds.BoxExtent * 2 : FVector::ZeroVector;
                UE_LOG(LogTemp, Display, TEXT("[ArtOfWar] LiveGrid %dx%dx%d pitch=%.2f cm fighter=%s mesh bounds=%s cm anchor=%s"),
                    Grid->GetWidth(), Grid->GetLength(), Grid->GetHeight(), Grid->GetCellSize(),
                    *Attacker->GetFighterId().ToString(), *Dimensions.ToString(),
                    *Grid->GridToWorld(Attacker->GetCurrentCell()).ToString());
            }
            return;
        }

        for (AFighterPawn* Defender : Battle->GetInitiativeOrderSnapshot())
        {
            if (!Defender || !Defender->IsAlive() || Defender->bIsAttacker == Attacker->bIsAttacker)
            {
                continue;
            }
            if (Attacker->PreviewBasicAttack(Defender).Block != ESkaldTacticalBlock::None)
            {
                // Place the test fighters within reach so this scenario does not
                // depend on the distance between the map's random spawn cells.
                const FIntPoint Cell = Defender->GetCurrentCell();
                TArray<FIntPoint> Candidates = {Cell + FIntPoint(1, 0), Cell + FIntPoint(-1, 0),
                    Cell + FIntPoint(0, 1), Cell + FIntPoint(0, -1), Cell + FIntPoint(1, 1),
                    Cell + FIntPoint(-1, 1), Cell + FIntPoint(1, -1), Cell + FIntPoint(-1, -1)};
                if (SkaldWar::Enabled())
                {
                    // Wider footprints and spear reach can permit anchors past
                    // the neighboring cell, particularly beside stepped terrain.
                    for (int32 X = -2; X <= 2; ++X)
                        for (int32 Y = -2; Y <= 2; ++Y)
                            if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) == 2)
                                Candidates.Add(Cell + FIntPoint(X, Y));
                }
                for (const FIntPoint& Position : Candidates)
                {
                    if (SkaldWar::Enabled() &&
                        !SkaldWar::Resolve(Attacker, Defender, Position, Attacker->EngagedAt(Position)).Legal())
                        continue;
                    if (Attacker->TryForceMoveToCell(Position) &&
                        Attacker->PreviewBasicAttack(Defender).Block == ESkaldTacticalBlock::None)
                    {
                        break;
                    }
                }
            }
            return;
        }
    }

    void ObserveTacticalProgress(ASkaldPlayerController& PC, ASkaldGameState& State,
                                 USkaldGameInstance& Game, AFighterPawn* Fighter)
    {
        const double Now = FPlatformTime::Seconds();
        const FString Token = Game.GetTravelSessionToken();
        if (WatchedBattle != Token || TacticalStartedAt == 0.0)
        {
            WatchedBattle = Token;
            TacticalStartedAt = LastTacticalProgress = Now;
            SeenTacticalPositions.Reset();
            LastTotalHealth = INDEX_NONE;
            LastCompletedRollCount = 0;
            LastObservedTacticalRound = LastCombatProgressRound = State.GetReplicatedBattleRound();
            bReportedTacticalStall = false;
            ObservedFighter.Reset();
            LastMovingFighter.Reset();
            LastMoveTarget.Reset();
            RejectedMoveTargets.Reset();
            TacticalDecision.Reset();
            LastConfirmedAction.Reset();
            LastUnconfirmedAction.Reset();
        }
        const int32 Round = State.GetReplicatedBattleRound();
        if (Round != LastObservedTacticalRound) {
            // A refusal only describes the last board state.
            RejectedMoveTargets.Reset();
            LastMoveTarget.Reset();
            LastObservedTacticalRound = Round;
            LastTacticalProgress = Now;
        }
        const UNetworkMatchDiceProbe* Probe = DiceProbe.Get();
        const int32 CompletedRollCount = Probe ? Probe->GetCompletedRollCount() : 0;
        if (CompletedRollCount != LastCompletedRollCount)
        {
            LastCompletedRollCount = CompletedRollCount;
            // Initiative results are real authoritative progress too. The
            // separate round-based combat check still catches idle cycles.
            LastTacticalProgress = Now;
        }
        if (AFighterPawn* Observed = ObservedFighter.Get())
        {
            const bool Attack = ObservedAction.StartsWith(TEXT("attack"));
            if (Attack && (Observed->OrderStamp != ObservedActivation ||
                !Observed->IsCurrentlyActive()))
            {
                ObservedFighter.Reset();
            }
            else if (Observed->GetCurrentCell() != ObservedCell ||
                Observed->GetActionsRemaining() < ObservedActions)
            {
                LastConfirmedAction = ObservedAction;
                if (ObservedAction.StartsWith(TEXT("attack")))
                {
                    LastCombatProgressRound = Round;
                    LastTacticalProgress = Now;
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TacticalAttackStarted %s"), *ObservedAction);
                }
                ObservedFighter.Reset();
            }
        }

        int32 TotalHealth = 0;
        TArray<FString> Positions;
        TArray<FString> Details;
        for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
        {
            if (!It->IsAlive())
            {
                continue;
            }
            const FIntPoint Cell = It->GetCurrentCell();
            TotalHealth += It->Stats.Health;
            Positions.Add(FString::Printf(TEXT("%s:%d:%d"), *It->GetName(), Cell.X, Cell.Y));
            Details.Add(FString::Printf(TEXT("%s[%d,%d hp=%d ap=%d move=%d rolling=%d moving=%d]"),
                *It->GetName(), Cell.X, Cell.Y, It->Stats.Health, It->GetActionsRemaining(),
                It->Stats.Movement, It->IsAwaitingPhysicalAttackRoll(), It->IsMoving()));
        }
        Positions.Sort();
        const FString PositionKey = FString::Join(Positions, TEXT(";"));
        if (TotalHealth != LastTotalHealth)
        {
            LastTotalHealth = TotalHealth;
            SeenTacticalPositions.Reset();
            LastTacticalProgress = Now;
            LastCombatProgressRound = Round;
        }
        if (!SeenTacticalPositions.Contains(PositionKey))
        {
            SeenTacticalPositions.Add(PositionKey);
            LastTacticalProgress = Now;
            LastCombatProgressRound = Round;
        }
        const bool bIdleRounds = Round - LastCombatProgressRound >= 4;
        if (!bReportedTacticalStall && (Now - LastTacticalProgress >= 55.0 || bIdleRounds))
        {
            bReportedTacticalStall = true;
            const ATurnManager* Turns = PC.GetTurnManager();
            const USkaldDiceManager* Dice = Game.GetSubsystem<USkaldDiceManager>();
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TacticalStall Battle=%s Stage=%d Phase=%d Round=%d Player=%d Fighter=%s Rolling=%d Elapsed=%.1f Idle=%.1f LastCombatRound=%d Decision=%s Confirmed=%s Unconfirmed=%s Units=%s"),
                *Token, static_cast<int32>(State.BattlePhase),
                Turns ? static_cast<int32>(Turns->GetCurrentPhase()) : INDEX_NONE,
                State.GetReplicatedBattleRound(), State.ActivePlayerId, *GetNameSafe(Fighter),
                Dice && Dice->HasActiveRolls(), Now - TacticalStartedAt, Now - LastTacticalProgress, LastCombatProgressRound,
                *TacticalDecision, *LastConfirmedAction, *LastUnconfirmedAction,
                *FString::Join(Details, TEXT(";")));
        }
    }

    bool TickWithdrawal(ASkaldPlayerController& PC, AFighterPawn& Fighter)
    {
        if (!bWithdrawalRun || NaturalReturns!=2 || bWithdrawalIssued ||
            !Fighter.IsCurrentlyActive() || Fighter.GetActionsRemaining()<=0 || Fighter.IsMoving() ||
            Fighter.IsResolvingQueuedAttack() || Fighter.IsAwaitingPhysicalAttackRoll()) return false;
        if (WithdrawalPawn.IsValid() && WithdrawalPawn.Get()!=&Fighter) return false;
        WithdrawalPawn=&Fighter;
        const auto Here=Fighter.GetCurrentCell();
        if (!bWithdrawalProbe && !Fighter.AtBattleEdge()) {
            bWithdrawalProbe=true;
            PC.ServerExecuteTacticalCommand(&Fighter, EBattleCommandMode::Withdraw,Here,nullptr);
            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WithdrawalInvalid interior"));
            for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It) {
                if (It->bIsAttacker!=Fighter.bIsAttacker && It->IsAlive()) {
                    PC.ServerExecuteTacticalCommand(*It,EBattleCommandMode::Withdraw,It->GetCurrentCell(),nullptr);
                    UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WithdrawalInvalid enemy"));
                    break;
                }
            }
            return true;
        }
        if (Fighter.AtBattleEdge() && Fighter.CanBreakAway()) {
            const FString Path=TacticalCapturePrefix+TEXT("-WithdrawalEdge.png");
            if (!TacticalCapturePrefix.IsEmpty() && !IFileManager::Get().FileExists(*Path)) {
                if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path,true,false);
                return true;
            }
            bWithdrawalIssued=true;
            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WithdrawalRequest Attack=%d Cost=%d Cell=%s HP=%d"),
                Fighter.bIsAttacker,Fighter.Stats.ArmyCost,*Here.ToString(),Fighter.Stats.Health);
            auto* HUD=PC.GetBattleHUD();
            const auto* Property=FindFProperty<FObjectProperty>(UBattleHUDWidget::StaticClass(),TEXT("WithdrawCommand"));
            auto* Button=HUD && Property ? Cast<UButton>(Property->GetObjectPropertyValue_InContainer(HUD)) : nullptr;
            if (!TacticalCapturePrefix.IsEmpty() && Button && Button->IsVisible() && Button->GetIsEnabled()) {
                Button->OnClicked.Broadcast();
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WithdrawalUI clicked"));
            } else PC.ServerExecuteTacticalCommand(&Fighter,EBattleCommandMode::Withdraw,Here,nullptr);
            PC.ServerExecuteTacticalCommand(&Fighter,EBattleCommandMode::Withdraw,Here,nullptr);
            return true;
        }
        if (!Fighter.CanBreakAway()) return false;
        auto* Grid=Fighter.GetGrid();
        if (!Grid) return false;
        if (LastMovingFighter.Get()!=&Fighter || LastMoveOrigin!=Here) {
            LastMovingFighter=&Fighter;
            LastMoveOrigin=Here;
            LastMoveTarget.Reset();
            RejectedMoveTargets.Reset();
        } else if (LastMoveTarget.IsSet()) {
            RejectedMoveTargets.Add(LastMoveTarget.GetValue());
            LastMoveTarget.Reset();
        }
        auto Score=[&](const FIntPoint& Anchor) {
            if (SkaldWar::Enabled() && SkaldWar::AtEdge(Grid,Fighter.GetFighterId(),Anchor)) return 0;
            int32 Distance=MAX_int32;
            for (const auto& Cell : Fighter.GetOccupiedCells(Anchor))
                Distance=FMath::Min(Distance,FMath::Min(FMath::Min(Cell.X,Grid->GetWidth()-1-Cell.X),
                    FMath::Min(Cell.Y,Grid->GetLength()-1-Cell.Y)));
            return Distance;
        };
        FIntPoint Best=Here;
        int32 BestScore=Score(Here);
        const int32 Move=SkaldWar::Enabled() ? Fighter.NormalAllowance() : Fighter.Stats.Movement;
        for (int Y=-Move; Y<=Move; ++Y) for (int X=-Move; X<=Move; ++X) {
            const FIntPoint Candidate=Here+FIntPoint(X,Y);
            if (!RejectedMoveTargets.Contains(Candidate) && Score(Candidate)<BestScore && Fighter.CanPreviewAutomationMove(Candidate)) {
                Best=Candidate;
                BestScore=Score(Candidate);
            }
        }
        if (Best==Here) return false;
        LastMoveTarget=Best;
        PC.ServerExecuteTacticalCommand(&Fighter,EBattleCommandMode::Move,Best,nullptr);
        return true;
    }

    void TickCompleteTactical(ASkaldPlayerController& PC, AFighterPawn& Fighter)
    {
        if (!Fighter.IsCurrentlyActive())
        {
            if (!Fighter.HasActivatedThisRound())
            {
                TacticalDecision = TEXT("request activation");
                PC.ServerSetTacticalActivation(&Fighter, true);
            }
            return;
        }

        const double Now = FPlatformTime::Seconds();
        const FIntPoint Here = Fighter.GetCurrentCell();
        const int32 Actions = Fighter.GetActionsRemaining();
        if (Fighter.IsAwaitingPhysicalAttackRoll() || Fighter.IsResolvingQueuedAttack() ||
            (ObservedFighter.Get() == &Fighter && ObservedAction.StartsWith(TEXT("attack")) &&
             Actions < ObservedActions))
        {
            TacticalDecision = TEXT("wait for authoritative attack resolution");
            PC.ServerTriggerManualAttackRoll(&Fighter);
            return;
        }
        if (Fighter.IsMoving())
        {
            TacticalDecision = TEXT("wait for movement");
            return;
        }
        if (Actions <= 0)
        {
            TacticalDecision = TEXT("finish exhausted activation");
            PC.ServerTriggerManualAttackRoll(&Fighter);
            PC.ServerSetTacticalActivation(&Fighter, false);
            return;
        }

        if (LastMovingFighter.Get() != &Fighter || LastMoveOrigin != Here)
        {
            LastMovingFighter = &Fighter;
            LastMoveOrigin = Here;
            LastMoveTarget.Reset();
            RejectedMoveTargets.Reset();
        }
        if (LastMoveTarget.IsSet())
        {
            RejectedMoveTargets.Add(LastMoveTarget.GetValue());
            LastUnconfirmedAction = FString::Printf(TEXT("move %s target=%s ap=%d movement=%d no position change; try another legal cell"),
                *Fighter.GetName(), *LastMoveTarget.GetValue().ToString(), Actions, Fighter.Stats.Movement);
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TacticalUnconfirmed %s"), *LastUnconfirmedAction);
            LastMoveTarget.Reset();
        }

        TArray<AFighterPawn*> Enemies;
        for (TActorIterator<AFighterPawn> It(PC.GetWorld()); It; ++It)
        {
            if (!It->IsAlive() || It->bIsAttacker == Fighter.bIsAttacker)
            {
                continue;
            }
            Enemies.Add(*It);
            if (Fighter.PreviewBasicAttack(*It).Block != ESkaldTacticalBlock::None)
            {
                continue;
            }
            if (ObservedFighter.Get() == &Fighter && ObservedAction.StartsWith(TEXT("attack")) &&
                ObservedActions == Actions)
            {
                const FName Receipt = PC.GetAttackReceipt(ObservedAttackRequest);
                if (Receipt == TEXT("Ready"))
                {
                    ObservedFighter.Reset();
                    TacticalDecision = TEXT("presentation drained, recheck attack next tick");
                    return;
                }
                PC.ServerTriggerManualAttackRoll(&Fighter);
                if (Now < AttackObservationDeadline)
                {
                    TacticalDecision = TEXT("wait for attack acknowledgement");
                    return;
                }
                LastUnconfirmedAction = ObservedAction + FString::Printf(
                    TEXT(" request=%u receipt=%s no action consumed; finish activation"),
                    ObservedAttackRequest, *Receipt.ToString());
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TacticalUnconfirmed %s"), *LastUnconfirmedAction);
                ObservedFighter.Reset();
                PC.ServerSetTacticalActivation(&Fighter, false);
                return;
            }
            ObserveCommand(Fighter, FString::Printf(TEXT("attack %s target=%s ap=%d"), *Fighter.GetName(),
                *It->GetName(), Actions));
            AttackObservationDeadline = Now + 3.0;
            PendingRollPrompt = &Fighter;
            ObservedActivation = Fighter.OrderStamp;
            PC.ServerExecuteTacticalCommand(&Fighter, EBattleCommandMode::Attack, It->GetCurrentCell(), *It);
            ObservedAttackRequest = PC.GetLastAttackRequest();
            return;
        }

        FIntPoint Best = Here;
        if (SkaldWar::Enabled() && SkaldChampions::Enabled())
        {
            MarchProbe.PrepareApproach();
            Best = SkaldWar::Approach(Fighter, &RejectedMoveTargets);
        }
        else if (UGridOverlayComponent* Grid = Fighter.GetGrid(); Grid && !Enemies.IsEmpty())
        {
            int32 BestScore = MAX_int32;
            const int32 Range = Fighter.Stats.AttackRange;
            const int32 Budget = FMath::Max(0, SkaldWar::Enabled() ? Fighter.FateMovement() : Fighter.Stats.Movement);
            const TArray<FIntPoint> CurrentFootprint = Fighter.GetOccupiedCells();
            TSet<FIntPoint> Walkable;
            TMap<FIntPoint, int32> RouteToAttack;
            TArray<FIntPoint> Frontier;
            const bool bMeasured = SkaldWar::Enabled();
            const SkaldWar::FPlacement Field(Grid,Fighter.GetFighterId(),&Fighter);
            for (int32 Y = 0; Y < Grid->GetLength(); ++Y)
            {
                for (int32 X = 0; X < Grid->GetWidth(); ++X)
                {
                    const FIntPoint Anchor(X, Y);
                    const auto Footprint = Fighter.GetOccupiedCells(Anchor);
                    if (Footprint.IsEmpty() || Footprint.ContainsByPredicate([&](const FIntPoint& Cell) {
                        return !Grid->IsCellInBounds(Cell) || Grid->IsObscured(Cell) ||
                            (Grid->IsOccupied(Cell) && !CurrentFootprint.Contains(Cell));
                    }))
                    {
                        continue;
                    }
                    if (!Field.Clear(Anchor,Anchor)) continue;
                    Walkable.Add(Anchor);
                    if (Enemies.ContainsByPredicate([&](const AFighterPawn* Enemy) {
                        if (bMeasured)
                            return SkaldWar::Resolve(&Fighter, Enemy, Anchor, Fighter.EngagedAt(Anchor)).Legal();
                        const auto TargetCells = Enemy->GetOccupiedCells();
                        return Footprint.ContainsByPredicate([&](const FIntPoint& From) {
                            return TargetCells.ContainsByPredicate([&](const FIntPoint& To) {
                                const int32 Distance = FMath::Max(FMath::Abs(From.X - To.X), FMath::Abs(From.Y - To.Y));
                                return Distance <= Range && Grid->HasLineOfSight(From, To);
                            });
                        });
                    }))
                    {
                        RouteToAttack.Add(Anchor, 0);
                        Frontier.Add(Anchor);
                    }
                }
            }
            const FIntPoint Directions[] = {FIntPoint(1, 0), FIntPoint(-1, 0),
                FIntPoint(0, 1), FIntPoint(0, -1), FIntPoint(1, 1), FIntPoint(1, -1),
                FIntPoint(-1, 1), FIntPoint(-1, -1)};
            const bool IgnoreTerrain=bMeasured && !!(Fighter.ReadyKit() & SkaldKit::Pendant);
            // Relax reverse edges using the cost of the forward step. An expensive
            // diagonal or difficult tile can be reached more cheaply later.
            // Build the reverse route through plausible transitions. Validate
            // the actual move again using the fighter's full path rules below.
            for (int32 Index = 0; Index < Frontier.Num(); ++Index)
            {
                const FIntPoint From = Frontier[Index];
                for (int32 Direction = 0; Direction < (bMeasured ? UE_ARRAY_COUNT(Directions) : 4); ++Direction)
                {
                    const FIntPoint Offset = Directions[Direction];
                    const FIntPoint Neighbor = From + Offset;
                    if (Walkable.Contains(Neighbor) && (bMeasured || !RouteToAttack.Contains(Neighbor)))
                    {
                        const bool bBlockedCorner = Offset.X && Offset.Y &&
                            (!Walkable.Contains(From + FIntPoint(Offset.X, 0)) ||
                             !Walkable.Contains(From + FIntPoint(0, Offset.Y)));
                        if (bMeasured && (bBlockedCorner || !Field.Clear(Neighbor,From,true) || !Grid->CanTraverseVertical(Neighbor, From)))
                            continue;
                        const int32 Cost=RouteToAttack.FindChecked(From)+(bMeasured ?
                            SkaldWar::Step(&Fighter,Grid,Neighbor,From,IgnoreTerrain) : 1);
                        if (const auto* Old=RouteToAttack.Find(Neighbor); Old && *Old<=Cost) continue;
                        if (bMeasured && Fighter.StopsAtContact(Neighbor)) continue;
                        RouteToAttack.Add(Neighbor,Cost);
                        Frontier.Add(Neighbor);
                    }
                }
            }
            if (const int32* CurrentRoute = RouteToAttack.Find(Here); bMeasured && CurrentRoute)
                BestScore = *CurrentRoute;
            const int32 PriorScore=BestScore;
            for (int32 Y = -Budget; Y <= Budget; ++Y)
            {
                for (int32 X = -Budget; X <= Budget; ++X)
                {
                    const FIntPoint Cell = Here + FIntPoint(X, Y);
                    if (RejectedMoveTargets.Contains(Cell) || !Fighter.CanPreviewAutomationMove(Cell))
                    {
                        continue;
                    }
                    const int32* Route = RouteToAttack.Find(Cell);
                    const int32 Score = Route ? *Route : MAX_int32;
                    if (Score < BestScore)
                    {
                        BestScore = Score;
                        Best = Cell;
                    }
                }
            }
            if (bMeasured)
                UE_LOG(LogTemp,Display,TEXT("[ClashRoute] Unit=%s From=%s To=%s Before=%d After=%d Rejected=%d"),
                    *Fighter.GetName(),*Here.ToString(),*Best.ToString(),PriorScore,BestScore,RejectedMoveTargets.Num());
        }

        if (Best != Here)
        {
            if (MarchProbe.Preview(PC,Fighter,Best)) return;
            LastMoveTarget = Best;
            ObserveCommand(Fighter, FString::Printf(TEXT("move %s target=%s ap=%d"), *Fighter.GetName(),
                *Best.ToString(), Actions));
            PC.ServerExecuteTacticalCommand(&Fighter, EBattleCommandMode::Move, Best, nullptr);
            return;
        }
        TacticalDecision = Fighter.GetGrid() ? TEXT("no verified approach or attack; finish activation")
                                             : TEXT("no visible tactical grid; finish activation");
        PC.ServerSetTacticalActivation(&Fighter, false);
    }

    void ObserveCommand(AFighterPawn& Fighter, FString Action)
    {
        ObservedFighter = &Fighter;
        ObservedActions = Fighter.GetActionsRemaining();
        ObservedCell = Fighter.GetCurrentCell();
        TacticalDecision = Action;
        ObservedAction = MoveTemp(Action);
    }

    void LogTraffic(const TCHAR* Stage, UWorld& World) const
    {
        if (const UNetDriver* Driver = World.GetNetDriver(); bObserveSync && Driver)
        {
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Traffic Stage=%s InBytes=%u OutBytes=%u"),
                Stage, Driver->InTotalBytes, Driver->OutTotalBytes);
        }
    }

    void LogWorldCheckpoint(const TCHAR* Event, const ASkaldGameState& State, const AWorldMap& Map)
    {
        TArray<FString> TerritoryValues;
        TArray<FString> PlayerValues;
        for (const ATerritory* Territory : Map.Territories)
        {
            if (Territory)
            {
                TerritoryValues.Add(FString::Printf(TEXT("%d:%d:%d:%d:%d:%d"), Territory->TerritoryID,
                    Territory->OwningPlayer ? Territory->OwningPlayer->GetStablePlayerId() : INDEX_NONE,
                    Territory->ArmyUnits, Territory->bIsCapital, Territory->BuiltSiegeID, Territory->bHasTreasure));
            }
        }
        for (const ASkaldPlayerState* PS : State.Players)
        {
            if (PS)
            {
                PlayerValues.Add(FString::Printf(TEXT("%d:%d:%d:%d:%d"), PS->GetStablePlayerId(),
                    PS->Resources, PS->DeployableUnits, PS->IsEliminated, static_cast<int32>(PS->Faction)));
            }
        }
        TerritoryValues.Sort();
        PlayerValues.Sort();
        const FString Order = FString::JoinBy(State.OverviewTurnOrder, TEXT(","), [](int32 Id) {
            return FString::FromInt(Id);
        });
        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] %s Active=%d Turn=%d Order=%s Players=%s Territories=%s"),
            Event, State.ActivePlayerId, State.OverviewTurnNumber, *Order,
            *FString::Join(PlayerValues, TEXT(",")), *FString::Join(TerritoryValues, TEXT(",")));
    }

    void TickReturn(ASkaldPlayerController& PC, ASkaldGameState& State, ATurnManager& Turns)
    {
        if (!bReturned)
        {
            const bool bLogWait = FPlatformTime::Seconds() >= NextReturnDiagnostic;
            if (bLogWait)
            {
                NextReturnDiagnostic = FPlatformTime::Seconds() + 5.0;
            }
            for (TActorIterator<AWorldMap> Map(PC.GetWorld()); Map; ++Map)
            {
                const ATerritory* Source = Map->GetTerritoryById(SourceTerritoryId);
                const ATerritory* Target = Map->GetTerritoryById(TargetTerritoryId);
                if (bLogWait)
                {
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AwaitingOverview Active=%d Territories=%d Source=%s Target=%s"),
                        Map->IsWorldActive(), Map->GetTerritoryCount(), *GetNameSafe(Source), *GetNameSafe(Target));
                }
                if (!Map->IsWorldActive())
                {
                    continue;
                }
                if (!Source || !Target || (!Source->OwningPlayer && !Source->Unrest.bNeutral) ||
                    (!Target->OwningPlayer && !Target->Unrest.bNeutral))
                {
                    continue;
                }
                const int32 SourceOwner = Source->OwningPlayer ? Source->OwningPlayer->GetStablePlayerId() : 0;
                const int32 TargetOwner = Target->OwningPlayer ? Target->OwningPlayer->GetStablePlayerId() : 0;
                bReturned = true;
                ReturnSamples = 0;
                NextReturnSample = FPlatformTime::Seconds();
                LogTraffic(TEXT("BattleReturned"), *PC.GetWorld());
                if (bComplete)
                {
                    ++BattleCount;
                    LastReturnedAttacker = TacticalAttackerId;
                    LogWorldCheckpoint(TEXT("BattleReconciliation"), State, **Map);
                }
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleReturned Source=%d,%d,%d Target=%d,%d,%d Active=%d"),
                    SourceTerritoryId, SourceOwner, Source->ArmyUnits,
                    TargetTerritoryId, TargetOwner, Target->ArmyUnits, State.ActivePlayerId);
                UE_CLOG(bComplete && !WatchedBattle.IsEmpty(), LogTemp, Display,
                    TEXT("[NetworkMatch] BattleCommitted Id=%s Source=%d,%d,%d Target=%d,%d,%d Active=%d"),
                    *WatchedBattle, SourceTerritoryId, SourceOwner, Source->ArmyUnits,
                    TargetTerritoryId, TargetOwner, Target->ArmyUnits, State.ActivePlayerId);
                break;
            }
        }
        if (!bReturned)
        {
            return;
        }
        if (bAtlasRun && !bAtlasReturnLogged) {
            for (TActorIterator<AWorldMap> Map(PC.GetWorld()); Map; ++Map)
                if (ObservePrintedAtlas(**Map,TEXT("Return"))) { bAtlasReturnLogged = true; break; }
            if (!bAtlasReturnLogged) return;
        }
        // In the diagnostic run both seats sample the same quiet phase before issuing commands.
        if (bObserveSync && ReturnSamples < 5)
        {
            if (FPlatformTime::Seconds() >= NextReturnSample)
            {
                for (TActorIterator<AWorldMap> Map(PC.GetWorld()); Map; ++Map)
                {
                    if (Map->IsWorldActive())
                    {
                        const FString Event = FString::Printf(TEXT("SyncReturn Phase=%d"),
                            static_cast<int32>(Turns.GetCurrentPhase()));
                        LogWorldCheckpoint(*Event, State, **Map);
                        ++ReturnSamples;
                        NextReturnSample = FPlatformTime::Seconds() + 0.5;
                        break;
                    }
                }
            }
            return;
        }
        if (!bHost && DisconnectAt == TEXT("results"))
        {
            DisconnectClient(TEXT("results"));
            return;
        }
        if (!bAcknowledged)
        {
            if (bObserveSync || (bWithdrawalRun && NaturalReturns==2))
            {
                TArray<UUserWidget*> Reports;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Reports, UBattleResultWidget::StaticClass(), true);
                auto** Found = Reports.FindByPredicate([&PC](UUserWidget* Widget) {
                    return Widget && Widget->IsInViewport() && Widget->GetOwningPlayer() == &PC;
                });
                if (!Found) return;
                auto* Report = *Found;
                auto ReadText = [Report](const TCHAR* Name) {
                    const auto* Prop = FindFProperty<FObjectProperty>(UBattleResultWidget::StaticClass(), Name);
                    const auto* Text = Prop ? Cast<UTextBlock>(Prop->GetObjectPropertyValue_InContainer(Report)) : nullptr;
                    return Text ? Text->GetText().ToString() : FString();
                };
                const FString Territory = ReadText(TEXT("ResultsText"));
                const FString Aftermath = ReadText(TEXT("Aftermath"));
                const FString Outcome = ReadText(TEXT("BattleResultText"));
                if (Territory.IsEmpty() || Aftermath.IsEmpty() || Outcome.IsEmpty()) return;
                const auto* Prop = FindFProperty<FObjectProperty>(UBattleResultWidget::StaticClass(), TEXT("CloseButton"));
                auto* Button = Prop ? Cast<UButton>(Prop->GetObjectPropertyValue_InContainer(Report)) : nullptr;
                if (!Button) return;
                if (bWithdrawalRun && NaturalReturns==2 && !TacticalCapturePrefix.IsEmpty()) {
                    const FString Path=TacticalCapturePrefix+TEXT("-WithdrawalResults.png");
                    if (!IFileManager::Get().FileExists(*Path)) {
                        if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path,true,false);
                        return;
                    }
                }
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleReportDisplayed Territory=%s Aftermath=%s"),
                    *Territory, *Aftermath);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleReportLocal Outcome=%s OwnLosses=%s EnemyLosses=%s"),
                    *Outcome, *ReadText(TEXT("Casualties")), *ReadText(TEXT("EnemyCasualties")));
                Button->OnClicked.Broadcast();
                bAcknowledged = !Report->IsInViewport();
                if (bAcknowledged) UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattleReportClosed"));
                return;
            }
            bAcknowledged = true;
            PC.ServerAcknowledgeBattleResults();
        }
        if (bRevoltScenario && !Turns.IsAwaitingBattleResultAcknowledgement())
        {
            bRevoltReturned = true;
            if (bNaturalRevolts)
            {
                ++NaturalReturns;
                // Select the historical regression board before either peer can order
                // the neutral attack. Restore the campaign pool on entry, as for Forest.
                if (bHost && NaturalReturns == 1 && FParse::Param(FCommandLine::Get(), TEXT("SkaldArenaNeutral")))
                {
                    FBattleMapDescriptor Arena;
                    Arena.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Arena/Maps/Demonstration_Battlefields.Demonstration_Battlefields")));
                    PreviousBoards = Turns.BattleMapEntries;
                    Turns.BattleMapEntries = {Arena};
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ArenaNeutralRequested"));
                }
                TacticalStartedAt = 0.;
                if (DiceProbe.IsValid())
                {
                    if (auto* Dice = PC.GetGameInstance<USkaldGameInstance>()->GetSubsystem<USkaldDiceManager>())
                        Dice->OnDiceRollCompleted.RemoveDynamic(DiceProbe.Get(), &UNetworkMatchDiceProbe::RecordRoll);
                    DiceProbe.Reset();
                }
            }
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltBattleReturned Faction=%d Phase=%d"),
                static_cast<int32>(PC.GetPlayerState<ASkaldPlayerState>()->Faction), static_cast<int32>(Turns.GetCurrentPhase()));
            const auto& Chronicle=PC.GetPlayerState<ASkaldPlayerState>()->Campaign;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ReturnedFate Round=%d Card=%d Draws=%d"),
                Chronicle.FateRound,Chronicle.Fate(),Chronicle.FateHistory.Num());
            bSawBattle = bLoggedRound = bLockedFighters = bReturned = bAcknowledged = false;
            bSawPreparation = bIssuedTacticalAttack = false;
            CompletedSmokeAttacks = 0;
            TacticalAttacker.Reset();
            return;
        }
        if (bComplete)
        {
            if (!Turns.IsAwaitingBattleResultAcknowledgement())
            {
                bSawBattle = bLoggedRound = bLockedFighters = bReturned = bAcknowledged = false;
                bSawPreparation = bRequestedRetreat = bRequestedAttack = false;
                RequestedPhase = INDEX_NONE;
                NextAttackRequest = FPlatformTime::Seconds() + 2.0;
            }
            return;
        }
        if (!CameraCapture(TEXT("Restored"))) return;
        if (bLegendHallCheck && LegendHallStep < 2) {
            auto* HUD=PC.GetHUDWidget();
            if (!HUD) return;
            if (LegendHallStep==0) {
                if (ClickCouncil(*HUD,TEXT("Hall of Legends"))) ++LegendHallStep;
                return;
            }
            auto* Close=CouncilButton(*HUD,TEXT("Return to campaign"));
            if (!Close || !CameraCapture(TEXT("LegendHall"))) return;
            if (ClickCouncil(*HUD,TEXT("Return to campaign"))) ++LegendHallStep;
            return;
        }
        if (DisconnectAt.IsEmpty() &&
            State.ActivePlayerId == PC.GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId() &&
            !Turns.IsAwaitingBattleResultAcknowledgement() &&
            Turns.GetCurrentPhase() == ETurnPhase::Attack &&
            FPlatformTime::Seconds() >= NextResumeRequest)
        {
            NextResumeRequest = FPlatformTime::Seconds() + 1.0;
            PC.EndPhase();
        }
        if (!bLoggedResume && (Turns.GetCurrentPhase() == ETurnPhase::Engineering ||
            Turns.GetCurrentPhase() == ETurnPhase::EndActions))
        {
            bLoggedResume = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TurnResumed Active=%d"), State.ActivePlayerId);
        }
    }

    void DisconnectClient(const TCHAR* Stage)
    {
        if (!bDisconnectRequested)
        {
            bDisconnectRequested = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] DisconnectRequested Stage=%s"), Stage);
            FPlatformMisc::RequestExit(false);
        }
    }

    bool ReadyRetreatCompleted(UWorld& World) const
    {
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map)
        {
            const ATerritory* Target = Map->GetTerritoryById(RetreatTargetId);
            const ATerritory* Destination = Map->GetTerritoryById(RetreatDestinationId);
            if (Target && Target->OwningPlayer && Destination &&
                Target->OwningPlayer->GetStablePlayerId() == RetreatAttackerId &&
                Destination->ArmyUnits == ExpectedRetreatDestinationArmy)
            {
                return true;
            }
        }
        return false;
    }

    USkaldCouncilButton* CouncilButton(USkaldMainHUDWidget& HUD, const TCHAR* Prefix)
    {
        TArray<UWidget*> Widgets;
        HUD.WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<USkaldCouncilButton>(Widget);
            if (!Button || !Button->GetIsEnabled()) continue;
            auto* Text = Cast<UTextBlock>(Button->GetContent());
            if (!Text) if (auto* Row = Cast<UHorizontalBox>(Button->GetContent())) {
                for (auto* Child : Row->GetAllChildren()) {
                    if (auto* Caption = Cast<UTextBlock>(Child)) { Text = Caption; break; }
                }
            }
            if (!Text || !Text->GetText().ToString().StartsWith(Prefix)) continue;
            bool Visible = true;
            for (UWidget* Parent = Button; Parent; Parent = Parent->GetParent()) {
                if (!Parent->IsVisible()) { Visible = false; break; }
            }
            if (Visible) return Button;
        }
        return nullptr;
    }

    bool CouncilScreenshot(const TCHAR* Name)
    {
        const FString Path = CouncilCapturePrefix + TEXT("-") + Name + TEXT(".png");
        if (IFileManager::Get().FileExists(*Path)) return true;
        if (!CouncilShots.Contains(Path) && !FScreenshotRequest::IsScreenshotRequested())
        {
            CouncilShots.Add(Path);
            FScreenshotRequest::RequestScreenshot(Path, true, false);
        }
        return false;
    }

    bool ClickCouncil(USkaldMainHUDWidget& HUD, const TCHAR* Label)
    {
        if (auto* Button = CouncilButton(HUD, Label))
        {
            Button->OnClicked.Broadcast();
            return true;
        }
        return false;
    }

    void TickAtlasRestart(UWorld& World, APlayerController& Local)
    {
        if (World.GetNetMode() != NM_Standalone) return;
        auto* Game = World.GetGameInstance<USkaldGameInstance>();
        if (!Game) return;
        if (!RestartGameInstance.IsValid()) RestartGameInstance = Game;
        if (RestartGameInstance.Get() != Game) return;
        if (UGameplayStatics::GetCurrentLevelName(&World,true) == TEXT("Skald_Lobby")) {
            if (!RestartRun && FParse::Param(FCommandLine::Get(),TEXT("SkaldFateRestart"))) {
                if (bArtifactTravelRequested) return;
                auto* Save=USkaldSaveGameLibrary::LoadSkaldGame(ArtifactFixtureSlot,0);
                FText Error;
                if (!Save || !USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) ||
                    Save->Players.IsEmpty() || Save->Players[0].Campaign.FateHistory.IsEmpty()) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Expected valid postbattle Fate fixture"));
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                bArtifactTravelRequested=true;
                Game->ResetSessionData();
                Game->LoadedSaveGame=Save;
                UGameplayStatics::OpenLevel(&World,FName(*Save->MapAssetPath));
                return;
            }
            if (bRestartQuit) {
                if (Game->IsTravelPending() || Game->bIsInBattleMap || Game->bResumeTurns || Game->bTurnStateFrozenForTravel ||
                    Game->LoadedSaveGame || Game->HasTerminalMatchResult() || !Game->CachedWorldMapTerritories.IsEmpty()) return;
                bRestartQuit = false;
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Atlas restart returned to lobby with cleared session"));
            }
            TArray<UUserWidget*> Widgets;
            if (RestartMenuStep == 0) {
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Local, Widgets, UTitleScreenWidget::StaticClass(), true);
                for (auto* Widget : Widgets) if (Widget->IsInViewport()) {
                    CastChecked<UTitleScreenWidget>(Widget)->NativeOnKeyDown(FGeometry(), FKeyEvent());
                    return;
                }
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Local,Widgets,ULobbyMenuWidget::StaticClass(),true);
                for (auto* Widget : Widgets) if (auto* Menu = Cast<ULobbyMenuWidget>(Widget))
                    if (Menu->IsInViewport() && Menu->IsVisible() && Menu->StartButton && Menu->StartButton->IsVisible()) { Menu->StartButton->OnClicked.Broadcast(); ++RestartMenuStep; break; }
                return;
            }
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Local,Widgets,UStartGameWidget::StaticClass(),true);
            for (auto* Widget : Widgets) if (auto* Menu = Cast<UStartGameWidget>(Widget)) {
                if (!Menu->IsInViewport()) continue;
                if (RestartMenuStep == 1 && Menu->SingleplayerButton && Menu->SingleplayerButton->IsVisible()) {
                    Menu->SingleplayerButton->OnClicked.Broadcast(); ++RestartMenuStep; return;
                }
                if (RestartMenuStep == 2 && Menu->DisplayNameBox && Menu->FactionComboBox && Menu->AICountSpinBox && Menu->LockInButton) {
                    const FString Faction = SkaldArmies::Label(ESkaldFaction::Human, StaticEnum<ESkaldFaction>()->GetNameStringByValue(int64(ESkaldFaction::Human)));
                    Menu->DisplayNameBox->SetText(FText::FromString(TEXT("Atlas Restart Test")));
                    Menu->FactionComboBox->SetSelectedOption(Faction);
                    Menu->AICountSpinBox->SetValue(1.f);
                    if (Menu->FactionComboBox->GetSelectedOption() != Faction) return;
                    ++RestartMenuStep;
                    Menu->LockInButton->OnClicked.Broadcast();
                    return;
                }
            }
            return;
        }
        if (bRestartQuit) return;
        auto* PC = Cast<ASkaldPlayerController>(&Local);
        auto* Seat = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
        auto* Turns = PC ? PC->GetTurnManager() : nullptr;
        if (!PC || !Seat || !Turns || !PC->GetHUDWidget()) return;
        if (!RestartRun && bArtifactTravelRequested && FParse::Param(FCommandLine::Get(),TEXT("SkaldFateRestart"))) {
            if (Game->LoadedSaveGame || Seat->Campaign.FateHistory.IsEmpty() || !Turns->CanAcceptStrategicCommand()) return;
            UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Quitting restored Fate Round=%d Card=%d Draws=%d"),
                Seat->Campaign.FateRound,Seat->Campaign.Fate(),Seat->Campaign.FateHistory.Num());
            RestartRun=1;
            RestartMenuStep=LastChoice=0;
            bRestartQuit=true;
            Game->ReturnToMainMenu();
            return;
        }
        if (PC->OpeningChoice) {
            const int32 Contest = PC->OpeningChoice->bCampaign ? 2 : 1;
            if (LastChoice != Contest) { LastChoice = Contest; PC->ServerChooseFirst(PC->OpeningChoice->bCampaign,true); }
            return;
        }
        if (Seat->InitiativeRoll <= 0) { PC->ServerConfirmStrategicInitiativeRollReady(); return; }
        if (!Seat->bTabletopSetup || Turns->GetCurrentPhase()!=ETurnPhase::ArmyPlacement || Turns->GetActiveController()!=PC) return;
        if (RestartRun==0 && bRestartAutoSent && Seat->DeployableUnits < SkaldTotalWar::Reserve) {
            UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Atlas restart quitting during automatic opening reserve=%d"),Seat->DeployableUnits);
            RestartRun = 1;
            RestartMenuStep = LastChoice = 0;
            bRestartQuit = true;
            Game->ReturnToMainMenu();
            return;
        }
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map) {
            if (!Map->IsWorldActive() || Map->Territories.Num()!=42) continue;
            if (!RestartRun && !bRestartAutoSent && Seat->DeployableUnits==SkaldTotalWar::Reserve) {
                if (!ObservePrintedAtlas(**Map,TEXT("BeforeQuit"))) return;
                bRestartAutoSent=ClickCouncil(*PC->GetHUDWidget(),TEXT("Auto Deploy"));
                return;
            }
            if (RestartRun==1 && !bRestartManualSent) {
                if (const auto* State=World.GetGameState<ASkaldGameState>())
                    for (const auto* Side : State->Players)
                        if (Side && (Side->Campaign.FateRound || !Side->Campaign.FateHistory.IsEmpty() || Side->Campaign.AmnestySite || Side->Campaign.bUsedAmnesty ||
                                     !Side->Campaign.Warband.IsEmpty() || !Side->Campaign.LastBattle.IsEmpty() || !Side->Campaign.Legends.IsEmpty() ||
                                     Side->Campaign.RecoveryId.IsValid() || Side->Campaign.bPhysicians)) {
                            UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Fresh match retained Fate or warband state"));
                            FPlatformMisc::RequestExitWithStatus(false,1);
                            return;
                        }
                if (Seat->DeployableUnits != SkaldTotalWar::Reserve) {
                    UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Fresh manual placement changed unexpectedly reserve=%d"),Seat->DeployableUnits);
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                if (!RestartManualAt) { RestartManualAt=FPlatformTime::Seconds()+2.; return; }
                if (FPlatformTime::Seconds()<RestartManualAt || !ObservePrintedAtlas(**Map,TEXT("FreshMatch"))) return;
                for (ATerritory* Site : Map->Territories) if (Site && Site->OwningPlayer==Seat) {
                    RestartManualSite=Site->TerritoryID; RestartBefore=Site->ArmyUnits;
                    bRestartManualSent=true;
                    PC->ServerDeployUnits(RestartManualSite,5);
                    return;
                }
            }
            if (RestartRun==1 && bRestartManualSent && Seat->DeployableUnits==64) {
                const auto* Site=Map->GetTerritoryById(RestartManualSite);
                if (Site && Site->ArmyUnits==RestartBefore+5) {
                    UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Atlas same-process fresh manual deployment verified"));
                    FPlatformMisc::RequestExit(false);
                }
                return;
            }
        }
    }

    void TickArtifactStandalone(UWorld& World, APlayerController& Local)
    {
        if (World.GetNetMode() != NM_Standalone) return;
        auto* GI = World.GetGameInstance<USkaldGameInstance>();
        if (!GI) return;
        const bool bRestore = ArtifactStandaloneMode == TEXT("Restore");
        const bool bOffering = ArtifactStandaloneMode == TEXT("Offering");
        const bool bWarbandEndTurn = ArtifactStandaloneMode == TEXT("WarbandEndTurn");
        const bool bReturnFleetSave=ArtifactStandaloneMode==TEXT("ReturnFleetSave");
        const bool bReturnFleetRestore=ArtifactStandaloneMode==TEXT("ReturnFleetRestore");
        const bool bBattleSave = ArtifactStandaloneMode == TEXT("BattleSave") || bWarbandEndTurn || bReturnFleetSave;
        const bool bBattleRestore = ArtifactStandaloneMode == TEXT("BattleRestore") || bReturnFleetRestore;
        const bool bFleetSave = ArtifactStandaloneMode == TEXT("FleetSave");
        const bool bFleetRestore = ArtifactStandaloneMode == TEXT("FleetRestore");
        const bool bFleetAdvance = ArtifactStandaloneMode == TEXT("FleetAdvance");
        const bool bFleetArrival = ArtifactStandaloneMode == TEXT("FleetArrivalRestore");
        const FString LiveSlot = ArtifactFixtureSlot + (bReturnFleetSave || bReturnFleetRestore ? TEXT("_ReturnFleetLive") : bFleetArrival ? TEXT("_FleetArrival") :
            bFleetSave || bFleetRestore || bFleetAdvance ? TEXT("_FleetLive") :
            bAtlasRun ? TEXT("_AtlasLive") : TEXT("_Live"));
        if (!bArtifactTravelRequested) {
            auto* Save = USkaldSaveGameLibrary::LoadSkaldGame(bRestore || bOffering || bBattleRestore || bFleetRestore || bFleetAdvance || bFleetArrival ? LiveSlot : ArtifactFixtureSlot, 0);
            FText Error;
            if (!Save || !USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error)) {
                UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Invalid fixture: %s"), *Error.ToString());
                FPlatformMisc::RequestExitWithStatus(false, 1);
                return;
            }
            const int32 Owner = Save->GameFlow.TurnOrder[Save->GameFlow.ActiveTurnIndex].PlayerId;
            auto* Seat = Save->Players.FindByPredicate([Owner](const FPlayerSaveStruct& P) { return P.PlayerID == Owner; });
            if (!Seat) return;
            // Optional standalone cold-load probe. Only seed the disposable copy
            // before restoration. Never inject a live promotion or edit the source slot.
            if ((bBattleSave || bBattleRestore) && FParse::Param(FCommandLine::Get(),TEXT("SkaldArchiveProbe"))) {
                const FGuid Id(0xACADE522,0x48537411,0x8017A48B,0x342A7216);
                if (bBattleSave && Seat->Campaign.Legends.IsEmpty()) {
                    const auto Rows=SkaldArmies::Build(Seat->Faction);
                    if (Rows.IsEmpty()) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
                    auto& Record=Seat->Campaign.Legends.AddDefaulted_GetRef();
                    Record.Identity=Id;
                    Record.WarriorName=TEXT("Archive fixture");
                    Record.Faction=Seat->Faction;
                    Record.Profile=Rows[0].Id;
                    Record.Cost=Rows[0].Stats.ArmyCost;
                    Record.Marker=1;
                    Record.bArchived=true;
                    Record.Titles=1;
                    Record.Survived=1;
                    Record.Slain=2;
                    auto& Earned=Record.History.AddDefaulted_GetRef();
                    Earned.Battle=FGuid(1,2,3,4);
                    Earned.Site=3;
                    Earned.PersonalKills=2;
                    Earned.Deeds=1;
                    Earned.bSurvived=true;
                    auto& Fallen=Record.History.AddDefaulted_GetRef();
                    Record.LastEngagement=Fallen.Battle=FGuid(5,6,7,8);
                    Fallen.Site=4;
                }
                const auto* Archived=Seat->Campaign.Legends.FindByPredicate([Id](const FSkaldLegendRecord& R){return R.Identity==Id;});
                if (!Archived || !Archived->bArchived || Archived->WarriorName!=TEXT("Archive fixture") ||
                    Archived->History.Num()!=2 || !Archived->History[0].bSurvived || Archived->History[1].bSurvived ||
                    !USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error)) {
                    UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Archive probe failed: %s"),*Error.ToString());
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] Archive probe validated Cold=%d"),int32(bBattleRestore));
            }
            ArtifactFixtureTurn = Seat->Campaign.Turn;
            if (bReturnFleetSave) {
                // A controlled saved return-state fixture. This exercises cold
                // restoration, independently of the live ocean battle outcome.
                auto* Origin=Save->Territories.FindByPredicate([Owner](const FS_Territory& T) {
                    return T.OwnerPlayerID==Owner && (T.TerritoryName==TEXT("Frayton") || T.TerritoryName==TEXT("Killbrooke"));
                });
                auto* Far=Origin ? Save->Territories.FindByPredicate([Origin](const FS_Territory& T) {
                    return SkaldSea::Classify(TCHAR_TO_UTF8(*Origin->TerritoryName),TCHAR_TO_UTF8(*T.TerritoryName))==SkaldSea::Route::Ocean;
                }) : nullptr;
                auto* Held=Save->Territories.FindByPredicate([Owner](const FS_Territory& T){return T.OwnerPlayerID==Owner && (T.Relics.Held&32);});
                if (!Origin || !Far || !Held || Seat->Campaign.Warband.IsEmpty() || Seat->Campaign.Fate()!=16) {
                    UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Returning fleet fixture requires an owned port, recovered relic and Fate 16"));
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                auto Row=Seat->Campaign.Warband[0];
                Seat->Campaign.ReleaseCompany();
                Origin->ArmyUnits=FMath::Max(Origin->ArmyUnits,Row.Cost+1)-Row.Cost;
                Held->Relics.Held &= ~32;
                auto& Fleet=Seat->Campaign.Fleet;
                Fleet.From=Far->TerritoryID; Fleet.To=Origin->TerritoryID;
                Fleet.Points=Row.Cost; Fleet.Die=0;
                SkaldWorks::Stock Load;
                Load.Qty[SkaldWorks::Boat]=1;
                Fleet.Cargo.Write(Load); Fleet.Cargo.Artifacts=32;
                Row.Site=Origin->TerritoryID; Row.HP=FMath::Max(1,Row.Maximum-2);
                Row.Kit=32; Row.bAtSea=Row.bWithdrew=Row.bHurt=true;
                Row.bHold=Row.bStationed=false;
                Row.FirstRoll=2; Row.Replacement=0;
                Seat->Campaign.LastBattle={Row};
                Seat->Campaign.RecoveryId=FGuid::NewGuid();
                Seat->Campaign.bPhysicians=true;
                Save->GameFlow.CurrentPhase=Save->SavedTurnPhase=ETurnPhase::Attack;
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error)) {
                    UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Returning fleet fixture rejected: %s"),*Error.ToString());
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                ArtifactExpectedSave.Reset(Save);
            } else if (bFleetSave) {
                // Controlled post-conquest starting board: supply a legal ocean
                // origin, one boat and the recovered relic. Departure itself
                // must use the ordinary strategic command, not a seeded fleet.
                auto* From = Save->Territories.FindByPredicate([Owner](const FS_Territory& T) {
                    return T.OwnerPlayerID == Owner && (T.TerritoryName == TEXT("Frayton") || T.TerritoryName == TEXT("Killbrooke"));
                });
                auto* To = From ? Save->Territories.FindByPredicate([From](const FS_Territory& T) {
                    return SkaldSea::Classify(TCHAR_TO_UTF8(*From->TerritoryName), TCHAR_TO_UTF8(*T.TerritoryName)) == SkaldSea::Route::Ocean;
                }) : nullptr;
                auto* Held = Save->Territories.FindByPredicate([Owner](const FS_Territory& T) { return T.OwnerPlayerID == Owner && (T.Relics.Held & 32); });
                if (!From || !To || !Held || Seat->Campaign.Fleet.Points) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] No eligible ocean origin or recovered relic in fixture"));
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                    return;
                }
                Held->Relics.Held &= ~32;
                From->Relics.Held |= 32;
                auto Stock = From->Equipment.Read();
                Stock.Qty[SkaldWorks::Boat] = 1;
                From->Equipment.Write(Stock);
                From->ArmyUnits = FMath::Max(From->ArmyUnits, 11);
                ArtifactFrom = From->TerritoryID;
                ArtifactTo = To->TerritoryID;
                ArtifactBeforeFrom = From->ArmyUnits;
                ArtifactBeforeTo = To->ArmyUnits;
                ArtifactMask = From->Relics.Held;
                Save->GameFlow.CurrentPhase = Save->SavedTurnPhase = To->OwnerPlayerID == Owner ? ETurnPhase::EndActions : ETurnPhase::Attack;
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error)) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Invalid fleet starting board: %s"), *Error.ToString());
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                    return;
                }
            } else if (bFleetAdvance) {
                // Isolate the next-own-turn attrition checkpoint by loading
                // a controlled opponent-end-action starting state. The fleet
                // manifest itself comes from the actual prior departure save.
                const auto& Fleet = Seat->Campaign.Fleet;
                if (!Fleet.Points || Fleet.Die || Save->GameFlow.TurnOrder.Num()!=2) return;
                ArtifactFrom = Fleet.From;
                ArtifactTo = Fleet.To;
                ArtifactMask = Fleet.Cargo.Artifacts;
                ArtifactBeforeFrom = Fleet.Points;
                ArtifactBeforeTo = Seat->Campaign.Turn;
                const int32 OtherIndex = 1 - Save->GameFlow.ActiveTurnIndex;
                const int32 OtherId = Save->GameFlow.TurnOrder[OtherIndex].PlayerId;
                auto* OtherSeat = Save->Players.FindByPredicate([OtherId](const FPlayerSaveStruct& P) { return P.PlayerID == OtherId; });
                if (!OtherSeat || !Save->GameFlow.TurnOrder[OtherIndex].bIsAI) return;
                OtherSeat->DeployableUnits = OtherSeat->Campaign.Unplaced = 0;
                Save->GameFlow.ActiveTurnIndex = Save->SavedTurnIndex = OtherIndex;
                Save->SavedTurnPlayerID = OtherId;
                Save->GameFlow.CurrentPhase = Save->SavedTurnPhase = ETurnPhase::EndActions;
                // This fixture isolates the crossing from unrelated opening
                // revolts and offerings that have dedicated coverage.
                for (auto& Site : Save->Territories)
                    if (Site.OwnerPlayerID == Owner && Site.Unrest.DueTurn) {
                        Site.Unrest = FSkaldUnrest{};
                        Site.Unrest.bCleared = true;
                    }
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error)) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Invalid attrition starting board: %s"), *Error.ToString());
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                    return;
                }
            } else if (bBattleSave || bBattleRestore || bFleetRestore || bFleetArrival) {
                ArtifactExpectedSave.Reset(Save);
            } else if (!bRestore && !bOffering) {
                auto* Held = Save->Territories.FindByPredicate([Owner](const FS_Territory& T) { return T.OwnerPlayerID == Owner && T.Relics.Held; });
                if (!Held) return;
                for (auto& Capital : Save->Territories) {
                    if (Capital.OwnerPlayerID != Owner || !Capital.IsCapital) continue;
                    auto* Field = Save->Territories.FindByPredicate([&](const FS_Territory& T) {
                        return T.OwnerPlayerID == Owner && !T.IsCapital && T.ArmyUnits >= 2 && Capital.AdjacentIDs.Contains(T.TerritoryID);
                    });
                    if (!Field) continue;
                    ArtifactMask = Held->Relics.Held;
                    Held->Relics.Held = 0;
                    Field->Relics.Held |= ArtifactMask;
                    ArtifactFrom = Field->TerritoryID;
                    ArtifactTo = Capital.TerritoryID;
                    ArtifactBeforeFrom = Field->ArmyUnits;
                    ArtifactBeforeTo = Capital.ArmyUnits;
                    break;
                }
                if (!ArtifactFrom) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] No eligible capital route in fixture"));
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                    return;
                }
            } else {
                if (Seat->Campaign.EndActions.Num() != 1) return;
                const auto& Action = Seat->Campaign.EndActions[0];
                ArtifactTo = Action.TerritoryID;
                ArtifactMask = Action.Cargo.Artifacts;
                auto* Capital = Save->Territories.FindByPredicate([&](const FS_Territory& T) { return T.TerritoryID == ArtifactTo; });
                if (!Capital || !ArtifactMask) return;
                ArtifactBeforeTo = Capital->ArmyUnits;
                if (bRestore) ArtifactExpectedSave.Reset(Save);
                if (bOffering) {
                    ++Seat->Campaign.Turn;
                    Seat->Campaign.EndActions.Reset();
                    Seat->Campaign.EligibleRelics = ArtifactMask;
                    Seat->Campaign.bChoosingRelics = true;
                    Save->GameFlow.CurrentPhase = Save->SavedTurnPhase = ETurnPhase::Revolt;
                }
            }
            bArtifactTravelRequested = true;
            GI->ResetSessionData();
            GI->LoadedSaveGame = Save;
            UGameplayStatics::OpenLevel(&World, FName(*Save->MapAssetPath));
            return;
        }
        auto* Mode = World.GetAuthGameMode<ASkaldGameMode>();
        auto* PC = Cast<ASkaldPlayerController>(&Local);
        auto* Turns = Mode ? Mode->GetTurnManager() : nullptr;
        auto* Seat = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
        auto* HUD = PC ? PC->GetHUDWidget() : nullptr;
        if (bWarbandEndTurn && bWarbandEndTurnValidated && Turns && Seat && PC) {
            if (bWarbandEndTurnSent && Seat->Campaign.Warband.IsEmpty() && Seat->Campaign.LastBattle.IsEmpty() &&
                !Seat->Campaign.RecoveryId.IsValid() && !Seat->Campaign.bPhysicians &&
                Turns->GetActiveController()!=PC) {
                for (TActorIterator<AWorldMap> Map(&World); Map; ++Map) {
                    if (!Map->IsWorldActive()) continue;
                    for (const auto& Expected : ArtifactExpectedSave->Territories) {
                        if (Expected.OwnerPlayerID!=Seat->GetStablePlayerId()) continue;
                        const auto* Site=Map->GetTerritoryById(Expected.TerritoryID);
                        if (!Site || Site->OwningPlayer!=Seat || Site->ArmyUnits!=Expected.ArmyUnits ||
                            Site->Relics.Held!=Expected.Relics.Held) return;
                    }
                    UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] End turn released warband without crediting army points"));
                    FPlatformMisc::RequestExit(false);
                    return;
                }
            }
            if (!bWarbandEndPhaseSent && Turns->CanAcceptStrategicCommand() &&
                Turns->GetCurrentPhase()==ETurnPhase::Attack) {
                bWarbandEndPhaseSent=true;
                PC->EndPhase();
            } else if (!bWarbandEndTurnSent && Turns->CanAcceptStrategicCommand() &&
                       Turns->GetCurrentPhase()==ETurnPhase::EndActions) {
                bWarbandEndTurnSent=true;
                PC->EndTurn();
            }
            return;
        }
        if (!Mode || !Mode->IsWorldInitialized() || !Turns || !Seat || !HUD || GI->LoadedSaveGame ||
            Turns->GetActiveController() != PC) return;
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map) {
            if (Map->Territories.Num() != 42) continue;
            if (bFleetSave) {
                auto* From = Map->GetTerritoryById(ArtifactFrom);
                auto* To = Map->GetTerritoryById(ArtifactTo);
                if (!From || !To || From->OwningPlayer != Seat || !Turns->CanAcceptStrategicCommand()) return;
                if (ArtifactStandaloneStep == 0) {
                    if (From->ArmyUnits != ArtifactBeforeFrom || To->ArmyUnits != ArtifactBeforeTo ||
                        From->Relics.Held != ArtifactMask || SkaldSea::Boats(From) != 1) return;
                    ++ArtifactStandaloneStep;
                    if (To->OwningPlayer == Seat) {
                        FSkaldStores Cargo;
                        Cargo.Artifacts = ArtifactMask;
                        PC->ServerFortifyWithEquipment(ArtifactFrom, ArtifactTo, 10, Cargo);
                    } else PC->ServerHandleAttack(ArtifactFrom, ArtifactTo, 10, false);
                    return;
                }
                const auto& Fleet = Seat->Campaign.Fleet;
                if (Fleet.From != ArtifactFrom || Fleet.To != ArtifactTo || Fleet.Points != 10 || Fleet.Die ||
                    Fleet.Cargo.Artifacts != ArtifactMask || Fleet.Cargo.Read().Qty[SkaldWorks::Boat] != 1 ||
                    From->ArmyUnits != ArtifactBeforeFrom-10 || To->ArmyUnits != ArtifactBeforeTo ||
                    From->Relics.Held || SkaldSea::Boats(From)) return;
                auto* Save = NewObject<USkaldSaveGame>();
                Mode->FillSaveGame(Save);
                FText Error;
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) || !USkaldSaveGameLibrary::SaveSkaldGame(Save,LiveSlot,0)) return;
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] At-sea fleet saved"));
                FPlatformMisc::RequestExit(false);
                return;
            }
            if (bFleetAdvance) {
                const auto& Fleet = Seat->Campaign.Fleet;
                if (Seat->Campaign.Turn != ArtifactBeforeTo+1 || Turns->GetCurrentPhase() != ETurnPhase::Reinforcement ||
                    !Turns->CanAcceptStrategicCommand() || Fleet.From != ArtifactFrom || Fleet.To != ArtifactTo ||
                    Fleet.Die < 1 || Fleet.Die > 10 || Fleet.Points != ArtifactBeforeFrom-SkaldSea::Loss(Fleet.Die,ArtifactBeforeFrom) ||
                    Fleet.Cargo.Artifacts != ArtifactMask) return;
                auto* Save = NewObject<USkaldSaveGame>();
                Mode->FillSaveGame(Save);
                FText Error;
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) ||
                    !USkaldSaveGameLibrary::SaveSkaldGame(Save,ArtifactFixtureSlot+TEXT("_FleetArrival"),0)) return;
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Post-attrition fleet saved D10=%d Survivors=%d"), Fleet.Die, Fleet.Points);
                FPlatformMisc::RequestExit(false);
                return;
            }
            if (bBattleSave || bBattleRestore || bFleetRestore || bFleetArrival) {
                if (bAtlasRun && !bAtlasOpeningLogged) {
                    if (!ObservePrintedAtlas(**Map,TEXT("SaveRestore"))) return;
                    bAtlasOpeningLogged=true;
                }
                const auto& ExpectedSave = *ArtifactExpectedSave.Get();
                if (Turns->GetCurrentPhase()!=ExpectedSave.GameFlow.CurrentPhase ||
                    Seat->GetStablePlayerId()!=ExpectedSave.GameFlow.TurnOrder[ExpectedSave.GameFlow.ActiveTurnIndex].PlayerId ||
                    !Turns->CanAcceptStrategicCommand()) {
                    UE_CLOG((ArtifactStandaloneStep++ % 20) == 0, LogTemp, Display, TEXT("[ArtifactStandalone] Awaiting restored phase actual=%d expected=%d active=%d command=%d"),
                        int32(Turns->GetCurrentPhase()), int32(ExpectedSave.GameFlow.CurrentPhase), Seat->GetStablePlayerId(), Turns->CanAcceptStrategicCommand());
                    return;
                }
                bool bHasRecoveredItem = false;
                for (const auto& Expected : ExpectedSave.Territories) {
                    const auto* Site = Map->GetTerritoryById(Expected.TerritoryID);
                    if (!Site || (Site->OwningPlayer ? Site->OwningPlayer->GetStablePlayerId() : 0)!=FMath::Max(0,Expected.OwnerPlayerID) ||
                        Site->ArmyUnits!=Expected.ArmyUnits || Site->Relics.Held!=Expected.Relics.Held ||
                        Site->Relics.Retired!=Expected.Relics.Retired || Site->Relics.Used()!=Expected.Relics.Used() ||
                        Site->Unrest.bNeutral!=Expected.Unrest.bNeutral || Site->Unrest.DueTurn!=Expected.Unrest.DueTurn) {
                        UE_CLOG((ArtifactStandaloneStep++ % 20) == 0, LogTemp, Display,
                            TEXT("[ArtifactStandalone] Site mismatch Id=%d Owner=%d/%d Army=%d/%d Held=%d/%d Retired=%d/%d Used=%d/%d Neutral=%d/%d Due=%d/%d"),
                            Expected.TerritoryID, Site && Site->OwningPlayer ? Site->OwningPlayer->GetStablePlayerId() : 0, Expected.OwnerPlayerID,
                            Site ? Site->ArmyUnits : -1, Expected.ArmyUnits, Site ? Site->Relics.Held : -1, Expected.Relics.Held,
                            Site ? Site->Relics.Retired : -1, Expected.Relics.Retired, Site ? Site->Relics.Used() : -1, Expected.Relics.Used(),
                            Site ? Site->Unrest.bNeutral : -1, Expected.Unrest.bNeutral, Site ? Site->Unrest.DueTurn : -1, Expected.Unrest.DueTurn);
                        return;
                    }
                    if (bAtlasRun && bBattleRestore && !Site->GetActorLocation().Equals(Expected.Location,.1)) return;
                    bHasRecoveredItem |= Site->OwningPlayer==Seat && !!(Site->Relics.Held & 32);
                }
                if (bFleetRestore || bFleetArrival || bReturnFleetSave || bReturnFleetRestore) {
                    const auto* ExpectedSeat = ExpectedSave.Players.FindByPredicate([Seat](const FPlayerSaveStruct& P) { return P.PlayerID == Seat->GetStablePlayerId(); });
                    if (!ExpectedSeat) return;
                    const auto& ExpectedFleet = ExpectedSeat->Campaign.Fleet;
                    const auto& Fleet = Seat->Campaign.Fleet;
                    if (Fleet.From != ExpectedFleet.From || Fleet.To != ExpectedFleet.To || Fleet.Points != ExpectedFleet.Points ||
                        Fleet.Die != ExpectedFleet.Die || Fleet.Cargo.Artifacts != ExpectedFleet.Cargo.Artifacts ||
                        Fleet.Cargo.Counts != ExpectedFleet.Cargo.Counts || Seat->Campaign.Turn != ExpectedSeat->Campaign.Turn) return;
                    bHasRecoveredItem |= !!(Fleet.Cargo.Artifacts & 32);
                    if (bReturnFleetSave || bReturnFleetRestore)
                        UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] Returning fleet restored From=%d To=%d Points=%d Die=%d Kit=%d"),
                            Fleet.From,Fleet.To,Fleet.Points,Fleet.Die,Fleet.Cargo.Artifacts);
                }
                const auto* State = World.GetGameState<ASkaldGameState>();
                if (State) {
                    for (const auto& Expected : ExpectedSave.Players) {
                        const ASkaldPlayerState* Actual=nullptr;
                        for (const auto* Side : State->Players)
                            if (Side && Side->GetStablePlayerId()==Expected.PlayerID) { Actual=Side; break; }
                        if (!Actual || Actual->Campaign.FateHistory!=Expected.Campaign.FateHistory ||
                            Actual->Campaign.FateRound!=Expected.Campaign.FateRound ||
                            Actual->Campaign.GuildRecipient!=Expected.Campaign.GuildRecipient ||
                            Actual->Campaign.AmnestySite!=Expected.Campaign.AmnestySite ||
                            Actual->Campaign.bUsedAmnesty!=Expected.Campaign.bUsedAmnesty) return;
                        const auto& A=Actual->Campaign;
                        const auto& E=Expected.Campaign;
                        auto Equal=[](const TArray<FSkaldWarrior>& L,const TArray<FSkaldWarrior>& R) {
                            if (L.Num()!=R.Num()) return false;
                            for (int32 I=0; I<L.Num(); ++I) {
                                const auto& X=L[I]; const auto& Y=R[I];
                                if (X.Identity!=Y.Identity || X.Profile!=Y.Profile || X.Site!=Y.Site ||
                                    X.Cost!=Y.Cost || X.Maximum!=Y.Maximum || X.HP!=Y.HP || X.Kit!=Y.Kit ||
                                    X.bHold!=Y.bHold || X.bStationed!=Y.bStationed || X.bAtSea!=Y.bAtSea || X.bWithdrew!=Y.bWithdrew || X.bHurt!=Y.bHurt ||
                                    X.FirstRoll!=Y.FirstRoll || X.Replacement!=Y.Replacement) return false;
                            }
                            return true;
                        };
                        if (SkaldArmies::Enabled()) {
                            if (A.Legends.Num()!=E.Legends.Num()) return;
                            for (int32 I=0; I<A.Legends.Num(); ++I) {
                                const auto& X=A.Legends[I];
                                const auto& Y=E.Legends[I];
                                if (X.Identity!=Y.Identity || X.Profile!=Y.Profile || X.Faction!=Y.Faction ||
                                    X.WarriorName!=Y.WarriorName || X.bGuard!=Y.bGuard || X.bAtSea!=Y.bAtSea ||
                                    X.Cost!=Y.Cost || X.Site!=Y.Site || X.Marker!=Y.Marker ||
                                    X.bArchived!=Y.bArchived || X.Titles!=Y.Titles || X.Slain!=Y.Slain ||
                                    X.Survived!=Y.Survived || X.LastEngagement!=Y.LastEngagement ||
                                    X.History.Num()!=Y.History.Num()) return;
                                for (int32 J=0; J<X.History.Num(); ++J)
                                    if (X.History[J].Battle!=Y.History[J].Battle ||
                                        X.History[J].Deeds!=Y.History[J].Deeds ||
                                        X.History[J].bSurvived!=Y.History[J].bSurvived ||
                                        X.History[J].Site!=Y.History[J].Site ||
                                        X.History[J].PersonalKills!=Y.History[J].PersonalKills) return;
                            }
                            UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Legend records matched Count=%d"), A.Legends.Num());
                        }
                        if (A.RecoveryId!=E.RecoveryId || A.bPhysicians!=E.bPhysicians ||
                            !Equal(A.Warband,E.Warband) || !Equal(A.LastBattle,E.LastBattle)) return;
                        UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] Warband restored Fighters=%d Reports=%d Pending=%d"),
                            A.Warband.Num(),A.LastBattle.Num(),A.bPhysicians);
                    }
                    UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Fate restored Round=%d Card=%d Draws=%d"),
                        Seat->Campaign.FateRound,Seat->Campaign.Fate(),Seat->Campaign.FateHistory.Num());
                }
                const bool bReturnedCompany=ArtifactFixtureSlot.EndsWith(TEXT("_Withdrawal"));
                if (bReturnedCompany && !Seat->Campaign.Warband.ContainsByPredicate([](const FSkaldWarrior& R){return R.bWithdrew && R.HP>0;})) return;
                if ((!bHasRecoveredItem && !bReturnedCompany) || !State || State->ArtifactPlanning || State->ArtifactSpent || State->ArtifactDrops || State->ArtifactReserve) {
                    UE_CLOG((ArtifactStandaloneStep++ % 20) == 0, LogTemp, Display, TEXT("[ArtifactStandalone] Awaiting clean tactical state recovered=%d state=%d planning=%d spent=%d drops=%d reserve=%d"),
                        bHasRecoveredItem, State!=nullptr, State ? State->ArtifactPlanning : -1, State ? State->ArtifactSpent : -1,
                        State ? State->ArtifactDrops : -1, State ? State->ArtifactReserve : -1);
                    return;
                }
                for (TActorIterator<AFighterPawn> It(&World); It; ++It) if (It->CarriedKit || It->ActiveKit) return;
                if (bWarbandEndTurn) {
                    if (Seat->Campaign.Warband.IsEmpty() || Seat->Campaign.bPhysicians) return;
                    bWarbandEndTurnValidated=true;
                    return;
                }
                if (bBattleSave) {
                    auto* Save = NewObject<USkaldSaveGame>();
                    Mode->FillSaveGame(Save);
                    FText Error;
                    if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) || !USkaldSaveGameLibrary::SaveSkaldGame(Save,LiveSlot,0)) {
                        UE_CLOG((ArtifactStandaloneStep++ % 20) == 0, LogTemp, Display, TEXT("[ArtifactStandalone] Save rejected: %s"), *Error.ToString());
                        return;
                    }
                }
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] %s"), bFleetArrival ? TEXT("Post-attrition fleet restored") : bFleetRestore ? TEXT("At-sea fleet restored") : bBattleSave ? TEXT("Postbattle custody saved") : TEXT("Postbattle custody restored"));
                FPlatformMisc::RequestExit(false);
                return;
            }
            auto* Field = Map->GetTerritoryById(ArtifactFrom);
            auto* Capital = Map->GetTerritoryById(ArtifactTo);
            if (!Capital || Capital->OwningPlayer != Seat || (!bRestore && !bOffering && (!Field || Field->OwningPlayer != Seat))) continue;
            if (bRestore) {
                if (Turns->GetCurrentPhase() != ETurnPhase::EndActions || Seat->Campaign.Turn != ArtifactFixtureTurn ||
                    Seat->Campaign.EndActions.Num() != 1 || Capital->ArmyUnits != ArtifactBeforeTo ||
                    !(Capital->Relics.Held & ArtifactMask) ||
                    !(SkaldRelics::Locked(Seat->Campaign.EndActions) & ArtifactMask)) return;
                for (const auto& Expected : ArtifactExpectedSave->Territories) {
                    const auto* Site = Map->GetTerritoryById(Expected.TerritoryID);
                    if (!Site || !Site->OwningPlayer || Site->OwningPlayer->GetStablePlayerId() != Expected.OwnerPlayerID ||
                        Site->ArmyUnits != Expected.ArmyUnits || Site->Relics.Held != Expected.Relics.Held ||
                        Site->Relics.Retired != Expected.Relics.Retired || Site->Relics.Used() != Expected.Relics.Used()) return;
                }
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Restored delivery, armies, phase and travel lock"));
                FPlatformMisc::RequestExit(false);
                return;
            }
            if (bOffering) {
                if (Turns->GetCurrentPhase() == ETurnPhase::Reinforcement &&
                    (Capital->Relics.Retired & ArtifactMask) == ArtifactMask && !(Capital->Relics.Held & ArtifactMask) &&
                    Capital->ArmyUnits == ArtifactBeforeTo + SkaldRelics::Value(ArtifactMask)) {
                    UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Offering retired artifact and granted local troops"));
                    FPlatformMisc::RequestExit(false);
                    return;
                }
                if (Turns->GetCurrentPhase() != ETurnPhase::Revolt || !Seat->Campaign.bChoosingRelics) return;
                if (ArtifactStandaloneStep == 0 && HUD->HasTroopDialog() && CouncilScreenshot(TEXT("Offering"))) {
                    for (int32 I=0; I<10; ++I) if (ArtifactMask & SkaldRelics::Bit(I)) {
                        if (ClickCouncil(*HUD, SkaldRelics::Catalogue[I].Title)) ++ArtifactStandaloneStep;
                        break;
                    }
                } else if (ArtifactStandaloneStep == 1 && CouncilScreenshot(TEXT("OfferingSelected")) && ClickCouncil(*HUD, TEXT("Surrender selected"))) ++ArtifactStandaloneStep;
                return;
            }
            if (Turns->GetCurrentPhase() != ETurnPhase::EndActions || Seat->Campaign.Turn != ArtifactFixtureTurn) return;
            if (ArtifactStandaloneStep == 0) {
                // Confirm the restored HUD can inspect this specific holding before moving.
                if (!bArtifactCouncilReady) {
                    if (!HUD->HasTroopDialog()) {
                        HUD->InspectOverviewTerritory(Field);
                        ClickCouncil(*HUD, TEXT("War Council"));
                    } else if (ClickCouncil(*HUD, TEXT("Back to map"))) {
                        bArtifactCouncilReady = true;
                    }
                    return;
                }
                if (HUD->HasTroopDialog()) return;
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Delivery source=%d held=%d target=%d mask=%d"),
                    ArtifactFrom, Field->Relics.Held, ArtifactTo, ArtifactMask);
                HUD->SubmitMove(ArtifactFrom, ArtifactTo, 1);
                if (!HUD->HasTroopDialog()) {
                    UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Baggage prompt missing after restored move request"));
                    FPlatformMisc::RequestExitWithStatus(false, 1);
                    return;
                }
                ++ArtifactStandaloneStep;
            } else if (ArtifactStandaloneStep == 1 && HUD->HasTroopDialog() && CouncilButton(*HUD, TEXT("Load")) && CouncilScreenshot(TEXT("Baggage")) && ClickCouncil(*HUD, TEXT("Load"))) {
                ++ArtifactStandaloneStep;
            } else if (ArtifactStandaloneStep == 2 && CouncilScreenshot(TEXT("BaggageLoaded")) && ClickCouncil(*HUD, TEXT("Move 1 point"))) {
                ++ArtifactStandaloneStep;
            } else if (ArtifactStandaloneStep == 3 && Seat->Campaign.EndActions.Num() == 1 &&
                (Capital->Relics.Held & ArtifactMask) == ArtifactMask && !(Field->Relics.Held & ArtifactMask) &&
                Field->ArmyUnits == ArtifactBeforeFrom - 1 && Capital->ArmyUnits == ArtifactBeforeTo + 1) {
                auto* Save = NewObject<USkaldSaveGame>();
                Mode->FillSaveGame(Save);
                FText Error;
                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error) || !USkaldSaveGameLibrary::SaveSkaldGame(Save, LiveSlot, 0)) return;
                UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Live delivery saved"));
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
    }

    bool ObservePrintedAtlas(AWorldMap& Map, const TCHAR* Stage)
    {
        using namespace SkaldTotalWar;
        if (!Map.IsWorldActive() || Map.Territories.Num() != UE_ARRAY_COUNT(Cards)) return false;
        ATerritory* Sites[UE_ARRAY_COUNT(Cards)]{};
        TSet<int32> Ids;
        for (ATerritory* Site : Map.Territories) {
            if (!IsValid(Site) || !Site->bPrintedAnchor || !Site->bAtlasRules || Site->TerritoryID <= 0 || Ids.Contains(Site->TerritoryID)) return false;
            const int32 I = SkaldPrint::Index(TCHAR_TO_UTF8(*Site->TerritoryName));
            if (I<0 || Sites[I] || Site->bIsCapital != Cards[I].Capital || Site->ContinentID != Cards[I].Realm) return false;
            Sites[I] = Site;
            Ids.Add(Site->TerritoryID);
            if (Map.HasAuthority()) {
                const auto* Position = Map.SpawnedLocations.Find(Site->TerritoryID);
                if (!Position || !Position->Equals(Site->GetActorLocation(), .1)) return false;
            }
        }
        int32 Count = 0;
        TArray<FString> Layout;
        for (int32 I=0; I<UE_ARRAY_COUNT(Cards); ++I) {
            TSet<ATerritory*> Expected;
            for (const auto& Link : Links) {
                if (Link.Kind == ERoute::Ocean) continue;
                if (Link.A == I) Expected.Add(Sites[Link.B]);
                if (Link.B == I) Expected.Add(Sites[Link.A]);
            }
            if (Sites[I]->AdjacentTerritories.Num() != Expected.Num()) return false;
            for (auto* Adjacent : Sites[I]->AdjacentTerritories) if (!Expected.Contains(Adjacent)) return false;
            Count += Expected.Num();
            const auto Position = Sites[I]->GetActorLocation();
            Layout.Add(FString::Printf(TEXT("%d:%d:%.2f:%.2f:%.2f"),I,Sites[I]->TerritoryID,Position.X,Position.Y,Position.Z));
        }
        if (Count != 166) return false;
        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AtlasLayout Stage=%s Sites=42 Capitals=6 Immediate=83 Ocean=1 Positions=%s"), Stage, *FString::Join(Layout,TEXT(",")));
        return true;
    }

    bool ExercisePrintedAtlas(ASkaldPlayerController& PC, AWorldMap& Map)
    {
        auto* Pawn = Cast<ASkald_PlayerCharacter>(PC.GetPawn());
        auto* HUD = PC.GetHUDWidget();
        auto* Boom = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
        if (!Pawn || !Boom || !HUD || !HUD->WidgetTree || HUD->HasTroopDialog()) return false;
        auto Find = [&](const TCHAR* Name) -> ATerritory* {
            for (ATerritory* T : Map.Territories) if (T && T->TerritoryName == Name) return T;
            return nullptr;
        };
        auto ClickToken = [&](ATerritory* Site) {
            TArray<UWidget*> Widgets;
            HUD->WidgetTree->GetAllWidgets(Widgets);
            for (UWidget* Widget : Widgets) {
                auto* Token = Cast<USkaldMapTokenButton>(Widget);
                if (Token && Token->Holding.Get() == Site && Token->GetParent() && Token->GetParent()->IsVisible()) {
                    Token->OnClicked.Broadcast();
                    return true;
                }
            }
            return false;
        };
        auto HasRoute = [&](const TCHAR* Label) {
            TArray<UWidget*> Widgets;
            HUD->WidgetTree->GetAllWidgets(Widgets);
            for (auto* Widget : Widgets) if (auto* Text = Cast<UTextBlock>(Widget))
                if (Text->IsVisible() && Text->GetText().ToString().Contains(Label)) return true;
            return false;
        };
        auto* Top = Find(TEXT("Howling Veil"));
        auto* West = Find(TEXT("Frayton"));
        auto* East = Find(TEXT("Killbrooke"));
        auto* Bridge = Find(TEXT("Brell"));
        if (!Top || !West || !East || !Bridge) return false;
        constexpr double Alpha = (SkaldPrint::Pins[0].X-SkaldPrint::Pins[10].X)/(SkaldPrint::Pins[33].X-SkaldPrint::Pins[10].X);
        const float North = (Top->GetActorLocation()-FMath::Lerp(West->GetActorLocation(),East->GetActorLocation(),Alpha)).Rotation().Yaw;
        const double Now = FPlatformTime::Seconds();
        switch (AtlasUIStep) {
        case -3:
            AtlasPanOrigin=Pawn->GetActorLocation();
            AtlasYaw=PC.GetControlRotation().Yaw;
            PC.InputKey(FInputKeyParams(EKeys::W,IE_Pressed,1.));
            PC.InputKey(FInputKeyParams(EKeys::D,IE_Pressed,1.));
            AtlasUIAt=Now+.3;
            ++AtlasUIStep;
            break;
        case -2:
            if (Now<AtlasUIAt) break;
            PC.InputKey(FInputKeyParams(EKeys::W,IE_Released,0.));
            PC.InputKey(FInputKeyParams(EKeys::D,IE_Released,0.));
            AtlasForwardPan=Pawn->GetActorLocation()-AtlasPanOrigin;
            AtlasPanOrigin=Pawn->GetActorLocation();
            PC.InputKey(FInputKeyParams(EKeys::S,IE_Pressed,1.));
            PC.InputKey(FInputKeyParams(EKeys::A,IE_Pressed,1.));
            PC.InputKey(FInputKeyParams(EKeys::E,IE_Pressed,1.));
            AtlasUIAt=Now+.3;
            ++AtlasUIStep;
            break;
        case -1:
            if (Now<AtlasUIAt) break;
            PC.InputKey(FInputKeyParams(EKeys::S,IE_Released,0.));
            PC.InputKey(FInputKeyParams(EKeys::A,IE_Released,0.));
            PC.InputKey(FInputKeyParams(EKeys::E,IE_Released,0.));
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AtlasKeyboard WASD=%d E=%d"),
                AtlasForwardPan.Size()>10. && FVector::DotProduct(AtlasForwardPan,Pawn->GetActorLocation()-AtlasPanOrigin)<0.,
                FMath::Abs(FMath::FindDeltaAngleDegrees(AtlasYaw,PC.GetControlRotation().Yaw))>2.);
            ++AtlasUIStep;
            break;
        case 0:
            // Frame the board for inspection using the production zoom and
            // north control. Centering the local camera is presentation only.
            PC.RequestSelectTerritory(nullptr);
            Pawn->SetActorLocation(FVector(Map.GetActorLocation().X,Map.GetActorLocation().Y,Pawn->GetActorLocation().Z));
            AtlasInitialZoom=Boom->TargetArmLength;
            Pawn->AdjustZoom(-100.f);
            AtlasUIAt = Now+1.5;
            ++AtlasUIStep;
            break;
        case 1:
            if (Now < AtlasUIAt) break;
            AtlasZoom = Boom->TargetArmLength;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AtlasZoom From=%.1f To=%.1f"),AtlasInitialZoom,AtlasZoom);
            AtlasCameraLocation = Pawn->GetActorLocation();
            AtlasYaw = PC.GetControlRotation().Yaw;
            PC.InputKey(FInputKeyParams(EKeys::Q, IE_Pressed, 1.));
            AtlasUIAt = Now+.45;
            ++AtlasUIStep;
            break;
        case 2:
            if (Now < AtlasUIAt) break;
            PC.InputKey(FInputKeyParams(EKeys::Q, IE_Released, 0.));
            if (FMath::Abs(FMath::FindDeltaAngleDegrees(AtlasYaw,PC.GetControlRotation().Yaw)) < 2.) {
                // Offscreen input can lack Slate keyboard focus; exercise
                // the same bound native axis handler explicitly in that case.
                for (int32 I=0; I<30; ++I) Pawn->BattleRotateCamera(-1.f);
            }
            AtlasUIAt = Now+1.;
            ++AtlasUIStep;
            break;
        case 3:
            if (Now < AtlasUIAt || FMath::Abs(FMath::FindDeltaAngleDegrees(AtlasYaw,PC.GetControlRotation().Yaw)) < 2.) break;
            if (ClickCouncil(*HUD,TEXT("North Up"))) { AtlasUIAt=Now+1.5; ++AtlasUIStep; }
            break;
        case 4:
            if (Now < AtlasUIAt || FMath::Abs(FMath::FindDeltaAngleDegrees(North,PC.GetControlRotation().Yaw)) > 2. ||
                !Pawn->GetActorLocation().Equals(AtlasCameraLocation,5.) || !FMath::IsNearlyEqual(Boom->TargetArmLength,AtlasZoom,5.f)) break;
            if (CouncilScreenshot(TEXT("AtlasNorth")) && ClickToken(West)) { AtlasUIAt=Now+1.; ++AtlasUIStep; }
            break;
        case 5:
            if (Now < AtlasUIAt || !West->IsSelectionVisibleToLocalPlayer() || !HasRoute(TEXT("Ocean (2 turns)"))) break;
            if (CouncilScreenshot(TEXT("AtlasOcean"))) {
                PC.RequestSelectTerritory(nullptr);
                Pawn->SetActorLocation(AtlasCameraLocation);
                AtlasUIAt=Now+.5;
                ++AtlasUIStep;
            }
            break;
        case 6:
            // A visual-only foreign inspection need not change the replicated
            // map's selection pointer. Verify the next visible card in case 7.
            if (Now >= AtlasUIAt) {
                Pawn->SetActorLocation(AtlasCameraLocation);
                if (ClickToken(Bridge)) { AtlasUIAt=Now+1.; ++AtlasUIStep; }
            }
            break;
        case 7:
            if (Now < AtlasUIAt || !Bridge->IsSelectionVisibleToLocalPlayer() || !HasRoute(TEXT("Bridge")) || !HasRoute(TEXT("Sea"))) break;
            if (CouncilScreenshot(TEXT("AtlasBridge"))) {
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AtlasUI NorthConfirmed TokensSelected RouteCardsVerified"));
                ++AtlasUIStep;
                return true;
            }
            break;
        default: return true;
        }
        return false;
    }

    bool ExerciseCouncil(ASkaldPlayerController& PC, ATerritory* Capital)
    {
        auto* HUD = PC.GetHUDWidget();
        if (!HUD || !HUD->WidgetTree || !Capital) return false;
        // Exercise the actual modal chart and let the ordinary HUD refresh run
        // between interactions. The chart must remain open while it owns input.
        if (VoyageCaptureStep < 3)
        {
            if (VoyageCaptureStep == 0 && ClickCouncil(*HUD, TEXT("Voyages"))) ++VoyageCaptureStep;
            else if (VoyageCaptureStep == 1 && HUD->HasTroopDialog() && CouncilScreenshot(TEXT("Voyages")) &&
                     ClickCouncil(*HUD, TEXT("Next"))) ++VoyageCaptureStep;
            else if (VoyageCaptureStep == 2 && HUD->HasTroopDialog() && CouncilScreenshot(TEXT("VoyagesNext")) &&
                     ClickCouncil(*HUD, TEXT("Close"))) ++VoyageCaptureStep;
            return false;
        }
        switch (CouncilCaptureStep)
        {
        case 0:
            HUD->InspectOverviewTerritory(Capital);
            if (ClickCouncil(*HUD, TEXT("War Council"))) ++CouncilCaptureStep;
            break;
        case 1:
            if (HUD->HasTroopDialog() && CouncilScreenshot(TEXT("Open")) && ClickCouncil(*HUD, TEXT("Next holding"))) ++CouncilCaptureStep;
            break;
        case 2:
            if (CouncilScreenshot(TEXT("Next")) && ClickCouncil(*HUD, TEXT("Previous holding"))) ++CouncilCaptureStep;
            break;
        case 3:
            if (ClickCouncil(*HUD, TEXT("Scaling ladders"))) ++CouncilCaptureStep;
            break;
        case 4:
            if (CouncilScreenshot(TEXT("Selected")))
            {
                PC.ServerRequestCapitalEngineering(WorksTo, SkaldWorks::Gate);
                PC.ServerRequestCapitalEngineering(WorksFrom, 255);
                if (ClickCouncil(*HUD, TEXT("Confirm")) && !HUD->HasTroopDialog())
                {
                    PC.ServerRequestCapitalEngineering(WorksFrom, SkaldWorks::Gate);
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CouncilUI ConstructionConfirmed"));
                    return true;
                }
            }
            break;
        }
        return false;
    }

    bool ExerciseBaggage(ASkaldPlayerController& PC)
    {
        auto* HUD = PC.GetHUDWidget();
        if (!HUD || !HUD->WidgetTree) return false;
        switch (BaggageCaptureStep)
        {
        case 0:
            HUD->SubmitMove(WorksFrom, WorksTo, 1);
            ++BaggageCaptureStep;
            break;
        case 1:
            if (HUD->HasTroopDialog() && CouncilButton(*HUD, TEXT("Move 1 point")) && CouncilScreenshot(TEXT("BaggageZero")) &&
                ClickCouncil(*HUD, TEXT("Cancel")) && !HUD->HasTroopDialog()) ++BaggageCaptureStep;
            break;
        case 2:
            HUD->SubmitMove(WorksFrom, WorksTo, 1);
            ++BaggageCaptureStep;
            break;
        case 3:
            if (ClickCouncil(*HUD, TEXT("Scaling ladders"))) ++BaggageCaptureStep;
            break;
        case 4:
            if (CouncilScreenshot(TEXT("BaggageLoaded")) && ClickCouncil(*HUD, TEXT("Move 1 point")) && !HUD->HasTroopDialog())
            {
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CouncilUI BaggageConfirmed"));
                return true;
            }
            break;
        }
        return false;
    }

    // Round two of --engineering. Wait for the replicated history AND territory
    // snapshots before each command. The two actors need not arrive in order.
    void TickEngineering(ASkaldPlayerController& PC, ASkaldPlayerState& Player, AWorldMap& Map)
    {
        const auto& History = Player.Campaign.EndActions;
        if (!WorksStep)
        {
            for (ATerritory* Capital : Map.Territories)
            {
                if (!Capital || !Capital->bIsCapital || Capital->OwningPlayer != &Player ||
                    Capital->MobilePoints() < 1) continue;
                if (bTacticalArtifacts && !Capital->Relics.Held) continue;
                for (ATerritory* Adj : Map.Territories)
                {
                    if (!Adj || Adj->OwningPlayer != &Player || Adj->bIsCapital || !Adj->MobilePoints()) continue;
                    TArray<ATerritory*> Route;
                    if (!Map.FindTransportPath(Capital, Adj, Route, 1, 0) || Route.Num() < 2) continue;
                    for (ATerritory* Second : Map.Territories)
                    {
                        if (!Second || Second == Capital || !Second->bIsCapital || Second->OwningPlayer != &Player) continue;
                        WorksFrom = Capital->TerritoryID;
                        WorksTo = Adj->TerritoryID;
                        WorksOther = Second->TerritoryID;
                        WorksStart = Capital->ArmyUnits;
                        WorksEnd = Adj->ArmyUnits;
                        WorksResources = Player.Resources;
                        WorksStep = CouncilCapturePrefix.IsEmpty() ? 1 : -2;
                        if (WorksStep == -2) return;
                        PC.ServerRequestCapitalEngineering(WorksTo, SkaldWorks::Gate);
                        PC.ServerRequestCapitalEngineering(WorksFrom, 255);
                        PC.ServerRequestCapitalEngineering(WorksFrom, SkaldWorks::Ladders);
                        PC.ServerRequestCapitalEngineering(WorksFrom, SkaldWorks::Gate);
                        return;
                    }
                }
            }
            // The server seeds artifact custody when this phase begins. The
            // phase and territory actors can arrive in separate packets.
            if (bTacticalArtifacts) return;
            UE_LOG(LogTemp, Error, TEXT("[NetworkMatch] No supplied capital with a friendly regular route"));
            WorksStep = -1;
            return;
        }
        auto* From = Map.GetTerritoryById(WorksFrom);
        auto* To = Map.GetTerritoryById(WorksTo);
        auto* Second = Map.GetTerritoryById(WorksOther);
        if (!From || !To || !Second || Player.Resources != WorksResources) return;
        if (WorksStep == -2)
        {
            if (ExerciseCouncil(PC, From)) WorksStep = 1;
            return;
        }
        SkaldWorks::Stock Load;
        Load.Qty[SkaldWorks::Ladders] = 1;
        FSkaldStores Manifest;
        Manifest.Write(Load);
        if (bTacticalArtifacts) Manifest.Artifacts = Player.Campaign.bOpensRound ? 1 : 2;
        if (WorksStep == 1 && History.Num() == 1 && History[0].bEngineering &&
            From->Equipment.Read().Qty[SkaldWorks::Ladders] == 1)
        {
            if (!CouncilCapturePrefix.IsEmpty())
            {
                if (ExerciseBaggage(PC)) WorksStep = 2;
            }
            else
            {
                WorksStep = 2;
                PC.ServerFortifyWithEquipment(WorksFrom, WorksTo, 1, Manifest);
            }
        }
        else if (WorksStep == 2 && History.Num() == 2 && To->Equipment.Read().Qty[SkaldWorks::Ladders] == 1 &&
                 From->Equipment.Read().Qty[SkaldWorks::Ladders] == 0)
        {
            if (bTacticalArtifacts && (To->Relics.Held!=Manifest.Artifacts || From->Relics.Held ||
                History[1].Cargo.Artifacts!=Manifest.Artifacts)) return;
            WorksStep = 3;
            PC.ServerFortifyWithEquipment(WorksTo, WorksFrom, 1, Manifest);
            PC.ServerRequestCapitalEngineering(WorksOther, SkaldWorks::Gate);
        }
        else if (WorksStep == 3 && History.Num() == 3 && History[2].bEngineering &&
                 Second->Equipment.Read().Qty[SkaldWorks::Gate] == 1 && From->ArmyUnits == WorksStart-1 &&
                 To->ArmyUnits == WorksEnd+1 && !From->Equipment.Read().Qty[SkaldWorks::Gate])
        {
            CampaignFinishedRound = 2;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Works Player=%d From=%d To=%d Gate=%d"),
                Player.GetStablePlayerId(), WorksFrom, WorksTo, WorksOther);
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignRoundFinished Player=%d Round=2 Used=3"),
                Player.GetStablePlayerId());
            PC.EndTurn();
        }
    }

    // Drive the ordinary commands through two complete rounds. No ownership,
    // phase, army or action state is assigned by the scenario.
    void TickCampaignActions(ASkaldPlayerController& PC, ASkaldPlayerState& Player,
                             ATurnManager& Turns, AWorldMap& Map)
    {
        const int32 Round = Player.Campaign.Turn;
        if (Round < 1 || Round > 2 || CampaignFinishedRound >= Round) return;
        const ETurnPhase Phase = Turns.GetCurrentPhase();
        if (Phase == ETurnPhase::Reinforcement)
        {
            if (Player.DeployableUnits == 0) PC.EndPhase();
            return;
        }
        if (Phase == ETurnPhase::Attack)
        {
            // Reliable duplicate End Attack must leave the action window open.
            PC.EndPhase();
            PC.EndPhase();
            return;
        }
        if (Phase != ETurnPhase::EndActions) return;
        if (Round == 1 && !OverviewCapturePath.IsEmpty())
        {
            if (!OverviewCaptureRequestedAt) OverviewCaptureRequestedAt = FPlatformTime::Seconds();
            if (!bOverviewScreenshotRequested && FPlatformTime::Seconds() - OverviewCaptureRequestedAt >= 1.0)
            {
                FScreenshotRequest::RequestScreenshot(OverviewCapturePath, true, false);
                bOverviewScreenshotRequested = true;
            }
            if (!IFileManager::Get().FileExists(*OverviewCapturePath)) return;
        }

        if (Round == 2)
        {
            if (bArtifactRun)
            {
                const auto& Orders = Player.Campaign.EndActions;
                if (!SearchSite)
                {
                    for (ATerritory* Site : Map.Territories)
                    {
                        if (!Site || Site->OwningPlayer != &Player || Site->bIsCapital || Site->ArmyUnits < 5) continue;
                        SearchSite = Site->TerritoryID;
                        if (!CouncilCapturePrefix.IsEmpty()) return;
                        PC.ServerSearchArtifact(SearchSite,1,0);
                        PC.ServerSearchArtifact(SearchSite,2,0);
                        PC.ServerSearchArtifact(SearchSite,2,0);
                        return;
                    }
                    return;
                }
                auto* Field = Map.GetTerritoryById(FMath::Abs(SearchSite));
                if (!Field) return;
                if (!CouncilCapturePrefix.IsEmpty() && Orders.Num() < 2)
                {
                    auto* HUD = PC.GetHUDWidget();
                    if (!HUD) return;
                    if (!HUD->HasTroopDialog()) {
                        HUD->InspectOverviewTerritory(Field);
                        ClickCouncil(*HUD, TEXT("War Council"));
                        return;
                    }
                    if (!CouncilScreenshot(Orders.IsEmpty() ? TEXT("Reliquary") : TEXT("SearchMiss"))) return;
                    if (Orders.IsEmpty() && SearchSite > 0) {
                        if (ClickCouncil(*HUD, TEXT("Search"))) SearchSite = -SearchSite;
                    } else if (Orders.Num() == 1 && SearchSite < 0 && Field->Relics.Attempts == 1) {
                        if (ClickCouncil(*HUD, TEXT("Search"))) SearchSite = FMath::Abs(SearchSite);
                    }
                    return;
                }
                if (SearchSite > 0 && Orders.Num()==1 && !Orders[0].Discovery && Field->Relics.Attempts==1)
                {
                    PC.ServerSearchArtifact(SearchSite,2,1);
                    SearchSite = -SearchSite;
                    return;
                }
                if (Orders.Num()!=2 || !Field->Relics.bDiscovered || Field->Relics.Attempts!=2 ||
                    Field->Relics.Held!=Orders[1].Discovery || !Orders[1].Discovery) return;
                if (!CouncilCapturePrefix.IsEmpty()) {
                    auto* HUD = PC.GetHUDWidget();
                    if (!HUD) return;
                    if (!HUD->HasTroopDialog()) {
                        HUD->InspectOverviewTerritory(Field);
                        ClickCouncil(*HUD, TEXT("War Council"));
                        return;
                    }
                    if (!CouncilScreenshot(TEXT("ReliquaryFound"))) return;
                    ClickCouncil(*HUD, TEXT("Back to map"));
                }
                if (bHost && ArtifactFixtureSlot.StartsWith(TEXT("Automation_Artifact_"))) {
                    auto* Mode = PC.GetWorld()->GetAuthGameMode<ASkaldGameMode>();
                    auto* Save = NewObject<USkaldSaveGame>();
                    if (!Mode) return;
                    Mode->FillSaveGame(Save);
                    const int32 HumanId = Player.GetStablePlayerId();
                    for (auto& Controller : Save->Controllers) Controller.bIsAI = Controller.PlayerId != HumanId;
                    for (auto& Participant : Save->GameFlow.TurnOrder) Participant.bIsAI = Participant.PlayerId != HumanId;
                    for (auto& Seat : Save->Players) {
                        Seat.Campaign.EndActions.Reset();
                    }
                    FText Error;
                    if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error) ||
                        !USkaldSaveGameLibrary::SaveSkaldGame(Save, ArtifactFixtureSlot, 0)) {
                        UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Fixture failed: %s"), *Error.ToString());
                        return;
                    }
                    UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Fixture saved"));
                    ArtifactFixtureSlot.Reset();
                }
                PC.ServerSearchArtifact(Field->TerritoryID,2,2);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Search Player=%d Site=%d Mask=%d Miss=%d Rerolls=%d"),
                    Player.GetStablePlayerId(), Field->TerritoryID, Orders[1].Discovery, Orders[0].SearchDie, Orders[1].Rerolls);
                CampaignFinishedRound = Round;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignRoundFinished Player=%d Round=2 Used=2"), Player.GetStablePlayerId());
                PC.EndTurn();
                return;
            }
            if (bEngineeringRun) {
                TickEngineering(PC, Player, Map);
                return;
            }
            if (!Player.Campaign.EndActions.IsEmpty()) return;
            CampaignFinishedRound = Round;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignRoundFinished Player=%d Round=%d Used=0"), Player.GetStablePlayerId(), Round);
            PC.EndTurn();
            return;
        }

        auto& History = Player.Campaign.EndActions;
        if (FortifyStep == 0)
        {
            if (!History.IsEmpty()) return;
            for (ATerritory* Source : Map.Territories)
            {
                if (!IsValid(Source) || Source->OwningPlayer != &Player ||
                    Source->bIsCapital || Source->MobilePoints() < 3) continue;
                for (ATerritory* Target : Source->AdjacentTerritories)
                {
                    if (!IsValid(Target) || Target->OwningPlayer != &Player ||
                        Target->bIsCapital || Target->MobilePoints() < 1 || !SkaldSea::CanSail(Source,Target,3)) continue;
                    FortifySource = Source->TerritoryID;
                    FortifyTarget = Target->TerritoryID;
                    FortifySourceStart = Source->ArmyUnits;
                    FortifyTargetStart = Target->ArmyUnits;
                    FortifyStep = 1;
                    PC.ServerHandleMove(FortifySource, FortifyTarget, 0);
                    for (ATerritory* Other : Map.Territories)
                    {
                        if (!IsValid(Other) || Other == Source || Other->OwningPlayer != &Player) continue;
                        TArray<ATerritory*> Path;
                        if (!Map.FindPath(Source, Other, Path))
                        {
                            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignDisconnectedRouteTested Player=%d"), Player.GetStablePlayerId());
                            PC.ServerHandleMove(FortifySource, Other->TerritoryID, 1);
                            break;
                        }
                    }
                    PC.ServerHandleMove(FortifySource, FortifyTarget, 1);
                    return;
                }
            }
            return;
        }
        ATerritory* Source = Map.GetTerritoryById(FortifySource);
        ATerritory* Target = Map.GetTerritoryById(FortifyTarget);
        if (!IsValid(Source) || !IsValid(Target)) return;
        auto Matches = [&](int32 Count, int32 Delta) {
            return History.Num() == Count && Source->ArmyUnits == FortifySourceStart - Delta &&
                Target->ArmyUnits == FortifyTargetStart + Delta;
        };
        if (FortifyStep == 1 && Matches(1, 1))
        {
            FortifyStep = 2;
            PC.ServerHandleMove(FortifySource, FortifyTarget, 1);
        }
        else if (FortifyStep == 2 && Matches(2, 2))
        {
            // The target has two arrivals. Request a transfer that would include
            // one locked arrival, although its aggregate mobile count is sufficient.
            FortifyStep = 3;
            FortifyCheckAt = FPlatformTime::Seconds() + 1.5;
            PC.ServerHandleMove(FortifyTarget, FortifySource, Target->MobilePoints() - 1);
        }
        else if (FortifyStep == 3 && FPlatformTime::Seconds() >= FortifyCheckAt && Matches(2, 2))
        {
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignLockedArrivalRejected Player=%d"), Player.GetStablePlayerId());
            FortifyStep = 4;
            PC.ServerHandleMove(FortifyTarget, FortifySource, 1);
        }
        else if (FortifyStep == 4 && Matches(3, 1))
        {
            FortifyStep = 5;
            FortifyCheckAt = FPlatformTime::Seconds() + 1.5;
            PC.ServerHandleMove(FortifySource, FortifyTarget, 1);
        }
        else if (FortifyStep == 5 && FPlatformTime::Seconds() >= FortifyCheckAt && Matches(3, 1))
        {
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignFourthActionRejected Player=%d"), Player.GetStablePlayerId());
            CampaignFinishedRound = Round;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignRoundFinished Player=%d Round=%d Used=3"), Player.GetStablePlayerId(), Round);
            PC.EndTurn();
        }
    }

    bool ExerciseFateUI(ASkaldPlayerController& PC, const ASkaldPlayerState& Player)
    {
        if (CouncilCapturePrefix.IsEmpty() || Player.Campaign.FateHistory.IsEmpty()) return false;
        const int32 Round = Player.Campaign.FateRound;
        if (Round > 3) return false;
        auto* HUD = PC.GetHUDWidget();
        if (!HUD) return true;
        const double Now = FPlatformTime::Seconds();
        if (FateUIRound != Round) {
            FateUIRound = Round;
            FateUIStep = 0;
            FateUIAt = Now + .5;
        }
        if (Now < FateUIAt) return true;
        if (Round == 2) {
            if (FateUIStep == 0 && CouncilButton(*HUD, TEXT("FATE")) && CouncilScreenshot(TEXT("FateReveal")) &&
                ClickCouncil(*HUD, TEXT("FATE"))) ++FateUIStep;
            else if (FateUIStep == 1 && CouncilButton(*HUD, TEXT("Close chronicle")) && CouncilScreenshot(TEXT("FateChronicle")) &&
                ClickCouncil(*HUD, TEXT("Close chronicle"))) {
                ++FateUIStep;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] FateUI Round=2 RevealAndChronicleVerified"));
            }
            return FateUIStep < 2;
        }
        if (FateUIStep == 0 && ClickCouncil(*HUD, TEXT("FATE"))) ++FateUIStep;
        else if (FateUIStep == 1 && ClickCouncil(*HUD, TEXT("Earlier round"))) ++FateUIStep;
        else if (FateUIStep == 2 && CouncilButton(*HUD, TEXT("Later round")) && CouncilScreenshot(TEXT("FateEarlier")) &&
                 ClickCouncil(*HUD, TEXT("Later round"))) ++FateUIStep;
        else if (FateUIStep == 3 && CouncilButton(*HUD, TEXT("Earlier round")) && CouncilScreenshot(TEXT("FateLater")) &&
                 ClickCouncil(*HUD, TEXT("Close chronicle"))) {
            ++FateUIStep;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] FateUI Round=3 HistoryNavigationVerified"));
        }
        return FateUIStep < 4;
    }

    bool ObserveCampaignTurns(ASkaldPlayerController& PC, ASkaldGameState& State, ASkaldPlayerState& Player, ATurnManager& Turns, UWorld& World)
    {
        if (ExerciseFateUI(PC, Player)) return true;
        const ASkaldPlayerState* ActiveSeat = nullptr;
        if (bArtifactRun && Turns.HasAuthority() && !bArtifactSeeded)
        {
            // Each seat misses then finds a major. The second seat must reroll a duplicate.
            Turns.ArtifactTestRolls = {2,4,1,1, 3,4,2,1,3};
            bArtifactSeeded = true;
        }
        for (const ASkaldPlayerState* Seat : State.Players)
            if (Seat && Seat->GetStablePlayerId() == State.ActivePlayerId) ActiveSeat = Seat;
        if (bTacticalArtifacts && bEngineeringRun && Turns.HasAuthority() && ActiveSeat &&
            ActiveSeat->Campaign.Turn==2 && Turns.GetCurrentPhase()==ETurnPhase::EndActions &&
            !StockedSeats.Contains(State.ActivePlayerId)) {
            for (TActorIterator<AWorldMap> Map(&World); Map; ++Map) {
                if (!Map->IsWorldActive()) continue;
                for (ATerritory* Capital : Map->Territories) {
                    if (!Capital || Capital->OwningPlayer!=ActiveSeat || !Capital->bIsCapital || !Capital->MobilePoints()) continue;
                    for (ATerritory* Field : Map->Territories) {
                        TArray<ATerritory*> Route;
                        if (!Field || Field->OwningPlayer!=ActiveSeat || Field->bIsCapital || !Field->MobilePoints() ||
                            !Map->FindTransportPath(Capital,Field,Route,1,0) || Route.Num()<2) continue;
                        Capital->Relics.Held = ActiveSeat->Campaign.bOpensRound ? 1 : 2;
                        Capital->ForceNetUpdate();
                        StockedSeats.Add(State.ActivePlayerId);
                        break;
                    }
                    if (StockedSeats.Contains(State.ActivePlayerId)) break;
                }
            }
        }

        // Observe the active seat's persistent round counter even if the
        // reinforcement phase has already advanced before this polling tick.
        if (ActiveSeat && ActiveSeat->Campaign.Turn > 0 &&
            (Turns.GetCurrentPhase() == ETurnPhase::Reinforcement || Turns.GetCurrentPhase() == ETurnPhase::Attack ||
             Turns.GetCurrentPhase() == ETurnPhase::EndActions))
        {
            const FString Key = FString::Printf(TEXT("Player=%d Round=%d"), ActiveSeat->GetStablePlayerId(), ActiveSeat->Campaign.Turn);
            if (!ObservedCampaignTurns.Contains(Key))
            {
                ObservedCampaignTurns.Add(Key);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignTurnObserved %s"), *Key);
            }
        }
        if (!bCampaignOutOfTurnProbed && ActiveSeat && ActiveSeat != &Player &&
            Turns.GetCurrentPhase() == ETurnPhase::EndActions && ActiveSeat->Campaign.Turn == 1)
        {
            for (TActorIterator<AWorldMap> Map(&World); Map && !bCampaignOutOfTurnProbed; ++Map)
            {
                for (ATerritory* Source : Map->Territories)
                {
                    if (!IsValid(Source) || Source->OwningPlayer != &Player || Source->MobilePoints() <= 0) continue;
                    for (ATerritory* Target : Source->AdjacentTerritories)
                    {
                        if (!IsValid(Target) || Target->OwningPlayer != &Player) continue;
                        bCampaignOutOfTurnProbed = true;
                        PC.ServerHandleMove(Source->TerritoryID, Target->TerritoryID, 1);
                        break;
                    }
                    if (bCampaignOutOfTurnProbed) break;
                }
            }
        }
        if (!ActiveSeat || ActiveSeat->Campaign.Turn < 3) return false;
        // Wait until the final active turn and the board have replicated on both peers.
        if (CampaignFinishedRound < 2 || Turns.GetCurrentPhase() != ETurnPhase::Reinforcement) return true;
        if (!CampaignFinalAt) CampaignFinalAt = FPlatformTime::Seconds() + 1.5;
        if (FPlatformTime::Seconds() >= CampaignFinalAt && !bCampaignCompleteLogged)
        {
            for (TActorIterator<AWorldMap> Map(&World); Map; ++Map)
            {
                if (!Map->IsWorldActive() || Map->Territories.Num() != 42) continue;
                if (bArtifactRun) {
                    TArray<FString> Holdings;
                    for (const ATerritory* Site : Map->Territories) {
                        if (!Site || !Site->OwningPlayer) return true;
                        if (Site->Relics.Attempts || Site->Relics.Held || Site->Relics.Retired)
                            Holdings.Add(FString::Printf(TEXT("%d:%d:%d:%d:%d:%d"),
                                Site->OwningPlayer->GetStablePlayerId(), Site->TerritoryID, Site->Relics.Held,
                                Site->Relics.Attempts, int32(Site->Relics.bDiscovered), Site->Relics.Retired));
                    }
                    Holdings.Sort();
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Artifacts %s"), *FString::Join(Holdings, TEXT(",")));
                }
                if (bEngineeringRun) {
                    TArray<FString> Inventory;
                    if (bTacticalArtifacts) {
                        for (const ATerritory* Holding : Map->Territories)
                            if (Holding && Holding->OwningPlayer && Holding->Relics.Held)
                                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Delivery Player=%d Site=%d Mask=%d"),
                                    Holding->OwningPlayer->GetStablePlayerId(),Holding->TerritoryID,Holding->Relics.Held);
                    }
                    for (const ATerritory* Site : Map->Territories) {
                        if (!Site || !Site->OwningPlayer) return true;
                        const auto Stock = Site->Equipment.Read();
                        for (int32 I=0; I<SkaldWorks::Count; ++I)
                            if (Stock.Qty[I]) Inventory.Add(FString::Printf(TEXT("%d:%d:%d:%d"),
                                Site->OwningPlayer->GetStablePlayerId(), Site->TerritoryID, I, Stock.Qty[I]));
                    }
                    Inventory.Sort();
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Stores %s"), *FString::Join(Inventory, TEXT(",")));
                }
                LogWorldCheckpoint(TEXT("CampaignFinal"), State, **Map);
                bCampaignCompleteLogged = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignTurnsComplete"));
                break;
            }
        }
        return true;
    }

    // The authority seeds a controlled prior-conquest board after the ordinary
    // opening. All subsequent revolt checks, choices and battles use public RPCs.
    bool CanWithdrawTo(const ATerritory& Site, const ATerritory& Other) const
    {
        return SkaldSea::Between(&Site,&Other) == SkaldSea::Route::Inland && (Site.bIsCapital || !Other.bIsCapital) &&
            !(Site.TerritoryName == TEXT("Frayton") && Other.TerritoryName == TEXT("Killbrooke")) &&
            !(Site.TerritoryName == TEXT("Killbrooke") && Other.TerritoryName == TEXT("Frayton"));
    }

    // Prefer a real two-destination defence without modifying the atlas or
    // its ownership. The final authority payload and HUD remain the oracle.
    static int32 CountExits(const ATerritory& Site)
    {
        int32 Count = 0;
        for (const ATerritory* Exit : Site.AdjacentTerritories)
            if (IsValid(Exit) && Exit != &Site && Exit->OwningPlayer == Site.OwningPlayer &&
                SkaldSea::CanSail(&Site,Exit,1)) ++Count;
        return Count;
    }

    void SeedRevoltScenario(ASkaldGameState& State, ATurnManager& Turns, UWorld& World)
    {
        if (!bHost || bRevoltSeeded) return;
        ASkaldPlayerState* Opener = nullptr;
        for (ASkaldPlayerState* Seat : State.Players)
            if (Seat && Seat->Campaign.bOpensRound) Opener = Seat;
        // Seed the prior-conquest fixture only after the opener's normal
        // first reinforcement grant has been deployed. Otherwise the grant
        // can change the controlled capital's defender and rebel budgets.
        if (!Opener || Opener->Campaign.Turn != 1 ||
            Opener->DeployableUnits != 0 || Opener->Campaign.Unplaced != 0 ||
            Turns.GetCurrentPhase() == ETurnPhase::ArmyPlacement ||
            (State.ActivePlayerId == Opener->GetStablePlayerId() &&
             Turns.GetCurrentPhase() != ETurnPhase::Attack &&
             Turns.GetCurrentPhase() != ETurnPhase::EndActions)) return;
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map)
        {
            if (!Map->IsWorldActive() || Map->Territories.Num() != 42) continue;
            ATerritory* Regular = nullptr;
            ATerritory* Capital = nullptr;
            ATerritory* Loyal = nullptr;
            ATerritory* SeaOrigin = nullptr;
            bool FoundMultiple = false;
            for (ATerritory* Site : Map->Territories)
            {
                if (!IsValid(Site) || Site->OwningPlayer != Opener) continue;
                bool Friendly = false, Hostile = false;
                bool ChainNeighbor = false;
                bool Multiple = false;
                ATerritory* FriendlySea = nullptr;
                for (ATerritory* Neighbor : Site->AdjacentTerritories)
                {
                    if (!IsValid(Neighbor)) continue;
                    Friendly |= Neighbor->OwningPlayer == Opener && CanWithdrawTo(*Site, *Neighbor);
                    Hostile |= Neighbor->OwningPlayer != Opener;
                    if (Neighbor->OwningPlayer && Neighbor->OwningPlayer != Opener &&
                        !Neighbor->bIsCapital && CanWithdrawTo(*Site,*Neighbor)) {
                        const int32 Routes = bWithdrawalRun ? CountExits(*Neighbor) : 0;
                        ChainNeighbor |= !bWithdrawalRun || Routes > 0;
                        Multiple |= Routes > 1;
                    }
                    if (!Neighbor->bIsCapital && SkaldSea::Between(Site, Neighbor) == SkaldSea::Route::Passage &&
                        (!FriendlySea || Neighbor->OwningPlayer == Opener)) FriendlySea = Neighbor;
                }
                if (!Site->bIsCapital && Friendly && Hostile &&
                    (!Regular || (bPreferMultipleExits && Multiple && !FoundMultiple)) &&
                    (!bMaritimeRun || FriendlySea) && (!bWarbandChain || ChainNeighbor)) {
                    FoundMultiple = Multiple;
                    Regular = Site;
                    SeaOrigin = FriendlySea;
                }
                if (Site->bIsCapital && !Capital)
                {
                    int32 OwnedInRealm = 0;
                    for (const ATerritory* Holding : Map->Territories)
                        if (IsValid(Holding) && Holding->OwningPlayer == Opener && Holding->ContinentID == Site->ContinentID)
                            ++OwnedInRealm;
                    const bool CompleteRealm = Site->ContinentID >= 1 && Site->ContinentID <= 6 &&
                        OwnedInRealm == SkaldCampaign::RealmSize[Site->ContinentID];
                    const bool CanRise = SkaldRevolt::Rises(1, SkaldRevolt::Modifier(bNaturalRevolts ? 10 : 14,
                        !Hostile, true, CompleteRealm));
                    if (CanRise && (bNaturalRevolts ? Hostile : Friendly)) Capital = Site;
                }
            }
            for (ATerritory* Site : Map->Territories)
                if (IsValid(Site) && Site->OwningPlayer == Opener && Site != Regular && Site != Capital && (!bMaritimeRun || Site != SeaOrigin))
                { Loyal = Site; break; }
            if (!Regular || !Capital || !Loyal)
            {
                UE_CLOG(FPlatformTime::Seconds() >= NextRevoltDiagnostic, LogTemp, Display,
                    TEXT("[NetworkMatch] RevoltFixtureUnavailable Regular=%s Capital=%s Loyal=%s"),
                    *GetNameSafe(Regular), *GetNameSafe(Capital), *GetNameSafe(Loyal));
                return;
            }
            if (bMaritimeRun && SeaOrigin) {
                // The randomized opening may put the two shores on opposing
                // sides. Establish the controlled prior-conquest route before
                // testing real revolt and attack RPCs; never change a capital.
                if (SeaOrigin->OwningPlayer != Opener) {
                    ATerritory* Exchange = nullptr;
                    for (ATerritory* Holding : Map->Territories)
                        if (Holding && Holding->OwningPlayer == Opener && !Holding->bIsCapital &&
                            Holding != Regular && Holding != Loyal && !Regular->AdjacentTerritories.Contains(Holding) &&
                            !Capital->AdjacentTerritories.Contains(Holding)) { Exchange = Holding; break; }
                    if (!Exchange) return;
                    Exchange->OwningPlayer = SeaOrigin->OwningPlayer;
                    SeaOrigin->OwningPlayer = Opener;
                    Exchange->RefreshAppearance();
                    Exchange->ForceNetUpdate();
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MaritimeFixtureExchange From=%d Exchange=%d"), SeaOrigin->TerritoryID, Exchange->TerritoryID);
                }
                auto Stock = SeaOrigin->Equipment.Read();
                Stock.Qty[SkaldWorks::Boat] = 1;
                SeaOrigin->Equipment.Write(Stock);
                SeaOrigin->ArmyUnits = FMath::Max(SeaOrigin->ArmyUnits, 13);
                SeaOrigin->RefreshAppearance();
                SeaOrigin->ForceNetUpdate();
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MaritimeSeed From=%d To=%d Boats=1"), SeaOrigin->TerritoryID, Regular->TerritoryID);
            }
            if (bWarbandChain) {
                for (ATerritory* Neighbor : Regular->AdjacentTerritories) {
                    if (!Neighbor || !CanWithdrawTo(*Regular,*Neighbor)) continue;
                    if (Neighbor->OwningPlayer==Opener && !Neighbor->bIsCapital) {
                        Neighbor->ArmyUnits=13;
                        Neighbor->ForceNetUpdate();
                    } else if (Neighbor->OwningPlayer && Neighbor->OwningPlayer!=Opener && !Neighbor->bIsCapital) {
                        Neighbor->ArmyUnits=bWithdrawalRun ? 3 : 1;
                        Neighbor->ForceNetUpdate();
                    }
                }
            }
            Regular->ArmyUnits = 5;
            // The smoke run also exercises actual evacuation and re-preparation.
            // Natural certification retains the original five-versus-ten battle.
            Capital->ArmyUnits = bNaturalRevolts ? 10 : 14;
            for (ATerritory* Site : {Regular, Capital, Loyal})
            {
                Site->Unrest = FSkaldUnrest{};
                Site->Unrest.DueTurn = 2;
                Site->RefreshAppearance();
                Site->ForceNetUpdate();
                Turns.SetRevoltTestRoll(Site->TerritoryID, Site == Loyal ? 6 : 1, 3);
            }
            RevoltRegularSite = Regular->TerritoryID;
            RevoltCapitalSite = Capital->TerritoryID;
            RevoltLoyalSite = Loyal->TerritoryID;
            bRevoltSeeded = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltSeed Owner=%d Regular=%d Capital=%d Loyal=%d"),
                Opener->GetStablePlayerId(), RevoltRegularSite, RevoltCapitalSite, RevoltLoyalSite);
            return;
        }
    }

    bool CaptureCompany(ASkaldPlayerController& Local, const FSkaldCampaignSeat& Book)
    {
        if (TacticalCapturePrefix.IsEmpty() || CompanyCaptureStep >= 3) return true;
        auto* HUD=Local.GetHUDWidget();
        if (!HUD) return false;
        auto Screenshot=[&](const TCHAR* Label) {
            const FString Path=TacticalCapturePrefix+TEXT("-")+Label+TEXT(".png");
            if (IFileManager::Get().FileExists(*Path)) return true;
            if (!CouncilShots.Contains(Path) && !FScreenshotRequest::IsScreenshotRequested()) {
                CouncilShots.Add(Path);
                FScreenshotRequest::RequestScreenshot(Path,true,false);
            }
            return false;
        };
        if (CompanyCaptureStep==0) {
            if (Book.bPhysicians && CouncilButton(*HUD,TEXT("Keep all rolls"))) {
                if (!Screenshot(TEXT("WarbandsRecovery"))) return false;
                CompanyCaptureStep=1;
                return true;
            }
            if (!Book.bPhysicians && ClickCouncil(*HUD,TEXT("Warbands"))) CompanyCaptureStep=1;
        } else if (!Book.bPhysicians && CompanyCaptureStep==1 &&
            CouncilButton(*HUD,TEXT("Marching orders")) && Screenshot(TEXT("WarbandsReport")) &&
            ClickCouncil(*HUD,TEXT("Marching orders"))) {
            CompanyCaptureStep=2;
        } else if (!Book.bPhysicians && CompanyCaptureStep==2 &&
            CouncilButton(*HUD,TEXT("Return to campaign")) && Screenshot(TEXT("WarbandsOrders")) &&
            ClickCouncil(*HUD,TEXT("Return to campaign"))) {
            CompanyCaptureStep=3;
        } else if (Book.bPhysicians && CompanyCaptureStep==1) return true;
        return CompanyCaptureStep>=3;
    }

    void ObserveWarbandChain(ASkaldGameState& State, ATurnManager& Turns, UWorld& World)
    {
        if (bChainFinished || Turns.GetCurrentPhase()!=ETurnPhase::Attack) return;
        auto* Local=Cast<ASkaldPlayerController>(World.GetFirstPlayerController());
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map) {
            if (!Map->IsWorldActive() || Map->Territories.Num()!=42) continue;
            const ATerritory* From=Map->GetTerritoryById(ChainSite ? ChainSite : TargetTerritoryId);
            if (!From || !From->OwningPlayer || From->OwningPlayer->GetStablePlayerId()!=State.ActivePlayerId) return;
            const auto& Book=From->OwningPlayer->Campaign;
            const bool Own=Local && Local->GetPlayerState<ASkaldPlayerState>()==From->OwningPlayer;
            if (!ChainSite) {
                if (Book.bPhysicians || Book.Warband.Num()<2) return;
                const ATerritory* Target=nullptr;
                for (const ATerritory* Neighbor : From->AdjacentTerritories)
                    if (Neighbor && Neighbor->OwningPlayer && Neighbor->OwningPlayer!=From->OwningPlayer &&
                        !Neighbor->bIsCapital && CanWithdrawTo(*From,*Neighbor) &&
                        (!bWithdrawalRun || CountExits(*Neighbor)>0)) {
                        const bool Multiple = bPreferMultipleExits && CountExits(*Neighbor)>1;
                        const bool Previous = bPreferMultipleExits && Target && CountExits(*Target)>1;
                        if (!Target || (Multiple && !Previous) || (Multiple==Previous &&
                            (Neighbor->ArmyUnits<Target->ArmyUnits ||
                            (Neighbor->ArmyUnits==Target->ArmyUnits && Neighbor->TerritoryID<Target->TerritoryID))))
                            Target=Neighbor;
                    }
                if (!Target) return;
                ChainSite=From->TerritoryID;
                ChainTarget=Target->TerritoryID;
                for (const auto& Row : Book.Warband) if (Row.Site==ChainSite && !Row.Kit && !Row.bStationed) { ChainHeld=Row.Identity; break; }
            }
            if (NaturalReturns==2) {
                if (!ChainHeld.IsValid()) return;
                const auto* Held=Book.Warband.FindByPredicate([&](const FSkaldWarrior& R){return R.Identity==ChainHeld;});
                if (!Held) return;
                if (!Held->bHold) {
                    if (Own && !bChainHoldSent) {
                        bChainHoldSent=true;
                        Local->ServerWarbandOrder(Book.RecoveryId,ChainHeld,false,true);
                    }
                    return;
                }
                if (bChainAttackSent) return;
                if (!bChainOrderLogged) {
                    std::vector<int> Indices;
                    ChainPoints=SkaldMarch::Select(Book.Warband,ChainSite,From->MobilePoints(),1,Indices,false);
                    if (ChainPoints<=0) return;
                    if (bHost && bWithdrawalRun && FParse::Param(FCommandLine::Get(),TEXT("SkaldForestChain"))) {
                        FBattleMapDescriptor Forest;
                        Forest.Map=TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01.Skald_BM_Forest_Camp_01")));
                        PreviousBoards=Turns.BattleMapEntries;
                        Turns.BattleMapEntries={Forest};
                        UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] ForestChainRequested"));
                    }
                    bChainOrderLogged=true;
                    UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] ChainOrder From=%d To=%d Sent=%d Held=%s Army=%d"),
                        ChainSite,ChainTarget,ChainPoints,*ChainHeld.ToString(),From->ArmyUnits);
                    for (int Index : Indices) {
                        const auto& R=Book.Warband[Index];
                        UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] ChainExpected Id=%s Profile=%s HP=%d Cost=%d Kit=%d"),
                            *R.Identity.ToString(),*R.Profile.ToString(),R.HP,R.Cost,R.Kit);
                    }
                }
                if (!IFileManager::Get().FileExists(*(ContinuityGate+TEXT("Chain")))) return;
                bChainAttackSent=true;
                if (Own) Local->ServerHandleAttack(ChainSite,ChainTarget,ChainPoints,false);
                return;
            }
            if (NaturalReturns<3) return;
            if (!ChainStableAt) ChainStableAt=FPlatformTime::Seconds()+2.;
            if (FPlatformTime::Seconds()<ChainStableAt) return;
            const ATerritory* To=Map->GetTerritoryById(ChainTarget);
            if (!To || (!bWithdrawalRun && To->OwningPlayer!=From->OwningPlayer) || Book.LastBattle.IsEmpty()) return;
            if (Book.bPhysicians) {
                if (Own) Local->ServerWarbandOrder(Book.RecoveryId,FGuid(),true,false);
                return;
            }
            const auto* Held=Book.Warband.FindByPredicate([&](const FSkaldWarrior& R){return R.Identity==ChainHeld && R.Site==ChainSite;});
            if (!Held) return;
            for (const auto& R : Book.Warband)
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] ChainSurvivor Id=%s Site=%d HP=%d Cost=%d Kit=%d"),
                    *R.Identity.ToString(),R.Site,R.HP,R.Cost,R.Kit);
            if (bWithdrawalRun) {
                if (Turns.HasAuthority() && ArtifactFixtureSlot.StartsWith(TEXT("Automation_Artifact_"))) {
                    auto* Mode=World.GetAuthGameMode<ASkaldGameMode>();
                    if (!Mode || !Turns.CanAcceptStrategicCommand()) return;
                    auto* Save=NewObject<USkaldSaveGame>();
                    Mode->FillSaveGame(Save);
                    for (auto& Controller : Save->Controllers) Controller.bIsAI=Controller.PlayerId!=State.ActivePlayerId;
                    for (auto& Participant : Save->GameFlow.TurnOrder) Participant.bIsAI=Participant.PlayerId!=State.ActivePlayerId;
                    FText Error;
                    if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) ||
                        !USkaldSaveGameLibrary::SaveSkaldGame(Save,ArtifactFixtureSlot+TEXT("_Withdrawal"),0)) {
                        UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Withdrawal snapshot rejected: %s"),*Error.ToString());
                        return;
                    }
                    ArtifactFixtureSlot.Reset();
                    UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] Withdrawal fixture saved"));
                }
                for (const auto& R : Book.LastBattle)
                    UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WithdrawalWarrior Id=%s Site=%d Cost=%d HP=%d Max=%d First=%d Replacement=%d Withdrew=%d Kit=%d"),
                        *R.Identity.ToString(),R.Site,R.Cost,R.HP,R.Maximum,R.FirstRoll,R.Replacement,R.bWithdrew,R.Kit);
            }
            LogWorldCheckpoint(TEXT("ChainPublicState"),State,**Map);
            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] ChainFinal From=%d To=%d Source=%d Army=%d Turn=%d Captured=%d"),
                ChainSite,ChainTarget,From->ArmyUnits,To->ArmyUnits,Book.Turn,To->OwningPlayer==From->OwningPlayer);
            bChainFinished=true;
            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] WarbandChainComplete"));
            return;
        }
    }

    bool ObserveRevoltScenario(ASkaldGameState& State, ATurnManager& Turns, UWorld& World)
    {
        if (!bRevoltScenario) return false;
        if (bNaturalRevolts && bRevoltFinalLogged)
        {
            // The launcher releases both seats after their grant snapshots are recorded.
            if (!IFileManager::Get().FileExists(*ContinuityGate)) return true;
            if (bNeutralLogged) {
                if (bWarbandChain) ObserveWarbandChain(State,Turns,World);
                return true;
            }
            if (NaturalReturns < 2) return false;
            if (Turns.GetCurrentPhase() != ETurnPhase::Attack) return true;
            if (!NeutralStableAt) NeutralStableAt = FPlatformTime::Seconds() + 2.;
            if (FPlatformTime::Seconds() < NeutralStableAt) return true;
            for (TActorIterator<AWorldMap> Map(&World); Map; ++Map)
            {
                if (!Map->IsWorldActive() || Map->Territories.Num() != 42) continue;
                const ATerritory* From = Map->GetTerritoryById(SourceTerritoryId);
                const ATerritory* To = Map->GetTerritoryById(TargetTerritoryId);
                if (!From || !To || !From->OwningPlayer) continue;
                TSet<int32> Seen;
                for (const ATerritory* T : Map->Territories)
                    if (IsValid(T) && T->TerritoryID > 0) Seen.Add(T->TerritoryID);
                if (Seen.Num() != 42) continue;
                const auto& Company=From->OwningPlayer->Campaign;
                if (To->OwningPlayer==From->OwningPlayer) {
                    if (Company.LastBattle.IsEmpty()) return true;
                    auto* Local=Cast<ASkaldPlayerController>(World.GetFirstPlayerController());
                    if (Local && Local->GetPlayerState<ASkaldPlayerState>()==From->OwningPlayer &&
                        !CaptureCompany(*Local,Company)) return true;
                    if (Company.bPhysicians) {
                        const FString ReadyPath=ContinuityGate+TEXT("PendingRecoverySaved");
                        if (bWarbandChain && !IFileManager::Get().FileExists(*ReadyPath)) {
                            if (Turns.HasAuthority() && ArtifactFixtureSlot.StartsWith(TEXT("Automation_Artifact_"))) {
                                auto* Mode=World.GetAuthGameMode<ASkaldGameMode>();
                                if (!Mode || !Turns.CanAcceptStrategicCommand()) return true;
                                auto* Save=NewObject<USkaldSaveGame>();
                                Mode->FillSaveGame(Save);
                                for (auto& Controller : Save->Controllers) Controller.bIsAI=Controller.PlayerId!=State.ActivePlayerId;
                                for (auto& Participant : Save->GameFlow.TurnOrder) Participant.bIsAI=Participant.PlayerId!=State.ActivePlayerId;
                                FText Error;
                                if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) ||
                                    !USkaldSaveGameLibrary::SaveSkaldGame(Save,ArtifactFixtureSlot+TEXT("_Pending"),0)) {
                                    UE_LOG(LogTemp,Error,TEXT("[ArtifactStandalone] Pending warband save rejected: %s"),*Error.ToString());
                                    return true;
                                }
                                FFileHelper::SaveStringToFile(TEXT("Saved"),*ReadyPath);
                                UE_LOG(LogTemp,Display,TEXT("[ArtifactStandalone] Pending warband fixture saved"));
                            }
                            return true;
                        }
                        if (Local && Local->GetPlayerState<ASkaldPlayerState>()==From->OwningPlayer && RecoveryRequested!=Company.RecoveryId) {
                            RecoveryRequested=Company.RecoveryId;
                            for (const auto& R : Company.LastBattle) if (R.FirstRoll) {
                                Local->ServerWarbandOrder(Company.RecoveryId,R.Identity,true,false);
                                // Replay must not reroll a second time.
                                Local->ServerWarbandOrder(Company.RecoveryId,R.Identity,true,false);
                                break;
                            }
                        }
                        return true;
                    }
                }
                if (bTacticalArtifacts && Turns.HasAuthority() && ArtifactFixtureSlot.StartsWith(TEXT("Automation_Artifact_")) &&
                    To->OwningPlayer == From->OwningPlayer && (To->Relics.Held & 32)) {
                    auto* Mode = World.GetAuthGameMode<ASkaldGameMode>();
                    if (!Mode || !Turns.CanAcceptStrategicCommand()) return true;
                    auto* Save = NewObject<USkaldSaveGame>();
                    Mode->FillSaveGame(Save);
                    const int32 HumanId = State.ActivePlayerId;
                    for (auto& Controller : Save->Controllers) Controller.bIsAI = Controller.PlayerId != HumanId;
                    for (auto& Participant : Save->GameFlow.TurnOrder) Participant.bIsAI = Participant.PlayerId != HumanId;
                    FText Error;
                    if (!USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error) || !USkaldSaveGameLibrary::SaveSkaldGame(Save,ArtifactFixtureSlot,0)) {
                        UE_LOG(LogTemp, Error, TEXT("[ArtifactStandalone] Postbattle snapshot rejected: %s"), *Error.ToString());
                        return true;
                    }
                    UE_LOG(LogTemp, Display, TEXT("[ArtifactStandalone] Postbattle fixture saved"));
                    if (!bWithdrawalRun) ArtifactFixtureSlot.Reset();
                }
                if (bMaritimeRun) {
                    if (SkaldSea::Between(From,To) != SkaldSea::Route::Passage || SkaldSea::Boats(From) != 1 || SkaldSea::Boats(To) != 0) return true;
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MaritimeReturn From=%d To=%d SourceBoats=%d TargetBoats=%d"), From->TerritoryID, To->TerritoryID, SkaldSea::Boats(From), SkaldSea::Boats(To));
                }
                for (const auto& R : Company.LastBattle) {
                    const auto* Live=Company.Warband.FindByPredicate([&](const FSkaldWarrior& M){return M.Identity==R.Identity;});
                    UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] Warrior Id=%s Site=%d Cost=%d Max=%d HP=%d Hurt=%d D10=%d Reroll=%d After=%d Kit=%d"),
                        *R.Identity.ToString(),R.Site,R.Cost,R.Maximum,R.HP,int32(R.bHurt),R.FirstRoll,R.Replacement,
                        Live ? Live->HP : 0,Live ? Live->Kit : 0);
                }
                LogWorldCheckpoint(TEXT("NeutralPublicState"), State, **Map);
                if (bTacticalArtifacts)
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Captured Site=%d Owner=%d Mask=%d"),
                        To->TerritoryID, To->OwningPlayer ? To->OwningPlayer->GetStablePlayerId() : 0, To->Relics.Held);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] NeutralFinal Active=%d Turn=%d From=%d Source=%d To=%d Owner=%d Army=%d Neutral=%d Due=%d"),
                    State.ActivePlayerId, From->OwningPlayer->Campaign.Turn, From->TerritoryID, From->ArmyUnits,
                    To->TerritoryID, To->OwningPlayer ? To->OwningPlayer->GetStablePlayerId() : 0,
                    To->ArmyUnits, To->Unrest.bNeutral, To->Unrest.DueTurn);
                bNeutralLogged = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] NeutralScenarioComplete"));
                break;
            }
            return true;
        }
        SeedRevoltScenario(State, Turns, World);
        const ASkaldPlayerState* Opener = nullptr;
        for (const ASkaldPlayerState* Seat : State.Players)
            if (Seat && Seat->Campaign.bOpensRound) Opener = Seat;
        const bool bLogRevoltWait = FPlatformTime::Seconds() >= NextRevoltDiagnostic;
        if (bLogRevoltWait) {
            NextRevoltDiagnostic = FPlatformTime::Seconds() + 5.0;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltAwait Owner=%d Turn=%d Phase=%d Grant=%d Unplaced=%d Returned=%d"),
                Opener ? Opener->GetStablePlayerId() : 0, Opener ? Opener->Campaign.Turn : 0,
                int32(Turns.GetCurrentPhase()), Opener ? Opener->DeployableUnits : -1,
                Opener ? Opener->Campaign.Unplaced : -1, bRevoltReturned);
        }
        if (!Opener || Opener->Campaign.Turn < 2 || Turns.GetCurrentPhase() != ETurnPhase::Reinforcement) return false;
        if (!RevoltFinalAt) RevoltFinalAt = FPlatformTime::Seconds() + 2.0;
        if (bRevoltFinalLogged || FPlatformTime::Seconds() < RevoltFinalAt) return true;
        // No deployment is issued after the revolt phase; compare the actual grant.
        for (TActorIterator<AWorldMap> Map(&World); Map; ++Map)
        {
            if (bLogRevoltWait) UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltAwaitMap Active=%d Count=%d"), Map->IsWorldActive(), Map->Territories.Num());
            if (!Map->IsWorldActive() || Map->Territories.Num() != 42) continue;
            SkaldCampaign::Holdings Control;
            TArray<FString> Unrest;
            int32 NeutralCount = 0;
            int32 DueCount = 0;
            for (const ATerritory* Site : Map->Territories)
            {
                if (!IsValid(Site)) {
                    if (bLogRevoltWait) UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltAwaitInvalidSite"));
                    return true;
                }
                if (Site->OwningPlayer == Opener)
                {
                    Control.Add(Site->ContinentID, Site->bIsCapital);
                    if (Site->Unrest.DueTurn) ++DueCount;
                }
                if (Site->Unrest.bNeutral) ++NeutralCount;
                Unrest.Add(FString::Printf(TEXT("%d:%d:%d:%d:%d:%d:%d:%d"), Site->TerritoryID,
                    Site->OwningPlayer ? Site->OwningPlayer->GetStablePlayerId() : 0,
                    Site->ArmyUnits, Site->Unrest.DueTurn, Site->Unrest.Die, Site->Unrest.bNeutral,
                    static_cast<int32>(Site->Unrest.NeutralFaction), Site->Unrest.bNewNeutral));
            }
            if (bLogRevoltWait) UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltAwaitBoard Neutral=%d Due=%d Expected=%d Actual=%d"), NeutralCount, DueCount, Control.Award(false), Opener->DeployableUnits);
            if (!NeutralCount || DueCount || Opener->DeployableUnits != Control.Award(false) ||
                Opener->Campaign.Unplaced != Opener->DeployableUnits || !bRevoltReturned) return true;
            Unrest.Sort();
            FString Factions;
            for (const ASkaldPlayerState* Seat : State.Players)
                if (Seat) Factions += FString::Printf(TEXT("%d:%d,"), Seat->GetStablePlayerId(), static_cast<int32>(Seat->Faction));
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltFinal Owner=%d Grant=%d Neutral=%d Territories=%s"),
                Opener->GetStablePlayerId(), Opener->DeployableUnits, NeutralCount, *FString::Join(Unrest, TEXT(",")));
            LogWorldCheckpoint(TEXT("RevoltPublicState"), State, **Map);
            bRevoltFinalLogged = true;
            if (bTacticalArtifacts && Turns.HasAuthority()) {
                for (ATerritory* Field : Map->Territories) {
                    if (!Field || Field->bIsCapital || !Field->Unrest.bNeutral || Field->ArmyUnits<=0) continue;
                    Field->Relics.Held = 32;
                    Field->ForceNetUpdate();
                    break;
                }
            }
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltScenarioComplete"));
            return true;
        }
        return true;
    }

    void TickMatch(ASkaldPlayerController& PC)
    {
        UWorld* World = PC.GetWorld();
        ASkaldGameState* State = World->GetGameState<ASkaldGameState>();
        ASkaldPlayerState* Player = PC.GetPlayerState<ASkaldPlayerState>();
        if (!State || !Player || State->Players.Num() != 2 ||
            ((!bPlayerValidated || !(State->GetActiveBattlePayload().bRevolt || State->GetActiveBattlePayload().bNeutralDefence))
                && Player->Faction != ExpectedFaction()) ||
            Player->GetStablePlayerId() <= 0)
        {
            return;
        }

        if (bComplete)
        {
            for (const ASkaldPlayerState* Participant : State->Players)
            {
                if (Participant && Participant->IsEliminated)
                {
                    UE_CLOG(!bLoggedElimination, LogTemp, Display,
                        TEXT("[NetworkMatch] EliminationObserved Player=%d"), Participant->GetStablePlayerId());
                    bLoggedElimination = true;
                }
            }
            if (bRequestedRetreat && !bVerifiedRetreat && ReadyRetreatCompleted(*World))
            {
                bVerifiedRetreat = true;
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] DefenderRetreated Target=%d Owner=%d"),
                    RetreatTargetId, RetreatAttackerId);
            }
        }
        if (!bPlayerValidated)
        {
            bPlayerValidated = true;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] MatchIdentity PlayerId=%d Faction=%d"),
                Player->GetStablePlayerId(), static_cast<int32>(Player->Faction));
        }
        if (bComplete && State->ActivePlayerId > 0 && LastActivePlayer != State->ActivePlayerId)
        {
            LastActivePlayer = State->ActivePlayerId;
            LastReturnedAttacker = INDEX_NONE;
            RequestedPhase = INDEX_NONE;
            AttacksThisTurn = 0;
            bRequestedAttack = false;
        }
        if ((bComplete || bRevoltScenario) && PC.RevoltChoice && !PC.RevoltChoice->Choices.IsEmpty())
        {
            if (FPlatformTime::Seconds() >= NextRevoltInput)
            {
                NextRevoltInput = FPlatformTime::Seconds() + 1.0;
                PC.ServerResolveRevolt(PC.RevoltChoice->SiteId, PC.RevoltChoice->SeatTurn, PC.RevoltChoice->Choices[0]);
            }
            return;
        }
        if (PC.OpeningChoice)
        {
            const bool CampaignChoice = PC.OpeningChoice->bCampaign;
            const int32 Contest = CampaignChoice ? 2 : 1;
            if (LastChoice != Contest)
            {
                LastChoice = Contest;
                const bool Reverse = FParse::Param(FCommandLine::Get(), TEXT("SkaldReverseChoices"));
                PC.ServerChooseFirst(CampaignChoice, CampaignChoice == Reverse);
            }
            return;
        }
        if (Player->InitiativeRoll <= 0)
        {
            PC.ServerConfirmStrategicInitiativeRollReady();
        }

        const auto& Ready = State->GetPendingBattleReady();
        if (Ready.AttackerPlayerID > 0 && Ready.DefenderPlayerID > 0)
        {
            if (!bSawPreparation)
            {
                bSawPreparation = true;
                PreparationObservedAt = FPlatformTime::Seconds();
                if (bComplete && Ready.AttackerPlayerID == LastReturnedAttacker &&
                    Ready.AttackerPlayerID == State->ActivePlayerId)
                {
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] ConsecutiveAttackAccepted"));
                }
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] BattlePreparation Attacker=%d Defender=%d"),
                    Ready.AttackerPlayerID, Ready.DefenderPlayerID);
            }
            if (!bHost && DisconnectAt == TEXT("preparation"))
            {
                // Give both peers time to record readiness before the client leaves.
                if (FPlatformTime::Seconds() - PreparationObservedAt >= 1.0)
                {
                    DisconnectClient(TEXT("preparation"));
                }
                return;
            }
            if (bComplete && (bRetreatOnly || BattleCount >= 1) && PC.GetTurnManager() &&
                !bRequestedRetreat && !bVerifiedRetreat && Ready.DefenderPlayerID == Player->GetStablePlayerId())
            {
                const FS_BattlePayload& Pending = PC.GetTurnManager()->GetPendingBattlePreparation();
                // The ready-state property can arrive before the preparation payload.
                if (Pending.DefenderPlayerID != Ready.DefenderPlayerID ||
                    Pending.TargetTerritoryID <= 0)
                {
                    return;
                }
                if (!Pending.bRevolt && !Pending.bNeutralDefence)
                for (TActorIterator<AWorldMap> Map(World); Map; ++Map)
                {
                    if (const ATerritory* Target = Map->GetTerritoryById(Pending.TargetTerritoryID))
                    {
                        for (const ATerritory* Adjacent : Target->AdjacentTerritories)
                        {
                            if (Adjacent && Adjacent->OwningPlayer == Player &&
                                (!Target->bAtlasRules || SkaldSea::CanSail(Target, Adjacent,
                                    Target->ArmyUnits - Target->GarrisonPoints())))
                            {
                                bRequestedRetreat = true;
                                RetreatTargetId = Target->TerritoryID;
                                RetreatAttackerId = Ready.AttackerPlayerID;
                                RetreatDestinationId = Adjacent->TerritoryID;
                                ExpectedRetreatDestinationArmy = Adjacent->ArmyUnits + Target->ArmyUnits - Target->GarrisonPoints();
                                PC.ServerRequestRetreat();
                                PC.ServerConfirmRetreatDestination(Adjacent->TerritoryID);
                                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RetreatRequested From=%d To=%d"),
                                    Target->TerritoryID, Adjacent->TerritoryID);
                                return;
                            }
                        }
                    }
                }
            }
            if (bRevoltScenario && PC.GetTurnManager())
            {
                const auto& Pending = PC.GetTurnManager()->GetPendingBattlePreparation();
                if (Pending.TargetTerritoryID <= 0) return;
                if (Pending.bRevolt && Ready.DefenderPlayerID == Player->GetStablePlayerId())
                {
                    for (TActorIterator<AWorldMap> Map(World); Map; ++Map)
                    {
                        const ATerritory* Site = Map->GetTerritoryById(Pending.TargetTerritoryID);
                        if (!Site) continue;
                        if (Site->bIsCapital)
                        {
                            if (!bNaturalRevolts && Pending.DefenderArmyCount > Pending.RevoltGarrison)
                            {
                                if (bCapitalWithdrawalRequested) return;
                                for (const ATerritory* Other : Site->AdjacentTerritories)
                                {
                                    if (Other && Other->OwningPlayer == Player && CanWithdrawTo(*Site, *Other))
                                    {
                                        bCapitalWithdrawalRequested = true;
                                        PC.ServerRequestRetreat();
                                        PC.ServerConfirmRetreatDestination(Other->TerritoryID);
                                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CapitalWithdrawalRequested Site=%d Destination=%d"), Site->TerritoryID, Other->TerritoryID);
                                        return;
                                    }
                                }
                                return;
                            }
                            continue;
                        }
                        if (RetreatTargetId == Site->TerritoryID) return;
                        for (const ATerritory* Other : Site->AdjacentTerritories)
                        {
                            if (Other && Other->OwningPlayer == Player && CanWithdrawTo(*Site, *Other))
                            {
                                RetreatTargetId = Site->TerritoryID;
                                PC.ServerRequestRetreat();
                                PC.ServerConfirmRetreatDestination(Other->TerritoryID);
                                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] RevoltWithdrawalRequested Site=%d Destination=%d"), Site->TerritoryID, Other->TerritoryID);
                                return;
                            }
                        }
                    }
                }
            }
            if (!DiceCapturePrefix.IsEmpty() && FPlatformTime::Seconds() - PreparationObservedAt < 1.0)
            {
                return;
            }
            const int32 PlayerId = Player->GetStablePlayerId();
            if (bWithdrawalRun && NaturalReturns==2 && !bRefugeChosen) {
                TArray<UUserWidget*> Widgets;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC,Widgets,UPrepareForBattleWidget::StaticClass(),true);
                auto* Brief=Widgets.Num() ? Cast<UPrepareForBattleWidget>(Widgets[0]) : nullptr;
                if (!Brief) return;
                if (PlayerId==Ready.DefenderPlayerID) {
                    if (Brief->RoutesShown.IsEmpty()) return;
                    if (!ExpectedRefuge) {
                        if (Brief->RoutesShown.Num()>1) Brief->RouteButton->OnClicked.Broadcast();
                        ExpectedRefuge=Brief->RoutesShown[Brief->RouteIndex].Site;
                        PC.ServerChooseRefuge(Brief->DefendedSite,-1);
                        if (bPreferMultipleExits) return;
                    }
                    if (bPreferMultipleExits && !Ready.bAttackerReady) return;
                    if (!Brief->RoutesShown.IsValidIndex(Brief->RouteIndex) ||
                        Brief->RoutesShown[Brief->RouteIndex].Site != ExpectedRefuge) {
                        UE_LOG(LogTemp,Error,TEXT("[NetworkMatch] Defender destination changed across readiness"));
                        return;
                    }
                }
                if (!TacticalCapturePrefix.IsEmpty()) {
                    const FString Path=TacticalCapturePrefix+TEXT("-WithdrawalBriefing.png");
                    if (!IFileManager::Get().FileExists(*Path)) {
                        if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path,true,false);
                        return;
                    }
                }
                bRefugeChosen=true;
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] RefugeSelection Player=%d Site=%d Choices=%d"),
                    PlayerId,ExpectedRefuge,Brief->RoutesShown.Num());
                if (Brief->PrepareForBattleButton && Brief->PrepareForBattleButton->GetIsEnabled()) {
                    Brief->PrepareForBattleButton->OnClicked.Broadcast();
                    return;
                }
            }
            if ((Ready.AttackerPlayerID == PlayerId && !Ready.bAttackerReady) ||
                (Ready.DefenderPlayerID == PlayerId && !Ready.bDefenderReady))
            {
                PC.ServerSetReadyForBattle(true);
            }
        }

        const auto& ActivePayload=State->GetActiveBattlePayload();
        if (!bLockedFighters && State->BattlePhase!=EBattlePhase::None &&
            !ActivePayload.Marching.IsEmpty() && ActivePayload.AttackerPlayerID==Player->GetStablePlayerId()) {
            // The server automatically locks a marching company. There may
            // be no selection widget or FighterSelection frame on this peer.
            bLockedFighters=true;
            UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] FighterSelectionSubmitted LockedWarband"));
        }
        if (State->BattlePhase == EBattlePhase::FighterSelection && !bLockedFighters)
        {
            const TArray<FFighterDefinition> Available =
                UFighterDataLibrary::GetFightersForFaction(&PC, Player->Faction);
            const auto& Payload = State->GetActiveBattlePayload();
            if (bWithdrawalRun && NaturalReturns==2 && Player->GetStablePlayerId()==Payload.DefenderPlayerID) {
                TArray<int32> Picks;
                if (!SkaldRevolt::FieldArmy(Available,Payload.DefenderArmyCount,0,Picks) || Picks.Num()<2) return;
                TArray<FFighterDefinition> Army;
                for (int32 I : Picks) Army.Add(Available[I]);
                bLockedFighters=true;
                PC.Server_LockInSelection(Army);
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] FighterSelectionSubmitted WithdrawalDefence"));
                return;
            }
            if (Payload.bRevolt || Payload.bNeutralDefence || Payload.AssaultLadderToken != INDEX_NONE)
            {
                const bool IsAttacker = Player->GetStablePlayerId() == Payload.AttackerPlayerID;
                if (Player->Faction != (IsAttacker ? Payload.AttackerFaction : Payload.DefenderFaction)) return;
                TArray<int32> Picks;
                if (!SkaldRevolt::FieldArmy(Available, IsAttacker ? Payload.ArmyCountSent : Payload.DefenderArmyCount,
                    IsAttacker ? 0 : Payload.RevoltGarrison, Picks)) return;
                TArray<FFighterDefinition> Army;
                for (int32 Pick : Picks) Army.Add(Available[Pick]);
                bLockedFighters = true;
                PC.Server_LockInSelection(Army);
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] FighterSelectionSubmitted NeutralCommand"));
                return;
            }
            const FString Requested=TrialProfile(bHost);
            if (!Requested.IsEmpty()) {
                const auto* Selected=Available.FindByPredicate([&](const FFighterDefinition& C) {
                    return C.Id.ToString()==Requested;
                });
                if (!Selected) return;
                bLockedFighters=true;
                TArray<FFighterDefinition> RequestedRoster;
                RequestedRoster.Init(*Selected, MarchProbe.TrialCopies());
                PC.Server_LockInSelection(RequestedRoster);
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] FighterSelectionSubmitted Trial=%s"),*Requested);
                return;
            }
            const FFighterDefinition* Choice = Available.FindByPredicate(
                [](const FFighterDefinition& Candidate) { return Candidate.Stats.ArmyCost == 1; });
            FString SupportMode;
            if (Choice && FParse::Value(FCommandLine::Get(),TEXT("SkaldSupportHUD="),SupportMode))
            {
                const bool bInspire=SupportMode==TEXT("inspire");
                const FFighterDefinition* Support=Available.FindByPredicate([bInspire](const FFighterDefinition& Candidate)
                {
                    return SkaldOrders::Role(TCHAR_TO_UTF8(*Candidate.Id.ToString()))==
                        (bInspire ? SkaldOrders::Kind::Inspire : SkaldOrders::Kind::Mend);
                });
                if (!Support) return;
                TArray<FFighterDefinition> Roster{*Support,*Choice};
                if (bInspire) Roster.Add(*Choice);
                bLockedFighters=true;
                PC.Server_LockInSelection(Roster);
                UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] FighterSelectionSubmitted Support=%s"),*Support->Id.ToString());
                return;
            }
            if (Choice)
            {
                bLockedFighters = true;
                PC.Server_LockInSelection({*Choice});
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] FighterSelectionSubmitted"));
            }
        }

        ATurnManager* Turns = PC.GetTurnManager();
        USkaldGameInstance* Game = PC.GetGameInstance<USkaldGameInstance>();
        if (bComplete && Turns && Game && !Game->bIsInBattleMap &&
            FPlatformTime::Seconds() >= NextStrategicDiagnostic)
        {
            NextStrategicDiagnostic = FPlatformTime::Seconds() + 10.0;
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] StrategicWait Player=%d Active=%d Phase=%d Requested=%d PendingPrep=%d ResultAck=%d Travel=%d Locked=%d SawBattle=%d Returned=%d"),
                Player->GetStablePlayerId(), State->ActivePlayerId, static_cast<int32>(Turns->GetCurrentPhase()),
                RequestedPhase, Turns->HasPendingBattlePreparation(), Turns->IsAwaitingBattleResultAcknowledgement(),
                Game->IsTravelPending(), bLockedFighters, bSawBattle, bReturned);
        }
        if (bLockedFighters && Game && Game->bIsInBattleMap)
        {
            TickTacticalBattle(PC, *State, *Game);
            return;
        }
        if (bSawBattle && bLoggedRound && Turns)
        {
            TickReturn(PC, *State, *Turns);
            return;
        }
        if (bAtlasRun && Turns && !bAtlasOpeningLogged && Turns->GetCurrentPhase() == ETurnPhase::ArmyPlacement) {
            for (TActorIterator<AWorldMap> AtlasMap(World); AtlasMap; ++AtlasMap)
                if (ObservePrintedAtlas(**AtlasMap,TEXT("Opening"))) { bAtlasOpeningLogged = true; break; }
            if (!bAtlasOpeningLogged) return;
        }
        // Both peers must report completion, including the non-active seat.
        if (!bFinishedPlacement && Turns && Player->Campaign.Version == 1 &&
            !Player->bTabletopSetup && PC.OpeningRollPurpose == 2 && bValidatedTerritoryIds &&
            Turns->GetCurrentPhase() != ETurnPhase::ArmyPlacement && State->ActivePlayerId > 0)
        {
            bFinishedPlacement = true;
            LogTraffic(TEXT("PlacementEnded"), *World);
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] PlacementEnded PlayerId=%d Roll=%d Territory=%d Garrison=%d"),
                Player->GetStablePlayerId(), Player->InitiativeRoll, DeploymentTerritoryId, ExpectedGarrison);
        }
        if (bCampaignTurns && bFinishedPlacement && Turns &&
            ObserveCampaignTurns(PC, *State, *Player, *Turns, *World)) return;
        if (bRevoltScenario && bFinishedPlacement && Turns &&
            ObserveRevoltScenario(*State, *Turns, *World)) return;
        if (bCameraCheck && bFinishedPlacement && Turns && Turns->GetCurrentPhase() == ETurnPhase::Attack && !bCameraFixtureReady)
        {
            for (TActorIterator<AWorldMap> Map(World); Map; ++Map)
            {
                if (!Map->IsWorldActive()) continue;
                ATerritory* Origin = nullptr;
                ATerritory* Target = nullptr;
                ASkaldPlayerState* Active = nullptr;
                for (auto* Seat : State->Players)
                    if (Seat && Seat->GetStablePlayerId() == State->ActivePlayerId) Active = Seat;
                for (ATerritory* Site : Map->Territories)
                {
                    if (Site && Site->TerritoryID == 6) Origin = Site;
                    if (Site && Site->TerritoryID == 7) Target = Site;
                }
                if (!Origin || !Target || !Active || Origin->bIsCapital || Target->bIsCapital) return;
                auto CostFor=[&](ATerritory* Site) -> int32 {
                    if (!Site->OwningPlayer) return 0;
                    const bool bHostOwnsSite = (Site->OwningPlayer == Player) == bHost;
                    const FString Id=TrialProfile(bHostOwnsSite);
                    const auto Profiles=UFighterDataLibrary::GetFightersForFaction(&PC, Site->OwningPlayer->Faction);
                    for (const auto& C:Profiles)
                        if (C.Id.ToString()==Id) return C.Stats.ArmyCost * MarchProbe.TrialCopies();
                    return 0;
                };
                if (bHost)
                {
                    // Reproduce the exact streamed forest level from the original
                    // Argoth failure. This is confined to the editor test driver.
                    FBattleMapDescriptor Forest;
                    Forest.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01.Skald_BM_Forest_Camp_01")));
                    Turns->BattleMapEntries = {Forest};
                    if (bLegendHallCheck)
                    {
                        for (auto* Seat : State->Players)
                        {
                            if (!Seat || !Seat->Campaign.Legends.IsEmpty()) continue;
                            const auto Profiles=UFighterDataLibrary::GetFightersForFaction(&PC,Seat->Faction);
                            if (Profiles.IsEmpty()) continue;
                            const auto& Profile=Profiles[0];
                            auto& Record=Seat->Campaign.Legends.Emplace_GetRef();
                            Record.Identity=FGuid::NewGuid();
                            Record.WarriorName=TEXT("Warden of the Ashen Vale");
                            Record.Faction=Seat->Faction;
                            Record.Profile=Profile.Id;
                            Record.Cost=Profile.Stats.ArmyCost;
                            Record.Site=7;
                            Record.Marker=1;
                            Record.bArchived=true;
                            Record.Titles=SkaldLegend::Bloodhand | SkaldLegend::Sentinel;
                            Record.Slain=5;
                            Record.Survived=1;
                            Record.LastEngagement=FGuid::NewGuid();
                            auto& Entry=Record.History.Emplace_GetRef();
                            Entry.Battle=Record.LastEngagement;
                            Entry.Site=7;
                            Entry.PersonalKills=2;
                            Seat->ForceNetUpdate();
                        }
                    }
                    auto Exchange = [&](ATerritory* Site, bool bShouldOwn)
                    {
                        if ((Site->OwningPlayer == Active) == bShouldOwn) return;
                        for (ATerritory* Other : Map->Territories)
                        {
                            if (!Other || Other == Origin || Other == Target || Other->bIsCapital || !Other->OwningPlayer ||
                                (Other->OwningPlayer == Active) != bShouldOwn) continue;
                            Swap(Site->OwningPlayer, Other->OwningPlayer);
                            Site->RefreshAppearance(); Other->RefreshAppearance();
                            Site->ForceNetUpdate(); Other->ForceNetUpdate();
                            break;
                        }
                    };
                    Exchange(Origin, true);
                    Exchange(Target, false);
                    // Disposable Argoth fixture only. Match each army budget to
                    // the selected profile after exchanging territory ownership.
                    if (!TrialProfile(true).IsEmpty()) {
                        const int32 OriginCost=CostFor(Origin), TargetCost=CostFor(Target);
                        if (OriginCost<=0 || TargetCost<=0) return;
                        // The printed attack rules retain one point at an ordinary origin.
                        Origin->ArmyUnits=OriginCost + 1;
                        Target->ArmyUnits=TargetCost;
                        Origin->RefreshAppearance(); Target->RefreshAppearance();
                        Origin->ForceNetUpdate(); Target->ForceNetUpdate();
                    }
                    if (Origin->MobilePoints() <= 0)
                        for (ATerritory* Other : Map->Territories)
                            if (Other && Other != Origin && !Other->bIsCapital && Other->OwningPlayer == Active && Other->MobilePoints() > 0)
                            {
                                Swap(Origin->ArmyUnits, Other->ArmyUnits);
                                Origin->RefreshAppearance(); Other->RefreshAppearance();
                                Origin->ForceNetUpdate(); Other->ForceNetUpdate();
                                break;
                            }
                }
                bCameraFixtureReady = Origin->OwningPlayer == Active && Target->OwningPlayer && Target->OwningPlayer != Active && Origin->MobilePoints() > 0;
                if (bCameraFixtureReady && !TrialProfile(true).IsEmpty())
                    bCameraFixtureReady=Origin->MobilePoints()==CostFor(Origin) && Target->ArmyUnits==CostFor(Target);
                if (bCameraFixtureReady) UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CameraArgothFixture From=6 To=7 Active=%d"), State->ActivePlayerId);
                break;
            }
            if (!bCameraFixtureReady) return;
        }
        if (!Turns || State->ActivePlayerId != Player->GetStablePlayerId())
        {
            return;
        }
        for (TActorIterator<AWorldMap> Map(World); Map; ++Map)
        {
            if (!Map->IsWorldActive() || Map->Territories.IsEmpty())
            {
                continue;
            }
            if (Player->Campaign.Version == 1 && !bFinishedPlacement)
            {
                if (!Player->bTabletopSetup || Turns->GetCurrentPhase() != ETurnPhase::ArmyPlacement ||
                    Player->DeployableUnits <= 0) return;
                const double Now = FPlatformTime::Seconds();
                if (Player->DeployableUnits == LastBatchReserve &&
                    (Now - LastBatchRequestAt < 2.0 || BatchAttempts >= 3)) return;
                TArray<int32> Ids;
                ATerritory* Rally = nullptr;
                int32 Owned = 0;
                for (ATerritory* Site : Map->Territories)
                {
                    if (!IsValid(Site) || !Site->bAtlasRules || Site->TerritoryID <= 0 ||
                        Ids.Contains(Site->TerritoryID) || !Site->OwningPlayer) return;
                    Ids.Add(Site->TerritoryID);
                    if (Site->OwningPlayer != Player) continue;
                    ++Owned;
                    if (!Rally || Site->ArmyUnits < Rally->ArmyUnits) Rally = Site;
                }
                if (!Rally || Owned != 21 || Ids.Num() != 42) return;
                if (bAtlasRun && !CouncilCapturePrefix.IsEmpty() && !ExercisePrintedAtlas(PC,**Map)) return;
                if (!bValidatedTerritoryIds)
                {
                    Ids.Sort();
                    const FString List = FString::JoinBy(Ids,TEXT(","),[](int32 Id){return FString::FromInt(Id);});
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TerritoryIds %s"), *List);
                    bValidatedTerritoryIds = true;
                }
                if (!bCampaignTurns && !OverviewCapturePath.IsEmpty())
                {
                    if (!OverviewCaptureRequestedAt)
                    {
                        PC.RequestSelectTerritory(Rally);
                        OverviewCaptureRequestedAt = FPlatformTime::Seconds();
                    }
                    if (!bOverviewScreenshotRequested && FPlatformTime::Seconds()-OverviewCaptureRequestedAt >= 1.0)
                    {
                        FScreenshotRequest::RequestScreenshot(OverviewCapturePath,true,false);
                        bOverviewScreenshotRequested = true;
                    }
                    if (!IFileManager::Get().FileExists(*OverviewCapturePath)) return;
                }
                if (!CouncilCapturePrefix.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("SkaldAutoDeploy")) &&
                    Player->DeployableUnits < SkaldTotalWar::Reserve && !bAutoRequested)
                {
                    auto* HUD = PC.GetHUDWidget();
                    if (HUD && CouncilScreenshot(TEXT("AutoDeploy")) && ClickCouncil(*HUD, TEXT("Auto Deploy")))
                        bAutoRequested = true;
                    return;
                }
                DeploymentTerritoryId = Rally->TerritoryID;
                if (LastBatchReserve != Player->DeployableUnits) BatchAttempts = 0;
                else UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] PlacementRetry Reserve=%d Attempt=%d"), LastBatchReserve, BatchAttempts+1);
                LastBatchReserve = Player->DeployableUnits;
                LastBatchRequestAt = Now;
                ++BatchAttempts;
                const int32 BatchAmount = SkaldTotalWar::BatchLimit(LastBatchReserve);
                ExpectedGarrison = Rally->ArmyUnits + BatchAmount;
                // Leave the first manual order intact, then opt into all remaining alternating batches.
                if (FParse::Param(FCommandLine::Get(), TEXT("SkaldAutoDeploy")) &&
                    LastBatchReserve < SkaldTotalWar::Reserve)
                {
                    if (!bAutoRequested)
                    {
                        PC.ServerAutoDeploy(Player->Campaign.Turn,true);
                        bAutoRequested = true;
                    }
                    return;
                }
                PC.ServerDeployUnits(DeploymentTerritoryId,BatchAmount);
                return;
            }
            if (Player->Campaign.Version == 1 && Turns->GetCurrentPhase() == ETurnPhase::Reinforcement)
            {
                if (Player->Campaign.Turn < 1 || Player->Campaign.Unplaced != Player->DeployableUnits) return;
                if (Player->DeployableUnits > 0)
                {
                    if (LastGrantTurn == Player->Campaign.Turn && LastGrant == Player->DeployableUnits &&
                        FPlatformTime::Seconds() < NextGrantAttempt) return;
                    ATerritory* Capital = nullptr;
                    for (ATerritory* Site : Map->Territories)
                        if (IsValid(Site) && Site->bIsCapital && Site->OwningPlayer == Player &&
                            (!Capital || Site->ArmyUnits < Capital->ArmyUnits)) Capital = Site;
                    if (!Capital) return;
                    if (bCampaignTurns && LastGrantTurn != Player->Campaign.Turn)
                    {
                        SkaldCampaign::Holdings Control;
                        for (const ATerritory* Site : Map->Territories)
                            if (IsValid(Site) && Site->OwningPlayer == Player)
                                Control.Add(Site->ContinentID, Site->bIsCapital);
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] CampaignGrant Player=%d Round=%d Actual=%d Expected=%d"),
                            Player->GetStablePlayerId(), Player->Campaign.Turn, Player->DeployableUnits,
                            Control.Award(Player->Campaign.Turn == 1) + (Player->Campaign.Fate()==4 ? 2 :
                              Player->Campaign.Fate()==15 ? 3 : Player->Campaign.Fate()==5 ? -FMath::Min(2, Control.Base(false)) :
                              Player->Campaign.Fate()==11 && Player->Campaign.GuildRecipient==Player->GetStablePlayerId() ? 2 : 0));
                        UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] Fate Round=%d Card=%d Draws=%d"),
                            Player->Campaign.Turn,Player->Campaign.Fate(),Player->Campaign.FateHistory.Num());
                    }
                    LastGrant = Player->DeployableUnits;
                    LastGrantTurn = Player->Campaign.Turn;
                    NextGrantAttempt = FPlatformTime::Seconds() + 3.;
                    if (FParse::Param(FCommandLine::Get(), TEXT("SkaldAutoDeploy"))) {
                        PC.ServerAutoDeploy(Player->Campaign.Turn,false);
                        return;
                    }
                    PC.ServerDeployUnits(Capital->TerritoryID,SkaldCampaign::DeploymentLimit(*Map,Player,Capital));
                    return;
                }
            }
            if (bCampaignTurns && bFinishedPlacement)
            {
                TickCampaignActions(PC, *Player, *Turns, **Map);
                return;
            }
            if (bRevoltScenario && bFinishedPlacement)
            {
                const auto Phase = Turns->GetCurrentPhase();
                if (Phase == ETurnPhase::Revolt)
                {
                    if (FPlatformTime::Seconds() < NextRevoltInput) return;
                    for (ATerritory* Site : Map->Territories)
                    {
                        if (Site && Site->OwningPlayer == Player && Site->Unrest.DueTurn > 0 &&
                            Site->Unrest.DueTurn <= Player->Campaign.Turn && !Site->Unrest.Die)
                        {
                            NextRevoltInput = FPlatformTime::Seconds() + 1.0;
                            PC.ServerResolveRevolt(Site->TerritoryID, Player->Campaign.Turn, ESkaldFaction::None);
                            return;
                        }
                    }
                }
                else if (bNaturalRevolts && bRevoltFinalLogged && Phase == ETurnPhase::Attack)
                {
                    if (bNeutralSent || NaturalReturns != 1) return;
                    const ATerritory* Target = Map->GetTerritoryById(RetreatTargetId);
                    if (bTacticalArtifacts && (!Target || Target->Relics.Held!=32)) return;
                    if (!Target || Target->bIsCapital || Target->OwningPlayer || !Target->Unrest.bNeutral ||
                        Target->ArmyUnits <= 0) return;
                    const ATerritory* Best = nullptr;
                    for (const ATerritory* Candidate : Target->AdjacentTerritories)
                        if (IsValid(Candidate) && Candidate->OwningPlayer == Player &&
                            (bMaritimeRun ? SkaldSea::Between(Target, Candidate) == SkaldSea::Route::Passage &&
                                SkaldSea::Boats(Candidate) > 0 : CanWithdrawTo(*Target, *Candidate)) && Candidate->MobilePoints() > 0 &&
                            (!Best || Candidate->MobilePoints() > Best->MobilePoints())) Best = Candidate;
                    if (!Best) return;
                    bNeutralSent = true;
                    PC.ServerHandleAttack(Best->TerritoryID, Target->TerritoryID, bMaritimeRun ? FMath::Min(Best->MobilePoints(), 20) : bWithdrawalRun ? FMath::Min(Best->MobilePoints(),12) : Best->MobilePoints(), false);
                }
                else if (Player->Campaign.Turn == 1 || (bNaturalRevolts && bRevoltFinalLogged))
                {
                    if (Phase == ETurnPhase::EndActions) PC.EndTurn();
                    else if (Phase == ETurnPhase::Attack || (Phase == ETurnPhase::Reinforcement && Player->DeployableUnits == 0)) PC.EndPhase();
                }
                return;
            }
            if (Turns->GetCurrentPhase() == ETurnPhase::ArmyPlacement && !bFinishedPlacement)
            {
                if (Player->InitiativeRoll < 1 || Player->InitiativeRoll > 6)
                {
                    return;
                }
                if (!bValidatedTerritoryIds)
                {
                    TSet<int32> UniqueIds;
                    TArray<int32> Ids;
                    for (const ATerritory* Territory : Map->Territories)
                    {
                        if (!IsValid(Territory) || Territory->TerritoryID <= 0 ||
                            UniqueIds.Contains(Territory->TerritoryID))
                        {
                            break;
                        }
                        UniqueIds.Add(Territory->TerritoryID);
                        Ids.Add(Territory->TerritoryID);
                    }
                    if (Ids.Num() == Map->Territories.Num() && DeploymentTerritoryId > 0)
                    {
                        Ids.Sort();
                        const FString IdList = FString::JoinBy(Ids, TEXT(","), [](int32 Id)
                        {
                            return FString::FromInt(Id);
                        });
                        bValidatedTerritoryIds = true;
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] TerritoryIds %s"), *IdList);
                    }
                }
                if (DeploymentTerritoryId == 0)
                {
                    if (PlacementStarted == 0.0)
                    {
                        PlacementStarted = FPlatformTime::Seconds();
                    }
                    int32 OwnedTerritories = 0;
                    int32 OwnedTerritoriesWithId = 0;
                    for (ATerritory* Territory : Map->Territories)
                    {
                        if (!Territory || Territory->OwningPlayer != Player)
                        {
                            continue;
                        }
                        ++OwnedTerritories;
                        if (Territory->TerritoryID <= 0)
                        {
                            continue;
                        }
                        ++OwnedTerritoriesWithId;
                        if (Player->DeployableUnits > 0)
                        {
                            DeploymentTerritoryId = Territory->TerritoryID;
                            ExpectedDeployableUnits = Player->DeployableUnits - 1;
                            ExpectedGarrison = Territory->ArmyUnits + 1;
                            PC.ServerDeployUnits(DeploymentTerritoryId, 1);
                            return;
                        }
                    }
                    if (!bReportedPlacementWait && FPlatformTime::Seconds() - PlacementStarted >= 5.0)
                    {
                        bReportedPlacementWait = true;
                        UE_LOG(LogTemp, Warning, TEXT("[NetworkMatch] PlacementWaiting PlayerId=%d Owned=%d ValidIds=%d Deployable=%d"),
                            Player->GetStablePlayerId(), OwnedTerritories, OwnedTerritoriesWithId, Player->DeployableUnits);
                    }
                    continue;
                }
                const ATerritory* Deployed = Map->GetTerritoryById(DeploymentTerritoryId);
                if (bValidatedTerritoryIds && Deployed && Deployed->ArmyUnits == ExpectedGarrison &&
                    Player->DeployableUnits == ExpectedDeployableUnits)
                {
                    if (!bCampaignTurns && !OverviewCapturePath.IsEmpty())
                    {
                        if (OverviewCaptureRequestedAt == 0.0)
                        {
                            PC.RequestSelectTerritory(Map->GetTerritoryById(DeploymentTerritoryId));
                            OverviewCaptureRequestedAt = FPlatformTime::Seconds();
                            return;
                        }
                        if (!bOverviewScreenshotRequested && FPlatformTime::Seconds() - OverviewCaptureRequestedAt >= 1.0)
                        {
                            FScreenshotRequest::RequestScreenshot(OverviewCapturePath, true, false);
                            bOverviewScreenshotRequested = true;
                        }
                        if (!IFileManager::Get().FileExists(*OverviewCapturePath)) return;
                    }
                    bFinishedPlacement = true;
                    LogTraffic(TEXT("PlacementEnded"), *World);
                    UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] PlacementEnded PlayerId=%d Roll=%d Territory=%d Garrison=%d"),
                        Player->GetStablePlayerId(), Player->InitiativeRoll, DeploymentTerritoryId, ExpectedGarrison);
                    PC.EndPhase();
                }
                return;
            }
            if (bComplete && bFinishedPlacement)
            {
                const ETurnPhase Phase = Turns->GetCurrentPhase();
                if (Turns->HasPendingBattlePreparation())
                {
                    return;
                }
                if (Phase == ETurnPhase::Revolt && Player->Campaign.Version == 1)
                {
                    if (FPlatformTime::Seconds() < NextRevoltInput) return;
                    for (const ATerritory* Site : Map->Territories)
                    {
                        if (!Site || Site->OwningPlayer != Player || !Site->Unrest.DueTurn ||
                            Site->Unrest.DueTurn > Player->Campaign.Turn || Site->Unrest.Die) continue;
                        NextRevoltInput = FPlatformTime::Seconds() + 1.0;
                        PC.ServerResolveRevolt(Site->TerritoryID, Player->Campaign.Turn, ESkaldFaction::None);
                        break;
                    }
                    return;
                }
                if (Phase == ETurnPhase::Attack && AttacksThisTurn < 2 &&
                    FPlatformTime::Seconds() >= NextAttackRequest)
                {
                    ATerritory* BestSource = nullptr;
                    ATerritory* BestTarget = nullptr;
                    int32 BestScore = MIN_int32;
                    for (ATerritory* Source : Map->Territories)
                    {
                        if (!Source || Source->OwningPlayer != Player || Source->MobilePoints() <= 0)
                        {
                            continue;
                        }
                        for (ATerritory* Target : Source->AdjacentTerritories)
                        {
                            if (!Target || !Target->OwningPlayer || Target->OwningPlayer == Player ||
                                (Player->Campaign.Version == 1 && !SkaldCampaign::CanTarget(Player->Campaign.Turn,
                                Player->Campaign.AttackTargets.Num(), Player->Campaign.AttackTargets.Contains(Target->TerritoryID))) ||
                            !SkaldHelpers::MeetsCapitalAttackRequirement(Target->bIsCapital, Source->MobilePoints()))
                            {
                                continue;
                            }
                            if (!SkaldSea::CanSail(Source,Target,Source->MobilePoints())) continue;
                            const bool bOffersRetreat = Target->AdjacentTerritories.ContainsByPredicate(
                                [Target](const ATerritory* Adjacent) {
                                    return Adjacent && Adjacent != Target && Adjacent->TerritoryID > 0 &&
                                        Adjacent->OwningPlayer == Target->OwningPlayer &&
                                        (!Target->bAtlasRules || SkaldSea::CanSail(Target, Adjacent,
                                            Target->ArmyUnits - Target->GarrisonPoints()));
                                });
                            if (Target->bIsCapital && Player->Campaign.Version == 1 &&
                                (bRetreatOnly || !Source->Equipment.Read().CanAssault(Source->MobilePoints()))) continue;
                            if (bRetreatOnly && !bOffersRetreat)
                            {
                                continue;
                            }
                            const int32 Score = Source->ArmyUnits - Target->ArmyUnits +
                                (BattleCount == 1 && AttacksThisTurn == 1 && bOffersRetreat ? 1000 : 0);
                            if (Score > BestScore)
                            {
                                BestScore = Score;
                                BestSource = Source;
                                BestTarget = Target;
                            }
                        }
                    }
                    if (BestSource)
                    {
                        ++AttacksThisTurn;
                        NextAttackRequest = FPlatformTime::Seconds() + 3.0;
                        PC.ServerHandleAttack(BestSource->TerritoryID, BestTarget->TerritoryID,
                            BestSource->MobilePoints(), false);
                        return;
                    }
                }
                if (Phase == ETurnPhase::Attack && FPlatformTime::Seconds() < NextAttackRequest)
                {
                    return;
                }
                if (RequestedPhase == static_cast<int32>(Phase))
                {
                    return;
                }
                RequestedPhase = static_cast<int32>(Phase);
                if (Phase == ETurnPhase::Reinforcement)
                {
                    ++TurnCount;
                    LogWorldCheckpoint(TEXT("StrategicTurn"), *State, **Map);
                    if (Player->DeployableUnits > 0)
                    {
                        const ATerritory* Rally = nullptr;
                        for (const ATerritory* Territory : Map->Territories)
                        {
                            if (!Territory || !Territory->bIsCapital || Territory->OwningPlayer != Player ||
                                (Rally && Territory->ArmyUnits <= Rally->ArmyUnits))
                            {
                                continue;
                            }
                            Rally = Territory;
                        }
                        if (Rally)
                        {
                            PC.ServerDeployUnits(Rally->TerritoryID, Player->DeployableUnits);
                        }
                    }
                }
                if ((Phase == ETurnPhase::Movement && Turns->GetMovementActionsRemaining(Player->GetStablePlayerId()) > 0) ||
                    (Phase == ETurnPhase::EndActions && SkaldCampaign::Remaining(Player->Campaign.EndActions.Num())))
                {
                    // A complete tabletop run must supply its own assault ladders.
                    if (Phase == ETurnPhase::EndActions && Player->Campaign.Version == 1 &&
                        SkaldCampaign::Remaining(Player->Campaign.EndActions.Num()) >= 2) {
                        for (const ATerritory* Yard : Map->Territories) {
                            if (Yard && Yard->OwningPlayer == Player && Yard->bIsCapital &&
                                Yard->Equipment.Read().LadderToken() < 0 &&
                                SkaldCampaign::CanEngineer(Player->Campaign.EndActions, Yard->TerritoryID, true)) {
                                PC.ServerRequestCapitalEngineering(Yard->TerritoryID, SkaldWorks::Ladders);
                                break;
                            }
                        }
                    }
                    // Move one army action from an interior garrison to a friendly border.
                    for (const ATerritory* Source : Map->Territories)
                    {
                        if (!Source || Source->OwningPlayer != Player || Source->MobilePoints() <= 0 ||
                            Source->AdjacentTerritories.ContainsByPredicate([Player](const ATerritory* Neighbor) {
                                return Neighbor && Neighbor->OwningPlayer && Neighbor->OwningPlayer != Player;
                            }))
                        {
                            continue;
                        }
                        const auto* Destination = Source->AdjacentTerritories.FindByPredicate(
                            [Player,Source](const ATerritory* Neighbor) {
                                return Neighbor && SkaldSea::CanSail(Source,Neighbor,Source->MobilePoints()) && Neighbor->OwningPlayer == Player &&
                                    Neighbor->AdjacentTerritories.ContainsByPredicate([Player](const ATerritory* Border) {
                                        return Border && Border->OwningPlayer && Border->OwningPlayer != Player;
                                    });
                            });
                        if (Destination && *Destination)
                        {
                            const int Token = SkaldWorks::Available(Source->Equipment.Read(),
                                Player->Campaign.EndActions, Source->TerritoryID).LadderToken();
                            if (Token >= 0 && Phase == ETurnPhase::EndActions) {
                                SkaldWorks::Stock Load;
                                Load.Qty[Token] = 1;
                                FSkaldStores Manifest;
                                Manifest.Write(Load);
                                PC.ServerFortifyWithEquipment(Source->TerritoryID, (*Destination)->TerritoryID,
                                    Source->MobilePoints(), Manifest);
                            } else {
                                PC.ServerHandleMove(Source->TerritoryID, (*Destination)->TerritoryID, Source->MobilePoints());
                            }
                            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] StrategicMoveRequested Player=%d From=%d To=%d"),
                                Player->GetStablePlayerId(), Source->TerritoryID, (*Destination)->TerritoryID);
                            break;
                        }
                    }
                }
                UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] StrategicPhaseRequested Player=%d Phase=%d"),
                    Player->GetStablePlayerId(), static_cast<int32>(Phase));
                if (Phase == ETurnPhase::Revolt || Phase == ETurnPhase::EndActions)
                {
                    PC.ServerEndTurn();
                }
                else if (Phase != ETurnPhase::ArmyPlacement)
                {
                    PC.EndPhase();
                }
                return;
            }
            if (!bEndedReinforcement && bFinishedPlacement &&
                Turns->GetCurrentPhase() == ETurnPhase::Reinforcement)
            {
                bEndedReinforcement = true;
                PC.EndPhase();
                return;
            }
            if (!bRequestedAttack && bFinishedPlacement &&
                Turns->GetCurrentPhase() == ETurnPhase::Attack)
            {
                FString SupportMode;
                const int32 SupportBudget=FParse::Value(FCommandLine::Get(),TEXT("SkaldSupportHUD="),SupportMode)
                    ? (SupportMode==TEXT("inspire") ? 4 : 3) : 0;
                for (ATerritory* Source : Map->Territories)
                {
                    if (bCameraCheck && Source && Source->TerritoryID != 6) continue;
                    if (!Source || Source->TerritoryID <= 0 || Source->OwningPlayer != Player || Source->MobilePoints() <= 0)
                    {
                        continue;
                    }
                    for (ATerritory* Target : Source->AdjacentTerritories)
                    {
                        if (bCameraCheck && Target && Target->TerritoryID != 7) continue;
                        if (SupportBudget && Target && (Target->bIsCapital ||
                            Target->ArmyUnits<SupportBudget || Source->MobilePoints()<SupportBudget)) continue;
                        if (!Target || Target->TerritoryID <= 0 || !Target->OwningPlayer || Target->OwningPlayer == Player ||
                            (Player->Campaign.Version == 1 && !SkaldCampaign::CanTarget(Player->Campaign.Turn,
                                Player->Campaign.AttackTargets.Num(), Player->Campaign.AttackTargets.Contains(Target->TerritoryID))) ||
                            !SkaldHelpers::MeetsCapitalAttackRequirement(Target->bIsCapital, Source->MobilePoints()))
                        {
                            continue;
                        }
                        if (Target->bIsCapital && Player->Campaign.Version == 1 &&
                            !Source->Equipment.Read().CanAssault(Source->MobilePoints())) continue;
                        if (!SkaldSea::CanSail(Source,Target,Source->MobilePoints())) continue;
                        bRequestedAttack = true;
                        PC.ServerHandleAttack(Source->TerritoryID, Target->TerritoryID, Source->MobilePoints(), false);
                        UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] AttackRequested From=%d To=%d"),
                            Source->TerritoryID, Target->TerritoryID);
                        return;
                    }
                }
            }
        }
    }
};

FDelayedAutoRegisterHelper RegisterNetworkMatchDriver(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    FString Role;
    FString Standalone;
    if (FParse::Value(FCommandLine::Get(), TEXT("SkaldArtifactStandalone="), Standalone)) {
        auto Driver = MakeShared<FNetworkMatchDriver>();
        Driver->ArtifactStandaloneMode = Standalone;
        Driver->bAtlasRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldAtlasRun"));
        FParse::Value(FCommandLine::Get(), TEXT("SkaldArtifactFixtureSlot="), Driver->ArtifactFixtureSlot);
        FParse::Value(FCommandLine::Get(), TEXT("SkaldCouncilCapture="), Driver->CouncilCapturePrefix);
        if (!Driver->ArtifactFixtureSlot.StartsWith(TEXT("Automation_Artifact_")) || Driver->CouncilCapturePrefix.IsEmpty() ||
            (Standalone != TEXT("Create") && Standalone != TEXT("Restore") && Standalone != TEXT("Offering") &&
             Standalone != TEXT("BattleSave") && Standalone != TEXT("BattleRestore") && Standalone != TEXT("WarbandEndTurn") &&
             Standalone != TEXT("ReturnFleetSave") && Standalone != TEXT("ReturnFleetRestore") &&
             Standalone != TEXT("FleetSave") && Standalone != TEXT("FleetRestore") &&
             Standalone != TEXT("FleetAdvance") && Standalone != TEXT("FleetArrivalRestore") && Standalone != TEXT("AtlasRestart"))) return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
            [Driver](float DeltaTime) { return Driver->Tick(DeltaTime); }), 0.25f);
        return;
    }
    if (!FParse::Value(FCommandLine::Get(), TEXT("SkaldNetworkMatch="), Role) ||
        (Role != TEXT("Host") && Role != TEXT("Client")))
    {
        return;
    }
    TSharedRef<FNetworkMatchDriver> Driver = MakeShared<FNetworkMatchDriver>();
    Driver->bHost = Role == TEXT("Host");
    Driver->MarchProbe.Start(Driver->bHost);
    if (!Driver->MarchProbe.Prefix.IsEmpty()) {
        TWeakPtr<FNetworkMatchDriver> Observer=Driver;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Observer](float) {
            auto Owner=Observer.Pin();
            if (!Owner || !GEngine) return false;
            for (const auto& Context:GEngine->GetWorldContexts())
                if (Context.WorldType==EWorldType::Game && Context.World() && !Context.World()->bIsTearingDown)
                    Owner->MarchProbe.Observe(Context.World());
            return true;
        }));
    }
    FParse::Value(FCommandLine::Get(), TEXT("SkaldMenuAddress="), Driver->MenuAddress);
    Driver->bMenuDeparture = FParse::Param(FCommandLine::Get(), TEXT("SkaldMenuDeparture"));
    Driver->bObserveSync = FParse::Param(FCommandLine::Get(), TEXT("SkaldObserveSync"));
    Driver->bEngineeringRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldEngineeringRun"));
    Driver->bTacticalArtifacts = FParse::Param(FCommandLine::Get(), TEXT("SkaldTacticalArtifacts"));
    Driver->bWarbandChain = FParse::Param(FCommandLine::Get(), TEXT("SkaldWarbandChain"));
    Driver->bWithdrawalRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldWithdrawalRun"));
    Driver->bPreferMultipleExits = Driver->bWithdrawalRun && FParse::Param(FCommandLine::Get(), TEXT("SkaldMultiRefuge"));
    FParse::Value(FCommandLine::Get(), TEXT("SkaldTacticalCapture="), Driver->TacticalCapturePrefix);
    Driver->bArtifactRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldArtifactRun"));
    FParse::Value(FCommandLine::Get(), TEXT("SkaldCouncilCapture="), Driver->CouncilCapturePrefix);
    FParse::Value(FCommandLine::Get(), TEXT("SkaldArtifactFixtureSlot="), Driver->ArtifactFixtureSlot);
    Driver->bCampaignTurns = FParse::Param(FCommandLine::Get(), TEXT("SkaldCampaignTurns"));
    Driver->bRevoltScenario = FParse::Param(FCommandLine::Get(), TEXT("SkaldRevoltScenario"));
    FParse::Value(FCommandLine::Get(), TEXT("SkaldContinuityGate="), Driver->ContinuityGate);
    Driver->bNaturalRevolts = Driver->bRevoltScenario && !Driver->ContinuityGate.IsEmpty();
    Driver->bMaritimeRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldMaritimeRun"));
    Driver->bAtlasRun = FParse::Param(FCommandLine::Get(), TEXT("SkaldAtlasRun"));
    Driver->bObserveSync |= Driver->bRevoltScenario;
    Driver->bComplete = FParse::Param(FCommandLine::Get(), TEXT("SkaldCompleteMatch"));
    Driver->bRetreatOnly = FParse::Param(FCommandLine::Get(), TEXT("SkaldRetreatOnly"));
    FParse::Value(FCommandLine::Get(), TEXT("SkaldOverviewCapture="), Driver->OverviewCapturePath);
    FParse::Value(FCommandLine::Get(), TEXT("SkaldDiceCapture="), Driver->DiceCapturePrefix);
    Driver->bCameraCheck = FParse::Param(FCommandLine::Get(), TEXT("SkaldCameraCheck"));
    Driver->bMiniaturePreview = Driver->bCameraCheck && FParse::Param(FCommandLine::Get(), TEXT("SkaldMiniaturePreview"));
    Driver->bLegendHallCheck = Driver->bCameraCheck && FParse::Param(FCommandLine::Get(), TEXT("SkaldLegendHallCheck"));
    Driver->bComplete |= Driver->bRetreatOnly;
    FParse::Value(FCommandLine::Get(), TEXT("SkaldNetworkDisconnect="), Driver->DisconnectAt);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [Driver](float DeltaTime) { return Driver->Tick(DeltaTime); }), 0.25f);
});
}

#endif
