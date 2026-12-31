#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Characters/Player/PlayerMovementData.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Objects/DestructibleLadder.h"
#include "SoundSystem/FootstepComponent.h"
#include "SoundSystem/SoundID.h"
#include "TimerManager.h"

namespace
{
	/** Turns round after waiting this long for something in the way, falls after waiting once more. */
	constexpr float BlockedPatience = 1.5f;
	constexpr float AttackArmTime = 0.7f;
}

void FEnemyTraversalSettings::Validate()
{
	const FEnemyTraversalSettings Defaults;
	const auto Fix = [](float& Value, float Fallback, float Min, float Max) { if (!FMath::IsFinite(Value) || Value < Min || Value > Max) { Value = Fallback; } };
	Fix(LadderStandOff, Defaults.LadderStandOff, 42.f, 90.f);
	Fix(LadderChaseSpeed, Defaults.LadderChaseSpeed, 10.f, 300.f);
	Fix(LadderSpeed, Defaults.LadderSpeed, 10.f, 300.f);
	Fix(LadderWaitTime, Defaults.LadderWaitTime, 0.f, 600.f);
	Fix(LadderFollowDelay, Defaults.LadderFollowDelay, 0.f, 60.f);
	Fix(LadderAttackReach, Defaults.LadderAttackReach, 0.f, 200.f);
	Fix(LadderJumpOffHeight, Defaults.LadderJumpOffHeight, 0.f, 2000.f);
	Fix(MantleMaxHeight, Defaults.MantleMaxHeight, 46.f, 300.f);
	Fix(JumpMaxDistance, Defaults.JumpMaxDistance, 50.f, 1000.f);
	Fix(JumpMaxDrop, Defaults.JumpMaxDrop, 0.f, 1500.f);
	Fix(JumpMaxRise, Defaults.JumpMaxRise, 0.f, 300.f);
	Fix(JumpWindUp, Defaults.JumpWindUp, 0.f, 3.f);
	Fix(JumpRecovery, Defaults.JumpRecovery, 0.f, 3.f);
	Fix(CrouchHeight, Defaults.CrouchHeight, 92.f, 230.f);
	Fix(CrouchSpeedScale, Defaults.CrouchSpeedScale, 0.1f, 1.f);
	Fix(ClimbSpeed, Defaults.ClimbSpeed, 20.f, 600.f);
	Fix(CeilingSpeed, Defaults.CeilingSpeed, 20.f, 600.f);
	Fix(CeilingMinHeight, Defaults.CeilingMinHeight, 280.f, 600.f);
	Fix(CeilingMaxHeight, Defaults.CeilingMaxHeight, 280.f, 1500.f);
	Fix(CeilingTravelMinDistance, Defaults.CeilingTravelMinDistance, 300.f, 5000.f);
	Fix(CeilingTravelCooldown, Defaults.CeilingTravelCooldown, 0.f, 600.f);
	Fix(CeilingDropDelay, Defaults.CeilingDropDelay, 0.f, 3.f);
	Fix(CeilingAttackDelay, Defaults.CeilingAttackDelay, 0.f, 5.f);
	Fix(CeilingChaseMinDistance, Defaults.CeilingChaseMinDistance, 400.f, 5000.f);
	Fix(CeilingChaseMaxDistance, Defaults.CeilingChaseMaxDistance, 400.f, 5000.f);
	Fix(CeilingChaseCooldown, Defaults.CeilingChaseCooldown, 0.f, 600.f);
	Fix(CeilingChaseMaxTime, Defaults.CeilingChaseMaxTime, 0.5f, 60.f);
	Fix(SurfaceNodeSpacing, Defaults.SurfaceNodeSpacing, 60.f, 200.f);
	Fix(SurfaceRepathInterval, Defaults.SurfaceRepathInterval, 0.1f, 10.f);
	Fix(CrawlSpeed, Defaults.CrawlSpeed, 20.f, 600.f);
	Fix(CrawlChaseSpeed, Defaults.CrawlChaseSpeed, 20.f, 600.f);
	Fix(FallDamageThreshold, Defaults.FallDamageThreshold, 0.f, 1.f);
	Fix(FallDamageWindow, Defaults.FallDamageWindow, 0.05f, 60.f);
	Fix(FallStaggerTime, Defaults.FallStaggerTime, 0.f, 10.f);
	Fix(FallPullSpeed, Defaults.FallPullSpeed, 10.f, 10000.f);
	Fix(FailureCooldown, Defaults.FailureCooldown, 0.f, 600.f);
}

UEnemyTraversalComponent::UEnemyTraversalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UEnemyTraversalComponent::OnRegister()
{
	Super::OnRegister();
	Enemy = Cast<AEnemyBase>(GetOwner());
}

void UEnemyTraversalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shutdown();
	Super::EndPlay(EndPlayReason);
}

const FEnemyTraversalSettings& UEnemyTraversalComponent::GetSettings() const
{
	static const FEnemyTraversalSettings Defaults;
	const UEnemyStateMachineComponent* StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
	return StateMachine ? StateMachine->GetTraversalSettings() : Defaults;
}

UEnemyMovementComponent* UEnemyTraversalComponent::GetMovement() const
{
	return Enemy ? Cast<UEnemyMovementComponent>(Enemy->GetCharacterMovement()) : nullptr;
}

ADestructibleLadder* UEnemyTraversalComponent::GetLadder() const
{
	return Cast<ADestructibleLadder>(Plan.Support.Get());
}

bool UEnemyTraversalComponent::IsSupportGood() const
{
	if (Plan.Type == EEnemyTraversalType::Surface)
	{
		const FEnemyTraversalSegment* Segment = Plan.Segments.IsValidIndex(SegmentIndex) ? &Plan.Segments[SegmentIndex] : nullptr;
		if (Segment && Segment->bOnCeiling) { return HangsOnCeiling(); }
		const UPrimitiveComponent* Surface = Segment && !Segment->Surface.IsExplicitlyNull() ? Segment->Surface.Get() : Plan.Surface.Get();
		return IsValid(Surface) && Surface->IsRegistered() && Surface->IsQueryCollisionEnabled();
	}
	if (Plan.Type == EEnemyTraversalType::Crawl) { return GetPassage() && GetPassage()->IsUsable(); }
	if (Plan.Type != EEnemyTraversalType::Ladder)
	{
		const AEnemyTraversalLink* Link = Cast<AEnemyTraversalLink>(Plan.Support.Get());
		return IsInFlight() || (IsValid(Link) && Link->IsUsable());
	}
	const ADestructibleLadder* Ladder = GetLadder();
	return IsValid(Ladder) && Ladder->IsClimbable();
}

void UEnemyTraversalComponent::RequestWay(AActor* Way, bool bUp)
{
	RequestedWay = Way;
	bRequestedUp = bUp;
}

AActor* UEnemyTraversalComponent::TakeRequest(bool& bOutUp)
{
	AActor* Way = RequestedWay.Get();
	RequestedWay.Reset();
	bOutUp = bRequestedUp;
	return Way;
}

bool UEnemyTraversalComponent::StartLadder(ADestructibleLadder* Ladder, bool bUp, float Speed)
{
	UEnemyMovementComponent* Movement = GetMovement();
	FEnemyTraversalPlan NewPlan;
	if (IsHanging() || !IsValid(Ladder) || !Movement || !Movement->IsMovingOnGround() || !StandUp() || !Ladder->ReserveClimb(Enemy)) { return false; }
	if (!MakeLadderPlan(*Ladder, bUp, Speed, NewPlan))
	{
		Ladder->ReleaseClimb(Enemy);
		return false;
	}

	ClimbSpeed = Speed;
	UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	if (ADestructibleLadder* Previous = IgnoredLadder.Get(); Previous && Previous != Ladder) { Capsule->IgnoreActorWhenMoving(Previous, false); }
	IgnoredLadder = Ladder;
	Capsule->IgnoreActorWhenMoving(Ladder, true);
	Begin(MoveTemp(NewPlan));
	return true;
}

void UEnemyTraversalComponent::Begin(FEnemyTraversalPlan&& NewPlan)
{
	Plan = MoveTemp(NewPlan);
	SegmentIndex = 0;
	Progress = 0.f;
	bSegmentStarted = bReverseRequested = bTurnedBack = bFalling = bHurtInFlight = false;
	BlockedTime = 0.f;
	RecentDamage = 0.f;
	HeldUntil = -BIG_NUMBER;
	LastEnd = EEnemyTraversalEnd::None;
	LastBodyLocation = Enemy->GetActorLocation();
	bMoving = true;
	GetMovement()->StartTraversalMode();
}

bool UEnemyTraversalComponent::IsInFlight() const
{
	return bMoving && bSegmentStarted && Plan.Segments.IsValidIndex(SegmentIndex) && Plan.Segments[SegmentIndex].bBallistic;
}

void UEnemyTraversalComponent::Reverse()
{
	if (bMoving) { bReverseRequested = true; }
}

int32 UEnemyTraversalComponent::GetRestingRung() const
{
	return bMoving && !bSegmentStarted && Plan.Segments.IsValidIndex(SegmentIndex) && Plan.Segments[SegmentIndex].bStartsOnRung ? Plan.Segments[SegmentIndex].Rung : INDEX_NONE;
}

bool UEnemyTraversalComponent::IsAheadClear() const
{
	for (int32 Index = SegmentIndex; Index < Plan.Segments.Num(); ++Index)
	{
		const FEnemyTraversalSegment& Segment = Plan.Segments[Index];
		if (Index > SegmentIndex && (Segment.bStartsOnRung || IsOnSurface())) { break; }
		// In a vent it goes on until it touches somebody.
		if (!IsSegmentClear(Segment, Segment.bInside)) { return false; }
	}
	return true;
}

void UEnemyTraversalComponent::AddBlockedTime(float DeltaTime)
{
	GetMovement()->Velocity = FVector::ZeroVector;
	BlockedTime += DeltaTime;
	if (BlockedTime < BlockedPatience) { return; }
	if (GetRestingRung() != INDEX_NONE && !bTurnedBack)
	{
		bTurnedBack = bReverseRequested = true;
		BlockedTime = 0.f;
		BlockWay(Plan.Support.Get());
		return;
	}
	BlockWay(Plan.Support.Get());
	if (KeepsInPassage(EEnemyTraversalEnd::Blocked)) { return; }
	// Letting go would leave it on top of a narrow wall, where no path starts.
	if (Plan.Type == EEnemyTraversalType::Mantle && SegmentIndex > 0 && !bTurnedBack)
	{
		ClimbBack();
		return;
	}
	Drop(EEnemyTraversalEnd::Blocked);
}

void UEnemyTraversalComponent::ClimbBack()
{
	TArray<FEnemyTraversalSegment> Back;
	for (int32 Index = SegmentIndex; Index >= 0; --Index)
	{
		FEnemyTraversalSegment Segment = Plan.Segments[Index];
		const float Share = Index > SegmentIndex - 1 ? (bSegmentStarted ? Progress : 0.f) : 1.f;
		if (Share <= 0.f) { continue; }
		Swap(Segment.Start, Segment.End);
		Swap(Segment.StartGrip, Segment.EndGrip);
		if (Index == SegmentIndex) { Segment.Start = Enemy->GetActorLocation(); }
		Segment.Duration = FMath::Max(Segment.Duration * Share, 0.05f);
		Segment.StartYaw = Segment.EndYaw;
		Segment.bLands = false;
		Back.Add(Segment);
	}
	Plan.Segments = MoveTemp(Back);
	Plan.ExitLocation = Plan.Segments.Last().End - FVector::UpVector * Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	SegmentIndex = 0;
	Progress = 0.f;
	bSegmentStarted = false;
	bTurnedBack = true;
	BlockedTime = 0.f;
}

void UEnemyTraversalComponent::MoveBody(float DeltaTime)
{
	UEnemyMovementComponent* Movement = GetMovement();
	if (!bMoving || !Movement) { return; }
	if (!IsSupportGood())
	{
		Drop(EEnemyTraversalEnd::SupportLost);
		return;
	}
	if (GetWorld()->GetTimeSeconds() < HeldUntil)
	{
		Movement->Velocity = FVector::ZeroVector;
		return;
	}
	// Decompression moves the body between two frames.
	if (FVector::Dist(Enemy->GetActorLocation(), LastBodyLocation) > GetSettings().FallPullSpeed * DeltaTime + 0.5f && !IsInPassage())
	{
		Drop(EEnemyTraversalEnd::Pushed);
		return;
	}

	float Left = DeltaTime;
	for (int32 Guard = 0; Guard < 16 && Left > 0.f && bMoving; ++Guard)
	{
		if (!Plan.Segments.IsValidIndex(SegmentIndex))
		{
			Stop(bHurtInFlight ? EEnemyTraversalEnd::Damage : EEnemyTraversalEnd::Arrived);
			Movement->Velocity = FVector::ZeroVector;
			Movement->SetMovementMode(MOVE_Walking);
			return;
		}
		if (!bSegmentStarted)
		{
			if (const int32 Rung = GetRestingRung(); bReverseRequested && Rung != INDEX_NONE)
			{
				bReverseRequested = false;
				FEnemyTraversalPlan Back;
				Back.Type = Plan.Type;
				Back.Support = Plan.Support;
				if (AddClimb(*GetLadder(), Rung, !Plan.bUp, ClimbSpeed, Back))
				{
					Plan = MoveTemp(Back);
					SegmentIndex = 0;
				}
			}
			if (!IsAheadClear())
			{
				AddBlockedTime(Left);
				break;
			}
			bSegmentStarted = true;
			Progress = 0.f;
			if (Plan.Segments[SegmentIndex].bSmallBody) { SetSmallBody(); }
			if (AEnemyCrawlPassage* Passage = Plan.Segments[SegmentIndex].bOpensCover && !bCrawlsBack ? GetPassage() : nullptr) { Passage->OpenCover(Plan.Segments[SegmentIndex].bInside == Plan.bUp); }
		}

		const FEnemyTraversalSegment Segment = Plan.Segments[SegmentIndex];
		const float Before = Progress;
		const float Rest = (1.f - Progress) * Segment.Duration;
		const float Used = FMath::Min(Left, Rest);
		Progress = Left >= Rest ? 1.f : Progress + Left / Segment.Duration;
		const float Alpha = IsOnSurface() ? Segment.GetSurfaceAlpha(Progress) : Segment.RungStep != 0 ? FLadderClimbState::GetBodyAlpha(Segment.RungStep, Progress, GetRhythm()) : Segment.bBallistic ? Progress : FMath::Lerp(Progress, FMath::SmoothStep(0.f, 1.f, Progress), 0.75f);
		if (!Movement->MoveBodyTo(Segment.GetPlace(Alpha), FMath::Lerp(Segment.StartYaw, Segment.EndYaw, FMath::SmoothStep(0.f, 1.f, Progress)), Used))
		{
			if (Segment.bBallistic)
			{
				// Nobody waits in the air.
				BlockWay(Plan.Support.Get());
				Drop(EEnemyTraversalEnd::Blocked);
				break;
			}
			// Something came into the way: waits where it is.
			Progress = Before;
			AddBlockedTime(Left);
			break;
		}
		BlockedTime = 0.f;
		if (Segment.bSmallBody) { UpdateSurfaceBody(Segment, Alpha); }
		PlayStepSounds(Segment, Before, Progress);
		if (Progress >= 1.f)
		{
			++SegmentIndex;
			Progress = 0.f;
			bSegmentStarted = false;
		}
		Left -= Used;
	}
	LastBodyLocation = Enemy->GetActorLocation();
}

void UEnemyTraversalComponent::PlayStepSounds(const FEnemyTraversalSegment& Segment, float Before, float After)
{
	UFootstepComponent* Footstep = Enemy->GetFootstepComponent();
	const ADestructibleLadder* Ladder = GetLadder();
	if (Footstep && IsOnSurface())
	{
		// Heavy hands and feet on the wall, one pair after the other.
		constexpr float StepLength = 55.f;
		if (!Segment.bSmallBody || SurfaceTravel < StepLength) { return; }
		SurfaceTravel = FMath::Fmod(SurfaceTravel, StepLength);
		if (Segment.bInside)
		{
			// The sheet metal tells the player where it is.
			Footstep->PlayLadderSound(ESoundID::Enemy_VentCrawl, Enemy->GetActorLocation() - SurfaceFrame.GetUpVector() * 45.f, 1.f, 1.f, 0.f);
			return;
		}
		Footstep->PlayLadderSound(ESoundID::Enemy_Climb, Enemy->GetActorLocation() - SurfaceFrame.GetUpVector() * 45.f, 1.f, 1.f, 0.f);
		return;
	}
	if (Footstep && Segment.bLands && Before < 1.f && After >= 1.f)
	{
		// The step of the monster, heavier.
		Footstep->PlayLandingAtLocation(Enemy->GetNavAgentLocation(), ESoundID::None, 1.6f, 0.8f, 0.f);
		return;
	}
	if (!Footstep || !Ladder) { return; }
	const auto Passed = [&](float Moment) { return Before < Moment && After >= Moment; };
	const auto Play = [&](ESoundID Sound, float Height, float Volume)
	{
		const FVector Feet = Enemy->GetNavAgentLocation();
		Footstep->PlayLadderSound(Sound, FVector(Ladder->GetActorLocation().X, Ladder->GetActorLocation().Y, Feet.Z + Height), Volume, FMath::FRandRange(0.78f, 0.88f), 0.f);
	};
	if (Segment.RungStep != 0)
	{
		if (Passed(FLadderClimbState::GetHandPlantProgress(Segment.RungStep, GetRhythm()))) { Play(ESoundID::Ladder_Grab, 200.f, 0.8f); }
		if (Passed(FLadderClimbState::GetFootStepProgress(Segment.RungStep, GetRhythm()))) { Play(ESoundID::Ladder_Step, 0.f, 1.f); }
	}
	else if (Segment.StartGrip < Segment.EndGrip && Passed(0.7f)) { Play(ESoundID::Ladder_Grab, 200.f, 1.f); }
	else if (Segment.StartGrip > Segment.EndGrip && Passed(0.3f)) { Play(ESoundID::Ladder_Release, 100.f, 0.8f); }
}

void UEnemyTraversalComponent::Stop(EEnemyTraversalEnd Reason)
{
	bMoving = bFalling = bSegmentStarted = bReverseRequested = false;
	BlockedTime = 0.f;
	LastEnd = Reason;
	ReleasePassage();
	LeaveSurface();
	ReleaseLadder();
}

void UEnemyTraversalComponent::Drop(EEnemyTraversalEnd Reason)
{
	if (!bMoving || KeepsInPassage(Reason)) { return; }
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] lets go of %s (%d)"), *GetNameSafe(Enemy), *GetNameSafe(Plan.Support.Get()), static_cast<int32>(Reason));
	Stop(Reason);
	bFalling = true;
	UEnemyMovementComponent* Movement = GetMovement();
	Movement->Velocity = FVector::ZeroVector;
	Movement->SetMovementMode(MOVE_Falling);
}

void UEnemyTraversalComponent::NotifyMovementTakenOver()
{
	if (!bMoving) { return; }
	if (KeepsInPassage(EEnemyTraversalEnd::Pushed))
	{
		GetMovement()->StartTraversalMode();
		return;
	}
	Stop(EEnemyTraversalEnd::Pushed);
	bFalling = true;
}

void UEnemyTraversalComponent::NotifyLanded()
{
	bFalling = false;
}

void UEnemyTraversalComponent::Shutdown()
{
	RequestedWay.Reset();
	if (IsInPassage())
	{
		// No room to fall over.
		bLiesInPassage = true;
		bMoving = bSegmentStarted = false;
		ReleasePassage();
		EnableHitBody(false);
		return;
	}
	if (IsHanging()) { Stop(LastEnd); }
	RestoreBody();
}

void UEnemyTraversalComponent::ReleasePassage()
{
	if (AEnemyCrawlPassage* Passage = GetPassage()) { Passage->Release(Enemy); }
}

void UEnemyTraversalComponent::ReleaseLadder()
{
	if (ADestructibleLadder* Ladder = GetLadder()) { Ladder->ReleaseClimb(Enemy); }
	if (GetWorld()) { GetWorld()->GetTimerManager().SetTimer(IgnoredLadderTimer, this, &UEnemyTraversalComponent::UpdateIgnoredLadder, 0.1f, true); }
}

void UEnemyTraversalComponent::UpdateIgnoredLadder()
{
	if (bMoving || !Enemy) { return; }
	UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	ADestructibleLadder* Ladder = IgnoredLadder.Get();
	if (Ladder && Ladder->IsClimbable())
	{
		const FLadderGeometry Geometry = Ladder->GetGeometry();
		const FVector Feet = Ladder->GetLadderTransform().InverseTransformPosition(Enemy->GetNavAgentLocation());
		const double Reach = Capsule->GetScaledCapsuleRadius() + 3.0;
		if (FMath::Abs(Feet.X) < Reach && FMath::Abs(Feet.Y) < Geometry.Width * 0.5 + Reach && Feet.Z < Geometry.GetRailTop()) { return; }
	}
	if (Ladder) { Capsule->IgnoreActorWhenMoving(Ladder, false); }
	IgnoredLadder.Reset();
	GetWorld()->GetTimerManager().ClearTimer(IgnoredLadderTimer);
}

void UEnemyTraversalComponent::NotifyDamage(float Amount, float MaxHealth)
{
	const FEnemyTraversalSettings& Settings = GetSettings();
	if (!bMoving || Settings.FallDamageThreshold <= 0.f || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - RecentDamageSince > Settings.FallDamageWindow)
	{
		RecentDamage = 0.f;
		RecentDamageSince = Now;
	}
	RecentDamage += Amount;
	if (RecentDamage < Settings.FallDamageThreshold * MaxHealth - KINDA_SMALL_NUMBER) { return; }
	// Nothing to let go of in a jump: staggers after the landing.
	if (Plan.Type == EEnemyTraversalType::Jump) { bHurtInFlight = true; }
	else { Drop(EEnemyTraversalEnd::Damage); }
}

void UEnemyTraversalComponent::BlockWay(const AActor* Way, float Seconds)
{
	if (Way && GetWorld()) { BlockedWays.Add(Way, GetWorld()->GetTimeSeconds() + (Seconds < 0.f ? GetSettings().FailureCooldown : Seconds)); }
}

bool UEnemyTraversalComponent::IsWayBlocked(const AActor* Way) const
{
	const float* Until = BlockedWays.Find(Way);
	return Until && GetWorld() && GetWorld()->GetTimeSeconds() < *Until;
}

void UEnemyTraversalComponent::NotifyAttack()
{
	LastAttackAt = GetWorld()->GetTimeSeconds();
}

float UEnemyTraversalComponent::GetAttackAlpha() const
{
	const float Age = GetWorld() ? GetWorld()->GetTimeSeconds() - LastAttackAt : BIG_NUMBER;
	return Age < AttackArmTime ? FMath::Sin(UE_PI * FMath::Sqrt(Age / AttackArmTime)) : 0.f;
}

FEnemyLadderPose UEnemyTraversalComponent::GetLadderPose() const
{
	FEnemyLadderPose Pose;
	const ADestructibleLadder* Ladder = GetLadder();
	if (!bMoving || !Ladder || Plan.Segments.IsEmpty()) { return Pose; }
	const FEnemyTraversalSegment& Segment = Plan.Segments[FMath::Min(SegmentIndex, Plan.Segments.Num() - 1)];
	Pose.bActive = true;
	Pose.Climb.Rung = Segment.Rung;
	Pose.Climb.Direction = bSegmentStarted ? Segment.RungStep : 0;
	Pose.Climb.Progress = Progress;
	Pose.Geometry = Ladder->GetGeometry();
	Pose.Ladder = Ladder->GetLadderTransform();
	// Lets go early, takes hold late.
	const float Alpha = Segment.StartGrip < Segment.EndGrip ? (Progress - 0.4f) / 0.5f : Progress / 0.6f;
	Pose.Weight = FMath::Lerp(Segment.StartGrip, Segment.EndGrip, FMath::SmoothStep(0.f, 1.f, Alpha));
	return Pose;
}

FEnemyLinkPose UEnemyTraversalComponent::GetLinkPose() const
{
	FEnemyLinkPose Pose;
	if (!bMoving || Plan.Type == EEnemyTraversalType::Ladder || Plan.Segments.IsEmpty()) { return Pose; }
	const FEnemyTraversalSegment& Segment = Plan.Segments[FMath::Min(SegmentIndex, Plan.Segments.Num() - 1)];
	Pose.Edge = Plan.Edge;
	Pose.Yaw = Segment.EndYaw;
	Pose.Squat = Segment.bCrouches ? 32.f * FMath::Sin(UE_PI * FMath::Sqrt(Progress)) : 0.f;
	if (Plan.bHasEdge && !Segment.bBallistic)
	{
		// Pulls itself up with the hands, then sets a foot on the edge and stands up over it.
		const float Left = Plan.Edge.Z - Enemy->GetNavAgentLocation().Z;
		const bool bAcross = Segment.EndGrip < Segment.StartGrip;
		const float Up = bAcross ? FMath::SmoothStep(0.2f, 1.f, Progress) : 0.f;
		const float Onto = FMath::SmoothStep(-110.f, -45.f, -Left) * (Segment.EndGrip > Segment.StartGrip ? 0.f : 1.f);
		Pose.EdgeWeight = (bAcross ? 0.f : FMath::Lerp(Segment.StartGrip, Segment.EndGrip, FMath::SmoothStep(0.f, 1.f, Progress))) * FMath::SmoothStep(45.f, 95.f, Left);
		Pose.StepWeight = Onto * (1.f - Up);
		Pose.Squat = 48.f * Onto * (1.f - Up);
	}
	Pose.bInAir = bSegmentStarted && Segment.bBallistic;
	return Pose;
}

FString UEnemyTraversalComponent::Describe() const
{
	if (bFalling) { return TEXT("falling"); }
	if (!bMoving) { return FString(); }
	const FEnemyTraversalSegment& Segment = Plan.Segments[FMath::Min(SegmentIndex, Plan.Segments.Num() - 1)];
	if (Plan.Type == EEnemyTraversalType::Crawl)
	{
		return FString::Printf(TEXT("vent %d/%d%s%s"), SegmentIndex + 1, Plan.Segments.Num(), bCrawlsBack ? TEXT("  back") : TEXT(""), IsBlocked() ? TEXT("  blocked") : TEXT(""));
	}
	if (Plan.Type == EEnemyTraversalType::Surface)
	{
		return FString::Printf(TEXT("%s %d/%d%s"), IsHoldingStill() ? TEXT("hangs on the ceiling") : Segment.bOnCeiling ? TEXT("ceiling") : TEXT("wall"), SegmentIndex + 1, Plan.Segments.Num(), IsBlocked() ? TEXT("  blocked") : TEXT(""));
	}
	if (Plan.Type != EEnemyTraversalType::Ladder)
	{
		return FString::Printf(TEXT("%s %d/%d%s"), Plan.Type == EEnemyTraversalType::Jump ? TEXT("jump") : TEXT("mantle"), SegmentIndex + 1, Plan.Segments.Num(), IsBlocked() ? TEXT("  blocked") : TEXT(""));
	}
	return FString::Printf(TEXT("ladder %s  rung %d%s"), Plan.bUp ? TEXT("up") : TEXT("down"), Segment.Rung, IsBlocked() ? TEXT("  blocked") : TEXT(""));
}

void UEnemyTraversalComponent::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	if (!bMoving || !GetWorld()) { return; }
	for (int32 Index = 0; Index < Plan.Segments.Num(); ++Index)
	{
		const FEnemyTraversalSegment& Segment = Plan.Segments[Index];
		for (int32 Piece = 0; Piece < (Segment.bBallistic ? 10 : 1); ++Piece)
		{
			const float Size = Segment.bBallistic ? 0.1f : 1.f;
			DrawDebugLine(GetWorld(), Segment.GetPlace(Piece * Size), Segment.GetPlace((Piece + 1) * Size), Index < SegmentIndex ? FColor::Silver : Index == SegmentIndex ? FColor::Yellow : FColor::Green, false, 0.f, 0, 2.f);
		}
		DrawDebugPoint(GetWorld(), Segment.End, 6.f, FColor::White, false, 0.f);
	}
	DrawDebugSphere(GetWorld(), Plan.ExitLocation, 15.f, 8, FColor::Green, false, 0.f);
#endif
}
