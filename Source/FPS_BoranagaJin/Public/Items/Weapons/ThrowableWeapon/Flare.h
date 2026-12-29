#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Flare.generated.h"

class UFlareBurnComponent;

/**
 * Lights in the hand when the player aims and burns until it is used up (Docs/ThrowableFlare_Design.md).
 * It leaves the count when it is lit, not when it is thrown.
 */
UCLASS()
class FPS_BORANAGAJIN_API AFlare : public AThrowableWeapon
{
	GENERATED_BODY()

public:
	AFlare();

	bool IsLit() const;
	UFlareBurnComponent* GetBurn() const { return Burn; }

	virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
	virtual void OnDeactivateToPool() override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnAimStarted() override;
	virtual bool IsThrowablePaid() const override { return IsLit(); }
	virtual void OnProjectileLaunched(AThrowableWeaponProjectile* Projectile) override;

private:
	/** The lit one falls to the feet and burns on there. */
	void DropLit();
	void HandleBurntOut();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlareBurnComponent> Burn;
};
