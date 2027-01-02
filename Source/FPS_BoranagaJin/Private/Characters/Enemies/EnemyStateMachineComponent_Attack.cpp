// The blow: windup, hit, follow-through (Docs/EnemyAI_Design.md 12.42). Not a state: Attack and BreachDoor pause while it
// strikes, like after a burst of gas. UEnemyAnimInstance draws it. Blows on ladders, walls and ceilings still hit at once.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "SoundSystem/EnemyAudioComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/StaminaComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interface/DamageInterface.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Objects/DestructibleCabinet.h"
#include "Objects/DestructibleDoor.h"

namespace
{
	const TCHAR* const AttackMotionNames[] = { TEXT("rake right"), TEXT("rake left"), TEXT("smash"), TEXT("stab"), TEXT("pincer") };
	static_assert(UE_ARRAY_COUNT(AttackMotionNames) == static_cast<int32>(EEnemyAttackMotion::Count));
	/** A shorter step is not worth it. */
	constexpr float ShortestLunge = 45.f;
	/** Too tired to jump at the player. */
	constexpr float LungeStaminaPercent = 0.2f;
}

void FEnemyAttackSettings::Validate()
{
	const FEnemyAttackSettings Defaults;
	const auto Fix = [](float& Value, float Fallback, float Min, float Max) { if (!FMath::IsFinite(Value) || Value < Min || Value > Max) { Value = Fallback; } };
	Fix(WindupTime, Defaults.WindupTime, 0.f, 3.f);
	Fix(FollowTime, Defaults.FollowTime, 0.f, 2.f);
	Fix(ReturnTime, Defaults.ReturnTime, 0.01f, 2.f);
	Fix(TrackingPortion, Defaults.TrackingPortion, 0.f, 1.f);
	Fix(HitTolerance, Defaults.HitTolerance, 0.f, 300.f);
	Fix(HitAngle, Defaults.HitAngle, 5.f, 180.f);
	Fix(LungeNearDistance, Defaults.LungeNearDistance, 0.f, 1000.f);
	Fix(LungeFarDistance, Defaults.LungeFarDistance, 0.f, 1000.f);
	Fix(LungeDistance, Defaults.LungeDistance, 0.f, 400.f);
	Fix(LungeStopDistance, Defaults.LungeStopDistance, 50.f, 300.f);
	LungeFarDistance = FMath::Max(LungeFarDistance, LungeNearDistance + 1.f);
}

bool UEnemyStateMachineComponent::IsStriking() const
{
	return AttackAction.bActive && AttackAction.Age < AttackAction.Windup + AttackAction.Follow;
}

bool UEnemyStateMachineComponent::HoldsAttackTransition(EEnemyTransitionPriority Priority) const
{
	// Bullets that hit it, or the player out of sight for a moment, do not stop a blow. Fire, flight and death do.
	return IsStriking() && Priority > EEnemyTransitionPriority::Survival;
}

float UEnemyStateMachineComponent::GetRoomAhead(const FVector& Direction, float Distance) const
{
	UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* Data = Navigation ? Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	FNavLocation Start;
	if (!Data || !Navigation->ProjectPointToNavigation(Enemy->GetNavAgentLocation(), Start, FVector(40.f, 40.f, 120.f))) { return 0.f; }
	const FVector End = Start.Location + Direction * Distance;
	FVector Hit = End;
	const bool bBlocked = Data->Raycast(Start.Location, End, Hit, Data->GetDefaultQueryFilter(), Enemy);
	const float Room = bBlocked ? static_cast<float>(FVector::Dist2D(Start.Location, Hit)) : Distance;
	return IsFireOnPath(FNavigationPath({ Start.Location, Start.Location + Direction * Room })) ? 0.f : Room;
}

bool UEnemyStateMachineComponent::ShouldLunge(const AActor& Player) const
{
	if (!AttackMotion.bEnableLunge || AttackMotion.WindupTime <= 0.f || GetLegHitSpeedScale() < 1.f ||
		(StaminaComponent && StaminaComponent->GetStaminaPercent() < LungeStaminaPercent) ||
		ADestructibleCabinet::FindAt(GetWorld(), Player.GetActorLocation(), 0.f)) { return false; }

	const FVector Here = Enemy->GetActorLocation();
	FVector Velocity = Player.GetVelocity();
	Velocity.Z = 0.0;
	// Where the player will be if it goes on like this.
	const FVector Way = Player.GetActorLocation() + Velocity * AttackMotion.WindupTime - Here;
	const FVector Direction = Way.GetSafeNormal2D();
	const float Gap = Way.Size2D();
	float Chance = (Gap - AttackMotion.LungeNearDistance) / (AttackMotion.LungeFarDistance - AttackMotion.LungeNearDistance);
	if (Chance <= 0.f) { return false; }
	if (bLastBlowFellShort) { Chance += 0.25f; }
	// A step is hard to correct: rather not at a player who runs past.
	if (FMath::Abs(Velocity | FVector(-Direction.Y, Direction.X, 0.0)) > 200.0) { Chance -= 0.25f; }
	return FMath::FRand() < Chance && GetRoomAhead(Direction, ShortestLunge * 2.f) >= ShortestLunge;
}

EEnemyAttackMotion UEnemyStateMachineComponent::SelectAttackMotion(const AActor& Target) const
{
	TArray<EEnemyAttackMotion, TInlineAllocator<static_cast<int32>(EEnemyAttackMotion::Count)>> Motions;
	// No room to swing sideways in the door of a cabinet.
	const bool bNarrow = ADestructibleCabinet::FindAt(GetWorld(), Target.GetActorLocation(), 0.f) != nullptr;
	// A lying player is out of reach of a stab.
	const bool bLow = Target.GetActorLocation().Z < Enemy->GetActorLocation().Z - 40.0;
	for (int32 Index = 0; Index < static_cast<int32>(EEnemyAttackMotion::Count); ++Index)
	{
		const EEnemyAttackMotion Motion = static_cast<EEnemyAttackMotion>(Index);
		if (Motion == AttackAction.Motion && bHasStruck) { continue; }
		if (bNarrow && Motion != EEnemyAttackMotion::Smash && Motion != EEnemyAttackMotion::Stab) { continue; }
		if (bLow && !bNarrow && (Motion == EEnemyAttackMotion::Stab || Motion == EEnemyAttackMotion::Pincer)) { continue; }
		Motions.Add(Motion);
	}
	return Motions[FMath::RandHelper(Motions.Num())];
}

void UEnemyStateMachineComponent::BeginAttackAction(AActor* Target, float DoorReach)
{
	if (!IsValid(Enemy) || !IsValid(Target)) { return; }
	LastAttackTime = GetWorld()->GetTimeSeconds();
	const bool bDoor = DoorReach > 0.f;
	if (EnemyAudioComponent && !bDoor) { EnemyAudioComponent->NotifyAttack(); }
	if (!AttackMotion.bEnable)
	{
		Enemy->AttackTarget(Target);
		return;
	}

	FEnemyAttackAction Next;
	Next.Motion = SelectAttackMotion(*Target);
	Next.Target = Target;
	Next.bActive = true;
	Next.bDoor = bDoor;
	Next.Reach = DoorReach;
	Next.bLunge = !bDoor && ShouldLunge(*Target);
	Next.Windup = AttackMotion.WindupTime;
	Next.Follow = AttackMotion.FollowTime;
	Next.Return = AttackMotion.ReturnTime;
	AttackAction = Next;
	bHasStruck = true;
	UpdateAttackAim();
	Task_StopMovement();
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] attacks %s: %s%s"), *GetNameSafe(Enemy), *GetNameSafe(Target), AttackMotionNames[static_cast<int32>(Next.Motion)], Next.bLunge ? TEXT(", steps forward") : TEXT(""));
	if (AttackAction.Windup <= 0.f) { StrikeBlow(); }
}

void UEnemyStateMachineComponent::UpdateAttackAim()
{
	const AActor* Target = AttackAction.Target.Get();
	if (!Target) { return; }
	if (const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target))
	{
		AttackAction.AimPoint = Door->GetEnemyBreachSurfacePoint(Enemy->GetActorLocation() + FVector(0.0, 0.0, 30.0));
		return;
	}
	// The chest.
	AttackAction.AimPoint = Target->GetActorLocation() + FVector(0.0, 0.0, Target->GetSimpleCollisionHalfHeight() * 0.35);
}

bool UEnemyStateMachineComponent::CanBlowHit() const
{
	const AActor* Target = AttackAction.Target.Get();
	if (!IsValid(Target)) { return false; }
	const FVector Here = Enemy->GetActorLocation();
	if (AttackAction.bDoor)
	{
		const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target);
		return Door && !Door->IsDead() && !Door->IsDoorOpen() && Door->CanEnemyBreachDoor() &&
			FVector::Dist2D(Here, Door->GetEnemyBreachSurfacePoint(Here)) <= AttackAction.Reach + AttackMotion.HitTolerance;
	}
	const IDamageableInterface* Living = Cast<IDamageableInterface>(Target);
	if (Living && Living->IsDead()) { return false; }
	const FVector Way = Target->GetActorLocation() - Here;
	if (Way.Size() > Enemy->AttackRange + AttackMotion.HitTolerance) { return false; }
	const float Side = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Enemy->GetActorForwardVector().GetSafeNormal2D() | Way.GetSafeNormal2D(), -1.0, 1.0)));
	if (Way.Size2D() > 1.0 && Side > AttackMotion.HitAngle) { return false; }

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyBlow), false, Enemy);
	Params.AddIgnoredActor(Target);
	TArray<AActor*> Held; // The gun of the player and what is mounted on it
	Target->GetAttachedActors(Held, true, true);
	Params.AddIgnoredActors(Held);
	const APawn* Pawn = Cast<APawn>(Target);
	const auto IsFree = [&](const FVector& From, const FVector& To) { return !GetWorld()->LineTraceTestByChannel(From, To, ECC_Visibility, Params); };
	return IsFree(Here, Target->GetActorLocation()) || (Pawn && IsFree(Enemy->GetPawnViewLocation(), Pawn->GetPawnViewLocation()));
}

void UEnemyStateMachineComponent::StrikeBlow()
{
	AttackAction.bStruck = true;
	AActor* Target = AttackAction.Target.Get();
	AttackAction.bHit = CanBlowHit();
	bLastBlowFellShort = !AttackAction.bHit && !AttackAction.bDoor && IsValid(Target) &&
		FVector::Dist(Enemy->GetActorLocation(), Target->GetActorLocation()) > Enemy->AttackRange + AttackMotion.HitTolerance;
	if (AttackAction.bHit) { Enemy->ApplyAttackDamage(Target); }
}

bool UEnemyStateMachineComponent::UpdateAttackAction(float DeltaTime)
{
	if (!AttackAction.bActive) { return false; }
	if (!IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead)
	{
		CancelAttackAction();
		return false;
	}
	AttackAction.Age += DeltaTime;
	if (AttackAction.Age >= AttackAction.Windup + AttackAction.Follow + AttackAction.Return)
	{
		AttackAction.bActive = false;
		// A very long frame still strikes.
		if (!AttackAction.bStruck) { StrikeBlow(); }
		return false;
	}

	if (!AttackAction.bStruck && AttackAction.Age <= AttackAction.Windup * (AttackAction.bDoor ? 1.f : AttackMotion.TrackingPortion))
	{
		UpdateAttackAim();
		RotateToTargetDirection(DeltaTime, AttackAction.AimPoint);
	}
	if (!AttackAction.bStruck) { UpdateLunge(); }
	if (!AttackAction.bStruck && AttackAction.Age >= AttackAction.Windup) { StrikeBlow(); }
	return IsStriking();
}

void UEnemyStateMachineComponent::UpdateLunge()
{
	LungeSpeed = 0.f;
	const float Alpha = AttackAction.GetLungeAlpha();
	if (Alpha <= 0.f || Alpha >= 1.f) { return; }
	const AActor* Target = AttackAction.Target.Get();
	if (AttackAction.LungeLength < 0.f)
	{
		AttackAction.LungeLength = 0.f;
		if (!Target) { return; }
		FVector Velocity = Target->GetVelocity();
		Velocity.Z = 0.0;
		const float TimeLeft = AttackAction.Windup - AttackAction.Age;
		const FVector Way = Target->GetActorLocation() + Velocity * TimeLeft - Enemy->GetActorLocation();
		AttackAction.LungeDirection = Way.GetSafeNormal2D();
		const float Wanted = FMath::Clamp(static_cast<float>(Way.Size2D()) - AttackMotion.LungeStopDistance, 0.f, AttackMotion.LungeDistance);
		AttackAction.LungeLength = Wanted > 1.f ? FMath::Min(Wanted, GetRoomAhead(AttackAction.LungeDirection, Wanted)) : 0.f;
	}
	if (AttackAction.LungeLength <= 1.f || AttackAction.LungeDirection.IsNearlyZero()) { return; }
	// Not into a player who came closer after all.
	if (Target && FVector::Dist2D(Target->GetActorLocation(), Enemy->GetActorLocation()) < AttackMotion.LungeStopDistance * 0.8f) { return; }
	// Starts and ends standing.
	const float Duration = AttackAction.Windup * (1.f - FEnemyAttackAction::LungeStart);
	LungeSpeed = AttackAction.LungeLength / Duration * UE_HALF_PI * FMath::Sin(UE_PI * Alpha);
	if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement(); Movement && Movement->IsMovingOnGround())
	{
		const double Fall = Movement->Velocity.Z;
		Movement->Velocity = AttackAction.LungeDirection * LungeSpeed;
		Movement->Velocity.Z = Fall;
		Enemy->AddMovementInput(AttackAction.LungeDirection);
	}
}

void UEnemyStateMachineComponent::CancelAttackAction()
{
	AttackAction.bActive = false;
	LungeSpeed = 0.f;
}

FString UEnemyStateMachineComponent::DescribeAttack() const
{
	if (!AttackAction.bActive) { return FString(); }
	return FString::Printf(TEXT("%s%s  %s"), AttackMotionNames[static_cast<int32>(AttackAction.Motion)], AttackAction.bLunge ? TEXT(" + step") : TEXT(""),
		!AttackAction.bStruck ? *FString::Printf(TEXT("windup %.0f%%"), 100.f * AttackAction.Age / FMath::Max(AttackAction.Windup, KINDA_SMALL_NUMBER)) : AttackAction.bHit ? TEXT("hit") : TEXT("missed"));
}
