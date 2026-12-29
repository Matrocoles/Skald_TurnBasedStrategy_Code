#pragma once

#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"
#include "HAL/IConsoleManager.h"

// Owned by the development network driver. No desktop cursor warps, forced
// movement, command substitution or changes to the tactical watchdog.
struct FSkaldMarchProbe
{
    FString Prefix;
    bool Host=false, Profile=false, Paired=false;
    int32 Filter=-1;
    int32 TrialCopies() const { return Paired ? 4 : 1; }

    void PrepareApproach()
    {
        if (!Paired || Samples) return;
        // ABBA order on the same activation. Do not change any move budget.
        const int32 Index=FMath::Max(0,Phase-1)%4;
        Filter=(Index==1 || Index==2) ? 1 : 0;
        IConsoleManager::Get().FindConsoleVariable(TEXT("skald.ApproachFilter"))->Set(Filter,ECVF_SetByConsole);
    }
    int32 Phase=0, Samples=0, Moves=0;
    TWeakObjectPtr<AFighterPawn> Subject;
    FIntPoint Origin{}, Goal{};
    FVector2D Previous{};
    double LastFrame=0.;
    TMap<TWeakObjectPtr<AFighterPawn>,FVector> Positions;

    void Start(bool IsHost)
    {
        if (!FParse::Value(FCommandLine::Get(),TEXT("SkaldMarchProbe="),Prefix) || Prefix.IsEmpty()) return;
        Host=IsHost;
        Profile=FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchProfile"));
        Paired=Profile && FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchAB"));
        IConsoleManager::Get().FindConsoleVariable(TEXT("skald.VerifyMarch"))->Set(Profile ? 0 : 1,ECVF_SetByConsole);
        UE_LOG(LogTemp,Display,TEXT("[MarchProbe] Verify=%d Host=%d"),!Profile,Host);
        if (Host && !Profile) Pace(.5f);
    }

    void Pace(float Value)
    {
        IConsoleManager::Get().FindConsoleVariable(TEXT("skald.MarchPace"))->Set(Value,ECVF_SetByConsole);
        UE_LOG(LogTemp,Display,TEXT("[MarchProbe] NextPace=%.1f"),Value);
    }

    void Shot(const TCHAR* Name)
    {
        if (!FScreenshotRequest::IsScreenshotRequested())
            FScreenshotRequest::RequestScreenshot(Prefix+TEXT("-")+Name+TEXT(".png"),true,false);
    }

    void Observe(UWorld* World)
    {
        const double Now=FPlatformTime::Seconds();
        if (Profile && Phase && LastFrame>0.)
            UE_LOG(LogTemp,Display,TEXT("[MarchFrame] Filter=%d Ms=%.4f"),Filter,1000.*(Now-LastFrame));
        LastFrame=Now;
        if (!World || Profile) return;
        if (Subject.IsValid() && Subject->GetWorld()==World && Subject->GetGrid()) {
            if ((Phase==3 || Phase==4 || Phase==6 || Phase==7) && Subject->IsCurrentlyActive()) {
                if (auto* PC=Cast<ASkaldPlayerController>(World->GetFirstPlayerController()))
                    Hover(*PC,*Subject,false);
            }
            if (Samples && !Subject->IsMoving() && Subject->GetCurrentCell()!=Origin) {
                TArray<FIntPoint> Stops, Path;
                Subject->CollectMeasuredStops(Stops);
                bool Pendant=false, Contact=false;
                int32 Cost=0;
                const bool Legal=Stops.Num() && Subject->PreviewMarch(Stops[0],Path,Cost,Pendant,Contact);
                UE_LOG(LogTemp,Display,TEXT("[MarchRefresh] Origin=%s Now=%s Legal=%d FreshStart=%d Stops=%d"),
                    *Origin.ToString(),*Subject->GetCurrentCell().ToString(),Legal,
                    int32(Path.Num()>0 && Path[0]==Subject->GetCurrentCell()),Stops.Num());
                Subject.Reset();
            }
        }
        for (TActorIterator<AFighterPawn> It(World); It; ++It) {
            if (!It->IsAlive()) continue;
            const FVector Pos=It->GetActorLocation();
            const TWeakObjectPtr<AFighterPawn> Key(*It);
            if (It->IsMoving() || Positions.Contains(Key)) {
                if (!Positions.Contains(Key) && Host) {
                    ++Moves;
                    UE_LOG(LogTemp,Display,TEXT("[MarchStart] Move=%d Pace=%.1f Length=%.2f Speed=%.2f"),
                        Moves,It->MarchPace,It->VisualMovementPathLength,It->MovementSpeed);
                }
                if (!Positions.Contains(Key) || !Pos.Equals(Positions[Key],.01) || !It->IsMoving())
                    UE_LOG(LogTemp,Display,TEXT("[MarchPose] Slot=%d Side=%d Cell=%s Moving=%d XYZ=%.2f,%.2f,%.2f"),
                        int32(It->BattleSlot),int32(It->bIsAttacker),*It->GetCurrentCell().ToString(),
                        int32(It->IsMoving()),Pos.X,Pos.Y,Pos.Z);
                if (It->IsMoving()) Positions.Add(Key,Pos);
                else {
                    Positions.Remove(Key);
                    if (Host && Moves>=1 && Moves<=4) {
                        const float Next[]={.5f,1.f,1.5f,2.f,1.f};
                        Pace(Next[Moves]);
                    }
                }
            }
        }
    }

    void Hover(ASkaldPlayerController& PC, AFighterPawn& Unit, bool Report=true)
    {
        auto* View=PC.GetWorld()->GetGameViewport();
        if (!View || !View->GetGameViewport() || !View->GetGameViewportWidget()) return;
        FVector2D Pixel;
        int32 W=0,H=0;
        PC.GetViewportSize(W,H);
        auto Project=[&](FIntPoint At,FVector2D& P) {
            return PC.ProjectWorldLocationToScreen(SkaldWar::CenterOf(Unit.GetGrid(),At,Unit.GetFighterId()),P)
                && P.X>.14*W && P.X<.86*W && P.Y>.20*H && P.Y<.76*H;
        };
        if (!Project(Goal,Pixel)) {
            TArray<FIntPoint> Stops;
            Unit.CollectMeasuredStops(Stops);
            double Best=0;
            for (auto Cell:Stops) {
                FVector2D P;
                const double Distance=(Cell-Origin).Size();
                if (Distance>Best && Project(Cell,P)) { Best=Distance; Goal=Cell; Pixel=P; }
            }
            if (!Best) return;
        }
        const FGeometry& Geometry=View->GetGameViewportWidget()->GetCachedGeometry();
        const FVector2D Abs=Geometry.LocalToAbsolute(Pixel/Geometry.GetAccumulatedLayoutTransform().GetScale());
        const TSet<FKey> Buttons;
        FPointerEvent Event(0,Abs,Previous,Buttons,EKeys::Invalid,0,FModifierKeysState());
        Previous=Abs;
        FSlateApplication::Get().ProcessMouseMoveEvent(Event,true);
        View->GetGameViewport()->OnMouseMove(Geometry,Event);
        if (!Report) return;
        TArray<FVector> Line,Base;
        const FString Hint=PC.GetBattleCommandHint(true,Line,Base);
        FVector2D First(0,0),Last(0,0);
        if (Line.Num()) {
            PC.ProjectWorldLocationToScreen(Line[0],First);
            PC.ProjectWorldLocationToScreen(Line.Last(),Last);
        }
        UE_LOG(LogTemp,Display,TEXT("[MarchHover] Phase=%d Pixel=%.1f,%.1f Path=%d Ring=%d Start=%.1f,%.1f End=%.1f,%.1f Hint=%s"),
            Phase,Pixel.X,Pixel.Y,Line.Num(),Base.Num(),First.X,First.Y,Last.X,Last.Y,*Hint);
    }

    bool Preview(ASkaldPlayerController& PC, AFighterPawn& Unit,FIntPoint To)
    {
        if (Prefix.IsEmpty() || Samples || !Unit.GetGrid()) return false;
        auto* HUD=PC.GetBattleHUD();
        if (!HUD || Unit.IsEngaged()) return false;
        if (!Phase) {
            Subject=&Unit;
            Goal=To;
            Origin=Unit.GetCurrentCell();
#if WITH_EDITOR
            if (!Profile && FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchTerrain")))
                PC.ConsoleCommand(TEXT("Skald.ValidateBattlefield"),true);
#endif
            UE_LOG(LogTemp,Display,TEXT("[MarchProbe] Grid=%s Profile=%s Origin=%s Goal=%s AP=%d"),
                *Unit.GetGrid()->GetPathName(),*Unit.GetFighterId().ToString(),*Origin.ToString(),*Goal.ToString(),Unit.GetActionsRemaining());
            PC.RequestLockedInEntrySelection(&Unit);
            if (!Profile)
                if (auto* ViewPawn=Cast<ASkald_PlayerCharacter>(PC.GetPawn())) ViewPawn->FocusCameraOnActor(&Unit);
            ++Phase;
            return true;
        }
        if (Subject.Get()!=&Unit || Origin!=Unit.GetCurrentCell()) {
            PC.ClearOrderInput();
            Phase=0;
            return false;
        }
        if (Profile) {
            if (IConsoleManager::Get().FindConsoleVariable(TEXT("skald.VerifyMarch"))->GetInt()!=0) {
                UE_LOG(LogTemp,Error,TEXT("[MarchProbe] Verification active, refusing profile"));
                Samples=1;
                return false;
            }
            TArray<FIntPoint> Stops,Path;
            bool Pendant=false,Contact=false;
            int32 Cost=0;
            const double Start=FPlatformTime::Seconds();
            PC.RequestLockedInEntrySelection(&Unit);
            const double Select=FPlatformTime::Seconds();
            Unit.MarchCache.Reset(); // Local preview tree only, for a cold sample.
            Unit.CollectMeasuredStops(Stops);
            const double Build=FPlatformTime::Seconds();
            int32 Valid=0;
            for (int32 I=0;I<64 && !Stops.IsEmpty();++I)
                Valid+=int32(Unit.PreviewMarch(Stops[I%Stops.Num()],Path,Cost,Pendant,Contact));
            const double End=FPlatformTime::Seconds();
            // Pair the same landing with an uncached search, after the timed sweep.
            const double WarmStart=FPlatformTime::Seconds();
            const bool OK=Unit.PreviewMarch(To,Path,Cost,Pendant,Contact);
            const double WarmEnd=FPlatformTime::Seconds();
            bool Spent=false;
            const auto Fresh=Unit.MeasureMove(To,&Spent);
            const double FreshEnd=FPlatformTime::Seconds();
            const bool Match=OK && Fresh.Block==ESkaldTacticalBlock::None && Fresh.Path==Path && Spent==Pendant;
            UE_LOG(LogTemp,Display,TEXT("[MarchSample] Filter=%d Select=%.5f Field=%.5f Hover=%.6f Warm=%.6f Search=%.5f Match=%d Valid=%d Stops=%d Goal=%s"),Filter,
                1000.*(Select-Start),1000.*(Build-Select),1000.*(End-Build)/64.,1000.*(WarmEnd-WarmStart),
                1000.*(FreshEnd-WarmEnd),int32(Match),Valid,Stops.Num(),*To.ToString());
            if (++Phase<=24) return true;
            if (Paired)
                IConsoleManager::Get().FindConsoleVariable(TEXT("skald.ApproachFilter"))->Set(1,ECVF_SetByConsole);
        } else {
            auto* Camera=Cast<ASkald_PlayerCharacter>(PC.GetPawn());
            switch (Phase) {
                case 1:
                    if (Camera) Camera->AdjustZoom(-4);
                    if (auto* Fn=HUD->FindFunction(TEXT("HandleMovePressed"))) HUD->ProcessEvent(Fn,nullptr);
                    break;
                case 2: Hover(PC,Unit); break;
                case 3: Hover(PC,Unit); Shot(TEXT("Preview")); break;
                case 4:
                    if (Camera) { Camera->OrbitBattleCamera(FVector2D(100,0)); Camera->AdjustZoom(-1); }
                    break;
                case 5: Hover(PC,Unit); break;
                case 6: Hover(PC,Unit); Shot(TEXT("Orbit")); break;
                case 7: PC.ClearOrderInput(); break;
                case 8:
                    Hover(PC,Unit);
                    Shot(TEXT("Cancelled"));
                    UE_LOG(LogTemp,Display,TEXT("[MarchProbe] Cancelled=%d Cell=%s AP=%d"),
                        !PC.HasCommittedBattleCommand(),*Unit.GetCurrentCell().ToString(),Unit.GetActionsRemaining());
                    break;
                default: break;
            }
            if (++Phase<=9) return true;
        }
        Samples=1;
        Phase=0;
        UE_LOG(LogTemp,Display,TEXT("[MarchProbe] Resume normal driver"));
        return false;
    }
};
