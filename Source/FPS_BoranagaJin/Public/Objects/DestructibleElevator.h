#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "Objects/ElevatorButton.h"
#include "DestructibleElevator.generated.h"

class ACharacterPlayer;
class ADestructibleElevator;
class AElevatorLandingDoor;
class UArrowComponent;
class UAudioComponent;
class UBoxComponent;
class UControlPanelComponent;
class UElevatorDisplayComponent;
class UPointLightComponent;
class USoundBase;
class USplineComponent;

UENUM(BlueprintType)
enum class EElevatorState : uint8
{
	/** At a floor with closed doors. */
	Idle,
	Opening,
	/** Doors are open. Stays here until somebody uses the elevator. */
	Open,
	/** Doors are closing, or the cab is waiting for a safe start. */
	Closing,
	Moving,
	/** Between floors after a power failure. */
	Stopped
};

UENUM(BlueprintType)
enum class EElevatorDoorOrder : uint8
{
	LandingDoorFirst,
	CabDoorFirst,
	Together
};

UENUM(BlueprintType)
enum class EElevatorDoorCloseOrder : uint8
{
	/** The door that opened last closes first. */
	ReverseOfOpening,
	LandingDoorFirst,
	CabDoorFirst,
	Together
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FElevatorFloor
{
	GENERATED_BODY()

	/** Text on the buttons. Empty: the floor number, counted from 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator")
	FText DisplayName;

	/** The outer door of this floor. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Elevator")
	TObjectPtr<AElevatorLandingDoor> LandingDoor;

	/** Where the cab floor stops, relative to this actor. Draggable in the viewport. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator", meta = (MakeEditWidget))
	FVector StopLocation = FVector::ZeroVector;

	/** Take the height of the stop from the landing door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator")
	bool bUseLandingDoorHeight = true;
};

USTRUCT()
struct FElevatorSaveState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) int32 Version = 0;
	UPROPERTY(SaveGame) EElevatorState State = EElevatorState::Idle;
	UPROPERTY(SaveGame) float TrackDistance = 0.f;
	UPROPERTY(SaveGame) float CabDoorAlpha = 0.f;
	UPROPERTY(SaveGame) float HatchAlpha = 0.f;
	UPROPERTY(SaveGame) bool bHatchOpen = false;
	UPROPERTY(SaveGame) int32 CurrentFloor = INDEX_NONE;
	UPROPERTY(SaveGame) int32 DoorFloor = INDEX_NONE;
	UPROPERTY(SaveGame) int32 Direction = 0;
	UPROPERTY(SaveGame) EElevatorDoorOrder OpenedOrder = EElevatorDoorOrder::LandingDoorFirst;
	UPROPERTY(SaveGame) TArray<bool> CabCalls;
	UPROPERTY(SaveGame) TArray<bool> UpCalls;
	UPROPERTY(SaveGame) TArray<bool> DownCalls;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnElevatorStateChanged, ADestructibleElevator*, Elevator, EElevatorState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnElevatorFloorReached, ADestructibleElevator*, Elevator, int32, FloorIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnElevatorServiceChanged, ADestructibleElevator*, Elevator, bool, bInService);

/**
 * An elevator powered by an APowerGenerator (its PoweredElevators list).
 *
 * This actor stays where it is placed; CabRoot travels along the track through Floors.
 * Without power, or with no health left, the cab stops exactly where it is. The player can
 * then open the ceiling hatch, climb onto the cab and force a landing door from the shaft.
 *
 * Cab space: origin at the center of the cab floor, +X toward the landing doors.
 */
UCLASS()
class FPS_BORANAGAJIN_API ADestructibleElevator : public ADestructibleObject
{
	GENERATED_BODY()
public:
	ADestructibleElevator();

#pragma region Power
	/** Called by APowerGenerator, like ADestructibleLight::SetExternalPowerAvailable. */
	UFUNCTION(BlueprintCallable, Category = "Elevator|Power")
	void SetExternalPowerAvailable(bool bAvailable);

	UFUNCTION(BlueprintPure, Category = "Elevator|Power")
	bool HasExternalPower() const { return bHasExternalPower; }

	/** No power, or broken. */
	UFUNCTION(BlueprintPure, Category = "Elevator|Power")
	bool IsOutOfService() const { return !bHasExternalPower || bDestroyed; }
#pragma endregion

#pragma region Controls
	UFUNCTION(BlueprintCallable, Category = "Elevator")
	void PressButton(EElevatorButtonType Type, int32 Floor, AActor* Presser);
	UFUNCTION(BlueprintPure, Category = "Elevator")
	bool CanPressButton(EElevatorButtonType Type, int32 Floor, const AActor* Presser) const;
	FText GetButtonText(EElevatorButtonType Type, int32 Floor) const;
	void RegisterButton(AElevatorButton* Button);
#pragma endregion

	UFUNCTION(BlueprintPure, Category = "Elevator")
	EElevatorState GetElevatorState() const { return State; }
	/** INDEX_NONE while the cab is between floors. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	int32 GetCurrentFloor() const { return CurrentFloor; }
	/** For floor displays: valid while moving too. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	int32 GetNearestFloor() const;
	/** Text of the buttons and displays. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	FText GetFloorName(int32 Floor) const;
	/** 1 up, -1 down, 0 no direction. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	int32 GetTravelDirection() const { return Direction; }
	UFUNCTION(BlueprintPure, Category = "Elevator")
	bool IsHatchOpen() const { return bHatchOpen; }
	UFUNCTION(BlueprintPure, Category = "Elevator")
	float GetCabDoorOpenAlpha() const { return CabDoorAlpha; }
	UFUNCTION(BlueprintPure, Category = "Elevator")
	bool IsActorInCab(const AActor* Actor) const;
	UFUNCTION(BlueprintPure, Category = "Elevator")
	bool IsActorOnRoof(const AActor* Actor) const;
	bool IsClimbing() const { return Climber.IsValid(); }

	FVector GetFloorWorldLocation(int32 Floor) const;
	USceneComponent* GetCabRoot() const { return CabRoot; }

	static bool IsPawnInBox(const UBoxComponent* Box);

	UPROPERTY(BlueprintAssignable, Category = "Elevator")
	FOnElevatorStateChanged OnElevatorStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "Elevator")
	FOnElevatorFloorReached OnFloorReached;
	UPROPERTY(BlueprintAssignable, Category = "Elevator")
	FOnElevatorServiceChanged OnServiceChanged;

	virtual void Tick(float DeltaTime) override;
	virtual void OnBeforeSave() override;
	virtual void OnAfterLoad() override;
	virtual void RestoreDestructibleObject() override;
	/** The nearest of the panels, in the cab and at the floors. */
	virtual FVector GetRepairPoint(const FVector& ViewLocation) const override;
	virtual float GetRepairViewRadius() const override { return 45.f; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	/** A broken cab stays in the shaft, so that nobody inside falls. */
	virtual bool ShouldKeepIntactMeshAfterBreak() const override { return true; }

#pragma region Components
	/** Everything that travels. IntactMesh is the cab body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> CabRoot;

	/** Cube walls, floor and roof, used only while IntactMesh has no mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TArray<TObjectPtr<UStaticMeshComponent>> PlaceholderParts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> CabDoorLeft;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> CabDoorRight;

	/** Hinge of the ceiling hatch. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> HatchPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> HatchMesh;

	/** Center of the hatch opening, at the ceiling. Its interaction area is HatchExtent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> HatchCenter;
	/** On top of the roof, where the player stands after climbing out. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UArrowComponent> RoofExitPoint;

	/** Inside of the cab. Everyone in it travels with the cab. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UBoxComponent> CabVolume;
	/** Space above the roof. Its bottom is the roof surface. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UBoxComponent> RoofVolume;
	/** A pawn in this box keeps the doors from closing. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UBoxComponent> CabDoorway;

	/** Where the cab buttons appear. Local +X is the side that is pressed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UArrowComponent> CabPanel;

	/** Floor, direction and status, above the cab buttons. Moves up when more rows of buttons need the space. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UElevatorDisplayComponent> CabDisplay;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPointLightComponent> CabLight;
	/** Battery light, on while the elevator is out of service. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPointLightComponent> EmergencyCabLight;

	/** Used when bUseTrackSpline is on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USplineComponent> TrackSpline;
#pragma endregion

#pragma region Settings
	/** Stops in track order, normally from bottom to top. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator")
	TArray<FElevatorFloor> Floors;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator", meta = (ClampMin = "0"))
	int32 StartFloor = 0;

	/** Off: straight lines from stop to stop. On: follow TrackSpline, for curved tracks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Movement")
	bool bUseTrackSpline = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Movement", meta = (ClampMin = "1.0", Units = "cm/s"))
	float MaxSpeed = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Movement", meta = (ClampMin = "1.0"))
	float Acceleration = 100.f;

	/** Order at a floor the cab was called to from the hall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	EElevatorDoorOrder CalledDoorOrder = EElevatorDoorOrder::LandingDoorFirst;

	/** Order at a floor chosen inside the cab. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	EElevatorDoorOrder DestinationDoorOrder = EElevatorDoorOrder::CabDoorFirst;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	EElevatorDoorCloseOrder DoorCloseOrder = EElevatorDoorCloseOrder::ReverseOfOpening;

	/** Off: the doors stay open until somebody uses the elevator. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	bool bAutoCloseDoors = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors", meta = (EditCondition = "bAutoCloseDoors", ClampMin = "0.0", Units = "s"))
	float AutoCloseDelay = 8.f;

	/** The doors stay open at least this long at a stop, even with more calls waiting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors", meta = (ClampMin = "0.0", Units = "s"))
	float MinimumOpenTime = 3.f;

	/** Time from a button press until open doors start to close. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors", meta = (ClampMin = "0.0", Units = "s"))
	float DepartureDelay = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors", meta = (ClampMin = "0.05", Units = "s"))
	float CabDoorDuration = 1.5f;

	/** How far each cab door slides, in cab space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	FVector CabDoorLeftSlide = FVector(0.f, -50.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Doors")
	FVector CabDoorRightSlide = FVector(0.f, 50.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Hatch")
	FRotator HatchOpenRotation = FRotator(90.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Hatch", meta = (ClampMin = "0.05", Units = "s"))
	float HatchDuration = 1.f;

	/** Half size of the opening. Must fit the player capsule. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Hatch")
	FVector HatchExtent = FVector(50.f, 50.f, 3.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Hatch", meta = (ClampMin = "10.0", Units = "cm/s"))
	float ClimbSpeed = 180.f;

	/** How far above the roof a landing door may start and still count as an escape route: a short jump plus a mantle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Hatch", meta = (ClampMin = "0.0", Units = "cm"))
	float EscapeReachHeight = 120.f;

	/** How much of a landing door must be visible above the roof to count as an escape route. A crouched player needs 80. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Hatch", meta = (ClampMin = "0.0", Units = "cm"))
	float MinimumEscapeOpening = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons")
	TSubclassOf<AElevatorButton> ButtonClass;

	/** Create floor, open and close buttons on CabPanel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons")
	bool bCreateCabButtons = true;
	/** Create up and down buttons on every landing door's HallPanel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons")
	bool bCreateHallButtons = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons", meta = (ClampMin = "1"))
	int32 CabButtonColumns = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons", meta = (ClampMin = "1.0", Units = "cm"))
	float ButtonSpacing = 13.f;

	/** How far the control panels reach beyond the outer buttons. Looking at a panel shows the aim dot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator|Buttons", meta = (ClampMin = "0.0", Units = "cm"))
	float PanelMargin = 6.f;

	/** Loop while the cab moves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> MovingLoopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> ArrivalSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> CabDoorSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> ButtonSound;
	/** Played when a moving cab loses power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> EmergencyStopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator|Sound")
	TObjectPtr<USoundBase> HatchSound;
#pragma endregion

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Elevator|Power")
	bool bHasExternalPower = true;

	UPROPERTY(SaveGame)
	FElevatorSaveState SavedElevator;

private:
	// Track. A position on it is one number: the distance from its start.
	void BuildTrack();
	FVector GetTrackLocation(float Distance) const;
	FVector GetStopLocation(int32 Floor) const;
	void PlaceCab();
	void UpdatePlaceholderParts();

	void CreateButtons();
	AElevatorButton* SpawnButton(USceneComponent* Parent, const FVector& Offset, EElevatorButtonType Type, int32 Floor, const FText& Text);
	/** One control panel around the buttons spawned on Parent. */
	void CreatePanel(USceneComponent* Parent);
	void KeepDisplayAboveButtons();
	void RefreshButtons();

	void SetState(EElevatorState NewState);
	void BeginOpening(int32 Floor, EElevatorDoorOrder Order);
	void BeginClosing();
	void HandleOutOfService();
	void HandleBackInService();
	void UpdateServiceVisuals();

	bool HasCalls() const;
	bool HasCallAt(int32 Floor) const;
	void ClearCalls();
	int32 SelectTargetFloor();
	void ServeFloor(int32 Floor);

	bool DriveDoors(bool bOpen, float DeltaTime);
	bool IsDoorwayBlocked() const;
	void ApplyCabDoors();

	void UpdateOpen(float DeltaTime);
	void UpdateClosing(float DeltaTime);
	void UpdateMoving(float DeltaTime);
	bool PrepareToTravel();
	bool IsPlayerInTheWay() const;
	bool IsPlayerOnRoof() const;
	void MoveCab(float NewDistance);

	void UpdateHatch(float DeltaTime);
	void ApplyHatch();
	bool HasRoofEscapeRoute() const;
	bool CanForceCabDoors() const;
	/** Through cab doors that were forced open between floors. */
	bool CanCrawlOut(const AActor* Actor) const;
	void StartCrawlOut(ACharacterPlayer* Player);
	void StartClimb(ACharacterPlayer* Player);
	void BeginClimbPath(ACharacterPlayer* Player, std::initializer_list<FVector> Path);
	void UpdateClimb(float DeltaTime);
	void StopClimb();

	void PlayCabSound(USoundBase* Sound) const;
	void UpdateMovingSound();

	TArray<float> FloorDistances;
	float TrackDistance = 0.f;
	float Speed = 0.f;

	EElevatorState State = EElevatorState::Idle;
	int32 CurrentFloor = INDEX_NONE;
	/** The floor whose landing door works together with the cab door. */
	int32 DoorFloor = INDEX_NONE;
	int32 TargetFloor = INDEX_NONE;
	int32 Direction = 0;
	EElevatorDoorOrder OpenedOrder = EElevatorDoorOrder::LandingDoorFirst;

	TArray<bool> CabCalls;
	TArray<bool> UpCalls;
	TArray<bool> DownCalls;

	float StateElapsed = 0.f;
	float SincePress = 0.f;
	float HoldRemaining = 0.f;
	bool bCloseRequested = false;

	float CabDoorAlpha = 0.f;
	FVector CabDoorLeftClosed = FVector::ZeroVector;
	FVector CabDoorRightClosed = FVector::ZeroVector;

	bool bHatchOpen = false;
	float HatchAlpha = 0.f;
	FQuat HatchClosedRotation = FQuat::Identity;

	TWeakObjectPtr<ACharacterPlayer> Climber;
	TArray<FVector, TInlineAllocator<3>> ClimbPath;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AElevatorButton>> SpawnedButtons;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UControlPanelComponent>> SpawnedPanels;
	TArray<TWeakObjectPtr<AElevatorButton>> Buttons;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveMovingSound;
};
