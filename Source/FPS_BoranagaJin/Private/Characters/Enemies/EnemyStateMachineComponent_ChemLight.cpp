// Reaction to the glow sticks of the player (Docs/EnemyAI_Design.md 12.23). Not a state: it uses Investigate.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/Cognition/EnemyEvidence.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Engine/World.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"
#include "Items/Weapons/ThrowableWeapon/FlareSubsystem.h"
#include "Objects/Fire/FireSubsystem.h"

bool UEnemyStateMachineComponent::CanNoticeChemLights() const
{
	return bInvestigateChemLight && CurrentState != EEnemyStateType::Dead && !IsDefensiveState();
}

bool UEnemyStateMachineComponent::KnowsChemLight(const AChemLightMarker& Stick) const
{
	return Stick.WasRestored() || SeenChemLights.Contains(Stick.GetInstanceID());
}

void UEnemyStateMachineComponent::NotifyChemLightSeen(const AChemLightMarker& Stick)
{
	if (!GetWorld() || !CanNoticeChemLights() || KnowsChemLight(Stick)) { return; }
	SeenChemLights.Add(Stick.GetInstanceID());
	const FVector Place = Stick.GetActorLocation();
	// Says little about where the player is now.
	RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::MarkerSeen, Place, 0.15f, 800.f));

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < ChemLightReadyAt || HasPriorityPlayerPositionMemory()) { return; }
	if (CurrentState == EEnemyStateType::Investigate)
	{
		// Mostly the noise of this stick. Another clue, such as a shot, is worth more than the stick.
		ChemLightReadyAt = Now + ChemLightInvestigateCooldown;
		return;
	}
	if (CurrentState != EEnemyStateType::Idle && CurrentState != EEnemyStateType::Patrol &&
		CurrentState != EEnemyStateType::TrackBlood && CurrentState != EEnemyStateType::Search)
	{
		return;
	}
	const UFlareSubsystem* Flares = GetWorld()->GetSubsystem<UFlareSubsystem>();
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	if ((Flares && Flares->IsLitAt(Place)) || (Fires && Fires->FindFireAt(Place))) { return; }

	ChemLightReadyAt = Now + ChemLightInvestigateCooldown;
	ProcessUnconfirmedInvestigationClue(Place, 10.f);
}
