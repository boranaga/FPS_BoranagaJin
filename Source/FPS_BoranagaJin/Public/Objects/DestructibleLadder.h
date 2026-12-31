#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/LadderClimbState.h"
#include "Interface/InteractableInterface.h"
#include "Objects/DestructibleObject.h"
#include "DestructibleLadder.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UTraversalLinkComponent;

/** How a player at a given place would get on. */
struct FLadderGrabSpot
{
	bool bFromTop = false;
	int32 Rung = 0;
};

/**
 * Vertical ladder (see Docs/Ladder_Design.md). Rails and rungs are placed from the number of rungs.
 *
 * Place the actor on the lower floor under the middle of the rungs. The arrow (+X) points in the direction the climber looks,
 * towards the wall. The last rung has to be level with the upper floor, which starts behind the ladder.
 *
 * The ladder never moves the player: UPlayerMovementComponent reads the geometry and does the climbing (EMS_Ladder).
 */
UCLASS()
class FPS_BORANAGAJIN_API ADestructibleLadder : public ADestructibleObject, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ADestructibleLadder();

	FLadderGeometry GetGeometry() const;
	/** Ladder space to world space. Without the actor scale: scaling the actor does not change a ladder. */
	FTransform GetLadderTransform() const { return FTransform(GetActorQuat(), GetActorLocation()); }

	/** Not broken and not removed. */
	bool IsClimbable() const { return !IsDead() && !IsActorBeingDestroyed(); }
	bool HasTopExit() const { return bHasTopExit; }
	float GetTopExitDistance() const { return TopExitDistance; }

	/** Only one Enemy at a time. False: another one is on it. */
	bool ReserveClimb(AActor* InClimber);
	void ReleaseClimb(const AActor* InClimber);
	AActor* GetClimber() const { return Climber.Get(); }

	/** Can feet at this place looking in this direction get on? Only geometry, no collision and no movement state. */
	bool FindGrabSpot(const FVector& FeetLocation, const FVector& ViewDirection, const FPlayerLadderSettings& Settings, FLadderGrabSpot& OutSpot) const;
	/** The place for the prompt: on the ladder, a little below the eyes. */
	FVector GetPromptLocation(const FVector& FeetLocation) const;

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;
	virtual void BeginFocus_Implementation(AActor* Interactor) override;
	virtual void EndFocus_Implementation(AActor* Interactor) override;

	virtual void OnAfterLoad() override;
	virtual void RestoreDestructibleObject() override;
	virtual FVector GetRepairPoint(const FVector& ViewLocation) const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	virtual void HideBrokenMesh() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void BuildLadder();
	/** Shows the rails and rungs, with collision, unless the ladder is broken. */
	void RefreshLadderVisibility();
	void SpawnDebris(const FVector& HitLocation, const FVector& HitDirection);
	void ClearDebris();
	/** Scale and rotation that turn a mesh modelled along Z into a bar of this thickness and length, centred on Center. */
	static FTransform MakeBarTransform(const UStaticMesh* Mesh, const FVector& Center, const FQuat& Rotation, float Thickness, float Length);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UInstancedStaticMeshComponent> RungMeshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UInstancedStaticMeshComponent> RailMeshes;

	/** Shows where the ladder can be used from. Sized from the settings below, no collision. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UBoxComponent> InteractionVolume;

	/** Set the height of the upper floor instead of the number of rungs. The rungs are spread evenly, close to RungSpacing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder")
	bool bFitToHeight = false;

	/** Height of the upper floor above the actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (EditCondition = "bFitToHeight", ClampMin = "150.0", ClampMax = "10000.0", Units = "cm"))
	float UpperFloorHeight = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (EditCondition = "!bFitToHeight", ClampMin = "5", ClampMax = "300"))
	int32 RungCount = 12;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "25.0", ClampMax = "40.0", Units = "cm"))
	float RungSpacing = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "5.0", ClampMax = "60.0", Units = "cm"))
	float FirstRungHeight = 20.f;

	/** Between the middles of the rails. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "30.0", ClampMax = "80.0", Units = "cm"))
	float LadderWidth = 45.f;

	/** The rails go on this far above the upper floor. The hands need them to climb out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "0.0", ClampMax = "200.0", Units = "cm"))
	float RailExtension = 110.f;

	/** The climber can get onto the upper floor and back from there onto the ladder. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder")
	bool bHasTopExit = true;

	/** The climber stands this far behind the ladder on the upper floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (EditCondition = "bHasTopExit", ClampMin = "42.0", ClampMax = "150.0", Units = "cm"))
	float TopExitDistance = 50.f;

	/** The ladder can be grabbed from this far in front of it (or behind it on the upper floor), and from this far beside its middle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Interaction", meta = (ClampMin = "50.0", ClampMax = "250.0", Units = "cm"))
	float InteractionReach = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Interaction", meta = (ClampMin = "30.0", ClampMax = "200.0", Units = "cm"))
	float InteractionHalfWidth = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Interaction")
	FText InteractionText;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Interaction", meta = (ClampMin = "0", ClampMax = "255"))
	int32 HighlightStencilValue = 1;

	/** Any mesh modelled along Z. It is scaled to the thickness and length below. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Mesh")
	TObjectPtr<UStaticMesh> RungMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Mesh")
	TObjectPtr<UStaticMesh> RailMesh;
	/** Empty = the material of the mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Mesh")
	TObjectPtr<UMaterialInterface> LadderMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Mesh", meta = (ClampMin = "1.0", ClampMax = "8.0", Units = "cm"))
	float RungThickness = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder|Mesh", meta = (ClampMin = "1.0", ClampMax = "12.0", Units = "cm"))
	float RailThickness = 5.f;

	/** A broken ladder falls apart into at most this many pieces, nearest to the hit first. They disappear with BrokenMeshLifeTime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Destruction|Ladder", meta = (ClampMin = "0", ClampMax = "80"))
	int32 MaxDebrisPieces = 24;
	/** The rails break into pieces of this length. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Destruction|Ladder", meta = (ClampMin = "30.0", Units = "cm"))
	float RailPieceLength = 100.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Debris;

	/** The way of Enemies over the ladder, made at runtime (Docs/EnemyTraversal_Design.md 4.4). */
	UPROPERTY(Transient)
	TObjectPtr<UTraversalLinkComponent> NavLink;
	TWeakObjectPtr<AActor> Climber;
};
