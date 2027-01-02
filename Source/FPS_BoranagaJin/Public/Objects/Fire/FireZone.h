#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Objects/FireAreaComponent.h"
#include "FireZone.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UPointLightComponent;
class USoundBase;

struct FPS_BORANAGAJIN_API FFireZoneParams
{
	float Radius = 300.f;
	float Duration = 10.f;
	/** The flames reach the edge after this time. */
	float SpreadTime = 1.f;
	FFireDamageProfile Damage;
	USoundBase* LoopSound = nullptr;
	float LightScale = 1.f;
};

/** Fire on the floor. It spreads from the middle and does not pass walls or closed doors. Not saved. */
UCLASS(NotPlaceable)
class FPS_BORANAGAJIN_API AFireZone : public AActor
{
	GENERATED_BODY()

public:
	AFireZone();

	/** Returns nullptr where nothing can burn. Floor is a point on the floor. */
	static AFireZone* Start(UWorld* World, const FVector& Floor, const FFireZoneParams& Params);
	/** Looks for the floor below a point. */
	static bool FindFloor(const UWorld* World, const FVector& From, float Depth, FVector& OutFloor);

	/** Walls, floors, doors, windows and lifts. Fire goes around and under characters and loose objects. */
	static bool TraceStructure(const UWorld* World, const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* Ignored = nullptr);

	virtual void Tick(float DeltaTime) override;
	/** An Enemy that flees from the fire hides from the flames, not from a point on the floor. */
	virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	bool IsBurning() const { return bBurning; }
	int32 GetFlameCount() const { return FlameLocations.Num(); }
	const TArray<FVector>& GetFlameLocations() const { return FlameLocations; }
	UFireAreaComponent* GetFireArea() const { return FireArea; }
	float GetSecondsLeft() const { return SecondsLeft; }
	/** Burns for at least this long from now on. Does not light a fire that is out. */
	void KeepBurning(float Seconds) { SecondsLeft = FMath::Max(SecondsLeft, Seconds); }
	void GoOut();

	static constexpr float FlameSpacing = 150.f;
	static constexpr float MaxStepHeight = 45.f;
	static constexpr float FadeTime = 1.5f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Burn(const FFireZoneParams& Params);
	void LightFlame(int32 Index);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFireAreaComponent> FireArea;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> Effects;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoopSound;

	TArray<FVector> FlameLocations;
	TArray<float> FlameDelays;
	int32 LitFlames = 0;
	bool bBurning = false;
	float Age = 0.f;
	float SecondsLeft = 0.f;
	float FadeLeft = 0.f;
	float Brightness = 0.f;
	float LightScale = 1.f;
};
