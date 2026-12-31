#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemyCrawlPassage.generated.h"

class AEnemyBase;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USplineComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTraversalLinkComponent;

/**
 * A vent or duct an Enemy crawls through (Docs/EnemyTraversal_Design.md 5.8). The NavMesh does not lead through places this low,
 * so the actor joins both ends with a link.
 *
 * The spline is the middle line of the duct, from opening to opening, with straight pieces. Both openings have to be in upright walls.
 * Corners are 90 degrees and at least 150 cm apart. The walls round the openings have to leave room: the actor does not cut holes.
 */
UCLASS()
class FPS_BORANAGAJIN_API AEnemyCrawlPassage : public AActor
{
	GENERATED_BODY()

public:
	AEnemyCrawlPassage();

	/** For code that spawns passages, before BeginPlay. World places. */
	void Setup(const TArray<FVector>& Points, float InInnerSize = 110.f, bool bCovers = false);

	/** nullptr: good, otherwise what is wrong with the line. */
	const TCHAR* FindProblem() const;
	bool IsUsable() const { return bUsable; }
	/** The middle line without points on straight pieces. bForward: from the first point. */
	TArray<FVector> GetLine(bool bForward) const;
	float GetInnerSize() const { return InnerSize; }
	/** On the floor in front of an opening. */
	const FVector& GetEntry(bool bEnd) const { return Entries[bEnd ? 1 : 0]; }
	bool IsInside(const FVector& Place) const;

	/** One at a time. */
	bool Reserve(AEnemyBase* Enemy);
	void Release(const AEnemyBase* Enemy);
	AEnemyBase* GetUser() const { return User.Get(); }

	/** nullptr: it has none, or it is off already. */
	UStaticMeshComponent* GetCover(bool bEnd) const;
	/** The cover falls off. Into: the way out of the duct. */
	void OpenCover(bool bEnd);

	static const TArray<TWeakObjectPtr<AEnemyCrawlPassage>>& GetAll() { return All; }

	/** How far in front of an opening the Enemy stands before and after. */
	static constexpr float EntryDistance = 175.f;
	static constexpr float ShortestPiece = 150.f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Free width and height. The body needs 90. */
	UPROPERTY(EditAnywhere, Category = "Crawl Passage", meta = (ClampMin = "100.0", ClampMax = "200.0", Units = "cm"))
	float InnerSize = 110.f;

	/** Builds the walls of the duct along the line. Off: the duct is made of other meshes in the map. */
	UPROPERTY(EditAnywhere, Category = "Crawl Passage")
	bool bBuildDuct = true;
	UPROPERTY(EditAnywhere, Category = "Crawl Passage", meta = (EditCondition = "bBuildDuct", ClampMin = "1.0", ClampMax = "20.0", Units = "cm"))
	float WallThickness = 4.f;
	UPROPERTY(EditAnywhere, Category = "Crawl Passage", meta = (EditCondition = "bBuildDuct"))
	TObjectPtr<UMaterialInterface> DuctMaterial;

	/** A grate in front of both openings. The first Enemy knocks it off. Until then the player cannot get in. */
	UPROPERTY(EditAnywhere, Category = "Crawl Passage")
	bool bHasCovers = false;
	UPROPERTY(EditAnywhere, Category = "Crawl Passage", meta = (EditCondition = "bHasCovers"))
	TSoftObjectPtr<UStaticMesh> CoverMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Fab/SpaceProps/SM_SP_VentGrate.SM_SP_VentGrate")));

private:
	void BuildDuct();
	void PlaceCovers();

	UPROPERTY(VisibleAnywhere, Category = "Crawl Passage")
	TObjectPtr<USplineComponent> Path;
	UPROPERTY(VisibleAnywhere, Category = "Crawl Passage")
	TObjectPtr<UInstancedStaticMeshComponent> Duct;
	UPROPERTY(VisibleAnywhere, Category = "Crawl Passage")
	TObjectPtr<UStaticMeshComponent> StartCover;
	UPROPERTY(VisibleAnywhere, Category = "Crawl Passage")
	TObjectPtr<UStaticMeshComponent> EndCover;
	UPROPERTY(Transient)
	TObjectPtr<UTraversalLinkComponent> NavLink;

	FVector Entries[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bUsable = false;
	bool bCoverOff[2] = { false, false };
	TWeakObjectPtr<AEnemyBase> User;
	static TArray<TWeakObjectPtr<AEnemyCrawlPassage>> All;
};
