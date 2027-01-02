// Presses the ON / OFF panel of a generator or temperature regulator (Docs/EnemyAI_Design.md 12.44).

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Components/CapsuleComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "NavigationSystem.h"
#include "Objects/DoorControlPanel.h"
#include "Objects/PowerSwitchPanel.h"

namespace
{
	/** The hand stays on the button this long after the press. */
	constexpr float PressHandHold = 0.15f;
}

bool UEnemyStateMachineComponent::CanStartMachineAction(bool bTurnOff) const
{
	if (!Enemy || !bInitialStateEntered || bTargetCurrentlyVisible || bSightDecisionPending || IsTraversing() || IsOpeningDoor()) { return false; }
	switch (CurrentState)
	{
	case EEnemyStateType::Idle:
	case EEnemyStateType::Patrol:
	case EEnemyStateType::Search:
		return true;
	case EEnemyStateType::Observe:
	case EEnemyStateType::Stalk:
		return bTurnOff;
	default:
		return false;
	}
}

bool UEnemyStateMachineComponent::FindMachineStandLocation(const APowerSwitchPanel& Panel, float ReachHeight, FVector& OutLocation) const
{
	const UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav || !Enemy) { return false; }

	const FVector Outward = Panel.GetActorForwardVector().GetSafeNormal2D();
	const float Body = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f;
	for (const float Distance : { FMath::Max(Body, DoorOpenReach * 0.6f), DoorOpenReach * 0.9f })
	{
		// The floor below the panel, as far down as the hand may be from it.
		const FVector Place = Panel.GetActorLocation() + Outward * Distance - FVector(0.f, 0.f, ReachHeight * 0.5f);
		FNavLocation Projected;
		if (!Nav->ProjectPointToNavigation(Place, Projected, FVector(40.f, 40.f, ReachHeight * 0.5f + 10.f))) { continue; }
		const FVector FromPanel = Projected.Location - Panel.GetActorLocation();
		if (-FromPanel.Z <= ReachHeight && (FromPanel | Outward) > 0.0 && FromPanel.Size2D() <= DoorOpenReach && IsReachableByCompletePath(Projected.Location, true))
		{
			OutLocation = Projected.Location;
			return true;
		}
	}
	return false;
}

bool UEnemyStateMachineComponent::IsMachineAction() const
{
	return ActiveIntent.IsValid() && ActiveIntent.ExecState == EEnemyStateType::InteractEnvironment && ActiveIntent.InteractTarget.IsValid() && ActiveIntent.InteractTarget->IsA<APowerSwitchPanel>();
}

bool UEnemyStateMachineComponent::IsAtMachinePanel() const
{
	const AActor* Panel = ActiveIntent.InteractTarget.Get();
	if (!Panel || !Enemy) { return false; }
	const FVector FromPanel = Enemy->GetActorLocation() - Panel->GetActorLocation();
	return FromPanel.Size2D() <= DoorOpenReach && (FromPanel | Panel->GetActorForwardVector()) > 0.0 &&
		(FVector::Dist2D(Enemy->GetActorLocation(), ActiveIntent.GoalLocation) <= 20.0 || !IsValid(AIController) || !AIController->IsFollowingAPath());
}

bool UEnemyStateMachineComponent::IsFacingPanel(const AActor* Panel) const
{
	return Panel && Enemy && ((Panel->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D() | Enemy->GetActorForwardVector()) >= 0.9;
}

bool UEnemyStateMachineComponent::GetPressHand(FVector& OutPlace, bool& bOutRight) const
{
	if (!Enemy || !GetWorld()) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const UControlPanelButtonComponent* Button = nullptr;
	if (CurrentState == EEnemyStateType::InteractEnvironment && IsMachineAction() && bEnvironmentCommitted && (MachinePressedAt < 0.f || Now - MachinePressedAt < PressHandHold))
	{
		Button = EnemyEnvironment::GetMachineButton(ActiveIntent.InteractTarget.Get(), GetEnvironmentAction());
	}
	else if (DoorOpenPanel.IsValid() && (DoorOpenStep == EEnemyDoorOpenStep::Press || (DoorOpenStep == EEnemyDoorOpenStep::Wait && Now - DoorPressedAt < PressHandHold)))
	{
		Button = DoorOpenPanel->GetOpenButton();
	}
	if (!Button) { return false; }
	OutPlace = Button->GetComponentLocation();
	// The hand on the side of the button. Straight ahead it is the right one.
	bOutRight = ((OutPlace - Enemy->GetActorLocation()) | Enemy->GetActorRightVector()) >= -10.0;
	return true;
}

FString UEnemyStateMachineComponent::DescribeMachineAction() const
{
	if (CurrentState != EEnemyStateType::InteractEnvironment || !IsMachineAction()) { return FString(); }
	const APowerSwitchPanel* Panel = CastChecked<APowerSwitchPanel>(ActiveIntent.InteractTarget.Get());
	return FString::Printf(TEXT("%s %s  (%s)"), GetEnvironmentAction() == EEnemyEnvironmentAction::TurnOnMachine ? TEXT("ON") : TEXT("OFF"),
		*GetNameSafe(Panel->GetMachine()), !bEnvironmentCommitted ? TEXT("walks there") : MachinePressedAt < 0.f ? TEXT("presses") : TEXT("done"));
}
