// Breathing sounds of the player and the rhythm of the breath sway. See Docs/PlayerBreathing_Design.md.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/Player/PlayerBreathingModel.h"
#include "SoundSystem/SoundID.h"
#include "PlayerBreathingComponent.generated.h"

enum class ELadderEvent : uint8;
class ACharacterPlayer;
class UAudioComponent;
struct FDamageParams;

/** One inhale or exhale, as broadcast by UPlayerBreathingComponent::OnBreath. */
struct FPlayerBreathEvent
{
	bool bInhale = false;
	EPlayerBreathTier Tier = EPlayerBreathTier::Calm;
	ESoundID SoundID = ESoundID::None;
	float Volume = 0.f;
	float Load = 0.f;
	/** False = silent, or no sound registered. */
	bool bPlayed = false;
};

DECLARE_LOG_CATEGORY_EXTERN(LogPlayerBreathing, Log, All);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlayerBreath, const FPlayerBreathEvent&);

/**
 * Turns stamina, movement, health and oxygen into one breathing load, runs the breath from it and plays one short sound
 * for each inhale and exhale. Coughs, gasps, pain and death come from the same mouth: only one of them sounds at a time.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UPlayerBreathingComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerBreathingComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 0..1, 0 = the inhale starts. */
	float GetBreathPhase() const { return State.Phase; }
	/** Fill of the lungs, -1..1. */
	float GetBreathWave() const { return State.GetWave(); }
	/** 0 = calm, 1 = out of breath. */
	UFUNCTION(BlueprintPure, Category = "Breathing")
	float GetBreathLoad() const { return State.Load; }
	UFUNCTION(BlueprintPure, Category = "Breathing")
	EPlayerBreathTier GetBreathTier() const { return State.Tier; }
	/** Sound that comes out of the mouth right now, None when it is quiet. */
	ESoundID GetCurrentVoice() const { return IsVoiceActive(0) ? VoiceSoundID : ESoundID::None; }
	const FPlayerBreathState& GetBreathState() const { return State; }
	const FPlayerBreathingSettings& GetBreathingSettings() const { return Settings; }

	/** Damage that was really applied and that the player survived. */
	void NotifyDamage(const FDamageParams& AppliedDamage);
	/** First touch of a jet of gas: cries out, and only coughs after that. Call before NotifyDamage. */
	void NotifyGasJet();

	FOnPlayerBreath OnBreath;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (AllowPrivateAccess = "true", ShowOnlyInnerProperties))
	FPlayerBreathingSettings Settings;

	FPlayerBreathState State;
	/** Sound of the current breath, chosen at its inhale. */
	EPlayerBreathTier BreathTier = EPlayerBreathTier::Calm;
	bool bBreathInjured = false;
	bool bBreathMask = false;
	/** 0..1, above 0 the breath shivers with cold. */
	float BreathShiver = 0.f;
	/** An exhale is only heard after its inhale. */
	bool bBreathStarted = false;

	void GatherInputs(float DeltaTime);
	float GetActivity() const;
	float GetStealthScale() const;
	bool IsDowned() const;
	FPlayerBreathInputs Inputs;
	float OxygenQueryTime = 0.f;
	uint32 MovementResetRevision = 0;
	bool bWasDowned = false;
	bool bGaspArmed = false;
	double HoldUntil = 0.0;

	void HandleBreathStep(bool bInhale);
	ESoundID GetBreathSound(bool bInhale) const;
	void DrawDebug() const;

	/** One voice. A sound only replaces one of the same or a lower priority. */
	enum EVoicePriority : int32
	{
		Voice_Breath = 10,
		Voice_Hurt = 50,
		Voice_Cough = 60,
		Voice_Death = 100,
	};
	bool PlayVoice(ESoundID SoundID, int32 Priority, float Volume = 1.f, float Pitch = 1.f);
	void StopVoice();
	bool IsVoiceActive(int32 AbovePriority) const;
	double NextCoughTime = 0.0;
	double NextHurtTime = 0.0;
	int32 VoicePriority = 0;
	ESoundID VoiceSoundID = ESoundID::None;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> VoiceComponent;

	UPROPERTY(Transient)
	TObjectPtr<ACharacterPlayer> Player;

	void HandleDeath();
	UFUNCTION()
	void HandleJump();
	UFUNCTION()
	void HandleWallJump();
	UFUNCTION()
	void HandleMantle();
	void HandleLadderEvent(ELadderEvent Event, const FVector& Location);
	/** Climbing up: the exhale follows the pull. */
	float GetLadderBreathRate() const;
	float BreathRate = 1.f;
	UFUNCTION()
	void HandleDash(FVector2D InputVector);
	UFUNCTION()
	void HandleLand(float ZSpeed);
};
