#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Items/ItemPickUp.h"
#include "ChemLightMarker.generated.h"

class UPointLightComponent;

/**
 * A thrown glow stick on the floor. It never goes out, is saved like every dropped item and gives one stick back.
 * The unused sticks of a level are ordinary pickups (BP_PickUp_ChemLight).
 */
UCLASS()
class FPS_BORANAGAJIN_API AChemLightMarker : public AItemPickUp
{
	GENERATED_BODY()

public:
	/** Half the thickness of the stick. */
	static constexpr float StickRadius = 1.f;

	AChemLightMarker();

	/** On the surface, along the way it was thrown. */
	static FTransform MakeRestingTransform(const FHitResult& Ground, const FVector& Along);

	/** Enemies look for this point. */
	FVector GetGlowLocation() const;
	const UPointLightComponent* GetGlow() const { return Glow; }
	/** Came from a save file: every Enemy knows it already. */
	bool WasRestored() const { return bRestored; }

	virtual void Tick(float DeltaTime) override;
	virtual void OnAfterLoad() override;
	virtual void OnActivateFromPool() override;
	virtual void OnDeactivateToPool() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The row with the light of this stick. */
	UPROPERTY(EditDefaultsOnly, Category = "ChemLight")
	FDataTableRowHandle SettingsRow;
	UPROPERTY(VisibleAnywhere, Category = "ChemLight")
	TObjectPtr<UPointLightComponent> Glow;

private:
	void StartGlowing();
	void StopGlowing();
	/** Rides on what is below: a lift, a door. Falls when that is gone. */
	void UpdateSupport();
	bool FindGround(float Distance, FHitResult& OutGround) const;

	bool bRestored = false;
	bool bFalling = false;
	float FallSpeed = 0.f;
};
