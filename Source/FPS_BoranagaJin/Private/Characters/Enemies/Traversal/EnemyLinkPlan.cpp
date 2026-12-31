// The way of an Enemy onto a box, over a wall and across a gap (Docs/EnemyTraversal_Design.md 5.2, 5.3).

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"

namespace
{
	/** The feet stay this far above a floor they slide over. */
	constexpr float LinkClearance = 3.f;
	/** Between the body and the wall it climbs. */
	constexpr float WallGap = 4.f;
	constexpr float ApproachSpeed = 200.f;
	constexpr float AcrossSpeed = 260.f;
	constexpr float LongestMantle = 400.f;
	constexpr float LinkTurnSpeed = 420.f;
	constexpr float ComfortableJumpSpeed = 700.f;

	FEnemyTraversalSegment& AddPiece(FEnemyTraversalPlan& Plan, const FVector& Start, const FVector& End, float Duration, float Yaw)
	{
		FEnemyTraversalSegment& Segment = Plan.Segments.AddDefaulted_GetRef();
		Segment.Start = Start;
		Segment.End = End;
		Segment.StartYaw = Segment.EndYaw = Yaw;
		Segment.StartGrip = Segment.EndGrip = 0.f;
		Segment.Duration = FMath::Max(Duration, 0.05f);
		return Segment;
	}

	/** Turns to the direction of the way. */
	void TurnTo(FEnemyTraversalSegment& Segment, float FromYaw)
	{
		const float Turn = FRotator::NormalizeAxis(Segment.EndYaw - FromYaw);
		Segment.StartYaw = Segment.EndYaw - Turn;
		Segment.Duration = FMath::Max(Segment.Duration, FMath::Abs(Turn) / LinkTurnSpeed);
	}
}

FVector FEnemyTraversalSegment::GetPlace(float Alpha) const
{
	FVector Place = FMath::Lerp(Start, End, Alpha);
	if (bBallistic) { Place.Z += 0.5 * Gravity * FMath::Square(Duration) * Alpha * (1.f - Alpha); }
	return Place;
}

bool UEnemyTraversalComponent::IsSegmentClear(const FEnemyTraversalSegment& Segment, bool bIgnorePawns) const
{
	const UEnemyMovementComponent* Movement = GetMovement();
	const AActor* Ignored = bMoving && Plan.Type == EEnemyTraversalType::Ladder ? Plan.Support.Get() : nullptr;
	const float HalfHeight = Segment.bSmallBody ? Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() : GetStandingHalfHeight();
	const int32 Pieces = Segment.bBallistic ? 10 : 1;
	for (int32 Index = 0; Index < Pieces; ++Index)
	{
		if (!Movement->IsWayClear(Segment.GetPlace(static_cast<float>(Index) / Pieces), Segment.GetPlace(static_cast<float>(Index + 1) / Pieces), Ignored, bIgnorePawns, HalfHeight, Segment.Margin)) { return false; }
	}
	return true;
}

bool UEnemyTraversalComponent::StartLink(AEnemyTraversalLink* Link, bool bForward)
{
	const UEnemyMovementComponent* Movement = GetMovement();
	if (IsHanging() || !IsValid(Link) || !Link->IsUsable() || !Movement || !Movement->IsMovingOnGround() || !StandUp()) { return false; }
	const float HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Start = Enemy->GetActorLocation() + FVector::UpVector * LinkClearance;
	const bool bJump = Link->GetLinkType() == EEnemyTraversalLinkType::Jump;

	FEnemyTraversalPlan NewPlan;
	NewPlan.Type = bJump ? EEnemyTraversalType::Jump : EEnemyTraversalType::Mantle;
	NewPlan.Support = Link;
	const TCHAR* Problem = nullptr;
	if (FVector::Dist2D(Link->GetPlace(!bForward), Start) > 150.f || FMath::Abs(Link->GetPlace(!bForward).Z + HalfHeight - Start.Z) > 80.f) { Problem = TEXT("the Enemy is not at the start"); }
	else if (!Movement->FindFloorAt(Link->GetPlace(bForward), 45.f, nullptr, NewPlan.ExitLocation)) { Problem = TEXT("no floor at the end"); }
	else
	{
		const FVector End = NewPlan.ExitLocation + FVector::UpVector * (HalfHeight + LinkClearance);
		NewPlan.bUp = End.Z > Start.Z;
		Problem = bJump ? MakeJumpPlan(Start, End, NewPlan) : MakeMantlePlan(Start, End, NewPlan);
	}
	if (Problem)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("[%s] cannot use %s %s: %s"), *GetNameSafe(Enemy), *Link->GetName(), bForward ? TEXT("forward") : TEXT("backward"), Problem);
		return false;
	}
	Begin(MoveTemp(NewPlan));
	return true;
}

const TCHAR* UEnemyTraversalComponent::MakeMantlePlan(const FVector& Start, const FVector& End, FEnemyTraversalPlan& OutPlan) const
{
	const FEnemyTraversalSettings& Settings = GetSettings();
	const UEnemyMovementComponent* Movement = GetMovement();
	const float Yaw = (End - Start).Rotation().Yaw;
	const FVector Direction = (End - Start).GetSafeNormal2D();
	const float Distance = FVector::Dist2D(Start, End);
	if (Distance < 30.f || Distance > LongestMantle) { return TEXT("the places are too close or too far apart"); }

	// Up to the wall in front of it, and on the other side from the wall behind it. No wall: the edge is below it.
	const auto GetFree = [&](const FVector& From, const FVector& Way) { return FMath::Max(0.f, Movement->GetFreeDistance(From, From + Way * Distance) - WallGap); };
	const float Near = GetFree(Start, Direction);
	const float Far = FMath::Min(GetFree(End, -Direction), Distance);
	const bool bWallAhead = Near < Distance - WallGap - 1.f, bWallBehind = Far < Distance - WallGap - 1.f;
	if (!bWallAhead && !bWallBehind) { return TEXT("nothing to climb over"); }
	const FVector Foot = bWallAhead ? Start + Direction * Near : Start;
	const FVector Down = bWallBehind ? End - Direction * Far : End;

	// The lowest height that leads across.
	const float Lowest = FMath::Max(Start.Z, End.Z);
	const float Highest = FMath::Min(Start.Z, End.Z) + Settings.MantleMaxHeight + LinkClearance + 1.f;
	float Height = Lowest;
	const auto At = [&](const FVector& Place) { return FVector(Place.X, Place.Y, Height); };
	for (; Height <= Highest; Height += 5.f)
	{
		if (Movement->IsWayClear(At(Foot), At(Down), nullptr, true)) { break; }
	}
	if (Height > Highest) { return TEXT("too high, or no room above it"); }

	const float Rise = Height - Start.Z, Fall = Height - End.Z;
	FEnemyTraversalSegment& Approach = AddPiece(OutPlan, Start, Foot, FVector::Dist(Start, Foot) / ApproachSpeed, Yaw);
	TurnTo(Approach, Enemy->GetActorRotation().Yaw);
	Approach.EndGrip = bWallAhead ? 1.f : 0.f;
	if (bWallAhead)
	{
		OutPlan.bHasEdge = true;
		OutPlan.Edge = Foot + Direction * (Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + WallGap);
		OutPlan.Edge.Z = Height - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	if (Rise > 1.f)
	{
		FEnemyTraversalSegment& Lift = AddPiece(OutPlan, Foot, At(Foot), FMath::GetMappedRangeValueClamped(FVector2f(45.f, 200.f), FVector2f(0.35f, 0.75f), Rise), Yaw);
		Lift.StartGrip = Lift.EndGrip = 1.f;
	}
	const float Across = FVector::Dist(At(Foot), At(Down));
	if (Across > 1.f)
	{
		FEnemyTraversalSegment& Over = AddPiece(OutPlan, At(Foot), At(Down), Across / AcrossSpeed, Yaw);
		Over.StartGrip = bWallAhead ? 1.f : 0.f;
	}
	if (Fall > 1.f)
	{
		const FVector Floor(Down.X, Down.Y, End.Z);
		FEnemyTraversalSegment& Lower = AddPiece(OutPlan, At(Down), Floor, FMath::Sqrt(2.f * Fall / FEnemyTraversalSegment::Gravity), Yaw);
		Lower.bBallistic = Lower.bLands = Fall > 30.f;
		if (!Lower.bBallistic) { Lower.Duration = 0.15f; }
	}
	OutPlan.ExitLocation = FVector(Down.X, Down.Y, OutPlan.ExitLocation.Z);
	for (const FEnemyTraversalSegment& Segment : OutPlan.Segments)
	{
		if (!IsSegmentClear(Segment, true)) { return TEXT("something is in the way"); }
	}
	return nullptr;
}

const TCHAR* UEnemyTraversalComponent::MakeJumpPlan(const FVector& Start, const FVector& End, FEnemyTraversalPlan& OutPlan) const
{
	const FEnemyTraversalSettings& Settings = GetSettings();
	const float Distance = FVector::Dist2D(Start, End), Drop = Start.Z - End.Z;
	if (Distance < 30.f || Distance > Settings.JumpMaxDistance + 50.f) { return TEXT("too close or too far for a jump"); } // The Enemy stands a little beside the start.
	if (Drop > Settings.JumpMaxDrop || -Drop > Settings.JumpMaxRise) { return TEXT("too deep or too high for a jump"); }
	const float Yaw = (End - Start).Rotation().Yaw;

	FEnemyTraversalSegment& Crouch = AddPiece(OutPlan, Start, Start, Settings.JumpWindUp, Yaw);
	TurnTo(Crouch, Enemy->GetActorRotation().Yaw);
	Crouch.bCrouches = true;
	const int32 Air = OutPlan.Segments.Num();
	FEnemyTraversalSegment& Flight = AddPiece(OutPlan, Start, End, 1.f, Yaw);
	Flight.bBallistic = Flight.bLands = true;

	// The flattest arc with room for the body that is not too fast. The high ones lead over a railing. Under a low ceiling a faster one.
	bool bFound = false;
	int32 Tries = 0;
	for (const float Apex : { 25.f, 40.f, 55.f, 80.f, 110.f, 130.f, 40.f, 25.f, 10.f })
	{
		++Tries;
		const float Up = FMath::Max(0.f, -Drop) + Apex;
		Flight.Duration = FMath::Sqrt(2.f * Up / FEnemyTraversalSegment::Gravity) + FMath::Sqrt(2.f * (Up + Drop) / FEnemyTraversalSegment::Gravity);
		if ((Tries > 6 || Distance / Flight.Duration <= ComfortableJumpSpeed) && IsSegmentClear(OutPlan.Segments[Air], true)) { bFound = true; break; }
	}
	if (!bFound) { return TEXT("no room for the arc"); }

	FEnemyTraversalSegment& Recovery = AddPiece(OutPlan, End, End, Settings.JumpRecovery, Yaw);
	Recovery.bCrouches = true;
	return nullptr;
}
