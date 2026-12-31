#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleContainer.h"
#include "SteelLocker.generated.h"

/**
 * Two-door steel locker that holds pickups. A container (Docs/DestructibleContainer.md) whose lid is the left door:
 * LidPivot is its hinge, LidMesh its mesh. The right door moves along with it.
 */
UCLASS()
class FPS_BORANAGAJIN_API ASteelLocker : public ADestructibleContainer
{
	GENERATED_BODY()

public:
	ASteelLocker();

	virtual void Serialize(FArchive& Ar) override;
	virtual void PostLoad() override;

protected:
	virtual void UpdateLid() override;
	virtual bool IsLidComponent(const UPrimitiveComponent* Component) const override;

	/**
	 * The root, without a mesh. Lockers placed before this class was a container saved their place in the map in a
	 * component of this name and type, so neither may change. The visible body is IntactMesh.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locker")
	TObjectPtr<UStaticMeshComponent> RightDoor;

	/** The left door uses LidOpenRotation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locker", meta = (Units = "deg"))
	float RightOpenYaw = -100.f;
};
