#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "ItemCarryBodyComponent.generated.h"

class AItemPickUp;
class ACharacterPlayer;
class USoundBase;

/** Feel of moving a pickup by hand (Docs/ItemPickUp_Carry.md). */
USTRUCT(BlueprintType)
struct FItemCarrySettings
{
	GENERATED_BODY()

	/** Off: the aim dot never appears on pickups. */
	UPROPERTY(EditAnywhere, Category = "Carry")
	bool bEnable = true;

	/** Makes small items easier to aim at. */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "0.0", Units = "cm"))
	float AimPadding = 4.f;

	/** The distance between the camera and the item stays as it was when it was grabbed, within these limits. */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "10.0", Units = "cm"))
	float MinHoldDistance = 70.f;

	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "10.0", Units = "cm"))
	float MaxHoldDistance = 130.f;

	/** How fast the item closes the gap to the aim dot (1/s). */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "1.0"))
	float FollowRate = 14.f;

	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "10.0", Units = "cm/s"))
	float MaxFollowSpeed = 900.f;

	/** Lets go of an item that something holds back farther than this from the aim dot... */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "10.0", Units = "cm"))
	float BreakDistance = 90.f;

	/** ...for this long. */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "0.0", Units = "s"))
	float BreakTime = 0.4f;

	/** Speed that is left when the item is let go. Small, so items are placed and not thrown. */
	UPROPERTY(EditAnywhere, Category = "Carry", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MaxReleaseSpeed = 40.f;

	/** Slower impacts are silent. 350 is a fall of about 60 cm. */
	UPROPERTY(EditAnywhere, Category = "Carry|Noise", meta = (ClampMin = "0.0", Units = "cm/s"))
	float NoiseImpactSpeed = 350.f;

	/** Enemies within this range hear a hard impact. 0: they never do. */
	UPROPERTY(EditAnywhere, Category = "Carry|Noise", meta = (ClampMin = "0.0", Units = "cm"))
	float NoiseRange = 800.f;

	UPROPERTY(EditAnywhere, Category = "Carry|Noise")
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditAnywhere, Category = "Carry|Noise", meta = (ClampMin = "0.0"))
	float ImpactVolume = 0.6f;
};

/**
 * Physics body of a pickup while it is carried or falls. Pickups themselves have no physics and overlap everything.
 * It is a box around the visible meshes that exists only while the item moves; the actor follows it.
 */
UCLASS()
class FPS_BORANAGAJIN_API UItemCarryBodyComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UItemCarryBodyComponent();

	/** Null if the pickup cannot move. An item that moves already goes on with its body. */
	static UItemCarryBodyComponent* Start(AItemPickUp& Pickup, const FItemCarrySettings& InSettings, ACharacterPlayer* InCarrier);

	/** Follows Location and turns with the view. Call it every frame while the item is carried. */
	void SetTarget(const FVector& Location, float ViewYaw, const FVector& CarrierVelocity);
	/** Something holds the item back, so it has to be let go. */
	bool IsStuck() const { return StuckTime > Settings.BreakTime; }
	/** Lets the item fall. It stops being physical when it has come to rest. */
	void Release();
	/** Ends the movement right here. */
	void Finish();
	bool IsHeld() const { return bHeld; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	bool IsBlockedAt(const FVector& Location) const;
	void SetSolid(bool bNewSolid);
	void MoveActor();
	void UpdateRest(float DeltaTime);
	void ReturnToStart();

	UFUNCTION()
	void HandleImpact(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(Transient)
	FItemCarrySettings Settings;
	TWeakObjectPtr<ACharacterPlayer> Carrier;

	/** Middle of the box in actor space. */
	FVector Center = FVector::ZeroVector;
	/** Last place where the item was at rest. */
	FTransform StartTransform;
	FQuat GrabRotation = FQuat::Identity;
	float GrabYaw = 0.f;
	bool bHasGrabYaw = false;
	FVector Target = FVector::ZeroVector;
	FVector TargetVelocity = FVector::ZeroVector;
	float TargetYaw = 0.f;

	FVector LastVelocity = FVector::ZeroVector;
	FVector RestLocation = FVector::ZeroVector;
	FQuat RestRotation = FQuat::Identity;
	float RestTime = 0.f;
	float StuckTime = 0.f;
	double LastNoiseTime = -1.0;
	bool bHeld = false;
	/** Off while the item is still inside the surface it lay on. */
	bool bSolid = true;
	bool bActorTicked = false;
};
