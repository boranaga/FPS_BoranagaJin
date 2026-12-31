// Vents on the way of a state (Docs/EnemyTraversal_Design.md 5.8). The state pauses, like on a ladder.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	/** From the middle of the body: about 1 m in front of its head. */
	constexpr float StrikeDistance = 160.f;
	/** The player was last seen this close to an opening. */
	constexpr float SeenAtOpening = 250.f;
	constexpr float EntryTolerance = 60.f;
	constexpr float LongestWayToOpening = 8.f;
}

bool UEnemyStateMachineComponent::CanUsePassage(const AEnemyCrawlPassage* Passage) const
{
	return Traversal.bEnableCrawl && CurrentState != EEnemyStateType::TrackBlood && CanTraverseNow(Passage) && Passage->IsUsable() && (!Passage->GetUser() || Passage->GetUser() == Enemy);
}

bool UEnemyStateMachineComponent::StartPassage(AEnemyCrawlPassage* Passage, bool bForward)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	if (IsOpeningDoor()) { CancelDoorOpen(); }
	StopAimDodge();
	Task_StopMovement();
	PursuedPassage.Reset();
	const bool bPlayerInside = IsValid(TargetActor) && Passage->IsInside(TargetActor->GetActorLocation());
	const bool bFast = CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Flee || bPlayerInside;
	// The state may have changed after the path was made, or another Enemy was faster.
	if (!CanUsePassage(Passage) || !Mover->StartPassage(Passage, bForward, bFast))
	{
		Mover->BlockWay(Passage);
		ResumeStateAfterPause(0.f, true);
		return false;
	}
	TraversalStartedAt = GetWorld()->GetTimeSeconds();
	TraversalFallStartedAt = -1.f;
	bTraversing = true;
	bFollowingClimber = false;
	HeldTransition = FEnemyHeldTransition();
	return true;
}

void UEnemyStateMachineComponent::UpdatePassageCrawl()
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	if (!Mover->GetPassage() || Mover->IsCrawlingBack() || Mover->GetCrawl() < 1.f || !IsValid(Player) || Player->IsDead() || IsFlashBlind()) { return; }
	const FVector Way = Player->GetActorLocation() - Enemy->GetActorLocation();
	if (Way.Size() > StrikeDistance || FVector::DotProduct(Way.GetSafeNormal(), Mover->GetSurfaceFrame().GetForwardVector()) < 0.6) { return; }
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyVentStrike), false, Enemy);
	Params.AddIgnoredActor(Player);
	if (GetWorld()->LineTraceTestByChannel(Enemy->GetActorLocation(), Player->GetActorLocation(), ECC_Visibility, Params)) { return; }
	// No closer: strikes until the player is out of reach.
	Mover->HoldStill(0.1f);
	Mover->KeepWaiting();
	TryLadderAttack(Player);
}

bool UEnemyStateMachineComponent::UpdatePassagePursuit(float DeltaTime)
{
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	const bool bChases = CurrentState == EEnemyStateType::Chase && IsValid(Player) && !Player->IsDead();
	if (!PursuedPassage.IsValid())
	{
		if (!bChases || !Traversal.bEnableCrawl) { return false; }
		for (const TWeakObjectPtr<AEnemyCrawlPassage>& Candidate : AEnemyCrawlPassage::GetAll())
		{
			AEnemyCrawlPassage* Passage = Candidate.Get();
			if (!Passage || Passage->GetWorld() != GetWorld() || !CanUsePassage(Passage) || !Passage->IsInside(Player->GetActorLocation())) { continue; }
			// It has to have seen where the player went.
			const FVector Seen = bTargetCurrentlyVisible ? Player->GetActorLocation() : LastSeenTargetLocation;
			const double ToStart = FVector::Dist(Seen, Passage->GetEntry(false)), ToEnd = FVector::Dist(Seen, Passage->GetEntry(true));
			if (!Passage->IsInside(Seen) && FMath::Min(ToStart, ToEnd) > SeenAtOpening) { continue; }
			PursuedPassage = Passage;
			bPursuedPassageForward = ToStart <= ToEnd;
			PassagePursuitTime = 0.f;
			StopAimDodge();
			if (IsOpeningDoor()) { CancelDoorOpen(); }
			Task_StopMovement();
			if (IsValid(AIController)) { AIController->MoveToExactLocationPoint(Passage->GetEntry(!bPursuedPassageForward), 25.f); }
			break;
		}
		if (!PursuedPassage.IsValid()) { return false; }
	}
	AEnemyCrawlPassage* Passage = PursuedPassage.Get();
	PassagePursuitTime += DeltaTime;
	// The player came out again, or another Enemy is in there now.
	if (!bChases || !CanUsePassage(Passage) || !Passage->IsInside(Player->GetActorLocation()) || PassagePursuitTime > LongestWayToOpening)
	{
		EndPassagePursuit(PassagePursuitTime > LongestWayToOpening);
		return false;
	}
	HoldTargetMemory(DeltaTime);
	if (FVector::Dist2D(Enemy->GetActorLocation(), Passage->GetEntry(!bPursuedPassageForward)) <= EntryTolerance) { return StartPassage(Passage, bPursuedPassageForward); }
	RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());
	return true;
}

void UEnemyStateMachineComponent::EndPassagePursuit(bool bBlock)
{
	if (bBlock) { Enemy->GetTraversalComponent()->BlockWay(PursuedPassage.Get()); }
	PursuedPassage.Reset();
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	Task_StopMovement();
	ResumeStateAfterPause(PassagePursuitTime, true);
}
