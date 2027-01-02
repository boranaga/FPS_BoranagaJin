// Breathing sounds of an Enemy. See Docs/EnemyBreathing_System.md.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/Player/PlayerBreathingModel.h"
#include "SoundSystem/EnemyBreathingSettings.h"
#include "SoundSystem/SoundID.h"
#include "EnemyBreathingComponent.generated.h"

class AEnemyBase;
class UAudioComponent;

/** One inhale or exhale, as broadcast by UEnemyBreathingComponent::OnBreath. */
struct FEnemyBreathEvent
{
	bool bInhale = false;
	ESoundID SoundID = ESoundID::None;
	float Volume = 0.f;
	/** False = silent, out of hearing range, or no sound registered. */
	bool bPlayed = false;
};

DECLARE_LOG_CATEGORY_EXTERN(LogEnemyBreathing, Log, All);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemyBreath, const FEnemyBreathEvent&);

/**
 * Runs the breathing math of the player (FPlayerBreathState) with the state, speed, stamina and health of an Enemy, and plays
 * one short sound at its head for each inhale and exhale. The breath waits while UEnemyAudioComponent plays a vocal.
 * Only the player hears it: it is not reported to the AI.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UEnemyBreathingComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UEnemyBreathingComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 0 = calm, 1 = out of breath. */
	UFUNCTION(BlueprintPure, Category = "Breathing")
	float GetBreathLoad() const { return State.Load; }
	const FPlayerBreathState& GetBreathState() const { return State; }
	const FEnemyBreathingSettings& GetBreathingSettings() const { return Settings; }
	/** One line for the debug displays. */
	FString DescribeBreath() const;

	FOnEnemyBreath OnBreath;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (AllowPrivateAccess = "true", ShowOnlyInnerProperties))
	FEnemyBreathingSettings Settings;

	FPlayerBreathInputs GatherInputs(EEnemyStateType EnemyState) const;
	void HandleBreathStep(bool bInhale, EEnemyStateType EnemyState);
	void StopBreath();

	FPlayerBreathingSettings Model;
	FPlayerBreathState State;
	/** Sound of the current breath, chosen at its inhale. */
	EPlayerBreathTier BreathTier = EPlayerBreathTier::Calm;
	bool bBreathInjured = false;
	/** An exhale is only heard after its inhale. */
	bool bBreathStarted = false;
	float LastHealth = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BreathSound;
	UPROPERTY(Transient)
	TObjectPtr<AEnemyBase> Enemy;
};
