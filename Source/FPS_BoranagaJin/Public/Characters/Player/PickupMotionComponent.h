#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PickupMotionComponent.generated.h"

class ACharacterPlayer;
class AItem;
class AItemPickUp;
class USceneComponent;
struct FPickupMotionSettings;

/**
 * Runs the pick-up motion: which hand, how long, and a copy of the item's meshes that flies into the hand. The arm itself is
 * posed by UPlayerCharacterAnimInstance::UpdatePickupPose, which reads the time from here.
 *
 * Only for show. The item is in the inventory before Play() is called, so the motion can be dropped at any moment.
 * See Docs/ItemPickupMotion_Design.md.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UPickupMotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPickupMotionComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** false: switched off in DT_PlayerAnim, or the player is downed, dead or moved by a script. */
	bool CanPlay() const;

	/** Empty hands use the right one. Ask before the item is stored, storing can equip it. */
	bool ShouldUseRightHand() const;

	/** Seconds between the key press and the item being in the hand. */
	float GetGrabTime() const;

	/**
	 * Starts over if a motion is already running. Call it while the pickup is still in the world: its meshes are copied.
	 * @param bTakeItem		false: the pickup stays in the world, only the hand moves
	 * @param bEquipsItem	the item is equipped at GetGrabTime(). The motion ends there.
	 */
	void Play(const AItemPickUp& Pickup, bool bRightHand, bool bTakeItem, bool bEquipsItem);
	void Cancel();

	bool IsPlaying() const { return bPlaying; }
	float GetTime() const;
	bool IsRightHand() const { return bRight; }
	/** The left hand keeps its flashlight, so it must not change its grip. */
	bool IsHandOccupied() const { return bWithFlashlight; }
	/** Where the item was in the world. */
	const FVector& GetItemLocation() const { return ItemStart; }
	/** Changes with every Play(). */
	int32 GetPlayId() const { return PlayId; }
	/** Root of the copied meshes, nullptr when nothing is shown. */
	const USceneComponent* GetShownItem() const { return ItemRoot; }

private:
	const FPickupMotionSettings& GetSettings() const;
	bool IsInterrupted() const;
	void ShowItem(const AItemPickUp& Pickup, bool bCopyMeshes);
	void HideItem();
	void UpdateItem(float Time);

	UPROPERTY(Transient)
	TObjectPtr<ACharacterPlayer> Player;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> ItemRoot;

	/** Item in the main hand when the motion started. Another one means that the player switched. */
	TWeakObjectPtr<AItem> HeldItem;

	FVector ItemStart = FVector::ZeroVector;
	/** Size of the item in the hand, 1 = as in the world. */
	float HeldScale = 1.f;
	double StartTime = 0.0;
	int32 PlayId = 0;
	bool bPlaying = false;
	bool bRight = false;
	bool bEquips = false;
	bool bWithFlashlight = false;
	bool bInHand = false;
};
