#pragma once

#include "CoreMinimal.h"
#include "Interface/InteractableInterface.h"
#include "Objects/DestructibleObject.h"
#include "DestructibleContainer.generated.h"

class AItemPickUp;
class UBoxComponent;
class UInteractionPointComponent;
class USoundBase;

/**
 * A box with a lid that holds pickups (Docs/DestructibleContainer.md).
 *
 * The body is IntactMesh, which has to be hollow. The contents are ordinary AItemPickUp actors that lie inside
 * InteriorVolume: placed by hand, made by an AItemSpawnPoint or put there by the player. The box keeps no list of them,
 * so nothing about them has to be saved. They cannot be taken while the lid is closed and fall out when the box breaks.
 */
UCLASS()
class FPS_BORANAGAJIN_API ADestructibleContainer : public ADestructibleObject, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ADestructibleContainer();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Container")
	void SetLidOpen(bool bNewOpen);
	/** True from the moment the lid starts to open until it starts to close. */
	UFUNCTION(BlueprintPure, Category = "Container")
	bool IsLidOpen() const { return bOpen; }
	UFUNCTION(BlueprintPure, Category = "Container")
	bool IsLidMoving() const { return OpenAlpha != (bOpen ? 1.f : 0.f); }

	/** The active pickups whose middle is inside InteriorVolume. */
	UFUNCTION(BlueprintCallable, Category = "Container")
	TArray<AItemPickUp*> GetContents() const;

	/** The pickup lies in a closed container, so nobody can reach it. */
	static bool IsSealed(const AItemPickUp& Pickup);

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	virtual bool ShouldSimulateBrokenStaticMesh() const override { return bSimulateBrokenMesh; }

	/** Puts the lid where OpenAlpha says, and hides it together with the body. A container with more doors moves them here too. */
	virtual void UpdateLid();
	/** Looking at this component closes the open container. */
	virtual bool IsLidComponent(const UPrimitiveComponent* Component) const;

	/** The hinge. Its place in the Blueprint is the closed pose. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|Component")
	TObjectPtr<USceneComponent> LidPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|Component")
	TObjectPtr<UStaticMeshComponent> LidMesh;

	/** The space for the pickups. No collision. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|Component")
	TObjectPtr<UBoxComponent> InteriorVolume;

	/** Place of the prompt. Moves with the lid. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|Component")
	TObjectPtr<UInteractionPointComponent> InteractionPoint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container")
	bool bStartOpen = false;

	/** How the open lid is turned from its closed pose. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Lid")
	FRotator LidOpenRotation = FRotator(105.f, 0.f, 0.f);

	/** How far the open lid is moved from its closed pose. For sliding lids and drawers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Lid", meta = (Units = "cm"))
	FVector LidOpenOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Lid", meta = (ClampMin = "0.05", Units = "s"))
	float LidMoveTime = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Sound")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Sound")
	TObjectPtr<USoundBase> CloseSound;

	/** Enemies hear a character that opens or closes the container. Works without any sound asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Enemy AI")
	bool bReportLidNoise = true;

	/** Both multiply LidNoiseRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Enemy AI", meta = (EditCondition = "bReportLidNoise", ClampMin = "0.0"))
	float OpenNoiseLoudness = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Enemy AI", meta = (EditCondition = "bReportLidNoise", ClampMin = "0.0"))
	float CloseNoiseLoudness = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Enemy AI", meta = (EditCondition = "bReportLidNoise", ClampMin = "0.0", Units = "cm"))
	float LidNoiseRange = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container")
	FText OpenInteractionText = NSLOCTEXT("Container", "Open", "Open");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container")
	FText CloseInteractionText = NSLOCTEXT("Container", "Close", "Close");

	/** Off: BrokenMesh appears in place and does not move, for debris that already lies on the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Destruction")
	bool bSimulateBrokenMesh = true;

	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Container")
	bool bOpen = false;

	/** 0: closed, 1: open. */
	UPROPERTY(SaveGame)
	float OpenAlpha = 0.f;

private:
	bool Contains(const AItemPickUp& Pickup) const;
	void ReportLidNoise(AActor* Interactor);

	FTransform ClosedLid;
};
