#pragma once

#include "CoreMinimal.h"
#include "Components/SphereComponent.h"
#include "Items/Weapons/ThrowableWeapon/FlareSettings.h"
#include "NavAreas/NavArea.h"
#include "FlareBurnComponent.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;

/** Floor lit by a flare. Expensive, not blocked: an Enemy with no other way must still find a path. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_FlareLight : public UNavArea
{
	GENERATED_BODY()

public:
	UNavArea_FlareLight();
};

/**
 * A burning flare: time, light, flame, sound, leaked gas and the NavMesh. The hand and the projectile use the same component,
 * so nothing jumps when the flare is thrown. The sphere is the area Enemies avoid and never collides.
 */
UCLASS()
class FPS_BORANAGAJIN_API UFlareBurnComponent : public USphereComponent
{
	GENERATED_BODY()

public:
	UFlareBurnComponent();

	static const FName TipSocket;
	/** An Enemy may come this close to the edge of the light before it counts as lit. */
	static constexpr float MarkSpacing = 150.f;

	void Ignite(const FFlareSettings& InSettings, UNiagaraSystem* FlameEffect);
	/** Goes on burning here with the time and the light of the other flare, which goes out without a sound. */
	void TakeOver(UFlareBurnComponent& Other);
	void Extinguish();
	/** Goes out within this time, whatever is left. */
	void FadeOut(float Seconds);

	bool IsBurning() const { return bBurning; }
	bool IsFading() const { return bFading; }
	bool IsHeld() const { return bHeld; }
	/** Held: less light and no marks on the NavMesh. */
	void SetHeld(bool bNewHeld) { bHeld = bNewHeld; }
	/** The flame starts at this component. A wall between it and the tip pulls the flame back. */
	void SetAnchor(USceneComponent* NewAnchor) { Anchor = NewAnchor; }
	/** Does not burn below this many seconds. */
	void SetMinimumSecondsLeft(float Seconds) { MinimumSecondsLeft = Seconds; }

	float GetSecondsLeft() const { return SecondsLeft; }
	void SetSecondsLeft(float Seconds) { SecondsLeft = Seconds; }
	/** 0..1 without the flicker. */
	float GetBrightness() const;
	float GetAvoidRadius() const { return Settings.AvoidRadius * GetBrightness(); }
	FVector GetFlameLocation() const { return FlameLocation; }
	FVector GetLightLocation() const;
	const UPointLightComponent* GetLight() const { return Light; }
	/** A character standing at this point of the floor is in the light Enemies avoid. Not true behind a wall or a closed door. */
	bool ReachesFloorPoint(const FVector& Point, float Margin = 0.f) const;
	int32 GetMarkCount() const { return Marks.Num(); }

	/** Burnt out by itself. */
	FSimpleMulticastDelegate OnBurntOut;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
	virtual bool IsNavigationRelevant() const override { return !Marks.IsEmpty() && CanEverAffectNavigation(); }
	/** Only the marks count, not the sphere. */
	virtual bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const override { return false; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Start(UNiagaraSystem* FlameEffect);
	void UpdateFlame(float DeltaTime);
	/** Marks the lit floor once the flare lies still, and again when it is moved or gets darker. */
	void UpdateMarks();
	void SetMarks(TArray<FVector>&& NewMarks);

	UPROPERTY(Transient) FFlareSettings Settings;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> FlameSystem;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Flame;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> LoopSound;
	TWeakObjectPtr<USceneComponent> Anchor;

	bool bBurning = false;
	bool bFading = false;
	bool bHeld = false;
	float SecondsBurnt = 0.f;
	float SecondsLeft = 0.f;
	float MinimumSecondsLeft = 0.f;
	/** The light goes from FadeFrom to 0 during the last FadeSeconds. */
	float FadeSeconds = 10.f;
	float FadeFrom = 1.f;
	float LightScale = 1.f;
	float LightLift = 0.f;
	float StepTime = 0.f;
	FVector FlameLocation = FVector::ZeroVector;
	FVector LastStepLocation = FVector::ZeroVector;
	bool bStill = false;

	/** Points on the lit floor, for the brightness MarkRadius stands for. */
	TArray<FVector> Marks;
	FVector MarkCenter = FVector::ZeroVector;
	float MarkRadius = 0.f;
};
