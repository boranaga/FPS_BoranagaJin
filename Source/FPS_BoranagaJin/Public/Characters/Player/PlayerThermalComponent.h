#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/PlayerThermalModel.h"
#include "Components/ActorComponent.h"
#include "PlayerThermalComponent.generated.h"

class ACharacterPlayer;
class UMaterialInstanceDynamic;
struct FPlayerBreathEvent;

/**
 * Cold and heat of the player's body: follows the temperature of the room, weakens the player, shows it with
 * visible breath and frost, and hurts in the end. See Docs/RoomTemperature_Design.md.
 */
UCLASS(ClassGroup = (Custom))
class FPS_BORANAGAJIN_API UPlayerThermalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerThermalComponent();

	/** -1 = freezing, 0 = comfortable, 1 = overheated. */
	UFUNCTION(BlueprintPure, Category = "Thermal")
	float GetThermalLoad() const { return Load; }
	/** Also used by the save system. */
	UFUNCTION(BlueprintCallable, Category = "Thermal")
	void SetThermalLoad(float NewLoad);
	/** Temperature of the air around the player, in degrees Celsius. */
	UFUNCTION(BlueprintPure, Category = "Thermal")
	float GetAirTemperature() const { return AirTemperature; }
	/** The same with the warmth of a fire nearby. */
	UFUNCTION(BlueprintPure, Category = "Thermal")
	float GetFeltTemperature() const { return FeltTemperature; }
	/** 0..1, how strongly the player shivers. */
	UFUNCTION(BlueprintPure, Category = "Thermal")
	float GetShiver01() const { return Settings.GetShiver01(Load); }
	/** Trembling of the weapon in degrees, X = pitch, Y = yaw. */
	FVector2f GetWeaponShiver() const;
	const FPlayerThermalSettings& GetThermalSettings() const { return Settings; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal", meta = (AllowPrivateAccess = "true", ShowOnlyInnerProperties))
	FPlayerThermalSettings Settings;

	void QueryTemperature();
	void ApplyEffects();
	void ApplyDamage(float DeltaTime);
	void UpdateScreen();
	void RemoveScreen();
	void HandleBreath(const FPlayerBreathEvent& Event);
	void DrawDebug() const;

	float Load = 0.f;
	float AirTemperature = 21.f;
	float FeltTemperature = 21.f;
	float QueryTime = 0.f;
	float SinceDamage = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<ACharacterPlayer> Player;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;
};
