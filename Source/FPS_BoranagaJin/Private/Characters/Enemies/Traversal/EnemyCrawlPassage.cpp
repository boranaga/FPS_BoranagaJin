#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/TraversalLinkComponent.h"
#include "Algo/Reverse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "SoundSystem/GameAudioSubsystem.h"
#include "SoundSystem/SoundID.h"
#include "UObject/ConstructorHelpers.h"

TArray<TWeakObjectPtr<AEnemyCrawlPassage>> AEnemyCrawlPassage::All;

namespace
{
	/** The floor may be this far below an opening. */
	constexpr float DeepestFloor = 500.f;
	bool IsUpright(const FVector& Way) { return FMath::Abs(Way.Z) > 0.7; }
}

AEnemyCrawlPassage::AEnemyCrawlPassage()
{
	PrimaryActorTick.bCanEverTick = false;
	Path = CreateDefaultSubobject<USplineComponent>(TEXT("Path"));
	SetRootComponent(Path);
	Path->SetMobility(EComponentMobility::Static);
	Path->SetSplinePoints({ FVector::ZeroVector, FVector(400.0, 0.0, 0.0) }, ESplineCoordinateSpace::Local);

	Duct = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Duct"));
	Duct->SetupAttachment(Path);
	Duct->SetMobility(EComponentMobility::Static);
	Duct->SetCollisionProfileName(TEXT("BlockAll"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Duct->SetStaticMesh(Cube.Object);

	const auto MakeCover = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Cover = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Cover->SetupAttachment(Path);
		Cover->SetMobility(EComponentMobility::Movable);
		Cover->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Cover->SetCanEverAffectNavigation(false);
		return Cover;
	};
	StartCover = MakeCover(TEXT("StartCover"));
	EndCover = MakeCover(TEXT("EndCover"));
}

void AEnemyCrawlPassage::Setup(const TArray<FVector>& Points, float InInnerSize, bool bCovers)
{
	Path->SetSplinePoints(Points, ESplineCoordinateSpace::World);
	InnerSize = InInnerSize;
	bHasCovers = bCovers;
}

TArray<FVector> AEnemyCrawlPassage::GetLine(bool bForward) const
{
	TArray<FVector> Line;
	for (int32 Index = 0; Index < Path->GetNumberOfSplinePoints(); ++Index)
	{
		const FVector Place = Path->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::World);
		if (Line.Num() && Line.Last().Equals(Place, 1.0)) { continue; }
		if (Line.Num() > 1 && FVector::DotProduct((Line.Last() - Line[Line.Num() - 2]).GetSafeNormal(), (Place - Line.Last()).GetSafeNormal()) > 0.999) { Line.Last() = Place; }
		else { Line.Add(Place); }
	}
	if (!bForward) { Algo::Reverse(Line); }
	return Line;
}

const TCHAR* AEnemyCrawlPassage::FindProblem() const
{
	const TArray<FVector> Line = GetLine(true);
	if (Line.Num() < 2) { return TEXT("the line needs two points"); }
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector Way = Line[Index] - Line[Index - 1];
		if (Way.Size() < ShortestPiece - 1.0) { return TEXT("a piece is shorter than 150 cm"); }
		const FVector Dir = Way.GetSafeNormal();
		if ((Index == 1 || Index == Line.Num() - 1) && FMath::Abs(Dir.Z) > 0.05) { return TEXT("an opening does not lead into an upright wall"); }
		if (Index > 1 && FMath::Abs(FVector::DotProduct(Dir, (Line[Index - 1] - Line[Index - 2]).GetSafeNormal())) > 0.1) { return TEXT("a corner is not 90 degrees"); }
	}
	return nullptr;
}

void AEnemyCrawlPassage::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (int32 Index = 0; Index < Path->GetNumberOfSplinePoints(); ++Index) { Path->SetSplinePointType(Index, ESplinePointType::Linear, false); }
	Path->UpdateSpline();
	BuildDuct();
	PlaceCovers();
}

void AEnemyCrawlPassage::BuildDuct()
{
	Duct->ClearInstances();
	Duct->SetMaterial(0, DuctMaterial);
	if (!bBuildDuct || FindProblem()) { return; }
	const TArray<FVector> Line = GetLine(true);
	const double Half = InnerSize * 0.5, Middle = Half + WallThickness * 0.5;
	TArray<FTransform> Walls;
	// A plate: Normal is its thin side.
	const auto AddPlate = [&](const FVector& Center, const FVector& Normal, const FVector& Along, double Length, double Width)
	{
		Walls.Emplace(FRotationMatrix::MakeFromZX(Normal, Along).ToQuat(), Center, FVector(Length, Width, WallThickness) / 100.0);
	};
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector Dir = (Line[Index] - Line[Index - 1]).GetSafeNormal();
		const FVector Side = IsUpright(Dir) ? FVector::ForwardVector : FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		// Upright pieces lie square to their neighbour.
		const FVector Square = IsUpright(Dir) ? FVector::VectorPlaneProject(Line[1] - Line[0], Dir).GetSafeNormal() : Side;
		const FVector Other = FVector::CrossProduct(Dir, Square);
		const FVector From = Index > 1 ? Line[Index - 1] + Dir * Half : Line[Index - 1];
		const FVector To = Index < Line.Num() - 1 ? Line[Index] - Dir * Half : Line[Index];
		const double Length = FVector::Dist(From, To);
		for (const FVector& Normal : { Square, -Square, Other, -Other })
		{
			const bool bWide = FMath::Abs(FVector::DotProduct(Normal, Other)) > 0.5;
			AddPlate((From + To) * 0.5 + Normal * Middle, Normal, Dir, Length, bWide ? InnerSize + WallThickness * 2.0 : InnerSize);
		}
		if (Index == Line.Num() - 1) { continue; }
		// The corner is a box that is open to both pieces.
		const FVector Next = (Line[Index + 1] - Line[Index]).GetSafeNormal();
		const FVector Third = FVector::CrossProduct(Dir, Next).GetSafeNormal();
		AddPlate(Line[Index] + Dir * Middle, Dir, Next, InnerSize, InnerSize);
		AddPlate(Line[Index] - Next * Middle, Next, Dir, InnerSize, InnerSize);
		for (const double Sign : { -1.0, 1.0 }) { AddPlate(Line[Index] + Third * (Middle * Sign), Third, Dir, InnerSize + WallThickness * 2.0, InnerSize + WallThickness * 2.0); }
	}
	Duct->AddInstances(Walls, false, true);
}

void AEnemyCrawlPassage::PlaceCovers()
{
	UStaticMesh* Mesh = bHasCovers && !FindProblem() ? CoverMesh.LoadSynchronous() : nullptr;
	const TArray<FVector> Line = GetLine(true);
	for (const bool bEnd : { false, true })
	{
		UStaticMeshComponent* Cover = bEnd ? EndCover : StartCover;
		Cover->SetStaticMesh(Mesh);
		Cover->SetCollisionEnabled(Mesh ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (!Mesh) { continue; }
		const FVector Mouth = bEnd ? Line.Last() : Line[0];
		const FVector Out = bEnd ? (Line.Last() - Line[Line.Num() - 2]).GetSafeNormal() : (Line[0] - Line[1]).GetSafeNormal();
		// The thinnest side of the mesh looks out, the others fill the opening.
		const FBox Box = Mesh->GetBoundingBox();
		const FVector Size = Box.GetSize();
		const int32 Thin = Size.X <= Size.Y && Size.X <= Size.Z ? 0 : Size.Y <= Size.Z ? 1 : 2;
		FVector Scale = FVector::OneVector;
		for (int32 Axis = 0; Axis < 3; ++Axis) { if (Axis != Thin) { Scale[Axis] = (InnerSize + 6.0) / FMath::Max(Size[Axis], 1.0); } }
		const FQuat Turn = Thin == 0 ? FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).ToQuat() : Thin == 1 ? FRotationMatrix::MakeFromYZ(Out, FVector::UpVector).ToQuat() : FRotationMatrix::MakeFromZX(Out, FVector::UpVector).ToQuat();
		const FVector Center = Turn.RotateVector(Box.GetCenter() * Scale);
		Cover->SetWorldTransform(FTransform(Turn, Mouth + Out * (Size[Thin] * 0.5 + 1.0) - Center, Scale));
	}
}

void AEnemyCrawlPassage::BeginPlay()
{
	Super::BeginPlay();
	All.RemoveAll([](const TWeakObjectPtr<AEnemyCrawlPassage>& Passage) { return !Passage.IsValid(); });
	All.Add(this);

	const TCHAR* Problem = FindProblem();
	const TArray<FVector> Line = GetLine(true);
	for (int32 End = 0; End < 2 && !Problem; ++End)
	{
		const FVector Mouth = End ? Line.Last() : Line[0];
		const FVector Out = (Mouth - (End ? Line[Line.Num() - 2] : Line[1])).GetSafeNormal();
		const FVector Above = Mouth + Out * EntryDistance;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCrawlEntry), false, this);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Above, Above - FVector::UpVector * DeepestFloor, FCollisionObjectQueryParams(ECC_WorldStatic), Params) || Hit.bStartPenetrating) { Problem = TEXT("no floor in front of an opening"); }
		else { Entries[End] = Hit.ImpactPoint; }
	}
	if (Problem)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("[%s] cannot be used: %s"), *GetName(), Problem);
		return;
	}
	bUsable = true;
	NavLink = NewObject<UTraversalLinkComponent>(this, NAME_None, RF_Transient);
	NavLink->Setup(GetActorTransform(), Entries[0], Entries[1], ENavLinkDirection::BothWays, UNavArea_CrawlPassage::StaticClass());
	NavLink->RegisterComponent();
}

void AEnemyCrawlPassage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bUsable = false;
	All.Remove(this);
	Super::EndPlay(EndPlayReason);
}

bool AEnemyCrawlPassage::IsInside(const FVector& Place) const
{
	const TArray<FVector> Line = GetLine(true);
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector Way = Line[Index] - Line[Index - 1];
		const double Along = FVector::DotProduct(Place - Line[Index - 1], Way) / FMath::Max(Way.SizeSquared(), 1.0);
		if (Along >= 0.0 && Along <= 1.0 && FVector::Dist(Place, Line[Index - 1] + Way * Along) <= InnerSize * 0.72) { return true; }
	}
	return false;
}

bool AEnemyCrawlPassage::Reserve(AEnemyBase* Enemy)
{
	if (!bUsable || (User.IsValid() && User != Enemy)) { return false; }
	User = Enemy;
	return true;
}

void AEnemyCrawlPassage::Release(const AEnemyBase* Enemy)
{
	if (User == Enemy) { User.Reset(); }
}

UStaticMeshComponent* AEnemyCrawlPassage::GetCover(bool bEnd) const
{
	UStaticMeshComponent* Cover = bEnd ? EndCover : StartCover;
	return Cover->GetStaticMesh() && !bCoverOff[bEnd ? 1 : 0] ? Cover : nullptr;
}

void AEnemyCrawlPassage::OpenCover(bool bEnd)
{
	UStaticMeshComponent* Cover = GetCover(bEnd);
	if (!Cover) { return; }
	bCoverOff[bEnd ? 1 : 0] = true;
	const TArray<FVector> Line = GetLine(!bEnd);
	const FVector Out = (Line[0] - Line[1]).GetSafeNormal();
	const UGameInstance* GameInstance = GetGameInstance();
	if (UGameAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr) { Audio->PlaySoundAtLocation(ESoundID::Enemy_VentCover, Cover->Bounds.Origin); }
	Cover->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Cover->SetCollisionProfileName(TEXT("PhysicsActor"));
	// Bodies neither trip over it nor kick it round.
	Cover->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Cover->SetSimulatePhysics(true);
	Cover->AddImpulse(Out * 220.0 + FVector::UpVector * 60.0, NAME_None, true);
	Cover->AddAngularImpulseInDegrees(FVector::CrossProduct(FVector::UpVector, Out) * 120.0, NAME_None, true);
}
