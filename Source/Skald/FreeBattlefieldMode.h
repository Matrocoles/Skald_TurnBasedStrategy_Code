#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "FreeBattlefieldMode.generated.h"

// Disposable movement-only map. Never install these classes in a campaign.
USTRUCT()
struct FFreeMarch
{
    GENERATED_BODY()
    UPROPERTY() FGuid Board;
    UPROPERTY() int32 Revision=0;
    UPROPERTY() int32 OwnerId=INDEX_NONE;
    UPROPERTY() int32 Actions=2;
    UPROPERTY() FVector2D Centre=FVector2D(-35.,-40.);
    UPROPERTY() TArray<FVector2D> Trail;
};

UCLASS(Transient, NotBlueprintable)
class AFreeBattlefieldState : public AGameStateBase
{
    GENERATED_BODY()
public:
    UPROPERTY(Replicated) FFreeMarch March;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

UCLASS(Transient, NotBlueprintable)
class AFreeBattlefieldMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AFreeBattlefieldMode();
    virtual void InitGame(const FString& Map,const FString& Options,FString& Error) override;
    virtual void PostLogin(APlayerController* PC) override;
};

UCLASS(Transient, NotBlueprintable)
class AFreeBattlefieldController : public APlayerController
{
    GENERATED_BODY()
public:
    AFreeBattlefieldController();
    virtual void SetupInputComponent() override;
    UFUNCTION(Server,Reliable)
    void ServerMarch(FGuid Board,int32 Revision,double X,double Y,double EndX,double EndY);
    bool Pick(FVector2D& At) const;
private:
    void Confirm();
};

UCLASS(Transient, NotBlueprintable)
class AFreeBattlefieldHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void SetStage();
    TWeakObjectPtr<class AStaticMeshActor> Model;
    int32 Seen=INDEX_NONE;
    double Started=-1.;
    double DisplayStart=0.;
    int32 Captured=INDEX_NONE;
    int32 Sent=INDEX_NONE;
    bool bPlaying=false;
public:
    bool Ready(int32 Revision) const { return Revision==Seen && !bPlaying; }
};
