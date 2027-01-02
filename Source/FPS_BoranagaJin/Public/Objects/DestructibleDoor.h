#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "Interface/InteractableInterface.h"
#include "DestructibleDoor.generated.h"

class USceneComponent;
class ADoorControlPanel;
class UDoorNavLinkComponent;
class UBoxComponent;
class UChildActorComponent;
class UInteractionPointComponent;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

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

/** How the player operates a door. */
UENUM(BlueprintType)
enum class EDoorInteractionType : uint8
{
	/** Look at the door and press the interact key. */
	Prompt	UMETA(DisplayName = "Interaction Prompt"),
	/** Aim at the open and close buttons on the wall. The door itself does not react. */
	ControlPanel	UMETA(DisplayName = "Control Panel")
};

/** What a moving door can be heard doing (Docs/DestructibleDoor_Sound_Design.md). */
enum class EDoorSoundEvent : uint8
{
	OpenStart,
	CloseStart,
	OpenStop,
	CloseStop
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
	/** SetDoorOpen, and Enemies that hear the door know who moved it. Without this nobody is told about the noise. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetDoorOpenBy(bool bOpen, AActor* InInstigator);
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorOpen() const;
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorMoving() const;

	/** False for doors that something other than the player's hand controls. They always keep their own interaction. */
	virtual bool SupportsControlPanel() const { return true; }

	/** The door has a sensor instead of a prompt or buttons (AAutomaticDoor). */
	virtual bool IsAutomatic() const { return false; }
	/** Whoever walks toward the closed door does not have to do anything to get through. */
	virtual bool OpensByItselfFor(const AActor* Actor) const { return false; }

	UFUNCTION(BlueprintPure, Category = "Door|Control Panel")
	bool UsesControlPanel() const { return InteractionType == EDoorInteractionType::ControlPanel && SupportsControlPanel(); }

	/** Whether the open (or close) button of a control panel does anything now. */
	UFUNCTION(BlueprintPure, Category = "Door|Control Panel")
	bool CanUseControlPanel(bool bOpen) const;

	/** The panels this door created, in ControlPanel mode. Either can be null. */
	UFUNCTION(BlueprintPure, Category = "Door|Control Panel")
	ADoorControlPanel* GetFrontControlPanel() const;
	UFUNCTION(BlueprintPure, Category = "Door|Control Panel")
	ADoorControlPanel* GetBackControlPanel() const;

	/** Every panel of this door reports here, also one placed by hand. */
	void RegisterControlPanel(ADoorControlPanel* Panel);
	void UnregisterControlPanel(ADoorControlPanel* Panel);
	/** The nearest panel that faces From and whose open button Presser can press now, or null. */
	ADoorControlPanel* FindOpenPanel(const FVector& From, const AActor* Presser) const;

	/** The door started or stopped moving, broke, was restored, loaded or locked. */
	FSimpleMulticastDelegate OnDoorStateChanged;

	/** The door can be heard, whether or not it has a sound asset. */
	TMulticastDelegate<void(EDoorSoundEvent)> OnDoorSoundEvent;

	UFUNCTION(BlueprintPure, Category = "Door|Emergency")
	bool IsEmergencyLocked() const { return bEmergencyLocked; }
	virtual void RequestEmergencyClosure(bool bLockPermanently);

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

	/** From the surface of the door to the NavMesh points on both sides that Enemies walk between when they open it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (ClampMin = "40.0", Units = "cm"))
	float EnemyPassageDistance = 90.f;

	// Absolute remaining durability threshold (health points). Negative disables.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (ClampMin = "-1.0"))
	float EnemyBreachMaximumDurability = -1.f;

	// With absolute threshold disabled, fraction of maximum health controls it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EnemyBreachMaximumDurabilityFraction = 0.5f;

	// Debris no longer obstructs Pawns or dynamic navigation once door breaks.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI")
	bool bClearBrokenDoorPath = true;

	/** Enemies hear this door when a character moves it. Works without any sound asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI")
	bool bReportDoorNoise = true;

	/** Multiplies DoorNoiseRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (EditCondition = "bReportDoorNoise", ClampMin = "0.0"))
	float OpenNoiseLoudness = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (EditCondition = "bReportDoorNoise", ClampMin = "0.0"))
	float CloseNoiseLoudness = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Enemy AI", meta = (EditCondition = "bReportDoorNoise", ClampMin = "0.0", Units = "cm"))
	float DoorNoiseRange = 1200.f;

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

	/** Everything the door can be heard doing goes through here. */
	void HandleDoorSoundEvent(EDoorSoundEvent Event);
	void PlayDoorSound(EDoorSoundEvent Event);
	/** Tells Enemies, if someone moved the door. Independent of what the player hears. */
	void ReportDoorNoise(EDoorSoundEvent Event);
	/** Cuts off the sound of a movement that did not end normally. */
	void StopDoorSound();
	/** 0 at the start of a full movement, 1 at its end. */
	double GetDoorProgress() const;

	/** Movements that start while this is set make no sound and no noise. */
	bool bMuteDoorSound = false;

	/** Create or remove the panel actors to match the settings. */
	void UpdateControlPanels();
	/** Expects the door in its closed pose. */
	void PlaceControlPanels();
	/** In the space of SceneRoot. Frame includes the visible meshes added in Blueprint. */
	bool GetPanelBoxes(FBox& OutDoor, FBox& OutFrame) const;
	/** Lets paths of Enemies lead through the closed door from every side that has a panel, or both if it opens by itself. */
	void UpdateNavLink();
	/** How far static level geometry sticks out in front of a surface point of the door, up to PanelWallSearchDistance. */
	double FindWallInFront(const FVector& Surface, const FVector& Outward) const;

	/** Re-evaluate local interaction targets after movement/destruction changes. */
	void RefreshDoorInteraction(bool bOnlyCurrentTarget);

	/** Whether a request to open (or close) turns a door around that is on its way to the other side. Otherwise it is ignored. */
	virtual bool CanReverseMovement(bool bOpen) const { return false; }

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel")
	EDoorInteractionType InteractionType = EDoorInteractionType::Prompt;

	/** The buttons. Use a Blueprint child for other meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel"))
	TSubclassOf<ADoorControlPanel> ControlPanelClass;

	/** Create the panel on the front: the +X or +Y side, whichever is the thin side of the door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel"))
	bool bCreateFrontPanel = true;

	/** Create the panel on the back (-X or -Y). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel"))
	bool bCreateBackPanel = true;

	/**
	 * Put the panels beside the door, from the size of its meshes: next to the handle of a rotating door, away from the
	 * slide direction of a sliding one. Off: place the FrontPanel and BackPanel components by hand.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel"))
	bool bAutoPlacePanels = true;

	/** Use the other side of the doorway. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel && bAutoPlacePanels"))
	bool bFlipPanelSide = false;

	/** From the edge of the door to the center of the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel && bAutoPlacePanels", Units = "cm"))
	float PanelSideDistance = 30.f;

	/** From the bottom of the door to the center of the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel && bAutoPlacePanels", Units = "cm"))
	float PanelHeight = 110.f;

	/** Moves both panels out of the wall (positive) or toward it (negative). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel && bAutoPlacePanels", Units = "cm"))
	float PanelWallOffset = 0.f;

	/**
	 * A wall or frame of the level may cover the door's own surface. The panels move out to the static mesh in front of it,
	 * up to this far. 0: stay on the surface of the door and its Blueprint frame.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Control Panel",
		meta = (EditCondition = "InteractionType == EDoorInteractionType::ControlPanel && bAutoPlacePanels", ClampMin = "0.0", Units = "cm"))
	float PanelWallSearchDistance = 100.f;

	/** Local +X is the side that is pressed. The panels do not move with the door and keep their size if the door is scaled. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Control Panel")
	TObjectPtr<UChildActorComponent> FrontPanel;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Control Panel")
	TObjectPtr<UChildActorComponent> BackPanel;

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

	/** When the door starts to open. All of these can stay empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundBase> OpenSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundBase> CloseSound;
	/** When the open door comes to rest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundBase> OpenStopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundBase> CloseStopSound;

	/** The door slows down toward the end, so it looks still before it has arrived. Part of the way at which the stop sound plays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float StopSoundProgress = 0.98f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound", meta = (ClampMin = "0.0"))
	float DoorSoundVolume = 1.f;
	/** Lower is heavier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound", meta = (ClampMin = "0.1"))
	float DoorSoundPitch = 1.f;
	/** Random part of the pitch, up and down, so repeated use does not sound the same. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float DoorSoundPitchVariation = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundAttenuation> DoorSoundAttenuation;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sound")
	TObjectPtr<USoundConcurrency> DoorSoundConcurrency;

	UPROPERTY(SaveGame)
	bool bEmergencyLocked = false;

	// The only serialized owner of DoorPivot pose and door movement state.
	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Door|Save")
	FDestructibleDoorRuntimeSaveState SavedDoorRuntimeState;

private:
	TArray<TWeakObjectPtr<ADoorControlPanel>> ControlPanels;
	UPROPERTY(Transient)
	TObjectPtr<UDoorNavLinkComponent> NavLink;
	/** In front of and behind the closed door, on the floor. Relative to the actor, set in BeginPlay. */
	FVector NavLinkFront = FVector::ZeroVector;
	FVector NavLinkBack = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MoveSound;
	/** Center of the closed door, and the floor below it. Relative to SceneRoot, set in BeginPlay. */
	FVector DoorwayCenter = FVector::ZeroVector;
	FVector DoorwayFloor = FVector::ZeroVector;
	bool bStopSoundPending = false;
	/** Only set during SetDoorOpenBy. */
	AActor* DoorInstigator = nullptr;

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