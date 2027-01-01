// Heartbeat of the player: how much danger the player is in. See Docs/PlayerHeartbeat_Design.md.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/Player/PlayerHeartbeatModel.h"
#include "SoundSystem/SoundID.h"
#include "PlayerHeartbeatComponent.generated.h"

class ACharacterPlayer;
class AEnemyBase;
class UAudioComponent;
struct FDamageParams;

/** One beat, as broadcast by UPlayerHeartbeatComponent::OnHeartbeat. */
struct FPlayerHeartbeatEvent
{
	ESoundID SoundID = ESoundID::None;
	float BeatsPerMinute = 0.f;
	float Volume = 0.f;
	float Danger = 0.f;
	/** False = silent, or no sound registered. */
	bool bPlayed = false;
};

DECLARE_LOG_CATEGORY_EXTERN(LogPlayerHeartbeat, Log, All);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlayerHeartbeat, const FPlayerHeartbeatEvent&);

/**
 * The rate follows everything that makes a heart beat faster, the volume only the danger. Exertion, injury and oxygen
 * come from UPlayerBreathingComponent; the fear of Enemies that the player has seen and the shock of a hit are added here.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UPlayerHeartbeatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerHeartbeatComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Beats per minute, 0 when the player is dead. */
	UFUNCTION(BlueprintPure, Category = "Heartbeat")
	float GetHeartRate() const { return bBeating ? State.GetBeatsPerMinute(Settings) : 0.f; }
	/** 0..1 */
	UFUNCTION(BlueprintPure, Category = "Heartbeat")
	float GetDanger() const { return bBeating ? State.Danger : 0.f; }
	/** 0..1, only from Enemies that the player has seen. */
	UFUNCTION(BlueprintPure, Category = "Heartbeat")
	float GetFear() const { return bBeating ? State.Fear : 0.f; }
	/** 0..1, 0 = the beat. */
	UFUNCTION(BlueprintPure, Category = "Heartbeat")
	float GetHeartPhase() const { return State.Phase; }
	const FPlayerHeartState& GetHeartState() const { return State; }
	const FPlayerHeartbeatSettings& GetHeartbeatSettings() const { return Settings; }

	/** Damage that was really applied and that the player survived. */
	void NotifyDamage(const FDamageParams& AppliedDamage);
	/** Shock of a hit that NotifyDamage does not count, such as the first touch of a jet of gas. */
	void NotifyShock(float DamageAmount);

	/** Is any part of the Enemy on the screen, with nothing but glass or the vents of a cabinet in between? */
	bool CanSeeEnemy(const AEnemyBase* Enemy) const;

	FOnPlayerHeartbeat OnHeartbeat;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heartbeat", meta = (AllowPrivateAccess = "true", ShowOnlyInnerProperties))
	FPlayerHeartbeatSettings Settings;

	FPlayerHeartState State;
	FPlayerHeartInputs Inputs;
	bool bBeating = false;
	uint32 MovementResetRevision = 0;

	/** Strongest fear of the Enemies seen now or in the last SightMemory seconds. */
	float FindFear();
	bool IsHunting(const AEnemyBase* Enemy) const;
	/** World time until which an Enemy counts as seen. */
	TMap<TWeakObjectPtr<const AEnemyBase>, double> SeenEnemies;
	float SightTime = 0.f;

	void Beat();
	void StopSound();
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BeatComponent;

	void DrawDebug() const;

	UPROPERTY(Transient)
	TObjectPtr<ACharacterPlayer> Player;
};
