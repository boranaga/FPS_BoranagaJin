#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "Interface/InteractableInterface.h"
#include "DestructibleDoor.generated.h"

class USceneComponent;
class UBoxComponent;
class UInteractionPointComponent;

UENUM(BlueprintType)
enum class EDoorOpenType : uint8
{
	Slide	UMETA(DisplayName = "Slide"),
	Rotate	UMETA(DisplayName = "Rotate")
};

UENUM(BlueprintType)
enum class EDoorRotationAxis : uint8
{
	X	UMETA(DisplayName = "X Axis"),
	Y	UMETA(DisplayName = "Y Axis"),
	Z	UMETA(DisplayName = "Z Axis")
};

/** Runtime movement is owned by DestructibleDoor, not ExitDoor.
 *  Static door design settings remain in Blueprint assets.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FDestructibleDoorRuntimeSaveState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	int32 Version = 0;

	UPROPERTY(SaveGame)
	FTransform DoorPivotRelativeTransform = FTransform::Identity;

	/** Current requested open/closed target, not necessarily the completed pose. */
	UPROPERTY(SaveGame)
	bool bTargetOpen = false;

	UPROPERTY(SaveGame)
	bool bMoving = false;
};

UCLASS()
class FPS_BORANAGAJIN_API ADestructibleDoor : public ADestructibleObject, public IInteractableInterface
{
	GENERATED_BODY()
public:
	ADestructibleDoor();
protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
public:
	UFUNCTION(BlueprintCallable, Category = "Door")
	void OpenDoor();
	UFUNCTION(BlueprintCallable, Category = "Door")
	void CloseDoor();
	UFUNCTION(BlueprintCallable, Category = "Door")
	void ToggleDoor();
	UFUNCTION(BlueprintCallable, Category = "Door")
	virtual void SetDoorOpen(bool bOpen); // Virtual for access-controlled child classes.
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorOpen() const;
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorMoving() const;

	UFUNCTION(BlueprintPure, Category = "Door|Emergency")
	bool IsEmergencyLocked() const { return bEmergencyLocked; }
	void RequestEmergencyClosure(bool bLockPermanently);

	/** The extra traceable region; the intact door mesh remains independently traceable. */
	UFUNCTION(BlueprintPure, Category = "Door|Interaction")
	UBoxComponent* GetInteractionVolume() const { return InteractionVolume; }

	/** Enable/disable the additional interaction region without changing mesh collision. */
	UFUNCTION(BlueprintCallable, Category = "Door|Interaction")
	void SetInteractionVolumeEnabled(bool bEnabled);

	/** Only closed, intact, weakened doors can be breached by Enemy AI. */
	UFUNCTION(BlueprintPure, Category = "Door|Enemy AI")
	bool CanEnemyBreachDoor() const;

	virtual void RestoreDestructibleObject() override;
	virtual void OnBeforeSave() override;
	virtual void OnAfterLoad() override;

	/** Closest surface point of intact mesh, useful with off-center door pivots. */
	UFUNCTION(BlueprintPure, Category = "Door|Enemy AI")
	FVector GetEnemyBreachSurfacePoint(const FVector& FromLocation) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI")
	bool bAllowEnemyBreach = true;

	// Absolute remaining durability threshold (health points). Negative disables.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (ClampMin = "-1.0"))
	float EnemyBreachMaximumDurability = -1.f;

	// With absolute threshold disabled, fraction of maximum health controls it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EnemyBreachMaximumDurabilityFraction = 0.5f;

	// Debris no longer obstructs Pawns or dynamic navigation once door breaks.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI")
	bool bClearBrokenDoorPath = true;

	// Preserve Blueprint navigation settings when a destroyed door is restored.
	bool bInitialIntactNavigationRelevant = true;

protected:
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	/** Used by ExitDoor to decide whether this door's position came from save. */
	bool HasSavedDoorRuntimeState() const { return SavedDoorRuntimeState.Version >= 1; }

	/** Keeps the extra trace collision in sync with destruction and door state. */
	void UpdateInteractionVolumeCollision();

	/** Finish interpolation and release the interaction lock. */
	void FinishDoorMovement();

	/** Re-evaluate local interaction targets after movement/destruction changes. */
	void RefreshDoorInteraction(bool bOnlyCurrentTarget);

	/** Speed of the current movement. Children can start it gently. */
	virtual float GetDoorInterpSpeed() const { return bIsOpen ? OpenInterpSpeed : CloseInterpSpeed; }

	void UpdateSlidingDoor(float DeltaTime);
	void UpdateRotatingDoor(float DeltaTime);

	FVector GetTargetLocation() const;
	FRotator GetTargetRotation() const;
	FRotator GetRotationOffset() const;
protected:
	/*
	 * 회전문의 중심축입니다.
	 *
	 * Rotate 방식에서는 이 컴포넌트를 회전시키므로
	 * Blueprint에서 DoorPivot의 위치를 문의 경첩 위치로 옮겨야 합니다.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Component")
	TObjectPtr<USceneComponent> DoorPivot;

	/** Default HUD anchor follows the moving door; add more points in Blueprint. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Interaction")
	TObjectPtr<UInteractionPointComponent> DefaultDoorInteractionPoint;

	/**
	 * Optional box hit by the same Visibility trace as IntactMesh.
	 * Attached to SceneRoot so the doorway region does not move with DoorPivot.
	 * Resize/reposition this component in the Blueprint editor.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Interaction")
	TObjectPtr<UBoxComponent> InteractionVolume;

	/** Enables Visibility trace hits on InteractionVolume. Does not affect IntactMesh. */
	UPROPERTY(EditAnywhere, SaveGame, BlueprintReadWrite, Category = "Door|Interaction")
	bool bEnableInteractionVolume = true;

	/**
	 * When true, InteractionVolume also blocks Visibility traces while the door is open.
	 * This allows interacting with an open door's empty doorway, but can occlude
	 * unrelated Visibility traces (such as AI sight). Disable if undesired.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Interaction",
		meta = (EditCondition = "bEnableInteractionVolume"))
	bool bInteractionVolumeActiveWhenOpen = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	EDoorOpenType DoorOpenType = EDoorOpenType::Rotate;

	/*
	 * Slide 방식에서 닫힌 위치를 기준으로 이동할 상대 좌표입니다.
	 *
	 * 예:
	 * (0, 200, 0)   : 로컬 Y 방향으로 이동
	 * (0, 0, 250)   : 위쪽으로 이동
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Slide", meta = (EditCondition = "DoorOpenType == EDoorOpenType::Slide"))
	FVector SlideOffset = FVector(0.f, 200.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Rotate", meta = (EditCondition = "DoorOpenType == EDoorOpenType::Rotate"))
	EDoorRotationAxis RotationAxis = EDoorRotationAxis::Z;

	/*
	 * 음수를 입력하면 반대 방향으로 열립니다.
	 */
	UPROPERTY(EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Rotate",
		meta = (
			EditCondition = "DoorOpenType == EDoorOpenType::Rotate",
			ClampMin = "-360.0",
			ClampMax = "360.0"
			)
	)
	float OpenAngle = 90.f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Movement",
		meta = (ClampMin = "0.0")
	)
	float OpenInterpSpeed = 4.f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Movement",
		meta = (ClampMin = "0.0")
	)
	float CloseInterpSpeed = 4.f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Movement",
		meta = (ClampMin = "0.001")
	)
	float LocationTolerance = 0.5f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Movement",
		meta = (ClampMin = "0.001")
	)
	float RotationTolerance = 0.5f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door"
	)
	bool bStartsOpen = false;

	UPROPERTY(
		VisibleAnywhere,
		BlueprintReadOnly,
		Category = "Door"
	)
	bool bIsOpen = false;

	UPROPERTY(
		VisibleAnywhere,
		BlueprintReadOnly,
		Category = "Door"
	)
	bool bIsMoving = false;

	UPROPERTY(SaveGame)
	bool bEmergencyLocked = false;

	// The only serialized owner of DoorPivot pose and door movement state.
	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Door|Save")
	FDestructibleDoorRuntimeSaveState SavedDoorRuntimeState;

private:
	FVector ClosedRelativeLocation = FVector::ZeroVector;
	FRotator ClosedRelativeRotation = FRotator::ZeroRotator;

	FVector OpenRelativeLocation = FVector::ZeroVector;
	FRotator OpenRelativeRotation = FRotator::ZeroRotator;

#pragma region InteractableInterface
public:
	virtual void Interact_Implementation(AActor* Interactor) override;

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;

	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;

	virtual void BeginFocus_Implementation(AActor* Interactor) override;

	virtual void EndFocus_Implementation(AActor* Interactor) override;

protected:
	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Interaction"
	)
	FText OpenInteractionText = NSLOCTEXT("Door", "OpenDoor", "OpenDoor");

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Interaction"
	)
	FText CloseInteractionText = NSLOCTEXT("Door", "CloseDoor", "CloseDoor");

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Interaction"
	)
	bool bHighlightWhenFocused = true;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Door|Interaction",
		meta = (
			EditCondition = "bHighlightWhenFocused",
			ClampMin = "0"
			)
	)
	int32 HighlightStencilValue = 1;

#pragma endregion
};