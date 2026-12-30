#include "Objects/DestructibleElectricWire.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Objects/Fire/FireSubsystem.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
	/** Thicker than it looks, so that shots hit it and it does not sink into the floor. */
	constexpr float WireCollisionRadius = 2.5f;
	/** Longest piece of a bend of the fixed wire. */
	constexpr float BendLength = 30.f;
	constexpr float SparkTime = 0.22f;
	constexpr float PawnSearchInterval = 0.1f;

	/** The point of the capsule axis next to Point, and the distance from the surface to it. */
	double GetDistanceToBody(const APawn& Pawn, const FVector& Point, FVector& OutAxisPoint)
	{
		float Radius, HalfHeight;
		Pawn.GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FVector Center = Pawn.GetActorLocation();
		const FVector Up(0.0, 0.0, FMath::Max(0.f, HalfHeight - Radius));
		OutAxisPoint = FMath::ClosestPointOnSegment(Point, Center - Up, Center + Up);
		return FVector::Dist(Point, OutAxisPoint) - Radius;
	}
}

#pragma region Segment
void UElectricWireSegment::AddImpulse(FVector Impulse, FName BoneName, bool bVelChange)
{
	if (!IsSimulatingPhysics()) { return; }
	const FVector Push = bVelChange ? Impulse : Impulse / FMath::Max(GetMass(), 0.01f);
	if (!Push.ContainsNaN()) { Super::AddImpulse(Push.GetClampedToMaxSize(MaxPush), BoneName, true); }
}

void UElectricWireSegment::AddImpulseAtLocation(FVector Impulse, FVector Location, FName BoneName)
{
	AddImpulse(Impulse, BoneName);
}

void UElectricWireSegment::AddRadialImpulse(FVector Origin, float Radius, float Strength, ERadialImpulseFalloff Falloff, bool bVelChange)
{
	const FVector Away = GetComponentLocation() - Origin;
	const double Distance = Away.Size();
	if (Distance > Radius || Radius <= 0.f) { return; }
	AddImpulse(Away.GetSafeNormal() * Strength * (Falloff == RIF_Linear ? 1.0 - Distance / Radius : 1.0), NAME_None, bVelChange);
}
#pragma endregion

ADestructibleElectricWire::ADestructibleElectricWire()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	// Any hit cuts it, so there is no damaged state.
	MaxHealth = CurrentHealth = 10.f;
	bCanBurn = false;
	bHideBrokenMeshAfterDelay = false;
	bRepairable = true;
	RepairSettings = FRepairSettings(3.f, 1, 5.f, 1);
	RepairSettings.bCanRepairDamaged = false;

	WireSpline = CreateDefaultSubobject<USplineComponent>(TEXT("WireSpline"));
	WireSpline->SetupAttachment(SceneRoot);
	WireSpline->SetSplinePoints({ FVector::ZeroVector, FVector(400.0, 0.0, 0.0) }, ESplineCoordinateSpace::Local);
}

void ADestructibleElectricWire::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// The game builds its own in BeginPlay.
	if (!HasActorBegunPlay()) { BuildWire(); }
}

void ADestructibleElectricWire::BeginPlay()
{
	bDestroyActorAfterBreak = false;
	Super::BeginPlay();
	if (bStartsCut && bIsDestructible)
	{
		// Quietly: this happened long ago.
		CutPosition = StartCutPosition * WireSpline->GetSplineLength();
		LooseNow = FindLooseLength();
		CurrentHealth = CurrentDurability = 0.f;
		bDestroyed = bBrokenMeshHidden = true;
	}
	BuildWire();
}

#pragma region Shape
template <typename T>
T* ADestructibleElectricWire::AddPiece(USceneComponent* Parent)
{
	T* Piece = NewObject<T>(this, NAME_None, RF_Transient);
	Piece->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetupAttachment(Parent);
	Pieces.Add(Piece);
	return Piece;
}

void ADestructibleElectricWire::ClearWire()
{
	// The joints were added last and go first.
	for (int32 Index = Pieces.Num() - 1; Index >= 0; --Index)
	{
		if (IsValid(Pieces[Index])) { Pieces[Index]->DestroyComponent(); }
	}
	Pieces.Reset();
	for (FElectricWireStrand& Strand : Strands)
	{
		if (IsValid(Strand.Hum)) { Strand.Hum->Stop(); }
		Strand = FElectricWireStrand();
	}
}

void ADestructibleElectricWire::BuildWire()
{
	ClearWire();
	if (!GetWorld()) { return; }
	const float Length = WireSpline->GetSplineLength();
	const bool bCut = bDestroyed && bIsDestructible;
	if (Length > 1.f)
	{
		if (!bCut) { BuildFixed(0.f, Length); }
		else
		{
			const float Shortest = FMath::Min(10.f, Length * 0.5f);
			CutPosition = FMath::Clamp(CutPosition, Shortest, Length - Shortest);
			const float Loose = LooseNow > 0.f ? FMath::Max(LooseNow, Shortest) : Length;
			// A short fixed rest would look like a mistake.
			const float First = CutPosition - Loose < SegmentLength ? 0.f : CutPosition - Loose;
			const float Last = CutPosition + Loose > Length - SegmentLength ? Length : CutPosition + Loose;
			BuildFixed(0.f, First);
			BuildFixed(Last, Length);
			BuildStrand(Strands[0], First, CutPosition);
			BuildStrand(Strands[1], Last, CutPosition);
		}
	}
	SetActorTickEnabled(bCut && HasActorBegunPlay());
	UpdatePower();
}

void ADestructibleElectricWire::BuildFixed(float Start, float End)
{
	if (End - Start < 1.f) { return; }
	// Straight parts between two spline points are one piece, bends are several.
	TArray<float> Stops = { Start };
	for (int32 Point = 0; Point < WireSpline->GetNumberOfSplinePoints(); ++Point)
	{
		const float Distance = WireSpline->GetDistanceAlongSplineAtSplinePoint(Point);
		if (Distance > Start + 0.5f && Distance < End - 0.5f) { Stops.Add(Distance); }
	}
	Stops.Add(End);

	const auto At = [this](float Distance) { return WireSpline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World); };
	const auto Toward = [this](float Distance) { return WireSpline->GetDirectionAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World); };
	for (int32 Stop = 1; Stop < Stops.Num(); ++Stop)
	{
		const float From = Stops[Stop - 1], Part = Stops[Stop] - From;
		const bool bStraight = Part - FVector::Dist(At(From), At(Stops[Stop])) < 0.05;
		const int32 Count = bStraight ? 1 : FMath::Clamp(FMath::CeilToInt32(Part / BendLength), 2, 100);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float A = From + Part * Index / Count, B = From + Part * (Index + 1) / Count;
			AddSegment(At(A), At(B), false);
			// Directions from just inside the piece: a corner has two.
			const float Inside = FMath::Min(0.1f, (B - A) * 0.1f);
			ShapeMesh(AddMesh(), At(A), Toward(A + Inside), At(B), Toward(B - Inside));
		}
	}
}

void ADestructibleElectricWire::BuildStrand(FElectricWireStrand& Strand, float AnchorDistance, float CutDistance)
{
	const float Length = FMath::Abs(CutDistance - AnchorDistance);
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(Length / FMath::Max(8.f, SegmentLength)), 1, 80);
	const auto At = [&](int32 Index)
	{
		return WireSpline->GetLocationAtDistanceAlongSpline(FMath::Lerp(AnchorDistance, CutDistance, float(Index) / Count), ESplineCoordinateSpace::World);
	};
	Strand.Anchor = At(0);
	const bool bGame = HasActorBegunPlay();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Strand.Bodies.Add(AddSegment(At(Index), At(Index + 1), true));
		Strand.Meshes.Add(AddMesh());
	}
	UElectricWireSegment* Last = Strand.Bodies.Last();
	if (CutEndMesh)
	{
		UStaticMeshComponent* End = AddPiece<UStaticMeshComponent>(Last);
		End->SetStaticMesh(CutEndMesh);
		End->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		End->SetCanEverAffectNavigation(false);
		End->SetRelativeLocation(FVector(0.0, 0.0, Last->GetUnscaledCapsuleHalfHeight()));
		End->SetRelativeScale3D(FVector(WireRadius));
		End->RegisterComponent();
	}
	Strand.Light = AddPiece<UPointLightComponent>(Last);
	Strand.Light->SetRelativeLocation(FVector(0.0, 0.0, Last->GetUnscaledCapsuleHalfHeight() + 5.0));
	Strand.Light->SetIntensityUnits(ELightUnits::Unitless);
	Strand.Light->SetIntensity(0.f);
	Strand.Light->SetAttenuationRadius(500.f);
	Strand.Light->SetLightColor(FLinearColor(0.55f, 0.75f, 1.f));
	Strand.Light->SetCastShadows(false);
	Strand.Light->SetVisibility(false);
	Strand.Light->RegisterComponent();

	if (bGame)
	{
		for (UElectricWireSegment* Body : Strand.Bodies) { Body->SetSimulatePhysics(true); }
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Direction = Strand.Bodies[Index]->GetUpVector();
			UPhysicsConstraintComponent* Joint = AddPiece<UPhysicsConstraintComponent>(SceneRoot);
			Joint->SetWorldLocationAndRotation(At(Index), FRotationMatrix::MakeFromX(Direction).Rotator());
			FConstraintInstance& Settings = Joint->ConstraintInstance;
			Settings.SetDisableCollision(true);
			// Projection moves the bodies without asking the walls: a wire around a corner never came to rest.
			Settings.ProfileInstance.bEnableProjection = false;
			Settings.SetLinearLimits(LCM_Locked, LCM_Locked, LCM_Locked, 0.f);
			// The anchor lets it hang down from a ceiling; a wire does not fold in half further along.
			const EAngularConstraintMotion Swing = Index == 0 ? ACM_Free : ACM_Limited;
			Settings.SetAngularSwing1Limit(Swing, 40.f);
			Settings.SetAngularSwing2Limit(Swing, 40.f);
			Settings.SetAngularTwistLimit(ACM_Free, 0.f); // Nobody sees a round wire turn.
			Joint->RegisterComponent();
			Joint->SetConstrainedComponents(Index > 0 ? Strand.Bodies[Index - 1].Get() : nullptr, NAME_None, Strand.Bodies[Index], NAME_None);
		}
	}
	Strand.TimeToSpark = GetNextSparkTime();
	UpdateStrandMeshes(Strand);
}

UElectricWireSegment* ADestructibleElectricWire::AddSegment(const FVector& Start, const FVector& End, bool bLoose)
{
	UElectricWireSegment* Segment = AddPiece<UElectricWireSegment>(SceneRoot);
	const float Radius = FMath::Max(WireRadius, WireCollisionRadius);
	Segment->SetUsingAbsoluteScale(true);
	Segment->InitCapsuleSize(Radius, FMath::Max(Radius, float(FVector::Dist(Start, End)) * 0.5f));
	Segment->SetWorldLocationAndRotation((Start + End) * 0.5, FQuat::FindBetweenNormals(FVector::UpVector, (End - Start).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)));
	Segment->SetCanEverAffectNavigation(false);
	Segment->CanCharacterStepUpOn = ECB_No;
	Segment->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	// It is hit by shots and lies on things. Nobody is blocked by it, in the way or in the view: PushWire moves it aside.
	Segment->SetCollisionObjectType(bLoose ? ECC_PhysicsBody : ECC_WorldDynamic);
	Segment->SetCollisionResponseToAllChannels(ECR_Ignore);
	Segment->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block); // Projectile
	Segment->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block); // PlayerProjectile
	if (bLoose)
	{
		Segment->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Segment->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Segment->SetMassOverrideInKg(NAME_None, 0.3f);
		Segment->SetLinearDamping(0.2f);
		Segment->SetAngularDamping(1.6f);
		Segment->BodyInstance.bUseCCD = true;
		// A chain this long stretches with the usual number.
		Segment->BodyInstance.SetOverrideIterationCounts(true);
		Segment->BodyInstance.SetPositionSolverIterationCount(32);
		Segment->BodyInstance.SetVelocitySolverIterationCount(4);
		Segment->BodyInstance.SetMaxDepenetrationVelocity(100.f);
		// Thin bodies turn too easily for the solver.
		Segment->BodyInstance.InertiaTensorScale = FVector(2.0, 2.0, 20.0);
		Segment->BodyInstance.SleepFamily = ESleepFamily::Custom;
		Segment->BodyInstance.CustomSleepThresholdMultiplier = 2.f;
	}
	Segment->RegisterComponent();
	return Segment;
}

USplineMeshComponent* ADestructibleElectricWire::AddMesh()
{
	USplineMeshComponent* Mesh = AddPiece<USplineMeshComponent>(SceneRoot);
	Mesh->SetStaticMesh(WireMesh);
	if (WireMaterial) { Mesh->SetMaterial(0, WireMaterial); }
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetForwardAxis(ESplineMeshAxis::X, false);
	Mesh->SetStartScale(FVector2D(WireRadius), false);
	Mesh->SetEndScale(FVector2D(WireRadius), false);
	Mesh->RegisterComponent();
	return Mesh;
}

void ADestructibleElectricWire::ShapeMesh(USplineMeshComponent* Mesh, const FVector& Start, const FVector& StartDirection, const FVector& End, const FVector& EndDirection) const
{
	const FTransform& Space = Mesh->GetComponentTransform();
	const double Length = FVector::Dist(Start, End);
	// The up direction must not be the direction of the wire. The wire is round, so it may be another one in the next piece.
	const FVector Along = Space.InverseTransformVectorNoScale(End - Start).GetSafeNormal();
	Mesh->SetSplineUpDir(FMath::Abs(Along.Z) < 0.8 ? FVector::UpVector : FVector::ForwardVector, false);
	Mesh->SetStartAndEnd(Space.InverseTransformPosition(Start), Space.InverseTransformVector(StartDirection * Length),
		Space.InverseTransformPosition(End), Space.InverseTransformVector(EndDirection * Length), true);
}

void ADestructibleElectricWire::UpdateStrandMeshes(FElectricWireStrand& Strand) const
{
	const int32 Count = Strand.Bodies.Num();
	const auto Direction = [&Strand](int32 Index) { return Strand.Bodies[Index]->GetUpVector(); };
	const auto Tip = [&](int32 Index, double Side)
	{
		return Strand.Bodies[Index]->GetComponentLocation() + Direction(Index) * Side * Strand.Bodies[Index]->GetUnscaledCapsuleHalfHeight();
	};
	FVector Start = Strand.Anchor;
	FVector StartDirection = Direction(0);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const bool bLast = Index == Count - 1;
		const FVector End = bLast ? Tip(Index, 1.0) : (Tip(Index, 1.0) + Tip(Index + 1, -1.0)) * 0.5;
		const FVector EndDirection = bLast ? Direction(Index) : (Direction(Index) + Direction(Index + 1)).GetSafeNormal(UE_SMALL_NUMBER, Direction(Index));
		ShapeMesh(Strand.Meshes[Index], Start, StartDirection, End, EndDirection);
		Start = End;
		StartDirection = EndDirection;
	}
}

FVector ADestructibleElectricWire::GetCutEnd(const FElectricWireStrand& Strand)
{
	const UElectricWireSegment* Last = Strand.Bodies.Last();
	return Last->GetComponentLocation() + Last->GetUpVector() * Last->GetUnscaledCapsuleHalfHeight();
}

TArray<FVector> ADestructibleElectricWire::GetCutEnds() const
{
	TArray<FVector> Ends;
	for (const FElectricWireStrand& Strand : Strands) { if (!Strand.Bodies.IsEmpty()) { Ends.Add(GetCutEnd(Strand)); } }
	return Ends;
}
#pragma endregion

#pragma region State
float ADestructibleElectricWire::ReceiveDamage(const FDamageParams& DamageData)
{
	if (!HasAuthority() || !FMath::IsFinite(DamageData.DamageAmount)) { return 0.f; }
	FDamageParams Damage = DamageData;
	// Some callers do not tell where they hit.
	if (Damage.ImpactPoint.ContainsNaN() || Damage.ImpactPoint.IsZero())
	{
		Damage.ImpactPoint = IsValid(Damage.DamageCauser) ? Damage.DamageCauser->GetActorLocation()
			: WireSpline->GetLocationAtDistanceAlongSpline(WireSpline->GetSplineLength() * 0.5f, ESplineCoordinateSpace::World);
	}
	return Super::ReceiveDamage(Damage);
}

void ADestructibleElectricWire::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	if (bDestroyed || !bIsDestructible) { return; }
	CutPosition = WireSpline->GetDistanceAlongSplineAtLocation(HitLocation, ESplineCoordinateSpace::World);
	Super::BreakObject(WireSpline->GetLocationAtDistanceAlongSpline(CutPosition, ESplineCoordinateSpace::World), HitDirection);
	SavedBodies.Reset();
	LooseNow = FindLooseLength();
	BuildWire();
	const FVector Push = HitDirection.GetSafeNormal() * 150.0;
	for (FElectricWireStrand& Strand : Strands)
	{
		const int32 Count = Strand.Bodies.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Strand.Bodies[Index]->AddImpulse((Push + FMath::VRand() * 40.0) * (Index + 1.0) / Count, NAME_None, true);
		}
		// Both ends flash as the wire snaps.
		Strand.TimeToSpark = FMath::FRandRange(0.03f, 0.12f);
	}
}

float ADestructibleElectricWire::FindLooseLength() const
{
	if (LooseLength <= 0.f || !bHangsInTheWay) { return LooseLength; }
	const FVector Cut = WireSpline->GetLocationAtDistanceAlongSpline(CutPosition, ESplineCoordinateSpace::World);
	FHitResult Floor;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ElectricWireFloor), false, this);
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, Cut - FVector(0.0, 0.0, 10.0), Cut - FVector(0.0, 0.0, 3000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) { return LooseLength; }
	return FMath::Max(LooseLength, float(Cut.Z - Floor.ImpactPoint.Z) - HangHeight);
}

void ADestructibleElectricWire::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	SavedBodies.Reset();
	NextShockTimes.Reset();
	BuildWire();
}

void ADestructibleElectricWire::OnBeforeSave()
{
	Super::OnBeforeSave();
	SavedBodies.Reset();
	for (const FElectricWireStrand& Strand : Strands)
	{
		for (const UElectricWireSegment* Body : Strand.Bodies) { SavedBodies.Add(Body->GetComponentTransform()); }
	}
}

void ADestructibleElectricWire::OnAfterLoad()
{
	bDestroyActorAfterBreak = false;
	Super::OnAfterLoad();
	NextShockTimes.Reset();
	BuildWire();
	// A wire whose shape was changed since then falls again.
	if (SavedBodies.Num() != Strands[0].Bodies.Num() + Strands[1].Bodies.Num()) { return; }
	int32 Next = 0;
	for (FElectricWireStrand& Strand : Strands)
	{
		for (UElectricWireSegment* Body : Strand.Bodies)
		{
			const FTransform& Saved = SavedBodies[Next++];
			if (!Saved.ContainsNaN()) { Body->SetWorldLocationAndRotation(Saved.GetLocation(), Saved.GetRotation(), false, nullptr, ETeleportType::ResetPhysics); }
		}
		if (!Strand.Bodies.IsEmpty()) { UpdateStrandMeshes(Strand); }
	}
}

void ADestructibleElectricWire::SetExternalPowerAvailable(bool bAvailable)
{
	if (bHasExternalPower == bAvailable) { return; }
	bHasExternalPower = bAvailable;
	UpdatePower();
}

void ADestructibleElectricWire::UpdatePower()
{
	if (!HasActorBegunPlay()) { return; }
	for (FElectricWireStrand& Strand : Strands)
	{
		if (IsLive() && !Strand.Bodies.IsEmpty())
		{
			if (!IsValid(Strand.Hum) && HumLoopSound) { Strand.Hum = UGameplayStatics::SpawnSoundAttached(HumLoopSound, Strand.Bodies.Last()); }
			continue;
		}
		if (IsValid(Strand.Hum)) { Strand.Hum->Stop(); }
		Strand.Hum = nullptr;
	}
}

FVector ADestructibleElectricWire::GetRepairPoint(const FVector& ViewLocation) const
{
	FVector Best = WireSpline->FindLocationClosestToWorldLocation(ViewLocation, ESplineCoordinateSpace::World);
	double BestDistance = MAX_dbl;
	for (const FVector& End : GetCutEnds())
	{
		const double Distance = FVector::DistSquared(End, ViewLocation);
		if (Distance < BestDistance) { Best = End; BestDistance = Distance; }
	}
	return Best + GetActorQuat().RotateVector(RepairSettings.RepairPointOffset);
}
#pragma endregion

#pragma region Live
void ADestructibleElectricWire::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (FElectricWireStrand& Strand : Strands)
	{
		if (Strand.Bodies.IsEmpty()) { continue; }
		if (Strand.Bodies.ContainsByPredicate([](const TObjectPtr<UElectricWireSegment>& Body) { return Body->IsAnyRigidBodyAwake(); })) { UpdateStrandMeshes(Strand); }
		UpdateBodiesNear(Strand, DeltaSeconds);
		UpdateSparks(Strand, DeltaSeconds);
		// Sparks can explode gas, and that may repair, reload or remove anything.
		if (!bDestroyed || IsActorBeingDestroyed()) { return; }
	}
}

void ADestructibleElectricWire::FindPawns(const FBox& Box, TArray<APawn*>& OutPawns) const
{
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Player
	TArray<FOverlapResult> Hits;
	GetWorld()->OverlapMultiByObjectType(Hits, Box.GetCenter(), FQuat::Identity, Objects, FCollisionShape::MakeBox(Box.GetExtent()),
		FCollisionQueryParams(SCENE_QUERY_STAT(ElectricWirePawns), false, this));
	for (const FOverlapResult& Hit : Hits)
	{
		APawn* Pawn = Cast<APawn>(Hit.GetActor());
		const IDamageableInterface* Victim = Cast<IDamageableInterface>(Pawn);
		if (IsValid(Pawn) && (!Victim || !Victim->IsDead())) { OutPawns.AddUnique(Pawn); }
	}
}

void ADestructibleElectricWire::UpdateBodiesNear(FElectricWireStrand& Strand, float DeltaSeconds)
{
	if ((Strand.TimeToSearch -= DeltaSeconds) > 0.f) { return; }
	FBox Box(ForceInit);
	for (const UElectricWireSegment* Body : Strand.Bodies) { Box += Body->GetComponentLocation(); }
	TArray<APawn*> Pawns;
	FindPawns(Box.ExpandBy(40.0), Pawns);
	// Every frame only while somebody is here.
	Strand.TimeToSearch = Pawns.IsEmpty() ? PawnSearchInterval : 0.f;

	const double Now = GetWorld()->GetTimeSeconds();
	const FVector End = GetCutEnd(Strand);
	for (APawn* Pawn : Pawns)
	{
		PushWire(Strand, *Pawn);
		FVector Axis;
		if (!IsLive() || GetDistanceToBody(*Pawn, End, Axis) > ShockDistance) { continue; }
		double& NextShock = NextShockTimes.FindOrAdd(Pawn, 0.0);
		if (Now < NextShock) { continue; }
		NextShock = Now + FMath::Max(0.1f, ShockInterval);
		if (Hurt(Pawn, ShockDamage, End, ShockKnockback) && ShockSound) { UGameplayStatics::PlaySoundAtLocation(this, ShockSound, End); }
		Strand.FlashLeft = SparkTime;
	}
}

void ADestructibleElectricWire::PushWire(const FElectricWireStrand& Strand, const APawn& Pawn) const
{
	for (UElectricWireSegment* Body : Strand.Bodies)
	{
		FVector Axis;
		const FVector Point = Body->GetComponentLocation();
		const double Depth = Body->GetUnscaledCapsuleRadius() - GetDistanceToBody(Pawn, Point, Axis);
		if (Depth <= 0.0) { continue; }
		const FVector Away = (Point - Axis).GetSafeNormal(UE_SMALL_NUMBER, Pawn.GetActorForwardVector());
		// As fast as it takes to be out of the body soon, not faster: it leans against the body and does not bounce.
		const double Missing = FMath::Min(Depth * 12.0, 400.0) - FVector::DotProduct(Body->GetPhysicsLinearVelocity(), Away);
		if (Missing > 0.0) { Body->AddImpulse(Away * Missing, NAME_None, true); }
	}
}

float ADestructibleElectricWire::GetNextSparkTime() const
{
	const float Shortest = FMath::Max(0.05f, SparkInterval.X);
	return FMath::FRandRange(Shortest, FMath::Max(Shortest, SparkInterval.Y));
}

void ADestructibleElectricWire::UpdateSparks(FElectricWireStrand& Strand, float DeltaSeconds)
{
	if (Strand.FlashLeft > 0.f || Strand.Light->IsVisible())
	{
		Strand.FlashLeft = FMath::Max(0.f, Strand.FlashLeft - DeltaSeconds);
		const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
		const float Limit = UserSettings && UserSettings->bReduceFlashes ? 0.25f : 1.f;
		Strand.Light->SetIntensity(SparkLightIntensity * Limit * Strand.FlashLeft / SparkTime * FMath::FRandRange(0.4f, 1.f));
		Strand.Light->SetVisibility(Strand.FlashLeft > 0.f);
	}
	if (IsLive() && (Strand.TimeToSpark -= DeltaSeconds) <= 0.f)
	{
		Strand.TimeToSpark = GetNextSparkTime();
		Spark(Strand);
	}
}

void ADestructibleElectricWire::Spark(FElectricWireStrand& Strand)
{
	const FVector End = GetCutEnd(Strand);
	UElectricWireSegment* Last = Strand.Bodies.Last();
	Strand.FlashLeft = SparkTime;
	if (SparkEffect)
	{
		if (UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SparkEffect, End, Last->GetUpVector().Rotation()))
		{
			// The effect emits as long as it is active.
			FTimerHandle Timer;
			GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Effect, [Effect] { Effect->Deactivate(); }), 0.1f, false);
		}
	}
	if (!SparkSounds.IsEmpty())
	{
		if (USoundBase* Sound = SparkSounds[FMath::RandHelper(SparkSounds.Num())]) { UGameplayStatics::PlaySoundAtLocation(this, Sound, End, 1.f, FMath::FRandRange(0.92f, 1.08f)); }
	}

	if (SparkDamage > 0.f && SparkRadius > 0.f)
	{
		TArray<APawn*> Pawns;
		FindPawns(FBox::BuildAABB(End, FVector(SparkRadius)), Pawns);
		for (APawn* Pawn : Pawns)
		{
			FVector Axis;
			if (GetDistanceToBody(*Pawn, End, Axis) > SparkRadius) { continue; }
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ElectricWireSpark), false, this);
			Params.AddIgnoredActor(Pawn);
			if (!GetWorld()->LineTraceTestByChannel(End, Axis, ECC_Visibility, Params)) { Hurt(Pawn, SparkDamage, End, 0.f); }
		}
	}
	if (bSparksIgniteGas && HasAuthority())
	{
		if (UFireSubsystem* Fire = GetWorld()->GetSubsystem<UFireSubsystem>())
		{
			Fire->IgniteGas(this, End, [this, End](const FVector& Point, float Radius) { return FVector::DistSquared(Point, End) <= FMath::Square(double(SparkRadius + Radius)); });
		}
	}
}

bool ADestructibleElectricWire::Hurt(APawn* Pawn, float Damage, const FVector& End, float Knockback)
{
	IDamageableInterface* Victim = Cast<IDamageableInterface>(Pawn);
	if (!Victim || Damage <= 0.f || !HasAuthority()) { return false; }
	const FVector Away = (Pawn->GetActorLocation() - End).GetSafeNormal2D(UE_SMALL_NUMBER, -Pawn->GetActorForwardVector().GetSafeNormal2D());
	FDamageParams Params;
	Params.DamageAmount = Damage;
	Params.DamageType = EGameDamageType::Electric;
	Params.DamageCauser = this;
	Params.ImpactPoint = End;
	Params.HitDirection = Params.ImpulseDirection = Away;
	Params.ImpulseMagnitude = Knockback;
	return Victim->ReceiveDamage(Params) > 0.f;
}
#pragma endregion
