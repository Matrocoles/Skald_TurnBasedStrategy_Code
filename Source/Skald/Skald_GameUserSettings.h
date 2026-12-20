#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "Skald_GameUserSettings.generated.h"

/**
 * Persistent local presentation, camera, volume and host AI timing options.
 */
UCLASS()
class SKALD_API USkaldGameUserSettings : public UGameUserSettings {
  GENERATED_BODY()

public:
  /** Minimum pacing used when the AI advances phases on the world map. */
  static constexpr float MinimumEnemyTurnStepDelay = 5.0f;

  /** Default pacing applied to AI turns when no saved value exists. */
  static constexpr float DefaultEnemyTurnStepDelay =
      MinimumEnemyTurnStepDelay;

  /** Minimum pacing between automated battle actions. */
  static constexpr float MinimumBattleActionDelay = 1.0f;

  /** Default pacing between automated battle actions. */
  static constexpr float DefaultBattleActionDelay =
      MinimumBattleActionDelay;

  USkaldGameUserSettings();

  /** Accessor that casts the engine user settings to the custom type. */
  static USkaldGameUserSettings *GetSkaldGameUserSettings();

  float GetEnemyTurnStepDelay() const { return EnemyTurnStepDelay; }
  float GetBattleActionDelay() const { return BattleActionDelay; }

  UPROPERTY(Config)
  float MasterGain = 1.f;
  UPROPERTY(Config)
  float CameraPan = 1.f;
  UPROPERTY(Config)
  float CameraOrbit = 1.f;
  UPROPERTY(Config)
  float CameraZoom = 1.f;
  UPROPERTY(Config)
  float CameraShakeScale = 1.f;
  UPROPERTY(Config)
  bool bInvertPitch = false;
  UPROPERTY(Config)
  bool bFocusedDice = true;
  UPROPERTY(Config)
  float FaceHold = 1.10f;

  UPROPERTY(Config)
  bool bAppliedDicePacing = false;

  virtual void LoadSettings(bool bForceReload = false) override;
  void ApplyAudio(UWorld *World) const;
  void SetEnemyTurnStepDelay(float InDelay);
  void SetBattleActionDelay(float InDelay);

protected:
  virtual void SetToDefaults() override;

  /** Time between AI decision steps on the overworld. */
  UPROPERTY(Config, EditAnywhere, Category = "AI",
            meta = (ClampMin = "5.0"))
  float EnemyTurnStepDelay;

  /** Time between AI-controlled actions during battles. */
  UPROPERTY(Config, EditAnywhere, Category = "AI", meta = (ClampMin = "1.0"))
  float BattleActionDelay;
};
