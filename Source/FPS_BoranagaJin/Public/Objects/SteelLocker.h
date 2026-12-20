#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/InteractableInterface.h"
#include "SteelLocker.generated.h"

class UInteractionPointComponent;
class UStaticMeshComponent;
class USoundBase;

/**
 * Two-door steel locker opened and closed with the player's interact key (IA_PlayerInteract).
 * Once open, only the doors react, so items placed inside can still be picked up.
 */
UCLASS()
class FPS_BORANAGAJIN_API ASteelLocker : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ASteelLocker();

	virtual void Tick(float DeltaSeconds) override;

	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UStaticMeshComponent> LeftDoor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UStaticMeshComponent> RightDoor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UInteractionPointComponent> InteractionPoint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker")
	bool bStartOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker", meta = (Units = "deg"))
	float LeftOpenYaw = 105.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker", meta = (Units = "deg"))
	float RightOpenYaw = -100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker", meta = (ClampMin = "0.05", Units = "s"))
	float OpenDuration = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker|Sound")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker|Sound")
	TObjectPtr<USoundBase> CloseSound;

private:
	void ApplyDoorRotation();

	bool bOpen = false;

	/** 0 = closed, 1 = fully open. */
	float OpenAlpha = 0.f;
};
