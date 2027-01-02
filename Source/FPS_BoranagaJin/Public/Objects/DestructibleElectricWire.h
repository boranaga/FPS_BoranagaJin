#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "Objects/DestructibleObject.h"
#include "DestructibleElectricWire.generated.h"

class ADestructibleElectricWire;
class UPhysicsConstraintComponent;
class UPointLightComponent;
class USplineComponent;
class USplineMeshComponent;

/** One stiff piece of a wire. It is light, so every push becomes a limited change of speed. */
UCLASS(NotBlueprintable)
class FPS_BORANAGAJIN_API UElectricWireSegment : public UCapsuleComponent
{
	GENERATED_BODY()

public:
	virtual void AddImpulse(FVector Impulse, FName BoneName = NAME_None, bool bVelChange = false) override;
	virtual void AddImpulseAtLocation(FVector Impulse, FVector Location, FName BoneName = NAME_None) override;
	virtual void AddRadialImpulse(FVector Origin, float Radius, float Strength, ERadialImpulseFalloff Falloff, bool bVelChange = false) override;

	/** Highest change of speed by one push, in cm/s. */
	static constexpr double MaxPush = 450.0;
};

/** The loose part on one side of the cut: hangs on its anchor and ends in the bare cut. */
USTRUCT()
struct FElectricWireStrand
{
	GENERATED_BODY()

	/** From the anchor to the cut. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UElectricWireSegment>> Bodies;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> Meshes;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Hum;

	FVector Anchor = FVector::ZeroVector;
	float TimeToSpark = 0.f;
	float FlashLeft = 0.f;
	float TimeToSearch = 0.f;
};

/**
 * An electric wire along a spline, for ceilings, walls and the edges of floors.
 *
 * Damage cuts it where it was hit. A part of it on both sides of the cut then comes off and hangs on the rest as a
 * chain of physics bodies. Both cut ends are live: they shock whoever touches them, and they throw sparks at random
 * times, which hurt and can light leaked gas. Without the power of its APowerGenerator (PoweredElectricWires) a cut
 * wire only hangs there. A wire in no generator always has power.
 */
UCLASS()
class FPS_BORANAGAJIN_API ADestructibleElectricWire : public ADestructibleObject
{
	GENERATED_BODY()

public:
	ADestructibleElectricWire();

	virtual void Tick(float DeltaSeconds) override;
	virtual float ReceiveDamage(const FDamageParams& DamageData) override;
	virtual void RestoreDestructibleObject() override;
	virtual void OnBeforeSave() override;
	virtual void OnAfterLoad() override;
	virtual FVector GetRepairPoint(const FVector& ViewLocation) const override;
	virtual float GetRepairViewRadius() const override { return 45.f; }

	/** Called by APowerGenerator, like ADestructibleLight::SetExternalPowerAvailable. */
	UFUNCTION(BlueprintCallable, Category = "Electric Wire")
	void SetExternalPowerAvailable(bool bAvailable);

	/** Cut and with power: the ends are dangerous. */
	UFUNCTION(BlueprintPure, Category = "Electric Wire")
	bool IsLive() const { return bDestroyed && bHasExternalPower; }

	/** Where the bare ends are now. Empty while the wire is whole. */
	UFUNCTION(BlueprintPure, Category = "Electric Wire")
	TArray<FVector> GetCutEnds() const;

	const USplineComponent* GetWireSpline() const { return WireSpline; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	/** The wire has its own pieces and does not use the meshes of the base class. */
	virtual bool ShouldKeepIntactMeshAfterBreak() const override { return true; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USplineComponent> WireSpline;

	//-------------------------------------------------------------- Shape
	/** A tube along X with a radius of 1 cm. Its material needs "Used with Spline Meshes". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shape")
	TObjectPtr<UStaticMesh> WireMesh;
	/** The bare end, pointing to +Z, for a wire with a radius of 1 cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shape")
	TObjectPtr<UStaticMesh> CutEndMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shape")
	TObjectPtr<UMaterialInterface> WireMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shape", meta = (ClampMin = "0.2", ClampMax = "10.0", Units = "cm"))
	float WireRadius = 1.2f;

	//-------------------------------------------------------------- Cut
	/** How much of the wire comes off on each side of the cut, at least. The rest stays where it is. 0: everything up to the ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut", meta = (ClampMin = "0.0", Units = "cm"))
	float LooseLength = 150.f;
	/** Under a high ceiling more of the wire comes off, so that the bare ends hang HangHeight above the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut", meta = (EditCondition = "LooseLength > 0"))
	bool bHangsInTheWay = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bHangsInTheWay && LooseLength > 0"))
	float HangHeight = 100.f;
	/** Length of one stiff piece. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut", meta = (ClampMin = "8.0", ClampMax = "60.0", Units = "cm"))
	float SegmentLength = 16.f;
	/** The wire is already cut when the level starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut")
	bool bStartsCut = false;
	/** Where, as a part of the length. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Cut", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bStartsCut"))
	float StartCutPosition = 0.5f;

	//-------------------------------------------------------------- Shock
	/** Damage of touching a bare end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shock", meta = (ClampMin = "0.0"))
	float ShockDamage = 20.f;
	/** Time between two shocks for the same victim. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shock", meta = (ClampMin = "0.1", Units = "s"))
	float ShockInterval = 1.f;
	/** Distance between the bare end and the body that counts as touching. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shock", meta = (ClampMin = "1.0", Units = "cm"))
	float ShockDistance = 10.f;
	/** Speed that pushes the player away from the end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Shock", meta = (ClampMin = "0.0", Units = "cm/s"))
	float ShockKnockback = 350.f;

	//-------------------------------------------------------------- Sparks
	/** Shortest and longest time between two bursts of one end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks", meta = (Units = "s"))
	FVector2f SparkInterval = FVector2f(0.7f, 4.5f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks", meta = (ClampMin = "0.0"))
	float SparkDamage = 5.f;
	/** Distance between the bare end and the body in which sparks hurt. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks", meta = (ClampMin = "0.0", Units = "cm"))
	float SparkRadius = 50.f;
	/** Sparks explode leaked gas, by the rules of the project setting Fire and of the room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks")
	bool bSparksIgniteGas = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks", meta = (ClampMin = "0.0"))
	float SparkLightIntensity = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sparks")
	TObjectPtr<UNiagaraSystem> SparkEffect;

	//-------------------------------------------------------------- Sound
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sound")
	TArray<TObjectPtr<USoundBase>> SparkSounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sound")
	TObjectPtr<USoundBase> ShockSound;
	/** Loop at the bare ends while they are live. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Electric Wire|Sound")
	TObjectPtr<USoundBase> HumLoopSound;

private:
	void ClearWire();
	float FindLooseLength() const;
	/** The whole wire, or the fixed rest and the two loose strands. */
	void BuildWire();
	void BuildFixed(float Start, float End);
	void BuildStrand(FElectricWireStrand& Strand, float AnchorDistance, float CutDistance);
	UElectricWireSegment* AddSegment(const FVector& Start, const FVector& End, bool bLoose);
	USplineMeshComponent* AddMesh();
	void ShapeMesh(USplineMeshComponent* Mesh, const FVector& Start, const FVector& StartDirection, const FVector& End, const FVector& EndDirection) const;
	template <typename T>
	T* AddPiece(USceneComponent* Parent);

	void UpdateStrandMeshes(FElectricWireStrand& Strand) const;
	void UpdatePower();
	void UpdateBodiesNear(FElectricWireStrand& Strand, float DeltaSeconds);
	void PushWire(const FElectricWireStrand& Strand, const APawn& Pawn) const;
	void UpdateSparks(FElectricWireStrand& Strand, float DeltaSeconds);
	void Spark(FElectricWireStrand& Strand);
	bool Hurt(APawn* Pawn, float Damage, const FVector& End, float Knockback);
	void FindPawns(const FBox& Box, TArray<APawn*>& OutPawns) const;
	float GetNextSparkTime() const;

	static FVector GetCutEnd(const FElectricWireStrand& Strand);

	/** Both pieces of the wire that are fixed to their place, and everything else that has to go with a new shape. */
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> Pieces;
	UPROPERTY(Transient, DuplicateTransient)
	FElectricWireStrand Strands[2];

	/** Distance along the spline. */
	UPROPERTY(SaveGame)
	float CutPosition = 0.f;
	/** What comes off on each side of this cut. */
	UPROPERTY(SaveGame)
	float LooseNow = 0.f;
	/** Bodies of both strands, so that a loaded wire does not fall again. */
	UPROPERTY(SaveGame)
	TArray<FTransform> SavedBodies;
	UPROPERTY(SaveGame)
	bool bHasExternalPower = true;

	TMap<TWeakObjectPtr<APawn>, double> NextShockTimes;
};
