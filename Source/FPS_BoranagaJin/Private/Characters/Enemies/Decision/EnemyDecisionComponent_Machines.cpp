// Which generator or temperature regulator to turn off or on (Docs/EnemyAI_Design.md 12.44).

#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"

#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Engine/World.h"
#include "Objects/PowerGenerator.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Objects/TemperatureRegulator.h"

namespace
{
	/** After a plan that did not end with the press. */
	constexpr float MachineRetryDelay = 10.f;
	/** The player is unlikely to be in the room below this chance. */
	constexpr float MachineRoomEmptyChance = 0.25f;
	/** For the other kind of machine than last time. */
	constexpr float MachineChangeBonus = 0.1f;
	/** Paths looked for in one search. */
	constexpr int32 MachineMaxPaths = 3;

	const TArray<TObjectPtr<ARoom>>* GetMachineRooms(const AActor* Machine)
	{
		if (const APowerGenerator* Generator = Cast<APowerGenerator>(Machine)) { return &Generator->GetPoweredRooms(); }
		if (const ATemperatureRegulator* Regulator = Cast<ATemperatureRegulator>(Machine)) { return &Regulator->GetControlledRooms(); }
		return nullptr;
	}
}

float UEnemyDecisionComponent::GetPlayerChanceAt(const AActor* Machine) const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	const TArray<TObjectPtr<ARoom>>* Rooms = GetMachineRooms(Machine);
	if (!Tactics || !Memory || !Rooms || Memory->GetLocationConfidence() < Settings.MinimumCueConfidence) { return 0.f; }

	TMap<FName, TArray<FName>> Graph;
	Tactics->GetAdjacency(Graph);
	const TMap<FName, float>& Belief = Memory->GetRoomBelief();
	TMap<FName, float> Soon = Belief;
	EnemyBeliefMath::Predict(Soon, Graph, 4.f, Memory->BeliefMoveRate);
	float Chance = 0.f;
	for (const ARoom* Room : *Rooms)
	{
		const FName Node = FindRoomNode(Room);
		if (!Node.IsNone()) { Chance += FMath::Max(Belief.FindRef(Node), Soon.FindRef(Node)); }
	}
	return FMath::Min(Chance, 1.f);
}

bool UEnemyDecisionComponent::FindMachineOffer(bool bTurnOn, FEnemyEnvironmentOffer& OutOffer, bool bOnlyPlayers) const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Memory || !Enemy || !StateMachine) { return false; }
	const FEnemyMachineSettings& Rules = Settings.Machines;
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Location = Enemy->GetActorLocation();

	FVector View, PlayerGuess;
	const AActor* Ignore = nullptr;
	const bool bJustSeen = StateMachine->HasPriorityPlayerPositionMemory() && GetThreatView(View, PlayerGuess, Ignore);

	TArray<TPair<float, APowerSwitchPanel*>> Found;
	for (const TPair<TWeakObjectPtr<AActor>, FEnemyKnownObject>& Pair : Memory->GetKnownObjects())
	{
		APowerSwitchPanel* Panel = Cast<APowerSwitchPanel>(Pair.Key.Get());
		const FEnemyKnownObject& Known = Pair.Value;
		// What it believes, not what is: the real state shows when it gets there.
		if (!Panel || Known.MachineState != (bTurnOn ? EPowerSwitchState::Off : EPowerSwitchState::On) || Now < Known.FailedUntil || EnemyEnvironment::IsBlocked(Panel)) { continue; }
		const float Distance = FVector::Dist(Location, Panel->GetActorLocation());
		if (Distance > Rules.MaxDistance) { continue; }

		const AActor* Machine = Panel->GetMachine();
		const bool bGenerator = Machine->IsA<APowerGenerator>();
		const FEnemyMachineRecord Record = Tactics->GetMachineRecord(Machine);
		const float Chance = GetPlayerChanceAt(Machine);
		float Score = 0.f;
		if (bTurnOn)
		{
			if (Now - Record.EnemyOnAt < Rules.TurnOnCooldown || (bOnlyPlayers && Record.bOffByEnemy)) { continue; }
			if (Record.bOffByEnemy ? Now - Record.EnemyOffAt < (bGenerator ? Rules.DarkHoldTime : Rules.ColdHoldTime) || Chance >= MachineRoomEmptyChance : !Known.bOffByOther) { continue; }
			Score = 1.f - 0.4f * Distance / Rules.MaxDistance;
		}
		else
		{
			if (!(bGenerator ? Rules.bTurnOffGenerators : Rules.bTurnOffRegulators)) { continue; }
			if (Now - Record.EnemyOffAt < Rules.TurnOffCooldown || Now - Record.PlayerOnAt < Rules.PlayerRestoredProtection) { continue; }
			if (bJustSeen && FVector::Dist(PlayerGuess, Panel->GetActorLocation()) < Rules.MinPlayerDistance) { continue; }
			if (Chance <= 0.f || EnemyEnvironment::IsPlayerInPoweredElevator(Machine)) { continue; }
			Score = Chance * (bGenerator ? 1.f : 0.8f) * (1.f - 0.4f * Distance / Rules.MaxDistance) - 0.5f * GetEffectiveHazard01(Known.NodeId);
			if (Score < Rules.MinimumScore) { continue; }
			if (bTurnedOffMachine && bGenerator != bLastOffWasGenerator) { Score += MachineChangeBonus; }
		}
		Found.Emplace(Score, Panel);
	}

	Found.Sort([](const TPair<float, APowerSwitchPanel*>& A, const TPair<float, APowerSwitchPanel*>& B) { return A.Key > B.Key; });
	for (int32 Index = 0; Index < FMath::Min(Found.Num(), MachineMaxPaths); ++Index)
	{
		APowerSwitchPanel* Panel = Found[Index].Value;
		if (!StateMachine->FindMachineStandLocation(*Panel, Rules.ReachHeight, OutOffer.InteractionLocation))
		{
			// Too high or no way to it: not looked at again on every check.
			Memory->NoteObjectFailed(Panel, Now + Settings.EnvironmentFailureCooldown);
			continue;
		}
		OutOffer.Target = Panel;
		OutOffer.Action = bTurnOn ? EEnemyEnvironmentAction::TurnOnMachine : EEnemyEnvironmentAction::TurnOffMachine;
		return true;
	}
	return false;
}

bool UEnemyDecisionComponent::TryStartMachineAction()
{
	if (!Settings.Machines.bEnable || bShutDown || !CacheComponents() || !GetWorld() || !StateMachine->IsStrategicModeActive()) { return false; }
	if (GetWorld()->GetTimeSeconds() < NextMachineActionAt || !StateMachine->CanStartMachineAction(true)) { return false; }

	FEnemyEnvironmentOffer Offer;
	// What the player did comes first, its own tracks last.
	const bool bMayTurnOn = Settings.Machines.bTurnOn && StateMachine->CanStartMachineAction(false);
	const bool bFound = (bMayTurnOn && FindMachineOffer(true, Offer, true)) || FindMachineOffer(false, Offer) || (bMayTurnOn && FindMachineOffer(true, Offer));
	if (!bFound || !SubmitStrategy(EEnemyStrategy::ManipulateEnvironment, FEnemyDecisionContext(), &Offer)) { return false; }
	// Shortened when the button is not pressed.
	NextMachineActionAt = GetWorld()->GetTimeSeconds() + Settings.Machines.EnemyCooldown;
	return true;
}

void UEnemyDecisionComponent::NoteMachinePlanFinished(const AActor* Target, EEnemyPlanResult Result)
{
	const APowerSwitchPanel* Panel = Cast<APowerSwitchPanel>(Target);
	if (!Panel || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Result != EEnemyPlanResult::Succeeded)
	{
		NextMachineActionAt = Now + MachineRetryDelay;
		return;
	}
	NextMachineActionAt = Now + Settings.Machines.EnemyCooldown;
	const IPowerSwitchInterface* Switch = Cast<IPowerSwitchInterface>(Panel->GetMachine());
	if (Switch && Switch->GetPowerSwitchState() == EPowerSwitchState::Off)
	{
		bTurnedOffMachine = true;
		bLastOffWasGenerator = Panel->GetMachine()->IsA<APowerGenerator>();
	}
}
