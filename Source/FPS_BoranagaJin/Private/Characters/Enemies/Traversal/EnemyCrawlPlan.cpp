// The way of an Enemy through a vent (Docs/EnemyTraversal_Design.md 5.8). It cannot fall in there: it waits, goes on or crawls back.

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace
{
	/** Between the ball round the middle of the body and what it crawls on. */
	constexpr float CrawlGap = 4.f;
	constexpr float CrawlFloorClearance = 3.f;
	constexpr float GetDownDistance = 150.f;
	constexpr float GetDownTime = 0.55f;
	constexpr float WalkSpeed = 200.f;
	constexpr float CrawlTurnSpeed = 420.f;
	/** From this height of the opening on it climbs the wall below it. */
	constexpr float HighOpening = 220.f;
	/** The turn round a corner begins this far before it. */
	constexpr float CornerLength = 55.f;
	constexpr float CornerCut = 19.f;
	/** Stops for a moment after a hard hit. */
	constexpr float HurtPause = 0.3f;
	constexpr float StartledCooldown = 5.f;

	FQuat MakeCrawlFrame(const FVector& Ahead, const FVector& Out) { return FRotationMatrix::MakeFromXZ(Ahead, Out).ToQuat(); }
	bool IsUprightWay(const FVector& Way) { return FMath::Abs(Way.Z) > 0.7; }
}

AEnemyCrawlPassage* UEnemyTraversalComponent::GetPassage() const
{
	return Plan.Type == EEnemyTraversalType::Crawl ? Cast<AEnemyCrawlPassage>(Plan.Support.Get()) : nullptr;
}

bool UEnemyTraversalComponent::IsInPassage() const
{
	return bMoving && Plan.Type == EEnemyTraversalType::Crawl && Plan.Segments.IsValidIndex(SegmentIndex) && Plan.Segments[SegmentIndex].bInside;
}

bool UEnemyTraversalComponent::StartPassage(AEnemyCrawlPassage* Passage, bool bForward, bool bFast)
{
	const UEnemyMovementComponent* Movement = GetMovement();
	if (IsHanging() || !IsValid(Passage) || !Movement || !Movement->IsMovingOnGround() || !StandUp() || !Passage->Reserve(Enemy)) { return false; }
	for (const bool bEnd : { false, true })
	{
		if (UStaticMeshComponent* Cover = Passage->GetCover(bEnd)) { Enemy->GetCapsuleComponent()->IgnoreComponentWhenMoving(Cover, true); }
	}
	FEnemyTraversalPlan NewPlan;
	NewPlan.Type = EEnemyTraversalType::Crawl;
	NewPlan.Support = Passage;
	NewPlan.bUp = bForward;
	if (const TCHAR* Problem = MakeCrawlPlan(*Passage, bForward, bFast ? GetSettings().CrawlChaseSpeed : GetSettings().CrawlSpeed, NewPlan))
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("[%s] cannot use %s %s: %s"), *GetNameSafe(Enemy), *Passage->GetName(), bForward ? TEXT("forward") : TEXT("backward"), Problem);
		Passage->Release(Enemy);
		return false;
	}
	SurfaceTravel = 0.f;
	bCrawlsBack = false;
	HeldUntil = -BIG_NUMBER;
	Begin(MoveTemp(NewPlan));
	return true;
}

const TCHAR* UEnemyTraversalComponent::MakeCrawlPlan(const AEnemyCrawlPassage& Passage, bool bForward, float Speed, FEnemyTraversalPlan& OutPlan) const
{
	const UEnemyMovementComponent* Movement = GetMovement();
	const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = GetStandingHalfHeight();
	const float Distance = Radius + CrawlGap;
	const FVector Up = FVector::UpVector;
	const FVector Start = Enemy->GetActorLocation() + Up * CrawlFloorClearance;
	const TArray<FVector> Line = Passage.GetLine(bForward);
	const float Offset = Passage.GetInnerSize() * 0.5f - Distance;
	if (Offset < 0.f || Line.Num() < 2) { return TEXT("the passage is too narrow"); }

	// Which side of the duct it holds on to. Upright pieces: the wall ahead of it, so that it comes round the corners without rolling over.
	struct FPiece
	{
		FVector Dir;
		FVector OutStart;
		FVector OutEnd;
	};
	TArray<FPiece> Pieces;
	for (int32 Index = 1; Index < Line.Num(); ++Index) { Pieces.Add({ (Line[Index] - Line[Index - 1]).GetSafeNormal(), Up, Up }); }
	for (int32 Index = 1; Index < Pieces.Num() - 1; ++Index)
	{
		FPiece& Piece = Pieces[Index];
		if (!IsUprightWay(Piece.Dir)) { continue; }
		const double Sign = Piece.Dir.Z > 0.0 ? -1.0 : 1.0;
		Piece.OutStart = Pieces[Index - 1].Dir * Sign;
		Piece.OutEnd = Pieces[Index + 1].Dir * Sign;
	}
	TArray<FVector> Nodes;
	for (int32 Index = 0; Index < Line.Num(); ++Index)
	{
		FVector Away = Index > 0 ? Pieces[Index - 1].OutEnd : Pieces[0].OutStart;
		if (Index > 0 && Index < Pieces.Num()) { Away += FVector::VectorPlaneProject(Pieces[Index].OutStart, Away.GetSafeNormal()); }
		Nodes.Add(Line[Index] - Away * Offset);
	}

	const auto Add = [&](const FVector& From, const FVector& To, float Duration, const FQuat& FrameFrom, const FQuat& FrameTo, float CrawlFrom = 1.f, float CrawlTo = 1.f) -> FEnemyTraversalSegment&
	{
		FEnemyTraversalSegment& Segment = OutPlan.Segments.AddDefaulted_GetRef();
		Segment.Start = From;
		Segment.End = To;
		Segment.SurfaceNormal = FrameTo.GetUpVector();
		Segment.Duration = FMath::Max(Duration, 0.05f);
		Segment.StartGrip = Segment.EndGrip = 0.f;
		Segment.StartFrame = FrameFrom;
		Segment.EndFrame = FrameTo;
		Segment.StartCrawl = CrawlFrom;
		Segment.EndCrawl = CrawlTo;
		Segment.bSmallBody = true;
		Segment.Margin = 1.f;
		const auto GetYaw = [&](const FQuat& Frame)
		{
			const FVector Ahead = Frame.GetForwardVector();
			const FVector Flat = Ahead.Size2D() > 0.3 ? Ahead : Frame.GetUpVector() * (Ahead.Z > 0.0 ? -1.0 : 1.0);
			return static_cast<float>(Flat.Rotation().Yaw);
		};
		Segment.StartYaw = GetYaw(FrameFrom);
		Segment.EndYaw = Segment.StartYaw + FRotator::NormalizeAxis(GetYaw(FrameTo) - Segment.StartYaw);
		return Segment;
	};
	const auto Crawl = [&](const FVector& From, const FVector& To, const FQuat& FrameFrom, const FQuat& FrameTo) -> FEnemyTraversalSegment& { return Add(From, To, FVector::Dist(From, To) / Speed, FrameFrom, FrameTo); };

	// Everything in front of one opening. Out: away from the wall.
	struct FOpening
	{
		FVector Floor, Front, Stand, Crouched;
		FQuat Flat, Steep;
		bool bHigh = false;
	};
	const auto MeasureOpening = [&](bool bEnd, FOpening& Opening) -> const TCHAR*
	{
		const FVector Node = bEnd ? Nodes.Last() : Nodes[0];
		const FVector Out = bEnd ? Pieces.Last().Dir : -Pieces[0].Dir;
		const FVector Ahead = bEnd ? Out : -Out;
		if (!Movement->FindFloorAt(Passage.GetEntry(bEnd == bForward), 45.f, nullptr, Opening.Floor)) { return TEXT("no floor in front of an opening"); }
		Opening.Front = Node + Out * Distance;
		Opening.bHigh = Node.Z - Opening.Floor.Z >= HighOpening;
		const FVector Below(Node.X, Node.Y, Opening.Floor.Z + Distance + CrawlFloorClearance);
		Opening.Crouched = Below + Out * GetDownDistance;
		Opening.Stand = FVector(Opening.Floor.X, Opening.Floor.Y, Opening.Floor.Z + Half + CrawlFloorClearance);
		Opening.Flat = MakeCrawlFrame(Ahead, Up);
		const FVector Way = (bEnd ? Opening.Crouched - Opening.Front : Opening.Front - Opening.Crouched).GetSafeNormal();
		Opening.Steep = FMath::Abs(Way.Z) > 0.2 ? FRotationMatrix::MakeFromXZ(Way, Up).ToQuat() : Opening.Flat;
		return nullptr;
	};
	FOpening In, Exit;
	if (const TCHAR* Problem = MeasureOpening(false, In)) { return Problem; }
	if (const TCHAR* Problem = MeasureOpening(true, Exit)) { return Problem; }
	const FVector InDir = Pieces[0].Dir, OutDir = Pieces.Last().Dir;
	const FQuat Climbing = MakeCrawlFrame(Up, -InDir), Descending = MakeCrawlFrame(-Up, OutDir);
	const FQuat Upright = MakeCrawlFrame(InDir, Up);

	// Walks to the opening and turns to it.
	{
		const FVector Place = In.bHigh ? FVector(In.Front.X, In.Front.Y, In.Stand.Z) : In.Stand;
		const float Yaw = InDir.Rotation().Yaw, Turn = FRotator::NormalizeAxis(Yaw - Enemy->GetActorRotation().Yaw);
		FEnemyTraversalSegment& Approach = Add(Start, FVector(Place.X, Place.Y, FMath::Max(Place.Z, Start.Z)), FVector::Dist2D(Start, Place) / WalkSpeed, Upright, Upright, 0.f, 0.f);
		Approach.bSmallBody = false;
		Approach.Margin = -1.f;
		Approach.bEaseOut = true;
		Approach.StartYaw = Yaw - Turn;
		Approach.EndYaw = Yaw;
		Approach.Duration = FMath::Max(Approach.Duration, FMath::Abs(Turn) / CrawlTurnSpeed);
	}
	const FVector Standing = OutPlan.Segments.Last().End;
	const FVector Inside = Nodes[0] + InDir * FMath::Min(CornerLength, static_cast<float>(FVector::Dist(Nodes[0], Nodes[1]) * 0.5));
	if (In.bHigh)
	{
		// Up the wall and over the edge. The head has to stay below the upper edge.
		const FVector Held(In.Front.X, In.Front.Y, In.Floor.Z + Half + 28.f), Below = In.Front - Up * 70.0;
		const FQuat Edge = FQuat::Slerp(Climbing, In.Flat, 0.7);
		Add(Standing, Held, GetDownTime, Upright, Climbing, 0.f, 1.f).bEaseIn = true;
		if (Below.Z > Held.Z + 1.0) { Crawl(Held, Below, Climbing, Climbing); }
		const FVector From = OutPlan.Segments.Last().End;
		FEnemyTraversalSegment& Over = Crawl(From, In.Front, Climbing, Edge);
		Over.bOpensCover = true;
		Crawl(In.Front, Inside, Edge, In.Flat).bInside = true;
	}
	else
	{
		FEnemyTraversalSegment& Down = Add(Standing, In.Crouched, GetDownTime, Upright, In.Flat, 0.f, 1.f);
		Down.bEaseIn = true;
		FEnemyTraversalSegment& To = Crawl(In.Crouched, In.Front, In.Flat, In.Steep);
		To.bOpensCover = true;
		Crawl(In.Front, Inside, In.Steep, In.Flat).bInside = true;
	}

	// Along the duct.
	FVector Place = Inside;
	FQuat Frame = In.Flat;
	const auto Go = [&](const FVector& To, const FQuat& NewFrame)
	{
		if (FVector::Dist(Place, To) < 1.0) { return; }
		Crawl(Place, To, Frame, NewFrame).bInside = true;
		Place = To;
		Frame = NewFrame;
	};
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		const FPiece& Piece = Pieces[Index];
		const double Corner = FMath::Min(static_cast<double>(CornerLength), FVector::Dist(Nodes[Index], Nodes[Index + 1]) * 0.5);
		const FQuat End = MakeCrawlFrame(Piece.Dir, Piece.OutEnd);
		Go(Nodes[Index + 1] - Piece.Dir * Corner, End);
		if (Index == Pieces.Num() - 1) { break; }
		const FPiece& Next = Pieces[Index + 1];
		const FQuat After = MakeCrawlFrame(Next.Dir, Next.OutStart);
		// Flat corners are cut a little, so that the shoulders stay in the duct.
		const FVector Cut = IsUprightWay(Piece.Dir) || IsUprightWay(Next.Dir) ? FVector::ZeroVector : (Next.Dir - Piece.Dir) * CornerCut;
		Go(Nodes[Index + 1] + Cut, FQuat::Slerp(End, After, 0.5));
		Go(Nodes[Index + 1] + Next.Dir * FMath::Min(static_cast<double>(CornerLength), FVector::Dist(Nodes[Index + 1], Nodes[Index + 2]) * 0.5), After);
	}

	// And out, head first.
	if (Exit.bHigh)
	{
		const FQuat Edge = FQuat::Slerp(Exit.Flat, Descending, 0.3);
		FEnemyTraversalSegment& Over = Crawl(Place, Exit.Front, Frame, Edge);
		Over.bInside = Over.bOpensCover = true;
		const FVector Below = Exit.Front - Up * 70.0, Low(Exit.Front.X, Exit.Front.Y, Exit.Floor.Z + 135.0);
		Crawl(Exit.Front, Below, Edge, Descending);
		if (Below.Z > Low.Z + 1.0) { Crawl(Below, Low, Descending, Descending); }
		Add(OutPlan.Segments.Last().End, Exit.Crouched, 0.65f, Descending, Exit.Flat);
	}
	else
	{
		FEnemyTraversalSegment& Over = Crawl(Place, Exit.Front, Frame, Exit.Steep);
		Over.bInside = Over.bOpensCover = true;
		Crawl(Exit.Front, Exit.Crouched, Exit.Steep, Exit.Flat);
	}
	Add(Exit.Crouched, Exit.Stand, GetDownTime, Exit.Flat, Exit.Flat, 1.f, 0.f).bEaseOut = true;
	OutPlan.ExitLocation = Exit.Floor;

	for (const FEnemyTraversalSegment& Segment : OutPlan.Segments)
	{
		if (!IsSegmentClear(Segment, true)) { return Segment.bInside ? TEXT("something is in the passage") : TEXT("something is in front of an opening"); }
	}
	if (!Movement->IsWayClear(Exit.Stand, Exit.Stand, nullptr, true, Half)) { return TEXT("no room to stand in front of the exit"); }
	return nullptr;
}

void UEnemyTraversalComponent::CrawlBack()
{
	TArray<FEnemyTraversalSegment> Back;
	const int32 Last = FMath::Min(SegmentIndex, Plan.Segments.Num() - 1);
	for (int32 Index = Last; Index >= 0; --Index)
	{
		FEnemyTraversalSegment Segment = Plan.Segments[Index];
		const float Share = Index == Last ? (bSegmentStarted ? Progress : 0.f) : 1.f;
		// Walking backwards to the first place is not needed.
		if (Share <= 0.f || !Segment.bSmallBody) { continue; }
		Swap(Segment.Start, Segment.End);
		Swap(Segment.StartYaw, Segment.EndYaw);
		Swap(Segment.StartFrame, Segment.EndFrame);
		Swap(Segment.StartCrawl, Segment.EndCrawl);
		Swap(Segment.bEaseIn, Segment.bEaseOut);
		if (Index == Last)
		{
			Segment.Start = Enemy->GetActorLocation();
			Segment.StartYaw = Segment.EndYaw + FRotator::NormalizeAxis(Enemy->GetActorRotation().Yaw - Segment.EndYaw);
			Segment.StartFrame = SurfaceFrame;
			Segment.StartCrawl = SurfaceCrawl;
			Segment.Duration = FMath::Max(Segment.Duration * Share, 0.05f);
			Segment.bEaseIn = false;
			Segment.Margin = -1.f; // It may touch what stopped it.
		}
		Back.Add(Segment);
	}
	if (Back.IsEmpty()) { return; }
	Plan.Segments = MoveTemp(Back);
	Plan.ExitLocation = Plan.Segments.Last().End - FVector::UpVector * (GetStandingHalfHeight() + CrawlFloorClearance);
	SegmentIndex = 0;
	Progress = 0.f;
	bSegmentStarted = false;
	bCrawlsBack = !bCrawlsBack;
	BlockedTime = 0.f;
}

void UEnemyTraversalComponent::LeavePassageSoon()
{
	// The nearer end.
	float Ahead = 0.f, Behind = 0.f;
	for (int32 Index = 0; Index < Plan.Segments.Num(); ++Index)
	{
		const FEnemyTraversalSegment& Segment = Plan.Segments[Index];
		if (!Segment.bInside) { continue; }
		const float Share = Index < SegmentIndex ? 1.f : Index > SegmentIndex ? 0.f : Progress;
		const float Length = FVector::Dist(Segment.Start, Segment.End);
		Behind += Length * Share;
		Ahead += Length * (1.f - Share);
	}
	if (Behind >= Ahead) { return; }
	// Not in again at once.
	BlockWay(Plan.Support.Get(), StartledCooldown);
	CrawlBack();
}

bool UEnemyTraversalComponent::KeepsInPassage(EEnemyTraversalEnd Reason)
{
	if (!IsInPassage() || Reason == EEnemyTraversalEnd::SupportLost) { return false; }
	switch (Reason)
	{
	case EEnemyTraversalEnd::Damage:
		RecentDamage = 0.f;
		HoldStill(HurtPause);
		break;
	case EEnemyTraversalEnd::Startled:
		LeavePassageSoon();
		break;
	case EEnemyTraversalEnd::Blocked:
		CrawlBack();
		break;
	default:
		break;
	}
	return true;
}

void UEnemyTraversalComponent::HoldStill(float Seconds)
{
	if (GetWorld()) { HeldUntil = FMath::Max(HeldUntil, GetWorld()->GetTimeSeconds() + Seconds); }
}
