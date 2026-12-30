#include "CoreMinimal.h"

#if UE_BUILD_DEVELOPMENT
#include "ContentStreaming.h"
#include "DynamicRHI.h"
#include "Misc/FileHelper.h"
#include "Misc/CoreDelegates.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

// Process-local, sampled only on explicit request. Never call RHIGetTextureMemoryStats
// for telemetry: on D3D12 that query can also change the requested streaming pool.
namespace SkaldProfile
{
struct FRecorder
{
    FString Directory;
    double Previous = 0, NextSample = 0;
    int32 Window = 0;
    FString LastStage;
    FString Rows;
    TSet<FString> Captures;
#if PLATFORM_WINDOWS
    TRefCountPtr<IDXGIAdapter3> Adapter;
    void FindAdapter()
    {
        void* Module = FPlatformProcess::GetDllHandle(TEXT("dxgi.dll"));
        if (!Module) return;
        auto Create = reinterpret_cast<decltype(&CreateDXGIFactory1)>(
            FPlatformProcess::GetDllExport(Module, TEXT("CreateDXGIFactory1")));
        TRefCountPtr<IDXGIFactory1> Factory;
        if (Create && SUCCEEDED(Create(IID_PPV_ARGS(Factory.GetInitReference()))))
        {
            for (UINT Index = 0; ; ++Index)
            {
                TRefCountPtr<IDXGIAdapter1> Next;
                if (FAILED(Factory->EnumAdapters1(Index, Next.GetInitReference()))) break;
                DXGI_ADAPTER_DESC1 Desc{};
                if (SUCCEEDED(Next->GetDesc1(&Desc)) && Desc.DeviceId == GRHIDeviceId && Desc.VendorId == GRHIVendorId)
                {
                    Next->QueryInterface(IID_PPV_ARGS(Adapter.GetInitReference()));
                    break;
                }
            }
        }
        Factory.SafeRelease();
        FPlatformProcess::FreeDllHandle(Module);
    }
#endif
    void Flush()
    {
        if (Rows.IsEmpty()) return;
        if (!FFileHelper::SaveStringToFile(Rows, *(Directory / TEXT("Frames.csv")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append))
        {
            UE_LOG(LogTemp, Warning, TEXT("[RuntimeProfile] Frame write failed"));
        }
        Rows.Reset();
    }

    void Record()
    {
        UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
        if (!World || !World->IsGameWorld() || !GDynamicRHI || !GRHIGlobals.IsRHIInitialized) return;
        const double Now = FPlatformTime::Seconds();
        if (!Previous)
        {
#if PLATFORM_WINDOWS
            FindAdapter();
#endif
            Rows = TEXT("frame,seconds,interval_ms,game_ms,render_ms,gpu_ms,window\n");
            Previous = Now;
        }
        const auto* State = World->GetGameState<ASkaldGameState>();
        const auto* GI = World->GetGameInstance<USkaldGameInstance>();
        const int32 Round = State ? State->CurrentBattleRound : 0;
        const TCHAR* Stage = !State ? TEXT("Entry") :
            GI && GI->bTravelPending ? TEXT("Travel") :
            GI && GI->bIsInBattleMap ? (Round > 0 ? TEXT("Combat") : TEXT("Deploy")) :
            State->PendingBattleReadyState.AttackerPlayerID != INDEX_NONE ? TEXT("Prepare") :
            TEXT("Campaign");
        if (Now >= NextSample || LastStage != Stage)
        {
            Flush();
            LastStage = Stage;
            NextSample = Now + 2;
            int64 Used = -1, Budget = -1;
#if PLATFORM_WINDOWS
            DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
            if (Adapter && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)))
            {
                Used = Info.CurrentUsage;
                Budget = Info.Budget;
            }
#endif
            const auto& Stream = IStreamingManager::Get().GetRenderAssetStreamingManager();
            const int32 Site = State ? State->ActiveBattlePayload.TargetTerritoryID : 0;
            UE_LOG(LogTemp, Display, TEXT("[RuntimeProfile] Window=%d Frame=%llu Stage=%s Map=%s Site=%d Round=%d Local=%lld Budget=%lld Pool=%lld Over=%lld"),
                ++Window, GFrameCounter, Stage, *World->GetMapName(), Site, Round, Used, Budget,
                Stream.GetPoolSize(), Stream.GetMemoryOverBudget());
#if CSV_PROFILER
            // Bound high-detail GPU counters to a short sample per board.
            if (LastStage == TEXT("Combat") && Round >= 1 && !FCsvProfiler::Get()->IsCapturing())
            {
                const FString Name = FString::Printf(TEXT("Combat_%d"), Site);
                if (!Captures.Contains(Name))
                {
                    Captures.Add(Name);
                    FCsvProfiler::Get()->BeginCapture(240, Directory, Name + TEXT(".csv"));
                }
            }
#endif
        }
        Rows.Appendf(TEXT("%llu,%.4f,%.3f,%.3f,%.3f,%.3f,%d\n"), GFrameCounter, Now,
            (Now - Previous) * 1000., FPlatformTime::ToMilliseconds(GGameThreadTime),
            FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), Window);
        Previous = Now;
    }
};

static TUniquePtr<FRecorder> Recorder;
void Start()
{
    FString Path;
    if (!FParse::Value(FCommandLine::Get(), TEXT("SkaldRuntimeProfile="), Path) || Path.IsEmpty() ||
        IsRunningCommandlet() || FParse::Param(FCommandLine::Get(), TEXT("NullRHI"))) return;
    if (!IFileManager::Get().MakeDirectory(*Path, true) || FPaths::FileExists(Path / TEXT("Frames.csv"))) return;
    Recorder = MakeUnique<FRecorder>();
    Recorder->Directory = Path;
    FCoreDelegates::OnEndFrame.AddRaw(Recorder.Get(), &FRecorder::Record);
}
void Stop()
{
    if (!Recorder) return;
    FCoreDelegates::OnEndFrame.RemoveAll(Recorder.Get());
    Recorder->Flush();
    Recorder.Reset();
}
}
#endif
