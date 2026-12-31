#include "Objects/DestructibleLadder.h"

#include "Characters/Enemies/Traversal/TraversalLinkComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** The channel of wall run and mantle. A ladder is neither a wall to run on nor a ledge. */
	constexpr ECollisionChannel ParkourChannel = ECC_GameTraceChannel7;

	UPlayerMovementComponent* GetMovement(AActor* Interactor)
	{
		ACharacterPlayer* Player = Cast<ACharacterPlayer>(Interactor);
		return IsValid(Player) ? Player->GetPlayerMovementComponent() : nullptr;
	}
}

ADestructibleLadder::ADestructibleLadder()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(3.f, 1, 6.f, 2);
	RepairSettings.bCanRepairDamaged = false;
	// Metal: hard to break, does not burn. Turn bIsDestructible off for a ladder that is the only way.
	MaxHealth = 300.f;
	CurrentHealth = MaxHealth;
	bCanBurn = false;
	BreakImpulse = 300.f;
	InteractionText = NSLOCTEXT("Ladder", "Climb", "사다리 타기");

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	RungMesh = Cylinder.Object;
	RailMesh = Cylinder.Object;

	const auto CreateBars = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* Bars = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Bars->SetupAttachment(SceneRoot);
		Bars->SetUsingAbsoluteScale(true);
		Bars->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Bars->SetCollisionResponseToChannel(ParkourChannel, ECR_Ignore);
		return Bars;
	};
	RungMeshes = CreateBars(TEXT("RungMeshes"));
	RailMeshes = CreateBars(TEXT("RailMeshes"));

	InteractionVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionVolume"));
	InteractionVolume->SetupAttachment(SceneRoot);
	InteractionVolume->SetUsingAbsoluteScale(true);
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionVolume->SetGenerateOverlapEvents(false);
}

FLadderGeometry ADestructibleLadder::GetGeometry() const
{
	FLadderGeometry Geometry;
	Geometry.FirstRungHeight = FirstRungHeight;
	Geometry.RungSpacing = FMath::Max(RungSpacing, 10.f);
	Geometry.RungCount = FMath::Max(RungCount, 2);
	Geometry.Width = LadderWidth;
	Geometry.RailExtension = RailExtension;
	if (bFitToHeight)
	{
		const float Climb = FMath::Max(UpperFloorHeight - FirstRungHeight, Geometry.RungSpacing);
		const int32 Steps = FMath::Max(1, FMath::RoundToInt32(Climb / Geometry.RungSpacing));
		Geometry.RungCount = Steps + 1;
		Geometry.RungSpacing = Climb / Steps;
	}
	return Geometry;
}

void ADestructibleLadder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildLadder();
	RefreshLadderVisibility();
}

void ADestructibleLadder::BeginPlay()
{
	Super::BeginPlay();
	if (!bHasTopExit) { return; }
	// Where a body with a radius of 45 cm stands in front of the ladder and behind it.
	const FTransform Transform = GetLadderTransform();
	NavLink = NewObject<UTraversalLinkComponent>(this, NAME_None, RF_Transient);
	NavLink->Setup(GetActorTransform(), Transform.TransformPosition(FVector(-75.0, 0.0, 0.0)),
		Transform.TransformPosition(FVector(FMath::Max(TopExitDistance, 60.f) + 15.0, 0.0, GetGeometry().GetTopHeight())));
	NavLink->RegisterComponent();
}

bool ADestructibleLadder::ReserveClimb(AActor* InClimber)
{
	if (Climber.IsValid() && Climber != InClimber) { return false; }
	Climber = InClimber;
	return true;
}

void ADestructibleLadder::ReleaseClimb(const AActor* InClimber)
{
	if (Climber == InClimber) { Climber.Reset(); }
}

void ADestructibleLadder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDebris();
	Super::EndPlay(EndPlayReason);
}

FTransform ADestructibleLadder::MakeBarTransform(const UStaticMesh* Mesh, const FVector& Center, const FQuat& Rotation, float Thickness, float Length)
{
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Size = Box.GetSize().ComponentMax(FVector(0.01));
	const FVector Scale(Thickness / Size.X, Thickness / Size.Y, Length / Size.Z);
	// The pivot of the mesh does not have to be in its middle.
	return FTransform(Rotation, Center - Rotation.RotateVector(Box.GetCenter() * Scale), Scale);
}

void ADestructibleLadder::BuildLadder()
{
	const FLadderGeometry Geometry = GetGeometry();
	const auto Fill = [this](UInstancedStaticMeshComponent* Bars, UStaticMesh* Mesh, const TArray<FTransform>& Instances)
	{
		Bars->ClearInstances();
		Bars->SetStaticMesh(Mesh);
		Bars->SetMaterial(0, LadderMaterial);
		if (Mesh) Bars->AddInstances(Instances, false);
	};

	TArray<FTransform> Rungs;
	TArray<FTransform> Rails;
	if (RungMesh)
	{
		const FQuat Sideways = FRotationMatrix::MakeFromZ(FVector::RightVector).ToQuat();
		for (int32 Rung = 0; Rung < Geometry.RungCount; ++Rung)
		{
			Rungs.Add(MakeBarTransform(RungMesh, FVector(0.0, 0.0, Geometry.GetRungHeight(Rung)), Sideways, RungThickness, Geometry.Width));
		}
	}
	if (RailMesh)
	{
		const float Length = Geometry.GetRailTop();
		for (const float Side : { -0.5f, 0.5f })
		{
			Rails.Add(MakeBarTransform(RailMesh, FVector(0.0, Side * Geometry.Width, Length * 0.5f), FQuat::Identity, RailThickness, Length));
		}
	}
	Fill(RungMeshes, RungMesh, Rungs);
	Fill(RailMeshes, RailMesh, Rails);

	const float Height = Geometry.GetTopHeight() + (bHasTopExit ? 100.f : 0.f);
	InteractionVolume->SetBoxExtent(FVector(InteractionReach, InteractionHalfWidth, Height * 0.5f), false);
	InteractionVolume->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f));
}

void ADestructibleLadder::RefreshLadderVisibility()
{
	const bool bIntact = !bDestroyed;
	for (UInstancedStaticMeshComponent* Bars : { RungMeshes.Get(), RailMeshes.Get() })
	{
		Bars->SetVisibility(bIntact);
		Bars->SetCollisionEnabled(bIntact ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

bool ADestructibleLadder::FindGrabSpot(const FVector& FeetLocation, const FVector& ViewDirection, const FPlayerLadderSettings& Settings, FLadderGrabSpot& OutSpot) const
{
	if (!IsClimbable()) return false;
	const FTransform Transform = GetLadderTransform();
	const FVector Feet = Transform.InverseTransformPosition(FeetLocation);
	if (FMath::Abs(Feet.Y) > InteractionHalfWidth || FMath::Abs(Feet.X) > InteractionReach) return false;

	const FLadderGeometry Geometry = GetGeometry();
	constexpr double FloorTolerance = 45.0;
	const bool bAtTop = bHasTopExit && Feet.X > 0.0 && FMath::Abs(Feet.Z - Geometry.GetTopHeight()) < FloorTolerance;
	if (!bAtTop && (Feet.X >= 0.0 || Feet.Z < -FloorTolerance)) return false;

	// Looking at the ladder. Right in front of it the direction to its middle says nothing, so use its front.
	const FVector Front(bAtTop ? -1.0 : 1.0, 0.0, 0.0);
	const FVector ToLadder = FVector(-Feet.X, -Feet.Y, 0.0);
	const FVector View = Transform.InverseTransformVectorNoScale(ViewDirection).GetSafeNormal2D();
	const double Facing = FMath::Max(FVector::DotProduct(View, Front), ToLadder.SizeSquared() > FMath::Square(20.0) ? FVector::DotProduct(View, ToLadder.GetSafeNormal()) : -1.0);
	if (View.IsNearlyZero() || Facing < FMath::Cos(FMath::DegreesToRadians(static_cast<double>(Settings.MaxGrabAngle)))) return false;

	const int32 Highest = Geometry.GetHighestBodyRung(Settings);
	OutSpot.bFromTop = bAtTop;
	OutSpot.Rung = Highest;
	if (!bAtTop)
	{
		// The first rung that is not clearly below the feet, so a climber can also get on from a landing or a box.
		const double Steps = (Feet.Z - Geometry.FirstRungHeight) / Geometry.RungSpacing;
		if (Steps > Highest + 0.5) return false;
		OutSpot.Rung = FMath::Clamp(FMath::CeilToInt32(Steps - 0.25), 0, Highest);
	}
	return true;
}

FVector ADestructibleLadder::GetPromptLocation(const FVector& FeetLocation) const
{
	const FTransform Transform = GetLadderTransform();
	const double Height = Transform.InverseTransformPosition(FeetLocation).Z;
	const FLadderGeometry Geometry = GetGeometry();
	return Transform.TransformPosition(FVector(0.0, 0.0, FMath::Clamp(Height + 135.0, 0.0, FMath::Max(Geometry.GetRailTop() - 10.0, 0.0))));
}

void ADestructibleLadder::Interact_Implementation(AActor* Interactor)
{
	if (UPlayerMovementComponent* Movement = GetMovement(Interactor); IsValid(Movement)) Movement->TryGrabLadder(this);
}

bool ADestructibleLadder::CanInteract_Implementation(AActor* Interactor) const
{
	const UPlayerMovementComponent* Movement = GetMovement(Interactor);
	return IsValid(Movement) && Movement->CanGrabLadder(this);
}

FText ADestructibleLadder::GetInteractionText_Implementation(AActor* Interactor) const
{
	return IInteractableInterface::Execute_CanInteract(this, Interactor) ? InteractionText : FText::GetEmpty();
}

void ADestructibleLadder::BeginFocus_Implementation(AActor* Interactor)
{
	for (UInstancedStaticMeshComponent* Bars : { RungMeshes.Get(), RailMeshes.Get() })
	{
		Bars->SetRenderCustomDepth(true);
		Bars->SetCustomDepthStencilValue(HighlightStencilValue);
	}
}

void ADestructibleLadder::EndFocus_Implementation(AActor* Interactor)
{
	for (UInstancedStaticMeshComponent* Bars : { RungMeshes.Get(), RailMeshes.Get() })
	{
		Bars->SetRenderCustomDepth(false);
	}
}

void ADestructibleLadder::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	if (bDestroyed) return;
	Super::BreakObject(HitLocation, HitDirection);
	// The movement component of a climber sees IsClimbable() turn false and lets go.
	RefreshLadderVisibility();
	SpawnDebris(HitLocation, HitDirection);
}

void ADestructibleLadder::HideBrokenMesh()
{
	Super::HideBrokenMesh();
	ClearDebris();
}

void ADestructibleLadder::OnAfterLoad()
{
	Super::OnAfterLoad();
	// The debris of a broken ladder is not restored, the ladder just stays away.
	ClearDebris();
	RefreshLadderVisibility();
}

void ADestructibleLadder::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	ClearDebris();
	RefreshLadderVisibility();
}

FVector ADestructibleLadder::GetRepairPoint(const FVector& ViewLocation) const
{
	// The ladder is made of instances and has no intact mesh. In front of the chest.
	return GetPromptLocation(ViewLocation - FVector(0.0, 0.0, 170.0));
}

void ADestructibleLadder::ClearDebris()
{
	for (UStaticMeshComponent* Piece : Debris)
	{
		if (IsValid(Piece)) Piece->DestroyComponent();
	}
	Debris.Reset();
}

void ADestructibleLadder::SpawnDebris(const FVector& HitLocation, const FVector& HitDirection)
{
	ClearDebris();
	if (MaxDebrisPieces <= 0 || !GetWorld() || !GetWorld()->IsGameWorld()) return;

	struct FPiece
	{
		UStaticMesh* Mesh;
		FTransform World;
		FVector Center;
	};
	const FTransform Ladder = GetLadderTransform();
	const FLadderGeometry Geometry = GetGeometry();
	TArray<FPiece> Pieces;
	const auto AddPiece = [&](UStaticMesh* Mesh, const FVector& Center, const FQuat& Rotation, float Thickness, float Length)
	{
		Pieces.Add({ Mesh, MakeBarTransform(Mesh, Center, Rotation, Thickness, Length) * Ladder, Ladder.TransformPosition(Center) });
	};
	if (RungMesh)
	{
		const FQuat Sideways = FRotationMatrix::MakeFromZ(FVector::RightVector).ToQuat();
		for (int32 Rung = 0; Rung < Geometry.RungCount; ++Rung)
		{
			AddPiece(RungMesh, FVector(0.0, 0.0, Geometry.GetRungHeight(Rung)), Sideways, RungThickness, Geometry.Width);
		}
	}
	if (RailMesh)
	{
		const float Height = Geometry.GetRailTop();
		const int32 Count = FMath::Max(1, FMath::CeilToInt32(Height / FMath::Max(RailPieceLength, 30.f)));
		const float Length = Height / Count;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			for (const float Side : { -0.5f, 0.5f })
			{
				AddPiece(RailMesh, FVector(0.0, Side * Geometry.Width, (Index + 0.5f) * Length), FQuat::Identity, RailThickness, Length * 0.98f);
			}
		}
	}
	const FVector From = HitLocation.IsNearlyZero() ? GetActorLocation() : HitLocation;
	Pieces.Sort([&From](const FPiece& A, const FPiece& B) { return FVector::DistSquared(A.Center, From) < FVector::DistSquared(B.Center, From); });

	const int32 Num = FMath::Min(Pieces.Num(), MaxDebrisPieces);
	const FVector Push = HitDirection.GetSafeNormal() * BreakImpulse;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetStaticMesh(Pieces[Index].Mesh);
		if (LadderMaterial) Piece->SetMaterial(0, LadderMaterial);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		// Falls past the climber and does not get in anyone's way.
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ParkourChannel, ECR_Ignore);
		Piece->SetWorldTransform(Pieces[Index].World);
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		// Weaker with the distance, plus a little scatter so the pieces separate.
		const float Weight = 1.f / (1.f + FVector::Dist(Pieces[Index].Center, From) / 100.f);
		Piece->SetPhysicsLinearVelocity(Push * Weight + FMath::VRand() * 60.f);
		Piece->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 120.f);
		Debris.Add(Piece);
	}
}
