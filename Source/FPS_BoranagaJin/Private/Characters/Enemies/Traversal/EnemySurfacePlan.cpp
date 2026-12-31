// An Enemy on a wall (Docs/EnemyTraversal_Design.md 4.5, 5.5): the way up and down, the small capsule and the turned mesh.

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemySurfaceTools.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"

namespace
{
	constexpr float WalkToWallSpeed = 200.f;
	/** Less is not worth it. */
	constexpr float LowestClimb = 80.f;
	/** Middle of the body above its place on the floor where it takes hold, and where it leaves the wall head first. */
	constexpr float MountRise = 25.f;
	constexpr float DismountHeight = 135.f;
	/** The middle of the body comes out this far from the wall. */
	constexpr float DismountDistance = 150.f;
	constexpr float MountTime = 0.55f;
	constexpr float DismountTime = 0.65f;
	constexpr float StandUpTime = 0.55f;
	constexpr float BodyTurnSpeed = 420.f;
	/** The mesh is upright again this long after it let go. */
	constexpr float MeshReturnTime = 0.25f;
	/** The body along the surface, round the middle. */
	constexpr float HitBodyRadius = 42.f;
	constexpr float HitBodyHalfLength = 95.f;

	const ECollisionChannel BulletChannels[] = { ECC_GameTraceChannel1, ECC_GameTraceChannel3 }; // Projectile, PlayerProjectile
}

float FEnemyTraversalSegment::GetSurfaceAlpha(float Progress) const
{
	const float T = Progress, In = bEaseIn ? 0.f : 1.f, Out = bEaseOut ? 0.f : 1.f;
	return In * (T * T * T - 2.f * T * T + T) + (3.f - 2.f * T) * T * T + Out * (T * T * T - T * T);
}

float UEnemyTraversalComponent::GetStandingHalfHeight() const
{
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	return bSmallBody ? FullHalfHeight * Capsule->GetShapeScale() : Capsule->GetScaledCapsuleHalfHeight();
}

bool UEnemyTraversalComponent::StartWallClimb(const FVector& Direction, float Height, float HoldTime)
{
	const UEnemyMovementComponent* Movement = GetMovement();
	if (IsHanging() || !Movement || !Movement->IsMovingOnGround() || !StandUp()) { return false; }
	FEnemyTraversalPlan NewPlan;
	NewPlan.Type = EEnemyTraversalType::Surface;
	if (const TCHAR* Problem = MakeWallPlan(Direction, Height, HoldTime, NewPlan))
	{
		UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] cannot climb the wall: %s"), *GetNameSafe(Enemy), Problem);
		return false;
	}
	SurfaceTravel = 0.f;
	Begin(MoveTemp(NewPlan));
	return true;
}

const TCHAR* UEnemyTraversalComponent::FindWall(const FVector& Start, const FVector& Direction, float Height, FEnemyWallSpot& OutSpot) const
{
	using namespace EnemySurface;
	const UEnemyMovementComponent* Movement = GetMovement();
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius(), Distance = Radius + SurfaceGap;
	const FVector Up = FVector::UpVector;
	const FVector Ahead = Direction.GetSafeNormal2D();
	if (Ahead.IsZero()) { return TEXT("no direction"); }

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyWall), false, Enemy);
	FCollisionResponseParams Responses;
	Movement->InitCollisionParams(Params, Responses);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	const auto Trace = [&](FHitResult& Hit, const FVector& From, const FVector& Way) { return GetWorld()->LineTraceSingleByChannel(Hit, From, From + Way, Capsule->GetCollisionObjectType(), Params, Responses) && !Hit.bStartPenetrating; };

	FHitResult Wall;
	if (!Trace(Wall, Start, Ahead * WallSearchDistance)) { return TEXT("no wall there"); }
	if (FMath::Abs(Wall.ImpactNormal.Z) > 0.05f) { return TEXT("the wall is not upright"); }
	const FVector Out = Wall.ImpactNormal.GetSafeNormal2D();
	if (!IsGoodSurface(Wall.GetComponent())) { return TEXT("it moves or breaks"); }
	const FVector Nearest = FVector(Wall.ImpactPoint.X, Wall.ImpactPoint.Y, Start.Z) + Out * Distance;
	FVector Foot = Nearest;
	const FVector Side = FVector::CrossProduct(Up, Out);
	const auto IsEven = [&](float Above)
	{
		// Grooves and ledges are fine as long as hands and feet reach something. What stands out is found by the ball.
		for (const float Across : { -30.f, 30.f })
		{
			FHitResult Hit;
			if (!Trace(Hit, Foot + Up * Above + Side * Across, -Out * (Distance + HandDepth)) || !IsGoodSurface(Hit.GetComponent())) { return false; }
		}
		return true;
	};
	// Upwards as far as there is room for the hands above it and an even wall under them.
	const auto FindFree = [&]
	{
		float Free = 0.f;
		if (!Movement->IsWayClear(Foot, Foot, nullptr, true, Radius)) { return Free; }
		for (float Above = -60.f; Above <= Height + ReachAhead - 20.f; Above += 20.f)
		{
			if (!IsEven(Above) || (Above > 0.f && !Movement->IsWayClear(Foot + Up * (Above - 20.f), Foot + Up * Above, nullptr, true, Radius))) { break; }
			Free = Above;
		}
		return Free;
	};
	// Where the wall bulges the body keeps a little more distance. The hands still reach it.
	float Free = 0.f;
	for (const float Aside : { 0.f, 12.f, 24.f })
	{
		Foot = Nearest + Out * Aside;
		if (Free = FindFree(); Free >= LowestClimb) { break; }
	}
	// A hand needs less room than the ball: the last bit up to a ceiling.
	FHitResult Ceiling;
	const bool bCeiling = Trace(Ceiling, Foot, Up * (Height + ReachAhead));
	const float Limit = bCeiling ? Ceiling.Distance : Height + ReachAhead;
	OutSpot.Foot = Foot;
	OutSpot.Out = Out;
	OutSpot.FloorZ = Start.Z - FeetClearance - GetStandingHalfHeight();
	OutSpot.Free = Free;
	OutSpot.Climb = FMath::Min3(Height, Limit - ReachAhead, Free + 20.f + Radius - ReachAhead);
	OutSpot.Ceiling = bCeiling ? Limit : 0.f;
	OutSpot.bGoodCeiling = bCeiling && Ceiling.ImpactNormal.Z < -0.98f && IsGoodCeiling(Ceiling.GetComponent());
	OutSpot.Surface = Wall.GetComponent();
	return nullptr;
}

const TCHAR* UEnemyTraversalComponent::AddMount(const FEnemyWallSpot& Spot, const FVector& Start, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	const FVector Up = FVector::UpVector, Foot = Spot.Foot;
	const float InYaw = (-Spot.Out).Rotation().Yaw;
	const FQuat Upright = MakeFrame(-Spot.Out, Up), Climbing = MakeFrame(Up, Spot.Out);
	// Straight to the wall. The floor may have small steps: a little higher then.
	const float Turn = FRotator::NormalizeAxis(InYaw - Enemy->GetActorRotation().Yaw);
	bool bClear = false;
	for (const float Lift : { 0.f, 6.f, 14.f, 24.f })
	{
		OutPlan.Segments.Reset();
		const FVector Rise = Lift > 0.f ? Start + Up * Lift : Start;
		if (Lift > 0.f) { Add(OutPlan, Start, Rise, FVector::Dist(Start, Rise) / WalkToWallSpeed, Upright, Upright, InYaw, 0.f, 0.f); }
		Add(OutPlan, Rise, Foot + Up * Lift, FVector::Dist(Rise, Foot + Up * Lift) / WalkToWallSpeed, Upright, Upright, InYaw, 0.f, 0.f).bEaseOut = true;
		for (FEnemyTraversalSegment& Segment : OutPlan.Segments) { Segment.bSmallBody = false; }
		if (Lift > 0.f) { OutPlan.Segments[0].Margin = 0.f; } // Lifts itself off the floor.
		FEnemyTraversalSegment& Turning = OutPlan.Segments[0];
		Turning.StartYaw = InYaw - Turn;
		Turning.Duration = FMath::Max(Turning.Duration, FMath::Abs(Turn) / BodyTurnSpeed);
		bClear = true;
		for (const FEnemyTraversalSegment& Segment : OutPlan.Segments) { bClear &= IsSegmentClear(Segment, true); }
		if (bClear) { break; }
	}
	if (!bClear) { return TEXT("something is in front of the wall"); }
	const FVector Mount = OutPlan.Segments.Last().End;
	Add(OutPlan, Mount, Foot + Up * MountRise, MountTime, Upright, Climbing, InYaw, 0.f, 1.f).bEaseIn = true;
	return nullptr;
}

const TCHAR* UEnemyTraversalComponent::AddDismount(const FEnemyWallSpot& Spot, const FVector& Top, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	const UEnemyMovementComponent* Movement = GetMovement();
	const FVector Up = FVector::UpVector, Out = Spot.Out;
	const float Half = GetStandingHalfHeight(), Distance = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + SurfaceGap;
	const FVector Low(Spot.Foot.X, Spot.Foot.Y, Spot.FloorZ + DismountHeight);
	FVector Landing;
	if (!Movement->FindFloorAt(FVector(Spot.Foot.X, Spot.Foot.Y, Spot.FloorZ) + Out * (DismountDistance - Distance), 30.f, nullptr, Landing)) { return TEXT("no floor in front of it"); }
	const FVector Crouched = Landing + Up * (Distance + FeetClearance);
	const FVector Stand = Landing + Up * (Half + FeetClearance) + Out * 25.f;
	OutPlan.ExitLocation = Stand - Up * (Half + FeetClearance);
	if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()); Navigation && Navigation->GetDefaultNavDataInstance())
	{
		FNavLocation Place;
		if (!Navigation->ProjectPointToNavigation(OutPlan.ExitLocation, Place, FVector(40.0, 40.0, 60.0))) { return TEXT("no NavMesh in front of it"); }
	}
	if (!Movement->IsWayClear(Stand, Stand, nullptr, true, Half)) { return TEXT("no room to stand in front of it"); }

	const float InYaw = (-Out).Rotation().Yaw, OutYaw = Out.Rotation().Yaw;
	const FQuat Descending = MakeFrame(-Up, Out), Leaving = MakeFrame(Out, Up);
	FEnemyTraversalSegment& Down = Add(OutPlan, Top, Low, FVector::Dist(Top, Low) / GetSettings().ClimbSpeed, Descending, Descending, InYaw);
	Down.bEaseIn = true;
	Down.Surface = Spot.Surface;
	FEnemyTraversalSegment& Leave = Add(OutPlan, Low, Crouched, DismountTime, Descending, Leaving, InYaw);
	Leave.EndYaw = InYaw + FRotator::NormalizeAxis(OutYaw - InYaw);
	Leave.Surface = Spot.Surface;
	FEnemyTraversalSegment& Rise = Add(OutPlan, Crouched, Stand, StandUpTime, Leaving, Leaving, OutYaw, 1.f, 0.f);
	Rise.bEaseOut = true;
	Rise.Surface = Spot.Surface;
	return nullptr;
}

const TCHAR* UEnemyTraversalComponent::MakeWallPlan(const FVector& Direction, float Height, float HoldTime, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	const FVector Up = FVector::UpVector;
	const FVector Start = Enemy->GetActorLocation() + Up * FeetClearance;
	FEnemyWallSpot Spot;
	if (const TCHAR* Problem = FindWall(Start, Direction, Height, Spot)) { return Problem; }
	if (Spot.Climb < LowestClimb) { return TEXT("no room, or the wall is not even"); }
	if (const TCHAR* Problem = AddMount(Spot, Start, OutPlan)) { return Problem; }

	const float InYaw = (-Spot.Out).Rotation().Yaw;
	const FVector Held = OutPlan.Segments.Last().End, Top = Spot.Foot + Up * Spot.Climb;
	const FQuat Climbing = MakeFrame(Up, Spot.Out), Across = MakeFrame(FVector::CrossProduct(Up, Spot.Out), Spot.Out), Descending = MakeFrame(-Up, Spot.Out);
	Add(OutPlan, Held, Top, FVector::Dist(Held, Top) / GetSettings().ClimbSpeed, Climbing, Climbing, InYaw).bEaseOut = true;
	if (HoldTime > 0.f) { Add(OutPlan, Top, Top, HoldTime, Climbing, Climbing, InYaw); }
	Add(OutPlan, Top, Top, HalfTurnTime, Climbing, Across, InYaw).bEaseIn = true;
	Add(OutPlan, Top, Top, HalfTurnTime, Across, Descending, InYaw).bEaseOut = true;
	if (const TCHAR* Problem = AddDismount(Spot, Top, OutPlan)) { return Problem; }

	for (const FEnemyTraversalSegment& Segment : OutPlan.Segments)
	{
		if (!IsSegmentClear(Segment, true)) { return TEXT("something is in the way"); }
	}
	OutPlan.Support = Spot.Surface->GetOwner();
	OutPlan.Surface = Spot.Surface;
	return nullptr;
}

// -----------------------------------------------------------------------------
// The body. The capsule stays upright, the mesh lies along the surface.
// -----------------------------------------------------------------------------

FTransform UEnemyTraversalComponent::GetUprightMesh() const
{
	const ACharacter* Default = Enemy->GetClass()->GetDefaultObject<ACharacter>();
	FTransform Mesh = Default->GetMesh()->GetRelativeTransform();
	// The feet stay at the bottom of the capsule, whatever its height.
	Mesh.AddToTranslation(FVector(0.0, 0.0, Default->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Enemy->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	return Mesh;
}

void UEnemyTraversalComponent::SetSmallBody()
{
	if (bSmallBody) { return; }
	UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	FullHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	bSmallBody = true;
	Capsule->SetCapsuleHalfHeight(Capsule->GetUnscaledCapsuleRadius());
	MeshReturn = 1.f;
	SetComponentTickEnabled(false);
}

void UEnemyTraversalComponent::UpdateSurfaceBody(const FEnemyTraversalSegment& Segment, float Alpha)
{
	using namespace EnemySurface;
	const ACharacter* Default = Enemy->GetClass()->GetDefaultObject<ACharacter>();
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	SurfaceTravel += (Segment.StartCrawl + Segment.EndCrawl) * 0.5f * (FVector::Dist(Enemy->GetActorLocation(), LastBodyLocation)
		+ 60.f * static_cast<float>(SurfaceFrame.AngularDistance(FQuat::Slerp(Segment.StartFrame, Segment.EndFrame, Alpha))) * (Segment.Start.Equals(Segment.End) ? 1.f : 0.f));
	SurfaceFrame = FQuat::Slerp(Segment.StartFrame, Segment.EndFrame, Alpha);
	SurfaceCrawl = FMath::Clamp(FMath::Lerp(Segment.StartCrawl, Segment.EndCrawl, Alpha), 0.f, 1.f);

	USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	const FTransform Upright = Default->GetMesh()->GetRelativeTransform();
	const float Standing = -Upright.GetLocation().Z * Capsule->GetShapeScale(); // Middle of the whole body above the origin of the mesh.
	const float Height = FMath::Lerp(Standing, Capsule->GetScaledCapsuleRadius() + SurfaceGap, SurfaceCrawl);
	Mesh->SetWorldLocationAndRotation(Enemy->GetActorLocation() - SurfaceFrame.GetUpVector() * Height, SurfaceFrame * Upright.GetRotation());
	EnableHitBody(SurfaceCrawl > 0.4f);
}

void UEnemyTraversalComponent::EnableHitBody(bool bEnable)
{
	UCapsuleComponent* Body = Enemy->GetSurfaceHitBody();
	UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	if (!Body || bEnable == Body->IsQueryCollisionEnabled()) { return; }
	if (bEnable)
	{
		const USkeletalMeshComponent* Mesh = Enemy->GetMesh();
		const float Scale = FMath::Max(static_cast<float>(Mesh->GetComponentScale().GetAbsMin()), 0.01f);
		Body->SetCapsuleSize(HitBodyRadius / Scale, HitBodyHalfLength / Scale);
		// Along the back: the front of the mesh is +Y.
		Body->SetRelativeLocationAndRotation(FVector(0.0, 0.0, HitBodyRadius / Scale), FRotationMatrix::MakeFromZ(FVector::RightVector).Rotator());
		Body->SetCollisionObjectType(Capsule->GetCollisionObjectType());
		Body->SetCollisionResponseToChannels(Capsule->GetCollisionResponseToChannels());
		for (const ECollisionChannel Other : { ECC_Pawn, ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody }) { Body->SetCollisionResponseToChannel(Other, ECR_Ignore); }
		Body->SetGenerateOverlapEvents(true);
	}
	Body->SetCollisionEnabled(bEnable ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	// One of the two, or a bullet would count twice.
	const UCapsuleComponent* Default = Enemy->GetClass()->GetDefaultObject<ACharacter>()->GetCapsuleComponent();
	for (const ECollisionChannel Bullet : BulletChannels) { Capsule->SetCollisionResponseToChannel(Bullet, bEnable ? ECR_Ignore : Default->GetCollisionResponseToChannel(Bullet)); }
}

void UEnemyTraversalComponent::LeaveSurface()
{
	if (!bSmallBody) { return; }
	EnableHitBody(false);
	SurfaceCrawl = 0.f;
	MeshFrom = Enemy->GetMesh()->GetComponentTransform();
	RestoreBody();
	MeshFrom = MeshFrom.GetRelativeTransform(Enemy->GetCapsuleComponent()->GetComponentTransform());
	Enemy->GetMesh()->SetRelativeLocationAndRotation(MeshFrom.GetLocation(), MeshFrom.GetRotation());
	MeshReturn = 0.f;
	SetComponentTickEnabled(true);
}

bool UEnemyTraversalComponent::RestoreBody()
{
	if (!bSmallBody) { return true; }
	if (bLiesInPassage || bMoving || !Enemy || !GetMovement()) { return false; }
	UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius(), Half = GetStandingHalfHeight();
	const FVector Center = Enemy->GetActorLocation(), Up = FVector::UpVector;
	// Up or down as far as it takes.
	const float Need = Half - Radius + 2.f;
	const float Above = GetMovement()->GetFreeDistance(Center, Center + Up * Need * 2.f);
	const float Below = GetMovement()->GetFreeDistance(Center, Center - Up * Need * 2.f);
	if (Above + Below < 2.f * (Half - Radius) + 1.f) { return false; }
	const FVector Place = Center + Up * (Below < Need ? Need - Below : FMath::Min(Above - Need, 0.f));
	if (!GetMovement()->IsWayClear(Place, Place, nullptr, true, Half)) { return false; }
	// In the air it stays small above the head of a player: the feet would stand on it.
	if (Below >= Need)
	{
		const FVector Next = Place - Up * 10.0, Under = Place - Up * 60.0;
		if (!GetMovement()->IsWayClear(Next, Under, nullptr, false, Half, 5.f) && GetMovement()->IsWayClear(Next, Under, nullptr, true, Half, 5.f)) { return false; }
	}
	const FTransform Mesh = Enemy->GetMesh()->GetComponentTransform();
	Enemy->SetActorLocation(Place, false, nullptr, ETeleportType::None);
	bSmallBody = false;
	Capsule->SetCapsuleHalfHeight(FullHalfHeight);
	LastBodyLocation = Place;
	// The mesh does not jump.
	MeshFrom = Mesh.GetRelativeTransform(Capsule->GetComponentTransform());
	Enemy->GetMesh()->SetRelativeLocationAndRotation(MeshFrom.GetLocation(), MeshFrom.GetRotation());
	MeshReturn = 0.f;
	SetComponentTickEnabled(true);
	return true;
}

void UEnemyTraversalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Enemy || IsOnSurface())
	{
		SetComponentTickEnabled(false);
		return;
	}
	MeshReturn = FMath::Min(1.f, MeshReturn + DeltaTime / MeshReturnTime);
	const FTransform Upright = GetUprightMesh();
	const float Alpha = FMath::SmoothStep(0.f, 1.f, MeshReturn);
	Enemy->GetMesh()->SetRelativeLocationAndRotation(FMath::Lerp(MeshFrom.GetLocation(), Upright.GetLocation(), Alpha), FQuat::Slerp(MeshFrom.GetRotation(), Upright.GetRotation(), Alpha));
	if (MeshReturn >= 1.f) { SetComponentTickEnabled(false); }
}

// -----------------------------------------------------------------------------
// To look at it. The states climb walls only on the way to a ceiling (EnemyCeilingPlan.cpp).
// -----------------------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GClimbWallCommand(
	TEXT("ai.Enemy.ClimbWall"),
	TEXT("The nearest Enemy climbs the nearest wall, waits there and comes down again. [height in cm = 250] [seconds = 2]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (!Controller || !Controller->GetPawn()) { return; }
		AEnemyBase* Nearest = nullptr;
		for (TActorIterator<AEnemyBase> It(World); It; ++It)
		{
			if (!It->IsDead() && (!Nearest || It->GetDistanceTo(Controller->GetPawn()) < Nearest->GetDistanceTo(Controller->GetPawn()))) { Nearest = *It; }
		}
		const float Height = Args.IsValidIndex(0) ? FMath::Clamp(FCString::Atof(*Args[0]), 80.f, 3000.f) : 250.f;
		const float Hold = Args.IsValidIndex(1) ? FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 60.f) : 2.f;
		if (!Nearest) { return; }
		// The nearest walls first.
		TArray<TPair<float, FVector>> Ways;
		for (int32 Index = 0; Index < 16; ++Index)
		{
			const FVector Way = FRotator(0.f, Index * 22.5f, 0.f).Vector();
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyWallCommand), false, Nearest);
			if (World->LineTraceSingleByChannel(Hit, Nearest->GetActorLocation(), Nearest->GetActorLocation() + Way * EnemySurface::WallSearchDistance, ECC_Pawn, Params)) { Ways.Emplace(Hit.Distance, Way); }
		}
		Ways.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
		for (const TPair<float, FVector>& Way : Ways)
		{
			if (Nearest->GetStateMachineComponent()->StartWallClimb(Way.Value, Height, Hold, true)) { return; }
		}
		UE_LOG(LogEnemyAI, Display, TEXT("[%s] finds no wall to climb within 6 m"), *Nearest->GetName());
	}), ECVF_Cheat);
