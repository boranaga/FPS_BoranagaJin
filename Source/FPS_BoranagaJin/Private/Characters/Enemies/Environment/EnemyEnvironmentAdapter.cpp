#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"

#include "Characters/DamageParams.h"
#include "Characters/Enemies/Environment/EnemyTacticalInteractable.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Pawn.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleLight.h"
#include "Objects/ElevatorLandingDoor.h"
#include "Objects/EmergencyLight.h"
#include "Objects/ExitDoor.h"

namespace EnemyEnvironment
{
	IEnemyTacticalInteractable* FindInterface(AActor* Actor)
	{
		if (!IsValid(Actor)) { return nullptr; }
		if (IEnemyTacticalInteractable* Interface = Cast<IEnemyTacticalInteractable>(Actor)) { return Interface; }
		UActorComponent* Component = Actor->FindComponentByInterface(UEnemyTacticalInteractable::StaticClass());
		return Component ? Cast<IEnemyTacticalInteractable>(Component) : nullptr;
	}

	const IEnemyTacticalInteractable* FindInterface(const AActor* Actor)
	{
		return FindInterface(const_cast<AActor*>(Actor));
	}

	bool IsCandidate(const AActor* Actor)
	{
		return IsValid(Actor) && (Actor->IsA<ADestructibleLight>() || Actor->IsA<ADestructibleDoor>() ||
			FindInterface(Actor) != nullptr);
	}

	bool IsBlocked(const AActor* Actor)
	{
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed()) { return true; }
		if (Actor->ActorHasTag(BlockedTag)) { return true; }
		// Built-in protection: the way out and the emergency lighting are never AI tools (E02).
		if (Actor->IsA<AExitDoor>() || Actor->IsA<AEmergencyLight>()) { return true; }
		// Only the elevator itself moves its landing doors.
		if (Actor->IsA<AElevatorLandingDoor>()) { return true; }
		// A sensor undoes whatever an Enemy does to its door.
		if (const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Actor); Door && Door->IsAutomatic()) { return true; }
		const IEnemyTacticalInteractable* Interface = FindInterface(Actor);
		return Interface && Interface->IsEnemyInteractionBlocked();
	}

	static FVector GroundSpotNear(const AActor* Target, const AActor* Requester, float StandOff)
	{
		const FVector Location = Target->GetActorLocation();
		if (!Requester) { return Location; }
		const FVector From = Requester->GetActorLocation();
		FVector Spot(Location.X, Location.Y, From.Z);
		const FVector Back = (From - Spot).GetSafeNormal2D();
		return Spot + Back * StandOff;
	}

	void QueryOffers(AActor* Target, const AActor* Requester, TArray<FEnemyEnvironmentOffer>& OutOffers)
	{
		if (IsBlocked(Target)) { return; }

		if (const ADestructibleLight* Light = Cast<ADestructibleLight>(Target))
		{
			// Only a light that is really giving light now is worth anything.
			if (!Light->IsLightOn() || !Light->HasExternalPower()) { return; }
			FEnemyEnvironmentOffer Offer;
			Offer.Target = Target;
			Offer.InteractionLocation = GroundSpotNear(Target, Requester, 80.f);
			Offer.BaseBenefit01 = 0.6f;
			if (Light->CanBeDamagedByAI())
			{
				Offer.Action = EEnemyEnvironmentAction::DamageLight;
				Offer.bIrreversible = true;
			}
			else
			{
				Offer.Action = EEnemyEnvironmentAction::TurnOffLight;
			}
			OutOffers.Add(Offer);
			return;
		}

		if (const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target))
		{
			// The emergency system owns locked doors; a moving door is mid-request.
			if (Door->IsEmergencyLocked() || Door->IsDoorMoving() || Door->IsDead()) { return; }
			FEnemyEnvironmentOffer Offer;
			Offer.Target = Target;
			Offer.Action = Door->IsDoorOpen() ? EEnemyEnvironmentAction::CloseDoor : EEnemyEnvironmentAction::OpenDoor;
			const FVector From = Requester ? Requester->GetActorLocation() : Door->GetActorLocation();
			const FVector Surface = Door->GetEnemyBreachSurfacePoint(From);
			Offer.InteractionLocation = Surface + (From - Surface).GetSafeNormal2D() * 90.f;
			Offer.InteractionLocation.Z = From.Z;
			Offer.BaseBenefit01 = 0.5f;
			OutOffers.Add(Offer);
			return;
		}

		if (const IEnemyTacticalInteractable* Interface = FindInterface(Target))
		{
			Interface->QueryEnemyOffers(Requester, OutOffers);
		}
	}

	bool TryExecute(AActor* Target, AActor* Requester, int32 PlanId, EEnemyEnvironmentAction Action)
	{
		if (IsBlocked(Target)) { return false; }

		// The action must still be on offer: nothing is forced past the object's own rules.
		TArray<FEnemyEnvironmentOffer> Offers;
		QueryOffers(Target, Requester, Offers);
		if (!Offers.ContainsByPredicate([Action](const FEnemyEnvironmentOffer& Offer) { return Offer.Action == Action; }))
		{
			return false;
		}

		if (ADestructibleLight* Light = Cast<ADestructibleLight>(Target))
		{
			if (Action == EEnemyEnvironmentAction::DamageLight)
			{
				// The normal damage path, so breaking, effects and Save state stay the light's own.
				FDamageParams Damage;
				Damage.DamageAmount = Light->GetRemainingDurability() + 1.f;
				Damage.DamageType = EGameDamageType::Melee;
				Damage.DamageCauser = Requester;
				if (const APawn* Pawn = Cast<APawn>(Requester)) { Damage.InstigatorController = Pawn->GetController(); }
				if (Requester)
				{
					Damage.ImpulseDirection = (Light->GetActorLocation() - Requester->GetActorLocation()).GetSafeNormal();
				}
				Light->ReceiveDamage(Damage);
			}
			else
			{
				Light->TurnOffLight();
			}
			return true;
		}

		if (ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target))
		{
			Door->SetDoorOpenBy(Action == EEnemyEnvironmentAction::OpenDoor, Requester);
			return true;
		}

		IEnemyTacticalInteractable* Interface = FindInterface(Target);
		return Interface && Interface->TryExecuteEnemyAction(Requester, PlanId, Action);
	}

	bool IsActionDone(const AActor* Target, EEnemyEnvironmentAction Action)
	{
		switch (Action)
		{
		case EEnemyEnvironmentAction::DamageLight:
		case EEnemyEnvironmentAction::TurnOffLight:
		{
			// A destroyed light actor is also dark.
			const ADestructibleLight* Light = Cast<ADestructibleLight>(Target);
			return !IsValid(Light) || !Light->IsLightOn() || Light->IsDead();
		}
		case EEnemyEnvironmentAction::OpenDoor:
		case EEnemyEnvironmentAction::CloseDoor:
		{
			const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target);
			return IsValid(Door) && Door->IsDoorOpen() == (Action == EEnemyEnvironmentAction::OpenDoor);
		}
		default:
			// Props: the impulse itself is the result.
			return IsValid(Target);
		}
	}

	void ReadObservedState(const AActor* Target, FEnemyKnownObject& InOutKnown)
	{
		if (!IsValid(Target)) { return; }
		InOutKnown.Location = Target->GetActorLocation();
		if (const ADestructibleLight* Light = Cast<ADestructibleLight>(Target))
		{
			InOutKnown.bIsLight = true;
			InOutKnown.bLightOn = Light->IsLightOn() && Light->HasExternalPower() && !Light->IsDead();
		}
		else if (const ADestructibleDoor* Door = Cast<ADestructibleDoor>(Target))
		{
			InOutKnown.bIsDoor = true;
			InOutKnown.bDoorOpen = Door->IsDoorOpen();
			InOutKnown.bDoorLocked = Door->IsEmergencyLocked();
		}
	}

	FString ActionName(EEnemyEnvironmentAction Action)
	{
		const UEnum* Enum = StaticEnum<EEnemyEnvironmentAction>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Action)) : FString::FromInt(static_cast<int32>(Action));
	}
}
