#include "Objects/FireAreaComponent.h"

#include "AI/NavigationModifier.h"
#include "AI/Navigation/NavigationRelevantData.h"
#include "Characters/BurnStatusComponent.h"
#include "Characters/DamageParams.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interface/DamageInterface.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Objects/DestructibleObject.h"
#include "Objects/Fire/BlastLibrary.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Fire/FireZone.h"
#include "TimerManager.h"

UNavArea_Fire::UNavArea_Fire()
{
	DefaultCost = 20.f;
	DrawColor = FColor(255, 90, 0);
}

UFireAreaComponent::UFireAreaComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	InitSphereRadius(FireAreaRadius);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionObjectType(ECC_WorldDynamic);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(true);
}

void UFireAreaComponent::BeginPlay()
{
	Super::BeginPlay();
	SetSphereRadius(FireAreaRadius);
	// Blueprints saved the old overlap settings.
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
}

void UFireAreaComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DeactivateFireArea();
	Super::EndPlay(EndPlayReason);
}

void UFireAreaComponent::SetFlames(const TArray<FVector>& Locations, float Radius, const FFireDamageProfile& Profile)
{
	bUseFlames = true;
	FlameProfile = Profile;
	DamageInterval = 0.25f;
	FireAreaDamage = Profile.DamagePerSecond * DamageInterval;
	FireAreaRadius = Radius + FlameRadius;
	SetSphereRadius(FireAreaRadius);
	Flames.Reset();
	for (const FVector& Location : Locations) { Flames.Add({ Location, false }); }
}

void UFireAreaComponent::LightFlame(int32 Index)
{
	if (Flames.IsValidIndex(Index)) { Flames[Index].bBurning = true; }
}

void UFireAreaComponent::ActivateFireArea(AActor* InFireCauser)
{
	if (!GetWorld()) { return; }
	FireCauser = InFireCauser;
	bFireActive = true;
	ContactSeconds.Reset();
	SetSphereRadius(FireAreaRadius);
	GetWorld()->GetTimerManager().SetTimer(FireDamageTimerHandle, this, &UFireAreaComponent::ApplyFireAreaDamage, FMath::Max(0.05f, DamageInterval), true);
	if (UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>()) { Fires->AddFire(this); }
	UpdateNavigation();
}

void UFireAreaComponent::DeactivateFireArea()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireDamageTimerHandle);
		if (UFireSubsystem* Fires = World->GetSubsystem<UFireSubsystem>()) { Fires->RemoveFire(this); }
	}
	FireCauser = nullptr;
	ContactSeconds.Reset();
	if (bFireActive)
	{
		bFireActive = false;
		UpdateNavigation();
	}
}

bool UFireAreaComponent::ContainsPoint(const FVector& Point, float Margin) const
{
	if (!bUseFlames) { return FVector::DistSquared(Point, GetComponentLocation()) <= FMath::Square(GetScaledSphereRadius() + Margin); }
	return Flames.ContainsByPredicate([&Point, Margin](const FFlame& Flame)
	{
		return FVector::DistSquared2D(Point, Flame.Location) <= FMath::Square(FlameRadius + Margin) &&
			Point.Z >= Flame.Location.Z - 60.f && Point.Z <= Flame.Location.Z + FlameHeight;
	});
}

bool UFireAreaComponent::ReachesFloorPoint(const FVector& Point, float Margin) const
{
	if (!ContainsPoint(Point, Margin)) { return false; }
	const FVector Up(0.f, 0.f, 50.f);
	FHitResult Hit;
	if (!bUseFlames) { return !AFireZone::TraceStructure(GetWorld(), GetFireCenter(), Point + Up, Hit, GetOwner()); }
	return Flames.ContainsByPredicate([&](const FFlame& Flame)
	{
		return FVector::DistSquared2D(Point, Flame.Location) <= FMath::Square(FlameRadius + Margin) &&
			!AFireZone::TraceStructure(GetWorld(), Flame.Location + Up, Point + Up, Hit, GetOwner());
	});
}

FVector UFireAreaComponent::GetFireCenter() const
{
	if (bUseFlames && !Flames.IsEmpty()) { return Flames[0].Location + FVector(0.f, 0.f, 50.f); }
	return GetOwner() ? Blast::GetTargetPoint(GetOwner()) : GetComponentLocation();
}

double UFireAreaComponent::GetHeatInFlames() const
{
	if (!bFireActive) { return 0.0; }
	if (!bUseFlames) { return GetDefault<UTemperatureSettings>()->FlamesPerObject; }
	int32 Burning = 0;
	for (const FFlame& Flame : Flames) { Burning += Flame.bBurning ? 1 : 0; }
	return Burning;
}

float UFireAreaComponent::GetWarmth01(const FVector& Point, float Radius) const
{
	if (!bFireActive || !(Radius > 0.f)) { return 0.f; }
	FVector Source = GetFireCenter();
	double Best = bUseFlames ? TNumericLimits<double>::Max() : FVector::DistSquared(Point, Source);
	if (bUseFlames)
	{
		for (const FFlame& Flame : Flames)
		{
			const FVector Middle = Flame.Location + FVector(0.f, 0.f, 50.f);
			const double Distance = FVector::DistSquared(Point, Middle);
			if (Flame.bBurning && Distance < Best) { Best = Distance; Source = Middle; }
		}
	}
	FHitResult Hit;
	if (Best >= FMath::Square(static_cast<double>(Radius)) || AFireZone::TraceStructure(GetWorld(), Source, Point, Hit, GetOwner())) { return 0.f; }
	return 1.f - static_cast<float>(FMath::Sqrt(Best)) / Radius;
}

bool UFireAreaComponent::Touches(const FBox& Box, FVector& OutSource) const
{
	if (!bUseFlames)
	{
		OutSource = GetFireCenter();
		return Box.ComputeSquaredDistanceToPoint(GetComponentLocation()) <= FMath::Square(GetScaledSphereRadius());
	}
	double Best = FMath::Square(FlameRadius);
	bool bTouches = false;
	for (const FFlame& Flame : Flames)
	{
		if (!Flame.bBurning || Box.Min.Z > Flame.Location.Z + FlameHeight || Box.Max.Z < Flame.Location.Z - 10.f) { continue; }
		const double Distance = FMath::Square(FMath::Max3(Box.Min.X - Flame.Location.X, 0.0, Flame.Location.X - Box.Max.X)) +
			FMath::Square(FMath::Max3(Box.Min.Y - Flame.Location.Y, 0.0, Flame.Location.Y - Box.Max.Y));
		if (Distance > Best) { continue; }
		Best = Distance;
		OutSource = Flame.Location + FVector(0.f, 0.f, 40.f);
		bTouches = true;
	}
	return bTouches;
}

void UFireAreaComponent::ApplyFireAreaDamage()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World) { return; }

	if (ADestructibleObject* Burning = bUseFlames ? nullptr : Cast<ADestructibleObject>(Owner))
	{
		Burning->UpdateBurnAir(DamageInterval);
		if (!bFireActive) { return; }
	}

	const UFireSettings* Settings = GetDefault<UFireSettings>();
	FFireDamageProfile Profile = FlameProfile;
	if (!bUseFlames)
	{
		Profile.DamagePerSecond = FireAreaDamage / FMath::Max(0.05f, DamageInterval);
		Profile.AfterburnDamagePerSecond = Settings->AfterburnDamagePerSecond;
		Profile.AfterburnDuration = Settings->AfterburnDuration;
	}

	TArray<AActor*> Found;
	Blast::FindActors(World, GetComponentLocation(), GetScaledSphereRadius() + 50.f, {}, Found);
	TArray<TWeakObjectPtr<AActor>> Targets;
	Targets.Append(Found);
	TMap<TWeakObjectPtr<AActor>, float> Contacts;
	const TWeakObjectPtr<UFireAreaComponent> WeakThis(this);
	for (const TWeakObjectPtr<AActor>& Entry : Targets)
	{
		AActor* Target = Entry.Get();
		IDamageableInterface* Damageable = Cast<IDamageableInterface>(Target);
		if (!IsValid(Target) || !Damageable || Damageable->IsDead() || (!bDamageOwner && Target == Owner)) { continue; }

		ADestructibleObject* Object = Cast<ADestructibleObject>(Target);
		if (Object && !Object->CanCatchFire()) { continue; }
		APawn* Pawn = Cast<APawn>(Target);
		FBox Box = Target->GetComponentsBoundingBox(false);
		if (Pawn)
		{
			float Radius, HalfHeight;
			Pawn->GetSimpleCollisionCylinder(Radius, HalfHeight);
			Box = FBox::BuildAABB(Pawn->GetActorLocation(), FVector(0.5f * Radius, 0.5f * Radius, HalfHeight));
		}
		FVector Source;
		if (!Box.IsValid || !Touches(Box, Source) || !Blast::HasLineOfSight(World, Source, Target, { Owner }, false)) { continue; }

		if (UBurnStatusComponent* Burn = Pawn ? Pawn->FindComponentByClass<UBurnStatusComponent>() : nullptr)
		{
			// The character takes the damage itself, so several fires do not add up.
			Burn->Expose(Profile, Owner, DamageInterval + 0.1f);
			continue;
		}

		const float Contact = ContactSeconds.FindRef(Entry) + DamageInterval;
		Contacts.Add(Entry, Contact);
		FDamageParams Damage;
		Damage.DamageAmount = FireAreaDamage;
		Damage.DamageType = EGameDamageType::Fire;
		Damage.ImpactPoint = Blast::GetTargetPoint(Target);
		Damage.HitDirection = (Damage.ImpactPoint - Source).GetSafeNormal();
		Damage.DamageCauser = Owner;
		Damageable->ReceiveDamage(Damage);
		// An exploding barrel can put an end to this fire.
		if (!WeakThis.IsValid() || !bFireActive) { return; }
		if (bIgniteOtherDestructibleObjects && Contact >= Settings->ObjectIgniteDelay && Entry.IsValid() && Object) { Object->Ignite(FireCauser ? FireCauser : Owner); }
	}
	ContactSeconds = MoveTemp(Contacts);

	if (UFireSubsystem* Fires = World->GetSubsystem<UFireSubsystem>()) { Fires->IgniteGas(this); }
}

#pragma region Navigation
void UFireAreaComponent::UpdateNavigation()
{
	// The relevance is only read when a component registers.
	if (IsRegistered() && !IsBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown && GetOwner() && !GetOwner()->IsActorBeingDestroyed()) { ReregisterComponent(); }
}

bool UFireAreaComponent::IsNavigationRelevant() const
{
	return bFireActive && CanEverAffectNavigation();
}

void UFireAreaComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	if (!bFireActive) { return; }
	if (!bUseFlames)
	{
		const float Side = GetScaledSphereRadius() * 0.8f;
		Data.Modifiers.Add(FAreaNavModifier(FVector(Side, Side, GetScaledSphereRadius()), FTransform(GetComponentLocation()), UNavArea_Fire::StaticClass()));
		return;
	}
	for (const FFlame& Flame : Flames)
	{
		Data.Modifiers.Add(FAreaNavModifier(FVector(FlameRadius, FlameRadius, 80.f), FTransform(Flame.Location), UNavArea_Fire::StaticClass()));
	}
}
#pragma endregion
