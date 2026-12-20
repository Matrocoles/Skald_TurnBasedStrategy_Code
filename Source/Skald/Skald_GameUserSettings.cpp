#include "Skald_GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "AudioDevice.h"

void USkaldGameUserSettings::ApplyAudio(UWorld *World) const {
  if (!World || World->GetNetMode() == NM_DedicatedServer) return;
  auto Device = World->GetAudioDevice();
  if (Device.IsValid()) Device->SetTransientPrimaryVolume(FMath::Clamp(MasterGain,0.f,1.f));
}

USkaldGameUserSettings::USkaldGameUserSettings()
    : EnemyTurnStepDelay(DefaultEnemyTurnStepDelay),
      BattleActionDelay(DefaultBattleActionDelay) {}

USkaldGameUserSettings *USkaldGameUserSettings::GetSkaldGameUserSettings()
{
  if (GEngine)
  {
    if (UGameUserSettings *Settings = GEngine->GetGameUserSettings())
    {
      return Cast<USkaldGameUserSettings>(Settings);
    }
  }
  return nullptr;
}

void USkaldGameUserSettings::SetEnemyTurnStepDelay(float InDelay)
{
  EnemyTurnStepDelay = FMath::Max(MinimumEnemyTurnStepDelay, InDelay);
}

void USkaldGameUserSettings::SetBattleActionDelay(float InDelay)
{
  BattleActionDelay = FMath::Max(MinimumBattleActionDelay, InDelay);
}

void USkaldGameUserSettings::SetToDefaults()
{
  Super::SetToDefaults();
  MasterGain = CameraPan = CameraOrbit = CameraZoom = CameraShakeScale = 1.f;
  bInvertPitch = false;
  bFocusedDice = true;
  FaceHold = 1.45f;

  EnemyTurnStepDelay = DefaultEnemyTurnStepDelay;
  BattleActionDelay = DefaultBattleActionDelay;
}
