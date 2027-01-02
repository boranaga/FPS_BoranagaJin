#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemyTraversalLink.generated.h"

class UArrowComponent;
class UTraversalLinkComponent;

UENUM(BlueprintType)
enum class EEnemyTraversalLinkType : uint8
{
	/** Climbs onto a box or over a low wall. */
	Mantle,
	/** Over a gap or down from a higher place. */
	Jump
};

/**
 * Joins two places on the NavMesh that an Enemy reaches by climbing over something or by jumping (Docs/EnemyTraversal_Design.md 5.2, 5.3).
 * The actor stands at one place, EndPoint marks the other one. Both have to lie on the floor.
 * The way itself is measured when an Enemy starts, so the link needs no height or length.
 */
UCLASS()
class FPS_BORANAGAJIN_API AEnemyTraversalLink : public AActor
{
	GENERATED_BODY()

public:
	AEnemyTraversalLink();

	EEnemyTraversalLinkType GetLinkType() const { return LinkType; }
	FVector GetPlace(bool bEnd) const { return bEnd ? GetActorTransform().TransformPosition(EndPoint) : GetActorLocation(); }
	/** Not while the support is broken. */
	bool IsUsable() const;

	/** For code that spawns links. Before BeginPlay. */
	void Setup(EEnemyTraversalLinkType InType, const FVector& WorldEnd, bool bInForward = true, bool bInBackward = true);
	void SetSupport(AActor* InSupport) { Support = InSupport; bHasSupport = IsValid(InSupport); }

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, Category = "Enemy Traversal")
	EEnemyTraversalLinkType LinkType = EEnemyTraversalLinkType::Mantle;

	/** The other place, relative to the actor. */
	UPROPERTY(EditAnywhere, Category = "Enemy Traversal", meta = (MakeEditWidget = "true"))
	FVector EndPoint = FVector(200.0, 0.0, 0.0);

	/** From the actor to EndPoint. */
	UPROPERTY(EditAnywhere, Category = "Enemy Traversal")
	bool bForward = true;
	/** From EndPoint to the actor. */
	UPROPERTY(EditAnywhere, Category = "Enemy Traversal")
	bool bBackward = true;

	/** The box it climbs onto, when that can break. Without it the link stays open. */
	UPROPERTY(EditInstanceOnly, Category = "Enemy Traversal")
	TObjectPtr<AActor> Support;

private:
	UPROPERTY(VisibleAnywhere, Category = "Enemy Traversal")
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Enemy Traversal")
	TObjectPtr<UArrowComponent> Arrow;
	UPROPERTY(Transient)
	TObjectPtr<UTraversalLinkComponent> NavLink;
	bool bHasSupport = false;
};
