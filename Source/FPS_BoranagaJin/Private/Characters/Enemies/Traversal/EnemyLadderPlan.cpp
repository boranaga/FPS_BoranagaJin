// The way of an Enemy over a ladder (Docs/EnemyTraversal_Design.md 5.1).

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Characters/Player/PlayerMovementData.h"
#include "Components/CapsuleComponent.h"
#include "Objects/DestructibleLadder.h"

namespace
{
	/** The feet stay this far above a floor they slide over. */
	constexpr float FloorClearance = 3.f;
	constexpr float MountSpeed = 110.f;
	constexpr float ExitSpeed = 130.f;

	void AddMove(FEnemyTraversalPlan& Plan, const FVector& Start, const FVector& End, const FVector& Normal, float Speed, float StartYaw, float EndYaw,
		int32 Rung, float StartGrip, float EndGrip)
	{
		FEnemyTraversalSegment& Segment = Plan.Segments.AddDefaulted_GetRef();
		Segment.Start = Start;
		Segment.End = End;
		Segment.SurfaceNormal = Normal;
		Segment.StartYaw = StartYaw;
		Segment.EndYaw = StartYaw + FRotator::NormalizeAxis(EndYaw - StartYaw);
		Segment.Rung = Rung;
		Segment.StartGrip = StartGrip;
		Segment.EndGrip = EndGrip;
		Segment.Duration = FMath::Max3(0.15f, static_cast<float>(FVector::Dist(Start, End)) / Speed, FMath::Abs(Segment.EndYaw - StartYaw) / 240.f);
	}
}

const FPlayerLadderSettings& UEnemyTraversalComponent::GetRhythm()
{
	static const FPlayerLadderSettings Rhythm = []
	{
		FPlayerLadderSettings Settings;
		Settings.UpperHandHeight = 225.f; // The body is 240 cm high.
		return Settings;
	}();
	return Rhythm;
}

bool UEnemyTraversalComponent::AddClimb(const ADestructibleLadder& Ladder, int32 FromRung, bool bUp, float Speed, FEnemyTraversalPlan& OutPlan) const
{
	const UEnemyMovementComponent* Movement = GetMovement();
	const FLadderGeometry Geometry = Ladder.GetGeometry();
	const FTransform Transform = Ladder.GetLadderTransform();
	const float HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float StandOff = FMath::Max(GetSettings().LadderStandOff, Radius + 5.f);
	const float Yaw = Ladder.GetActorRotation().Yaw;
	const FVector Out = -Transform.GetUnitAxis(EAxis::X);
	const FVector Up = FVector::UpVector;
	const auto GetCenter = [&](float Height) { return Transform.TransformPosition(FVector(-StandOff, 0.0, Height)) + Up * HalfHeight; };

	OutPlan.bUp = bUp;
	const int32 Highest = Geometry.GetHighestBodyRung(GetRhythm());
	const int32 Last = bUp ? Highest : 0;
	const int32 Step = bUp ? 1 : -1;
	for (int32 Rung = FromRung; Rung != Last; Rung += Step)
	{
		FEnemyTraversalSegment& Segment = OutPlan.Segments.AddDefaulted_GetRef();
		Segment.Start = GetCenter(Geometry.GetRungHeight(Rung));
		Segment.End = GetCenter(Geometry.GetRungHeight(Rung + Step));
		Segment.SurfaceNormal = Out;
		Segment.Duration = Geometry.RungSpacing / FMath::Max(Speed, 1.f);
		Segment.StartYaw = Segment.EndYaw = Yaw;
		Segment.Rung = Rung;
		Segment.RungStep = Step;
		Segment.bStartsOnRung = true;
	}

	const FVector End = GetCenter(Geometry.GetRungHeight(Last));
	if (bUp)
	{
		if (!Ladder.HasTopExit()) { return false; }
		// The real floor behind the ladder may be a little higher or lower than the last rung.
		const float Behind = FMath::Max(Ladder.GetTopExitDistance(), Radius + 15.f);
		if (!Movement->FindFloorAt(Transform.TransformPosition(FVector(Behind, 0.0, Geometry.GetTopHeight())), 45.f, &Ladder, OutPlan.ExitLocation)) { return false; }
		const FVector Exit = OutPlan.ExitLocation + Up * (HalfHeight + FloorClearance);
		const FVector Corner(End.X, End.Y, FMath::Max(End.Z, Exit.Z));
		AddMove(OutPlan, End, Corner, Out, ExitSpeed, Yaw, Yaw, Last, 1.f, 1.f);
		OutPlan.Segments.Last().bStartsOnRung = true;
		AddMove(OutPlan, Corner, Exit, Up, ExitSpeed, Yaw, Yaw, Last, 0.6f, 0.f);
		return true;
	}
	if (!Movement->FindFloorAt(Transform.TransformPosition(FVector(-StandOff, 0.0, 0.0)), 45.f, &Ladder, OutPlan.ExitLocation)) { return false; }
	AddMove(OutPlan, End, OutPlan.ExitLocation + Up * (HalfHeight + FloorClearance), Out, MountSpeed, Yaw, Yaw, Last, 1.f, 0.f);
	OutPlan.Segments.Last().bStartsOnRung = true;
	return true;
}

bool UEnemyTraversalComponent::MakeLadderPlan(const ADestructibleLadder& Ladder, bool bUp, float Speed, FEnemyTraversalPlan& OutPlan) const
{
	const UEnemyMovementComponent* Movement = GetMovement();
	if (!Movement || !Ladder.IsClimbable() || !Ladder.HasTopExit()) { return false; }
	const FLadderGeometry Geometry = Ladder.GetGeometry();
	const FTransform Transform = Ladder.GetLadderTransform();
	const float HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float StandOff = FMath::Max(GetSettings().LadderStandOff, Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.f);
	const FVector Out = -Transform.GetUnitAxis(EAxis::X);
	const FVector Start = Enemy->GetActorLocation() + FVector::UpVector * FloorClearance;
	const float StartYaw = Enemy->GetActorRotation().Yaw;
	const float Yaw = Ladder.GetActorRotation().Yaw;

	OutPlan = FEnemyTraversalPlan();
	OutPlan.Type = EEnemyTraversalType::Ladder;
	OutPlan.Support = const_cast<ADestructibleLadder*>(&Ladder);
	const int32 First = bUp ? 0 : Geometry.GetHighestBodyRung(GetRhythm());
	const FVector Hold = Transform.TransformPosition(FVector(-StandOff, 0.0, Geometry.GetRungHeight(First))) + FVector::UpVector * HalfHeight;
	// It has to stand at the end it starts from.
	const FVector Feet = Transform.InverseTransformPosition(Start - FVector::UpVector * HalfHeight);
	if (FMath::Abs(Feet.Z - (bUp ? 0.f : Geometry.GetTopHeight())) > 80.f || Feet.Size2D() > 250.f) { return false; }
	if (bUp)
	{
		AddMove(OutPlan, Start, Hold, Out, MountSpeed, StartYaw, Yaw, First, 0.f, 1.f);
	}
	else
	{
		// Over the edge while it turns round, then down.
		const FVector Edge(Hold.X, Hold.Y, FMath::Max(Start.Z, Hold.Z));
		AddMove(OutPlan, Start, Edge, FVector::UpVector, ExitSpeed, StartYaw, Yaw, First, 0.f, 1.f);
		AddMove(OutPlan, Edge, Hold, Out, ExitSpeed, Yaw, Yaw, First, 1.f, 1.f);
	}
	if (!AddClimb(Ladder, First, bUp, Speed, OutPlan)) { return false; }

	// Checks the whole way before it starts, but not the people on it.
	for (const FEnemyTraversalSegment& Segment : OutPlan.Segments)
	{
		if (!Movement->IsWayClear(Segment.Start, Segment.End, &Ladder, true)) { return false; }
	}
	return true;
}
