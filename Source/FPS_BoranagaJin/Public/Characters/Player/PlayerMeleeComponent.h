#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerMeleeComponent.generated.h"

class ACharacterPlayer;
class AMeleeWeapon;
struct FDamageParams;

/** Quick melee attack with the left hand while a gun is held, and blocking (Docs/MeleeWeapon_Design.md chapters 7 and 8). */
UCLASS(ClassGroup = (Custom))
class FPS_BORANAGAJIN_API UPlayerMeleeComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerMeleeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The quick melee key. Strikes with the weapon in the hand, with the left hand beside a gun, or takes the melee weapon out. */
	void HandleQuickMeleePressed();
	bool TryQuickMelee();
	void CancelQuickMelee();
	/** Called by the weapon, however the swing ended. */
	void HandleQuickSwingEnded();
	/** The weapon in the left hand, otherwise nullptr. */
	AMeleeWeapon* GetQuickWeapon() const;

	UFUNCTION(BlueprintPure, Category = "Melee")
	bool IsGuarding() const;

	/** Takes most of the damage out of a blow from the front. Returns whether it was blocked. */
	bool ResolveGuard(FDamageParams& Damage);
	float GetBlockShakeScale() const { return BlockShakeScale; }

	static constexpr float MaxDamageReduction = 0.95f;

private:
	ACharacterPlayer* GetPlayer() const;

	/** To each side of the view. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Block", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float GuardHalfAngle = 60.f;
	/** Camera shake of a blocked blow, compared to one that hits. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Block", meta = (ClampMin = "0.0"))
	float BlockShakeScale = 0.4f;

	TWeakObjectPtr<AMeleeWeapon> QuickWeapon;
};
