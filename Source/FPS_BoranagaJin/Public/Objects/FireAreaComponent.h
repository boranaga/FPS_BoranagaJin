#pragma once

#include "CoreMinimal.h"
#include "Components/SphereComponent.h"
#include "NavAreas/NavArea.h"
#include "FireAreaComponent.generated.h"

/** Burning floor on the NavMesh. Expensive, not blocked: an Enemy inside a fire must still find the way out. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_Fire : public UNavArea
{
	GENERATED_BODY()

public:
	UNavArea_Fire();
};

/** What a fire does to a character. */
struct FPS_BORANAGAJIN_API FFireDamageProfile
{
	float DamagePerSecond = 10.f;
	float AfterburnDamagePerSecond = 5.f;
	float AfterburnDuration = 3.f;
	/** The one who started the fire takes this share of the damage. */
	TWeakObjectPtr<const AActor> Starter;
	float StarterDamageScale = 1.f;
};

/**
 * The place where a fire burns: a sphere around a burning object, or the flames of an AFireZone on the floor.
 * Hurts characters, ignites objects and leaked gas, and tells Enemies where not to walk.
 * Its sphere never collides. Each step looks for the targets itself.
 */
UCLASS()
class FPS_BORANAGAJIN_API UFireAreaComponent : public USphereComponent
{
	GENERATED_BODY()

public:
	UFireAreaComponent();

	/** A flame on the floor. Enemies avoid it from the start; it hurts once bBurning is set. */
	struct FFlame
	{
		FVector Location = FVector::ZeroVector;
		bool bBurning = false;
	};
	static constexpr float FlameRadius = 90.f;
	static constexpr float FlameHeight = 120.f;

	void ActivateFireArea(AActor* InFireCauser);
	void DeactivateFireArea();
	bool IsFireActive() const { return bFireActive; }

	/** Burns these flames instead of the sphere. Call before ActivateFireArea. */
	void SetFlames(const TArray<FVector>& Locations, float Radius, const FFireDamageProfile& Profile);
	void LightFlame(int32 Index);

	/** Flames that are about to start count too. */
	bool ContainsPoint(const FVector& Point, float Margin = 0.f) const;
	/** A character standing at this point is in the fire. Not true on the other side of a wall. */
	bool ReachesFloorPoint(const FVector& Point, float Margin) const;
	/** Middle of the fire, a little above the floor. */
	FVector GetFireCenter() const;
	/** Heat for the room, as a number of floor flames. */
	double GetHeatInFlames() const;
	/** 1 at the fire, 0 from Radius on or behind a wall. */
	float GetWarmth01(const FVector& Point, float Radius) const;

	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
	virtual bool IsNavigationRelevant() const override;
	/** Only the area counts. The sphere itself would leave a closed ring in the NavMesh around the fire. */
	virtual bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const override { return false; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void ApplyFireAreaDamage();
	bool Touches(const FBox& Box, FVector& OutSource) const;

	/** Damage of one interval. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire Area")
	float FireAreaDamage = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire Area")
	float DamageInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire Area")
	float FireAreaRadius = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire Area")
	bool bDamageOwner = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire Area")
	bool bIgniteOtherDestructibleObjects = true;

	UPROPERTY()
	AActor* FireCauser;

	FTimerHandle FireDamageTimerHandle;

private:
	void UpdateNavigation();

	bool bFireActive = false;
	bool bUseFlames = false;
	TArray<FFlame> Flames;
	FFireDamageProfile FlameProfile;
	/** Seconds each object has been touching the fire without a break. */
	TMap<TWeakObjectPtr<AActor>, float> ContactSeconds;
};
