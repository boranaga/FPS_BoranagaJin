#include "Items/Weapons/Flamethrower.h"

#include "Camera/CameraComponent.h"
#include "Characters/BurnStatusComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Interface/DamageInterface.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Objects/DestructibleObject.h"
#include "Objects/Fire/BlastLibrary.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Fire/FireZone.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName FlameMuzzleSocket(TEXT("Muzzle"));
	/** Distance between the points of the stream that are compared with a target. */
	constexpr float StreamStep = 25.f;
	/** A target counts as burning for a little longer than one step, or the damage would have gaps. */
	constexpr float ExposureMargin = 0.1f;
}

AFlamethrower::AFlamethrower()
{
	StreamLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StreamLight"));
	StreamLight->SetupAttachment(RootComponent);
	StreamLight->SetCastShadows(false);
	StreamLight->SetLightColor(FLinearColor(1.f, 0.45f, 0.14f));
	StreamLight->SetAttenuationRadius(1200.f);
	StreamLight->SetIntensity(0.f);
	// The weapon goes through its scene components to show and hide itself. The light goes by its intensity instead.
	StreamLight->SetUsingAbsoluteLocation(true);
}

void AFlamethrower::LoadWeaponData_Upgrade()
{
	Super::LoadWeaponData_Upgrade();
	// These ways to shoot do not go through FireSingleProjectile and would look for a projectile.
	bIsHitScan_L = bIsHitScan_R = false;
	bEnableMultiProjectile_L = bEnableMultiProjectile_R = false;
	bIsAirborneAutoAimActive = false;
}

void AFlamethrower::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopStream();
	Super::EndPlay(EndPlayReason);
}

void AFlamethrower::OnDeactivateToPool()
{
	StopStream();
	Super::OnDeactivateToPool();
}

void AFlamethrower::Unequip(ACharacterPlayer* TargetCharacter)
{
	StopStream();
	Super::Unequip(TargetCharacter);
}

void AFlamethrower::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Every way out of firing (button, empty tank, menu, weapon switch) changes the state.
	if (bStreamOn && (CurrentState != EWeaponStateType::WeaponStateType_FullAutoFiring || !IsValid(Character) || Character->IsDead())) { StopStream(); }
	if (bStreamOn) { UpdateStreamEffects(DeltaTime); }
}

#pragma region Stream
void AFlamethrower::FireSingleProjectile(FWeaponFireParams* FireData, int32, float, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float, bool, AActor*)
{
	UWorld* World = GetWorld();
	if (!World || !FireData || IsGameplayItemInputBlocked() || CurrentState == EWeaponStateType::WeaponStateType_Unequipped) { return; }
	if (!IsValid(Character) || Character->IsDead() || !Character->GetController()) { return; }
	if (!HasAmmoInCurrentMag(FMath::Max(1, FireData->AmmoCost))) { return; }
	FStream Stream;
	if (!FindStream(Stream)) { return; }

	ConsumeAmmo(FireData->AmmoCost, false);

	// The real time since the last step: tapping the button calls this more often than the fire rate, and it must not burn faster.
	const double Now = World->GetTimeSeconds();
	const float Seconds = LastStepAt < 0.0 ? FullAutoShotFireRate : FMath::Min(2.f * FullAutoShotFireRate, static_cast<float>(Now - LastStepAt));
	LastStepAt = Now;

	if (Now - LastNoiseAt >= Flame.NoiseInterval || LastNoiseAt < 0.0)
	{
		LastNoiseAt = Now;
		ReportFiringSoundToAI();
	}
	AddRecoilValue(bIsZoomIn ? &ZoomRecoil : &FireData->Recoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
	ApplyGripAdjustedFireCameraShake(bIsZoomIn ? ZoomCameraShakeClass : FireData->CamShake);
	AddArmRecoil(&FireData->Armrecoil);

	// Without oxygen only unburnt fuel comes out.
	if (!UFireSubsystem::CanBurnAt(World, Stream.Origin)) { StopStream(); return; }
	StartStream();

	const TWeakObjectPtr<AFlamethrower> WeakThis(this);
	BurnTargets(Stream, Seconds);
	if (!WeakThis.IsValid() || !IsValid(Character)) { return; }
	if (Flame.bLeavesFloorFire) { BurnFloor(Stream, Seconds); }

	if (UFireSubsystem* Fires = World->GetSubsystem<UFireSubsystem>())
	{
		// The stream can reach into the next room, and the gas there counts as well.
		const auto Touches = [this, &Stream](const FVector& Point, float Radius) { return StreamTouches(Stream, Point, Radius); };
		Fires->IgniteGas(this, Stream.At(0.9f * Stream.Length), Touches);
		if (WeakThis.IsValid()) { Fires->IgniteGas(this, Stream.Origin, Touches); }
	}
}

bool AFlamethrower::FindStream(FStream& OutStream) const
{
	const UCameraComponent* Camera = IsValid(Character) ? Character->GetCameraComponent() : nullptr;
	if (!Camera || !IsValid(WeaponMesh)) { return false; }
	const FVector Eyes = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	const FVector Muzzle = WeaponMesh->DoesSocketExist(FlameMuzzleSocket) || !IsValid(MuzzlePoint) ? WeaponMesh->GetSocketLocation(FlameMuzzleSocket) : MuzzlePoint->GetComponentLocation();

	// The nozzle can stick through a wall that the player stands at.
	FHitResult Hit;
	OutStream.Origin = AFireZone::TraceStructure(GetWorld(), Eyes, Muzzle, Hit, this) ? Hit.ImpactPoint + 5.f * Hit.ImpactNormal : Muzzle;

	const FVector End = Eyes + Forward * (Flame.Range + FVector::Dist(Eyes, OutStream.Origin));
	const FVector Aim = AFireZone::TraceStructure(GetWorld(), Eyes, End, Hit, this) ? Hit.ImpactPoint : End;
	OutStream.Direction = (Aim - OutStream.Origin).GetSafeNormal();
	// What the player looks at is closer than the nozzle: straight on.
	if ((OutStream.Direction | Forward) < 0.5f) { OutStream.Direction = Forward; }

	OutStream.bHitStructure = AFireZone::TraceStructure(GetWorld(), OutStream.Origin, OutStream.At(Flame.Range), Hit, this);
	OutStream.Length = OutStream.bHitStructure ? FMath::Max(1.f, Hit.Distance) : Flame.Range;
	if (OutStream.bHitStructure) { OutStream.HitNormal = Hit.ImpactNormal; }
	return true;
}

float AFlamethrower::GetStreamRadius(float Distance) const
{
	return Flame.NozzleRadius + Distance * FMath::Tan(FMath::DegreesToRadians(Flame.HalfAngle));
}

bool AFlamethrower::StreamTouches(const FStream& Stream, const FVector& Point, float Radius) const
{
	const float Along = FMath::Clamp(static_cast<float>((Point - Stream.Origin) | Stream.Direction), 0.f, Stream.Length);
	return FVector::DistSquared(Point, Stream.At(Along)) <= FMath::Square(Radius + GetStreamRadius(Along));
}

bool AFlamethrower::StreamTouches(const FStream& Stream, const FBox& Box) const
{
	for (float Along = 0.f; ; Along += StreamStep)
	{
		const float Distance = FMath::Min(Along, Stream.Length);
		if (Box.ComputeSquaredDistanceToPoint(Stream.At(Distance)) <= FMath::Square(GetStreamRadius(Distance))) { return true; }
		if (Distance >= Stream.Length) { return false; }
	}
}

void AFlamethrower::BurnTargets(const FStream& Stream, float Seconds)
{
	UWorld* World = GetWorld();
	FFireDamageProfile Profile;
	Profile.DamagePerSecond = Flame.DamagePerSecond;
	Profile.AfterburnDamagePerSecond = Flame.AfterburnDamagePerSecond;
	Profile.AfterburnDuration = Flame.AfterburnDuration;

	TArray<AActor*> Found;
	Blast::FindActors(World, Stream.At(0.5f * Stream.Length), 0.5f * Stream.Length + GetStreamRadius(Stream.Length), { this, Character }, Found);
	TArray<TWeakObjectPtr<AActor>> Targets;
	Targets.Append(Found);
	TMap<TWeakObjectPtr<ADestructibleObject>, float> Contacts;
	const TWeakObjectPtr<AFlamethrower> WeakThis(this);
	for (const TWeakObjectPtr<AActor>& Entry : Targets)
	{
		// Damage can destroy other actors of the list.
		AActor* Target = Entry.Get();
		IDamageableInterface* Damageable = Cast<IDamageableInterface>(Target);
		if (!IsValid(Target) || !Damageable || Damageable->IsDead()) { continue; }
		ADestructibleObject* Object = Cast<ADestructibleObject>(Target);
		if (Object && !Object->CanCatchFire()) { continue; }

		const APawn* Pawn = Cast<APawn>(Target);
		FBox Box = Target->GetComponentsBoundingBox(false);
		if (Pawn)
		{
			float Radius, HalfHeight;
			Pawn->GetSimpleCollisionCylinder(Radius, HalfHeight);
			Box = FBox::BuildAABB(Pawn->GetActorLocation(), FVector(0.7f * Radius, 0.7f * Radius, HalfHeight));
		}
		if (!Box.IsValid || !StreamTouches(Stream, Box) || !Blast::HasLineOfSight(World, Stream.Origin, Target, { this, Character }, false)) { continue; }

		if (UBurnStatusComponent* Burn = Pawn ? Pawn->FindComponentByClass<UBurnStatusComponent>() : nullptr)
		{
			// The weapon is the fire, not the player: burning tells an Enemy nothing about who did it.
			Burn->Expose(Profile, this, FullAutoShotFireRate + ExposureMargin);
			continue;
		}

		FDamageParams Damage;
		Damage.DamageAmount = Flame.ObjectDamagePerSecond * Seconds;
		Damage.DamageType = EGameDamageType::Fire;
		Damage.ImpactPoint = Blast::GetTargetPoint(Target);
		Damage.HitDirection = Stream.Direction;
		Damage.DamageCauser = this;
		if (Damage.DamageAmount > 0.f) { Damageable->ReceiveDamage(Damage); }
		// An exploding barrel can kill the player.
		if (!WeakThis.IsValid() || !IsValid(Character)) { return; }
		if (!Object || !Entry.IsValid()) { continue; }
		const float Contact = ContactSeconds.FindRef(Object) + Seconds;
		Contacts.Add(Object, Contact);
		if (Contact + KINDA_SMALL_NUMBER >= Flame.ObjectIgniteDelay && !Object->IsBurning() && !Object->IsDead()) { Object->Ignite(this); }
	}
	ContactSeconds = MoveTemp(Contacts);
}

void AFlamethrower::BurnFloor(const FStream& Stream, float Seconds)
{
	UWorld* World = GetWorld();
	// On the floor, at the foot of a wall, or below the end of a stream that hits nothing.
	const FVector From = Stream.bHitStructure ? Stream.At(Stream.Length) + 20.f * Stream.HitNormal : Stream.At(Stream.Length);
	FVector Floor;
	if (!AFireZone::FindFloor(World, From + FVector(0.f, 0.f, 5.f), 300.f, Floor)) { FloorSpotSeconds = 0.f; return; }

	FloorFires.RemoveAll([](const TWeakObjectPtr<AFireZone>& Fire) { return !Fire.IsValid() || !Fire->IsBurning(); });
	AFireZone* Near = nullptr;
	for (const TWeakObjectPtr<AFireZone>& Fire : FloorFires)
	{
		if (FVector::DistSquared2D(Fire->GetActorLocation(), Floor) < FMath::Square(Flame.FloorFireSpacing) && FMath::Abs(Fire->GetActorLocation().Z - Floor.Z) < 100.f) { Near = Fire.Get(); break; }
	}
	if (Near)
	{
		// The same fire burns on. A new one would update the NavMesh again.
		Near->KeepBurning(Flame.FloorFireDuration);
		FloorSpotSeconds = 0.f;
		return;
	}

	if (FVector::DistSquared(FloorSpot, Floor) > FMath::Square(Flame.FloorFireSpacing)) { FloorSpot = Floor; FloorSpotSeconds = 0.f; }
	FloorSpotSeconds += Seconds;
	if (FloorSpotSeconds + KINDA_SMALL_NUMBER < Flame.FloorFireInterval) { return; }
	FloorSpotSeconds = 0.f;

	while (FloorFires.Num() >= FMath::Max(1, Flame.MaxFloorFires))
	{
		FloorFires[0]->GoOut();
		FloorFires.RemoveAt(0);
	}
	FFireZoneParams Params;
	Params.Radius = 0.5f * AFireZone::FlameSpacing; // One flame
	Params.Duration = Flame.FloorFireDuration;
	Params.SpreadTime = 0.f;
	Params.Damage.DamagePerSecond = Flame.FloorFireDamagePerSecond;
	Params.Damage.AfterburnDamagePerSecond = Flame.AfterburnDamagePerSecond;
	Params.Damage.AfterburnDuration = Flame.AfterburnDuration;
	Params.Damage.Starter = Character;
	Params.Damage.StarterDamageScale = Flame.OwnerDamageScale;
	// Up to eight fires side by side: together about as bright and as loud as one Molotov.
	Params.LightScale = 0.3f;
	const bool bHeardAlready = FloorFires.ContainsByPredicate([&Floor](const TWeakObjectPtr<AFireZone>& Fire) { return FVector::DistSquared(Fire->GetActorLocation(), Floor) < FMath::Square(400.f); });
	Params.LoopSound = bHeardAlready ? nullptr : Flame.FloorFireLoopSound.Get();
	if (AFireZone* Fire = AFireZone::Start(World, Floor, Params)) { FloorFires.Add(Fire); }
}

int32 AFlamethrower::GetFloorFireCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AFireZone>& Fire : FloorFires) { Count += Fire.IsValid() && Fire->IsBurning() ? 1 : 0; }
	return Count;
}
#pragma endregion

#pragma region Effects
void AFlamethrower::StartStream()
{
	if (bStreamOn) { return; }
	bStreamOn = true;
	StreamAge = 0.f;
	if (GetNetMode() == NM_DedicatedServer) { return; }
	if (Flame.IgniteSound) { UGameplayStatics::SpawnSoundAttached(Flame.IgniteSound, WeaponMesh, FlameMuzzleSocket); }
	if (Flame.StreamLoopSound)
	{
		StreamAudio = UGameplayStatics::SpawnSoundAttached(Flame.StreamLoopSound, WeaponMesh, FlameMuzzleSocket);
		if (StreamAudio) { StreamAudio->FadeIn(0.12f); }
	}
	if (Flame.StreamEffect)
	{
		StreamFX = UNiagaraFunctionLibrary::SpawnSystemAttached(Flame.StreamEffect, WeaponMesh, FlameMuzzleSocket,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true, false);
	}
	UpdateStreamEffects(0.f);
	if (StreamFX)
	{
		const float Side = 100.f + GetStreamRadius(Flame.Range);
		StreamFX->SetSystemFixedBounds(FBox(FVector(-100.f, -Side, -Side), FVector(Flame.Range + 200.f, Side, Side)));
		StreamFX->Activate(true);
	}
}

void AFlamethrower::StopStream()
{
	ContactSeconds.Reset();
	FloorSpotSeconds = 0.f;
	if (!bStreamOn) { return; }
	bStreamOn = false;
	StreamLight->SetIntensity(0.f);
	if (IsValid(StreamAudio)) { StreamAudio->FadeOut(0.15f, 0.f); }
	StreamAudio = nullptr;
	if (IsValid(StreamFX))
	{
		// The flames that are already in the air fly on.
		StreamFX->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		StreamFX->Deactivate();
	}
	StreamFX = nullptr;
	const UWorld* World = GetWorld();
	if (Flame.StopSound && World && !World->bIsTearingDown && IsValid(WeaponMesh)) { UGameplayStatics::PlaySoundAtLocation(this, Flame.StopSound, WeaponMesh->GetSocketLocation(FlameMuzzleSocket)); }
}

void AFlamethrower::UpdateStreamEffects(float DeltaTime)
{
	StreamAge += DeltaTime;
	FStream Stream;
	if (!FindStream(Stream)) { return; }
	if (IsValid(StreamFX))
	{
		// The flames fly with the effect. Turning it a little late makes the stream swing like one from a hose.
		const FQuat Rotation = Stream.Direction.ToOrientationQuat();
		StreamFX->SetWorldLocationAndRotation(Stream.Origin, DeltaTime > 0.f ? FMath::QInterpTo(StreamFX->GetComponentQuat(), Rotation, DeltaTime, 18.f) : Rotation);
		StreamFX->SetVariableFloat(TEXT("User.JetLength"), Stream.Length);
		StreamFX->SetVariableFloat(TEXT("User.JetHalfAngle"), Flame.HalfAngle);
		StreamFX->SetVariableFloat(TEXT("User.HoleRadius"), Flame.NozzleRadius);
	}
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	const float Flicker = Settings && Settings->bReduceFlashes ? 1.f : 1.f + 0.2f * FMath::PerlinNoise1D(StreamAge * 9.f) + 0.12f * FMath::PerlinNoise1D(StreamAge * 23.f + 50.f);
	StreamLight->SetWorldLocation(Stream.At(FMath::Min(0.45f * Stream.Length, 300.f)));
	// Close to a wall the light would burn it out.
	const float Room = FMath::Clamp(Stream.Length / 500.f, 0.25f, 1.f);
	StreamLight->SetIntensity(Flame.LightIntensity * Room * FMath::Min(1.f, StreamAge / 0.1f) * Flicker);
}
#pragma endregion
