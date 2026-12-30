#include "FreeBattlefieldMode.h"
#include "FreeBattlefield.h"
#include "FourArmies.h"
#include "ArtOfWar.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UnrealClient.h"

namespace {
using namespace SkaldFree;
bool Pilot()
{
#if UE_BUILD_DEVELOPMENT
    return SkaldWar::Enabled() && FParse::Param(FCommandLine::Get(),TEXT("SkaldFreeBattlefield"));
#else
    return false;
#endif
}

const Board& Field()
{
    // Test geometry and rendered solids share a single description.
    static const Board Patch{{150,240},{
        {Kind::Wall,{15,95},{24,15}},
        {Kind::Wall,{8,-22},{3,3}},
        {Kind::Wall,{-96,-130},{14,59}},
        {Kind::Ally,{48,-118},SkaldPrint::Footprint("RUN-08")},
        {Kind::Enemy,{85,142},SkaldPrint::Footprint("IRN-09")}}, {.06,0.}};
    return Patch;
}
const Base Boots=SkaldPrint::Footprint("RUN-01");
double Allowance()
{
    static const double Printed=[](){
        for (const auto& Def:SkaldArmies::Build(ESkaldFaction::Dwarf))
            if (Def.Id==TEXT("RUN-01")) return double(Def.Stats.Movement);
        return 0.;
    }();
    return Printed;
}
Point MM(FVector2D V) { return {V.X,V.Y}; }
constexpr double TableZ=10000.;
FVector WorldPoint(Point P,double Lift=0.)
{
    return FVector(P.X,P.Y,Field().Height(P))*UnitsPerMM+FVector(0,0,TableZ+Lift);
}
int32 Seat(const APlayerController* PC)
{
    const auto* PS=PC->GetPlayerState<APlayerState>();
    return PS ? PS->GetPlayerId() : INDEX_NONE;
}
}

AFreeBattlefieldMode::AFreeBattlefieldMode()
{
    DefaultPawnClass=nullptr;
    PlayerControllerClass=AFreeBattlefieldController::StaticClass();
    GameStateClass=AFreeBattlefieldState::StaticClass();
    HUDClass=AFreeBattlefieldHUD::StaticClass();
}
void AFreeBattlefieldMode::InitGame(const FString& Map,const FString& Options,FString& Error)
{
    Super::InitGame(Map,Options,Error);
    if (!Pilot() || !Map.EndsWith(TEXT("Entry"))) Error=TEXT("Requires the isolated Development Entry map and free battlefield flags");
}
void AFreeBattlefieldMode::PostLogin(APlayerController* PC)
{
    Super::PostLogin(PC);
    auto* S=GetGameState<AFreeBattlefieldState>();
    if (!Pilot() || !S || !PC || Seat(PC)==INDEX_NONE) return;
    if (!S->March.Board.IsValid()) S->March.Board=FGuid::NewGuid();
    const bool Guest=FParse::Param(FCommandLine::Get(),TEXT("SkaldFreeGuest"));
    if (S->March.OwnerId==INDEX_NONE && PC->IsLocalController()!=Guest)
        S->March.OwnerId=Seat(PC);
    S->ForceNetUpdate();
}
void AFreeBattlefieldState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AFreeBattlefieldState,March);
}
AFreeBattlefieldController::AFreeBattlefieldController()
{
    bShowMouseCursor=true;
    bAutoManageActiveCameraTarget=false;
}
void AFreeBattlefieldController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::LeftMouseButton,IE_Pressed,this,&AFreeBattlefieldController::Confirm);
}
bool AFreeBattlefieldController::Pick(FVector2D& At) const
{
    FVector P,D;
    if (!DeprojectMousePositionToWorld(P,D)) return false;
    const FVector N(-Field().Grade.X,-Field().Grade.Y,1.);
    if ((D|N)>=-1.e-8) return false;
    const FVector Relative=P-FVector(0,0,TableZ);
    const FVector Local=(Relative-D*((Relative|N)/(D|N)))/UnitsPerMM;
    At={Local.X,Local.Y};
    return !At.ContainsNaN();
}
void AFreeBattlefieldController::Confirm()
{
    FVector2D Goal;
    const auto* S=GetWorld()->GetGameState<AFreeBattlefieldState>();
    auto* View=Cast<AFreeBattlefieldHUD>(GetHUD());
    if (!Pilot() || !S || !View || !View->Ready(S->March.Revision) || !Pick(Goal)) return;
    const auto& M=S->March;
    if (M.OwnerId==INDEX_NONE || Seat(this)!=M.OwnerId || M.Actions<=0 ||
        !Field().Plan(Boots,MM(M.Centre),MM(Goal),Allowance()).Legal()) return;
    ServerMarch(M.Board,M.Revision,M.Centre.X,M.Centre.Y,Goal.X,Goal.Y);
}
void AFreeBattlefieldController::ServerMarch_Implementation(FGuid Id,int32 Revision,double X,double Y,double EndX,double EndY)
{
    auto* S=GetWorld()->GetGameState<AFreeBattlefieldState>();
    if (!Pilot() || !S || !Id.IsValid() || Id!=S->March.Board || Seat(this)==INDEX_NONE) return;
    auto& M=S->March;
    Turn Active{MM(M.Centre),M.Revision,M.OwnerId,M.Actions,false};
    const Route Result=Commit(Field(),Boots,Allowance(),Active,Seat(this),{{X,Y},{EndX,EndY},Revision});
    UE_LOG(LogTemp,Display,TEXT("[FreeMarch] Request=%d Owner=%d Caller=%d Accepted=%d MM=%.9f"),
           Revision,M.OwnerId,Seat(this),int32(Result.Legal()),Result.MM);
    if (!Result.Legal()) return;
    M.Revision=Active.Revision;
    M.Actions=Active.Actions;
    M.Centre={Active.Position.X,Active.Position.Y};
    M.Trail.Reset();
    for (const auto P:Result.Path) M.Trail.Emplace(P.X,P.Y);
    S->ForceNetUpdate();
}

void AFreeBattlefieldHUD::SetStage()
{
    auto* W=GetWorld();
    auto* Camera=W->SpawnActor<ACameraActor>();
    const FRotator Angle(-59.,0.,0.);
    Camera->SetActorLocationAndRotation(WorldPoint({0,0})-Angle.Vector()*1500.,Angle);
    Camera->GetCameraComponent()->bConstrainAspectRatio=false;
    Camera->GetCameraComponent()->SetFieldOfView(80.f);
    auto& Grade=Camera->GetCameraComponent()->PostProcessSettings;
    Grade.bOverride_AutoExposureMethod=Grade.bOverride_AutoExposureBias=Grade.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Grade.AutoExposureMethod=AEM_Manual;
    Grade.AutoExposureApplyPhysicalCameraExposure=false;
    Grade.AutoExposureBias=-.5f;
    PlayerOwner->SetViewTarget(Camera);
    PlayerOwner->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    for (int32 I=0;I<2;++I) {
        auto* Sun=W->SpawnActor<ADirectionalLight>();
        auto* Light=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Sun->SetActorRotation(FRotator(I ? -30. : -62.,I ? 160. : -35.,0.));
        Light->SetIntensity(I ? 2.f : 7.f);
        Light->SetLightColor(I ? FLinearColor(.67f,.79f,1.f) : FLinearColor(1.f,.85f,.62f));
        Light->SetCastShadows(I==0);
    }
    auto Spawn=[W](Point P,Base R,const TCHAR* Id,bool Floor=false) {
        auto* A=W->SpawnActor<AStaticMeshActor>();
        auto* C=A->GetStaticMeshComponent();
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FString Asset=Id ? SkaldArmies::MeshPath(FName(Id)) : FString(TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Asset);
        if (!Mesh) { UE_LOG(LogTemp,Error,TEXT("[FreeMarch] Missing %s"),*Asset); return A; }
        C->SetStaticMesh(Mesh);
        const double Pitch=FMath::Atan(Field().Grade.X);
        A->SetActorRotation(FRotator(FMath::RadiansToDegrees(Pitch),0.,0.));
        if (Id) {
            if (R.X>R.Y && Mesh->GetBoundingBox().GetSize().Y>Mesh->GetBoundingBox().GetSize().X)
                A->AddActorLocalRotation(FRotator(0.,90.,0.));
            A->SetActorLocation(WorldPoint(P)-A->GetActorUpVector()*Mesh->GetBoundingBox().Min.Z);
        } else {
            const double H=Floor ? 15. : 95.;
            A->SetActorScale3D(FVector(2*UnitsPerMM*R.X/FMath::Cos(Pitch),2*UnitsPerMM*R.Y,H)/100.);
            A->SetActorLocation(WorldPoint(P)+A->GetActorUpVector()*(Floor ? -H*.5:H*.5));
            auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
            if (auto* Mat=C->CreateDynamicMaterialInstance(0,Material))
                Mat->SetVectorParameterValue(TEXT("Color"),Floor ? FLinearColor(.075f,.095f,.09f):FLinearColor(.32f,.21f,.115f));
        }
        return A;
    };
    Spawn({0,0},{Field().Half.X,Field().Half.Y},nullptr,true);
    for (const auto& O:Field().Solids)
        Spawn(O.Centre,O.Radius,O.Type==Kind::Ally ? TEXT("RUN-08") : O.Type==Kind::Enemy ? TEXT("IRN-09") : nullptr);
    Model=Spawn({0,0},Boots,TEXT("RUN-01"));
}

void AFreeBattlefieldHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC=Cast<AFreeBattlefieldController>(PlayerOwner);
    const auto* S=GetWorld()->GetGameState<AFreeBattlefieldState>();
    if (!Pilot() || !PC || !S || !S->March.Board.IsValid() || !Canvas) return;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Started<0.) { Started=Now; SetStage(); }
    if (!Model.IsValid() || !Model->GetStaticMeshComponent()->GetStaticMesh()) return;
    // Snapshot also on the listen host. An immediate local RPC can update the state.
    const FFreeMarch M=S->March;
    if (Seen!=M.Revision) {
        Seen=M.Revision;
        DisplayStart=Now;
        UE_LOG(LogTemp,Display,TEXT("[FreeMarch] Peer=%d Board=%s Revision=%d Centre=%.9f,%.9f AP=%d Trail=%d"),
            Seat(PC),*M.Board.ToString(),Seen,M.Centre.X,M.Centre.Y,M.Actions,M.Trail.Num());
    }
    Point Display=MM(M.Centre);
    double Travel=(Now-DisplayStart)*100.;
    for (int32 I=1;I<M.Trail.Num();++I) {
        const Point A=MM(M.Trail[I-1]), B=MM(M.Trail[I]);
        const double D=Distance(A,B);
        if (Travel<D) { Display=Add(A,Scale(Sub(B,A),Travel/D)); break; }
        Travel-=D;
    }
    Model->SetActorLocation(WorldPoint(Display)-Model->GetActorUpVector()*Model->GetStaticMeshComponent()->GetStaticMesh()->GetBoundingBox().Min.Z);
    const bool Probe=FParse::Param(FCommandLine::Get(),TEXT("SkaldFreeProbe"));
    const bool Mine=M.OwnerId!=INDEX_NONE && M.OwnerId==Seat(PC);
    FVector2D Goal=FVector2D::ZeroVector;
    const bool Picked=Probe || PC->Pick(Goal);
    if (Probe) Goal=M.Revision==0 ? FVector2D(-35.+.6*2.37*Inch,-40.+.8*2.37*Inch) : FVector2D(1.1188,-52.);
    const Point Here=MM(M.Centre);
    const auto R=Picked && M.Actions>0 ? Field().Plan(Boots,Here,MM(Goal),Allowance()) : Route{};
    const FLinearColor Gold(1.f,.69f,.24f), Mint(.41f,1.f,.8f), Red(1.f,.24f,.18f);
    auto Line=[&](Point A,Point B,FLinearColor Color,float Width) {
        const FVector L=Project(WorldPoint(A,3.)), End=Project(WorldPoint(B,3.));
        if (L.Z>0 && End.Z>0) DrawLine(L.X,L.Y,End.X,End.Y,Color,Width);
    };
    auto Outline=[&](Point At,Base Radius,FLinearColor Color) {
        Point Prev=Add(At,{Radius.X,0});
        for (int I=1;I<=64;++I) {
            const double Theta=I*UE_DOUBLE_TWO_PI/64.;
            const Point P=Add(At,{Radius.X*std::cos(Theta),Radius.Y*std::sin(Theta)});
            Line(Prev,P,Color,2.f);
            Prev=P;
        }
    };
    Outline(Display,Boots,Mint);
    for (const auto& O:Field().Solids) if (O.Body()) Outline(O.Centre,O.Radius,O.Type==Kind::Ally?Mint:Red);
    const bool Moving=Distance(Display,Here)>Tolerance;
    bPlaying=Moving;
    if (Picked && !Moving && M.Actions>0) {
        Outline(MM(Goal),Boots,R.Legal()?Gold:Red);
        double Spent=0,Tick=Inch;
        for (size_t I=1;I<R.Path.size();++I) {
            const auto A=R.Path[I-1], B=R.Path[I];
            Line(A,B,Mint,3.f);
            const double D=Distance(A,B);
            const auto V=Scale(Sub(B,A),1./D);
            for (;Tick<=Spent+D;Tick+=Inch) {
                const Point T=Add(A,Scale(V,Tick-Spent)),Across{-V.Y*3,V.X*3};
                Line(Sub(T,Across),Add(T,Across),Gold,3.f);
            }
            Spent+=D;
        }
    }
    const float X=Canvas->SizeX*.5f,Y=Canvas->SizeY-106.f;
    DrawRect(FLinearColor(.012f,.015f,.02f,.94f),X-305,Y,610,84);
    DrawRect(Gold,X-305,Y,610,2);
    DrawText(FString::Printf(TEXT("RUN-01    /    AXE & SHIELD       %d AP       %s"),M.Actions,
        !M.Actions?TEXT("Finished"):Mine?TEXT("Your move"):TEXT("Observing")),Gold,X-282,Y+11,GEngine->GetMediumFont(),1.25f);
    FString Hint=TEXT("Point at the board to measure a move");
    if (Moving) Hint=TEXT("Moving");
    else if (!M.Actions) Hint=TEXT("Activation complete");
    else if (Picked) Hint=R.Legal()?FString::Printf(TEXT("%.2f in    /    %.2f in unused    /    %s"),R.MM/Inch,
        FMath::Max(0.,Allowance()-R.MM/Inch),Mine?TEXT("Click to move"):TEXT("Preview")) :
        (Distance(Here,MM(Goal))>Allowance()*Inch+Tolerance ? TEXT("Beyond movement allowance"):TEXT("No clear route or landing"));
    DrawText(Hint,R.Legal() || Moving || !M.Actions || !Picked ? Mint:Red,X-282,Y+46,GEngine->GetMediumFont(),1.15f);
    if (!Probe || M.OwnerId==INDEX_NONE || Seat(PC)==INDEX_NONE) return;
    FString Output;
    if (Captured!=Seen && Now-DisplayStart>4. && FParse::Value(FCommandLine::Get(),TEXT("SkaldFreeCapture="),Output)) {
        Captured=Seen;
        if (Seen!=0) Output=FPaths::ChangeExtension(Output,TEXT(""))+FString::FromInt(Seen)+TEXT(".png");
        FScreenshotRequest::RequestScreenshot(Output,false,false);
    }
    if (Sent!=Seen && (Seen==0 || (Seen==1 && Mine)) && Now-DisplayStart>(Mine?10.:1.)) {
        Sent=Seen;
        UE_LOG(LogTemp,Display,TEXT("[FreeMarch] Preview=%.9f Legal=%d Own=%d"),R.MM,int32(R.Legal()),int32(Mine));
        PC->ServerMarch(M.Board,M.Revision,M.Centre.X,M.Centre.Y,Goal.X,Goal.Y);
        if (Mine && M.Revision==0) PC->ServerMarch(M.Board,0,M.Centre.X,M.Centre.Y,Goal.X,Goal.Y);
    }
}
