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
	/** Shortest stream that is drawn, so that the front has something to show in the first frame. */
	constexpr float FrontStart = 120.f;

	void DetachAndFinish(TObjectPtr<UNiagaraComponent>& Effect)
	{
		if (IsValid(Effect))
		{
			// The flames that are already in the air fly on.
			Effect->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Effect->Deactivate();
		}
		Effect = nullptr;
	}
}

AFlamethrower::AFlamethrower()
{
	StreamLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StreamLight"));
	StreamLight->SetupAttachment(RootComponent);
	StreamLight->SetCastShadows(false);
	StreamLight->SetLightColor(FLinearColor(1.f, 0.27f, 0.08f));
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
	StopPilot();
	Super::EndPlay(EndPlayReason);
}

void AFlamethrower::OnDeactivateToPool()
{
	StopStream();
	StopPilot();
	StreamGlow = 0.f;
	StreamLight->SetIntensity(0.f);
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
	UpdatePilot(DeltaTime);
	UpdateLight(DeltaTime);
	// Put away: this was the last tick, see ShouldTickWhileStored.
	if (CurrentState == EWeaponStateType::WeaponStateType_Unequipped && !ShouldTickWhileStored()) { SetActorTickEnabled(false); }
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
	const auto Spawn = [this](UNiagaraSystem* Effect) -> UNiagaraComponent*
	{
		return Effect ? UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, WeaponMesh, FlameMuzzleSocket,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true, false) : nullptr;
	};
	StreamFX = Spawn(Flame.StreamEffect);
	RollFX = Spawn(Flame.RollEffect);
	UpdateStreamEffects(0.f);
	const float Side = 250.f + GetStreamRadius(Flame.Range);
	for (UNiagaraComponent* Effect : { StreamFX.Get(), RollFX.Get() })
	{
		if (!Effect) { continue; }
		Effect->SetSystemFixedBounds(FBox(FVector(-100.f, -Side, -Side), FVector(Flame.Range + 300.f, Side, Side)));
		Effect->Activate(true);
	}
}

void AFlamethrower::StopStream()
{
	ContactSeconds.Reset();
	FloorSpotSeconds = 0.f;
	if (!bStreamOn) { return; }
	bStreamOn = false;
	if (IsValid(StreamAudio)) { StreamAudio->FadeOut(0.15f, 0.f); }
	StreamAudio = nullptr;
	DetachAndFinish(StreamFX);
	DetachAndFinish(RollFX);
	const UWorld* World = GetWorld();
	if (Flame.StopSound && World && !World->bIsTearingDown && IsValid(WeaponMesh)) { UGameplayStatics::PlaySoundAtLocation(this, Flame.StopSound, WeaponMesh->GetSocketLocation(FlameMuzzleSocket)); }
}

void AFlamethrower::UpdateStreamEffects(float DeltaTime)
{
	StreamAge += DeltaTime;
	FStream Stream;
	if (!FindStream(Stream)) { return; }
	const float Shown = FMath::Min(Stream.Length, FrontStart + Flame.FrontSpeed * StreamAge);
	const FQuat Rotation = Stream.Direction.ToOrientationQuat();
	// The flames fly with the effect. Turning it a little late makes the stream swing like one from a hose, and its end even later.
	const auto Place = [&](UNiagaraComponent* Effect, float Speed)
	{
		if (!IsValid(Effect)) { return; }
		Effect->SetWorldLocationAndRotation(Stream.Origin, DeltaTime > 0.f ? FMath::QInterpTo(Effect->GetComponentQuat(), Rotation, DeltaTime, Speed) : Rotation);
		Effect->SetVariableFloat(TEXT("User.JetLength"), Shown);
		Effect->SetVariableFloat(TEXT("User.JetHalfAngle"), Flame.HalfAngle);
		Effect->SetVariableFloat(TEXT("User.HoleRadius"), Flame.NozzleRadius);
	};
	Place(StreamFX, 18.f);
	Place(RollFX, 10.f);
	StreamLightAt = Stream.At(FMath::Min(0.45f * Shown, 300.f));
	// Close to a wall the light would burn it out.
	StreamLightRoom = FMath::Clamp(Stream.Length / 500.f, 0.25f, 1.f);
}

bool AFlamethrower::IsHeld() const
{
	return IsValid(Character) && !Character->IsDead() && CurrentState != EWeaponStateType::WeaponStateType_None && CurrentState != EWeaponStateType::WeaponStateType_Unequipped;
}

void AFlamethrower::UpdatePilot(float DeltaTime)
{
	const FVector Nozzle = IsValid(WeaponMesh) ? WeaponMesh->GetSocketLocation(FlameMuzzleSocket) : GetActorLocation();
	// The flame goes out where nothing burns, and the stream hides it anyway.
	if (!Flame.PilotEffect || bStreamOn || !IsHeld() || !UFireSubsystem::CanBurnAt(GetWorld(), Nozzle)) { StopPilot(); return; }
	if (!bPilotOn)
	{
		bPilotOn = true;
		LastNozzle = Nozzle;
		NozzleVelocity = FVector::ZeroVector;
		if (GetNetMode() != NM_DedicatedServer)
		{
			PilotFX = UNiagaraFunctionLibrary::SpawnSystemAttached(Flame.PilotEffect, WeaponMesh, FlameMuzzleSocket,
				FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true, false);
		}
		if (PilotFX)
		{
			// The socket carries the flame, but up stays up.
			PilotFX->SetUsingAbsoluteRotation(true);
			PilotFX->SetSystemFixedBounds(FBox(FVector(-60.f), FVector(60.f)));
		}
	}
	if (!IsValid(PilotFX)) { return; }
	if (DeltaTime > UE_SMALL_NUMBER) { NozzleVelocity = FMath::VInterpTo(NozzleVelocity, (Nozzle - LastNozzle) / DeltaTime, DeltaTime, 9.f); }
	LastNozzle = Nozzle;
	const FVector Forward = WeaponMesh->GetSocketQuaternion(FlameMuzzleSocket).GetForwardVector();
	const FVector Lean = (-0.01f * Flame.PilotLean * NozzleVelocity).GetClampedToMaxSize(1.3f);
	PilotFX->SetWorldRotation(FRotationMatrix::MakeFromZX(FVector::UpVector + 0.35f * Forward + Lean, Forward).Rotator());
	PilotFX->SetVariableFloat(TEXT("User.JetLength"), 1.f + 0.45f * FMath::PerlinNoise1D(FlickerTime * 2.3f) + 0.25f * FMath::PerlinNoise1D(FlickerTime * 7.f + 30.f));
	if (!PilotFX->IsActive()) { PilotFX->Activate(true); }
}

void AFlamethrower::StopPilot()
{
	if (!bPilotOn) { return; }
	bPilotOn = false;
	// Still on the socket: what is left of it has to move with the gun.
	if (IsValid(PilotFX)) { PilotFX->Deactivate(); }
	PilotFX = nullptr;
}

void AFlamethrower::UpdateLight(float DeltaTime)
{
	FlickerTime += DeltaTime;
	if (!IsHeld()) { StreamGlow = 0.f; }
	else if (bStreamOn) { StreamGlow = FMath::Min(1.f, StreamAge / 0.1f); }
	else { StreamGlow = Flame.LightFadeTime > 0.f ? FMath::Max(0.f, StreamGlow - DeltaTime / Flame.LightFadeTime) : 0.f; }
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	const float Flicker = Settings && Settings->bReduceFlashes ? 1.f : 1.f + 0.2f * FMath::PerlinNoise1D(FlickerTime * 9.f) + 0.12f * FMath::PerlinNoise1D(FlickerTime * 23.f + 50.f);
	// One light for both: the pilot flame takes it over when the stream has died down.
	const float Stream = Flame.LightIntensity * StreamLightRoom * StreamGlow * StreamGlow;
	const float Pilot = bPilotOn ? Flame.PilotLightIntensity : 0.f;
	const bool bPilotLight = Pilot >= Stream;
	if (bPilotLight && Pilot > 0.f) { StreamLight->SetWorldLocation(WeaponMesh->GetSocketLocation(FlameMuzzleSocket) + FVector(0.f, 0.f, 8.f)); }
	else if (Stream > 0.f) { StreamLight->SetWorldLocation(StreamLightAt); }
	StreamLight->SetIntensity(FMath::Max(Stream, Pilot) * Flicker);
}
#pragma endregion
