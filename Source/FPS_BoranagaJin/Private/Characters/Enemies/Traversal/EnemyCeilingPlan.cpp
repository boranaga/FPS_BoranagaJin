// Ways over the ceiling (Docs/EnemyTraversal_Design.md 5.5, 16): up a wall, along the ceiling with one bend at most, down a wall.

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemySurfaceTools.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/** The widest way round a corner that is not empty, and the least it climbs before. */
	constexpr float WidestCorner = 100.f;
	constexpr float LeastClimb = 60.f;
	/** Without anything to hold on to. The body is about 190 long. */
	constexpr float LongestCeilingGap = 60.f;
	/** The wall it comes down is at most this far from the goal. */
	constexpr float LandingReach = 400.f;
	constexpr int32 WallDirections = 16;
	constexpr int32 MostWayTries = 64;
	/** The nearest ones of each end. */
	constexpr int32 MostWalls = 4;
	/** The two ends of the ceiling are the same one. */
	constexpr float CeilingStep = 15.f;
}

const TCHAR* UEnemyTraversalComponent::FindCeilingWalls(const FVector& Start, TArray<FEnemyWallSpot>& OutSpots) const
{
	using namespace EnemySurface;
	const FEnemyTraversalSettings& Settings = GetSettings();
	const float Half = GetStandingHalfHeight();
	const TCHAR* Problem = TEXT("no wall there");
	int32 Best = 0;
	const auto Fail = [&](int32 Step, const TCHAR* Text) { if (Step >= Best) { Best = Step; Problem = Text; } };
	for (int32 Index = 0; Index < WallDirections; ++Index)
	{
		FEnemyWallSpot Spot;
		if (const TCHAR* Text = FindWall(Start, FRotator(0.f, Index * 360.f / WallDirections, 0.f).Vector(), Settings.CeilingMaxHeight - Half, Spot)) { Fail(1, Text); continue; }
		const float Height = Spot.Foot.Z + Spot.Ceiling - Spot.FloorZ;
		if (Spot.Ceiling <= 0.f || Height > Settings.CeilingMaxHeight + 3.f) { Fail(2, TEXT("ceiling too high")); continue; }
		if (Height < Settings.CeilingMinHeight - 3.f) { Fail(2, TEXT("ceiling too low")); continue; }
		if (!Spot.bGoodCeiling) { Fail(3, TEXT("the ceiling moves, breaks or is not level")); continue; }
		Spot.Cut = FMath::Max(0.f, FMath::CeilToFloat((Spot.Ceiling - ReachAhead - Spot.Free) / 20.f) * 20.f);
		if (Spot.Cut > WidestCorner || (Spot.Cut > 0.f && Spot.Ceiling - ReachAhead - Spot.Cut < LeastClimb)) { Fail(4, TEXT("the wall is not free up to the ceiling")); continue; }
		// The same place on the wall in two directions.
		if (!OutSpots.ContainsByPredicate([&](const FEnemyWallSpot& Other) { return FVector::Dist(Other.Foot, Spot.Foot) < 40.f; })) { OutSpots.Add(Spot); }
	}
	OutSpots.Sort([&](const FEnemyWallSpot& A, const FEnemyWallSpot& B) { return FVector::DistSquared(A.Foot, Start) < FVector::DistSquared(B.Foot, Start); });
	// Different places first: spots close together are blocked by the same things.
	TArray<FEnemyWallSpot> Rest;
	for (int32 Index = 1; Index < OutSpots.Num();)
	{
		bool bClose = false;
		for (int32 Other = 0; Other < Index; ++Other) { bClose |= FVector::Dist2D(OutSpots[Other].Foot, OutSpots[Index].Foot) < 120.f; }
		if (bClose) { Rest.Add(OutSpots[Index]); OutSpots.RemoveAt(Index); }
		else { ++Index; }
	}
	OutSpots.Append(Rest);
	if (OutSpots.Num() > MostWalls) { OutSpots.SetNum(MostWalls); }
	return OutSpots.IsEmpty() ? Problem : nullptr;
}

bool UEnemyTraversalComponent::IsCeilingWayClear(const FVector& From, const FVector& To) const
{
	using namespace EnemySurface;
	const UEnemyMovementComponent* Movement = GetMovement();
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	if (!Movement->IsWayClear(From, To, nullptr, true, Radius, 1.f)) { return false; }
	const float Length = FVector::Dist(From, To);
	const FVector Ahead = Length > 1.f ? (To - From) / Length : FVector::ForwardVector;
	const int32 Pieces = FMath::Max(1, FMath::CeilToInt(Length / 20.f));
	float Gap = 0.f;
	for (int32 Index = 0; Index <= Pieces; ++Index)
	{
		if (HasCeilingAt(FMath::Lerp(From, To, static_cast<float>(Index) / Pieces), Ahead)) { Gap = 0.f; }
		else if ((Gap += Length / Pieces) >= LongestCeilingGap || Length <= 1.f) { return false; }
	}
	return true;
}

bool UEnemyTraversalComponent::HasCeilingAt(const FVector& Place, const FVector& Ahead) const
{
	using namespace EnemySurface;
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCeiling), false, Enemy);
	FCollisionResponseParams Responses;
	GetMovement()->InitCollisionParams(Params, Responses);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	const float Reach = Capsule->GetScaledCapsuleRadius() + SurfaceGap + HandDepth + CeilingDrops[UE_ARRAY_COUNT(CeilingDrops) - 1];
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Ahead) * 30.0;
	for (const float Across : { -1.f, 1.f })
	{
		FHitResult Hit;
		const FVector From = Place + Side * Across;
		if (GetWorld()->LineTraceSingleByChannel(Hit, From, From + FVector::UpVector * Reach, Capsule->GetCollisionObjectType(), Params, Responses) && !Hit.bStartPenetrating && IsGoodCeiling(Hit.GetComponent())) { return true; }
	}
	return false;
}

bool UEnemyTraversalComponent::HangsOnCeiling() const
{
	const FVector Ahead = SurfaceFrame.GetForwardVector().GetSafeNormal2D();
	for (const float Along : { 0.f, 60.f, -60.f })
	{
		if (HasCeilingAt(Enemy->GetActorLocation() + Ahead * Along, Ahead)) { return true; }
	}
	return false;
}

bool UEnemyTraversalComponent::FindCeilingWay(const FVector& From, const FVector& To, const FVector& Along, TArray<FVector>& OutWay, int32& InOutTries) const
{
	const auto Try = [&](std::initializer_list<FVector> Places)
	{
		if (++InOutTries > MostWayTries) { return false; }
		OutWay = Places;
		for (int32 Index = 1; Index < OutWay.Num(); ++Index)
		{
			if (!IsCeilingWayClear(OutWay[Index - 1], OutWay[Index])) { return false; }
		}
		return true;
	};
	if (Try({ From, To })) { return true; }
	if (FVector::Dist2D(From, To) < 40.f) { return false; }
	// One bend: at a corner of the box between the two, then beside the middle of the way.
	const FVector Delta = To - From, Part = Along * FVector::DotProduct(Delta, Along);
	if (FMath::Min(Part.Size(), (Delta - Part).Size()) > 40.f && (Try({ From, From + Part, To }) || Try({ From, To - Part, To }))) { return true; }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Delta.GetSafeNormal2D());
	for (const float Aside : { 120.f, -120.f, 260.f, -260.f })
	{
		if (Try({ From, (From + To) * 0.5 + Side * Aside, To })) { return true; }
	}
	return false;
}

const TCHAR* UEnemyTraversalComponent::MakeCeilingPlan(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	if (GetPathMode() == EEnemySurfacePathMode::FreeCrawl)
	{
		const TCHAR* Problem = MakeFreePlan(Goal, HoldTime, KeepAwayFrom, OutPlan);
		if (!Problem) { return nullptr; }
		UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] No free way over the ceiling: %s"), *GetNameSafe(Enemy), Problem);
	}
	const float Half = GetStandingHalfHeight(), Distance = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + SurfaceGap;
	const FVector Up = FVector::UpVector;
	const FVector Start = Enemy->GetActorLocation() + Up * FeetClearance;
	const bool bComesBack = HoldTime > 0.f;

	TArray<FEnemyWallSpot> Ups, Downs;
	if (const TCHAR* Problem = FindCeilingWalls(Start, Ups)) { return Problem; }
	if (!bComesBack)
	{
		if (FindCeilingWalls(Goal + Up * (Half + FeetClearance), Downs)) { return TEXT("no wall to come down near the goal"); }
		Downs.RemoveAll([&](const FEnemyWallSpot& Spot) { return FVector::Dist2D(Spot.Foot, Goal) > LandingReach || (KeepAwayFrom && FVector::Dist2D(Spot.Foot + Spot.Out * 126.f, *KeepAwayFrom) < 200.f); });
		if (Downs.IsEmpty()) { return TEXT("no wall to come down near the goal"); }
	}

	const TCHAR* Problem = TEXT("something is in the way on the ceiling");
	int32 Tries = 0;
	for (const FEnemyWallSpot& From : Ups)
	{
		FEnemyTraversalPlan Mount;
		if (const TCHAR* Text = AddMount(From, Start, Mount)) { Problem = Text; continue; }
		for (int32 Index = 0; Index < (bComesBack ? 1 : Downs.Num()); ++Index)
		{
			const FEnemyWallSpot& To = bComesBack ? From : Downs[Index];
			const float FromCeiling = From.Foot.Z + From.Ceiling, ToCeiling = To.Foot.Z + To.Ceiling;
			if (FMath::Abs(FromCeiling - ToCeiling) > CeilingStep) { continue; }
			for (const float Lower : CeilingDrops)
			{
				if (Tries >= MostWayTries) { return Problem; }
				const float Height = FMath::Min(FromCeiling, ToCeiling) - Distance - Lower;
				const auto AtWall = [&](const FEnemyWallSpot& Spot) { return FVector(Spot.Foot.X, Spot.Foot.Y, Height + Distance - ReachAhead - Spot.Cut); };
				const auto AtCeiling = [&](const FEnemyWallSpot& Spot) { return FVector(Spot.Foot.X, Spot.Foot.Y, Height) + Spot.Out * (ReachAhead - Distance + Spot.Cut); };
				const FVector Last = bComesBack ? FVector(Goal.X, Goal.Y, Height) : AtCeiling(To);
				TArray<FVector> Way;
				if (!FindCeilingWay(AtCeiling(From), Last, From.Out, Way, Tries)) { continue; }
				if (bComesBack) { for (int32 Back = Way.Num() - 2; Back >= 0; --Back) { Way.Add(FVector(Way[Back])); } }

				FEnemyTraversalPlan Whole = Mount;
				FEnemyCrawlState State;
				State.At = { Whole.Segments.Last().End, From.Out, false, From.Surface };
				State.Yaw = (-From.Out).Rotation().Yaw;
				AddCrawl(Whole, State, { AtWall(From), From.Out, false, From.Surface });
				for (int32 Stop = 0; Stop < Way.Num(); ++Stop)
				{
					AddCrawl(Whole, State, { Way[Stop], -Up, true });
					if (bComesBack && Stop == Way.Num() / 2) { AddHold(Whole, State, HoldTime); }
				}
				// Head first down the other wall.
				AddCrawl(Whole, State, { AtWall(To), To.Out, false, To.Surface });
				if (const TCHAR* Text = AddDismount(To, AtWall(To), Whole)) { Problem = Text; break; }

				bool bClear = true;
				for (const FEnemyTraversalSegment& Segment : Whole.Segments) { bClear = bClear && (Segment.bOnCeiling || IsSegmentClear(Segment, true)); }
				if (!bClear)
				{
					Problem = TEXT("something is in the way on the wall");
					continue;
				}
				Whole.Type = EEnemyTraversalType::Surface;
				Whole.bCeiling = true;
				Whole.Support = From.Surface->GetOwner();
				Whole.Surface = From.Surface;
				OutPlan = MoveTemp(Whole);
				return nullptr;
			}
		}
	}
	return Problem;
}

const TCHAR* UEnemyTraversalComponent::StartCeiling(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom)
{
	const UEnemyMovementComponent* Movement = GetMovement();
	if (IsHanging() || !Movement || !Movement->IsMovingOnGround() || !StandUp()) { return TEXT("not on its feet"); }
	FEnemyTraversalPlan NewPlan;
	if (const TCHAR* Problem = MakeCeilingPlan(Goal, HoldTime, KeepAwayFrom, NewPlan))
	{
		UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] finds no way over the ceiling: %s"), *GetNameSafe(Enemy), Problem);
		return Problem;
	}
	SurfaceTravel = 0.f;
	Begin(MoveTemp(NewPlan));
	return nullptr;
}

bool UEnemyTraversalComponent::IsOnCeiling() const
{
	return IsOnSurface() && Plan.bCeiling && Plan.Segments.IsValidIndex(SegmentIndex) && Plan.Segments[SegmentIndex].bOnCeiling;
}

bool UEnemyTraversalComponent::IsHoldingStill() const
{
	return bMoving && Plan.Segments.IsValidIndex(SegmentIndex) && Plan.Segments[SegmentIndex].bHolds;
}

void UEnemyTraversalComponent::EndHold()
{
	if (IsHoldingStill()) { Plan.Segments[SegmentIndex].Duration = 0.05f; }
}

void UEnemyTraversalComponent::DropTo(const FVector& Feet, float Yaw)
{
	if (!bMoving) { return; }
	// The mesh keeps its place while the body turns and gets its height back.
	const FTransform Mesh = Enemy->GetMesh()->GetComponentTransform();
	Enemy->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	Enemy->GetMesh()->SetWorldLocationAndRotation(Mesh.GetLocation(), Mesh.GetRotation());
	Drop(EEnemyTraversalEnd::LetGo);
	if (!bFalling) { return; }
	UEnemyMovementComponent* Movement = GetMovement();
	const FVector Place = Enemy->GetActorLocation();
	const float Fall = Place.Z - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Feet.Z;
	const FVector Aside = FVector(Feet.X - Place.X, Feet.Y - Place.Y, 0.0);
	if (Fall < 20.f || !Movement->IsWayClear(Place, Place + Aside, nullptr, true)) { return; }
	const float Time = FMath::Sqrt(2.f * Fall / FMath::Max(1.f, -Movement->GetGravityZ()));
	Movement->Velocity = (Aside / Time).GetClampedToMaxSize(350.0);
}

static FAutoConsoleCommandWithWorldAndArgs GClimbCeilingCommand(
	TEXT("ai.Enemy.ClimbCeiling"),
	TEXT("The nearest Enemy climbs up a wall to the ceiling above the player, waits there and comes back. 0 s: comes down a wall near the player instead. [seconds = 4]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Player = Controller ? Controller->GetPawn() : nullptr;
		if (!Player) { return; }
		AEnemyBase* Nearest = nullptr;
		for (TActorIterator<AEnemyBase> It(World); It; ++It)
		{
			if (!It->IsDead() && (!Nearest || It->GetDistanceTo(Player) < Nearest->GetDistanceTo(Player))) { Nearest = *It; }
		}
		if (!Nearest) { return; }
		const float Hold = Args.IsValidIndex(0) ? FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 60.f) : 4.f;
		const TCHAR* Problem = Nearest->GetStateMachineComponent()->StartCeiling(Player->GetNavAgentLocation(), Hold, true);
		UE_LOG(LogEnemyAI, Display, TEXT("[%s] ceiling: %s"), *Nearest->GetName(), Problem ? Problem : TEXT("on the way"));
	}), ECVF_Cheat);
