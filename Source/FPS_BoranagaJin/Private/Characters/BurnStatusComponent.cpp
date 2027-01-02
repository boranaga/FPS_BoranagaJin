#include "Characters/BurnStatusComponent.h"

#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Interface/DamageInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/FireVisualLibrary.h"
#include "Sound/SoundBase.h"

UBurnStatusComponent::UBurnStatusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UBurnStatusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Extinguish();
	Super::EndPlay(EndPlayReason);
}

bool UBurnStatusComponent::IsInFire() const
{
	return bBurning && Exposures.ContainsByPredicate([](const FExposure& Exposure) { return Exposure.SecondsLeft > 0.f; });
}

bool UBurnStatusComponent::Start(const FFireDamageProfile& Profile, AActor* Fire)
{
	const IDamageableInterface* Damageable = Cast<IDamageableInterface>(GetOwner());
	if (!Damageable || Damageable->IsDead() || !UFireSubsystem::CanBurnAt(GetWorld(), GetOwner()->GetActorLocation())) { return false; }

	const bool bCaughtFire = !bBurning;
	if (bCaughtFire)
	{
		bBurning = true;
		AfterburnLeft = AfterburnDamagePerSecond = 0.f;
		SinceDamage = 0.f;
		SetComponentTickEnabled(true);
		StartEffects();
	}
	const float Scale = Profile.Starter.IsValid() && Profile.Starter.Get() == GetOwner() ? FMath::Clamp(Profile.StarterDamageScale, 0.f, 1.f) : 1.f;
	AfterburnLeft = FMath::Max(AfterburnLeft, Profile.AfterburnDuration);
	AfterburnDamagePerSecond = FMath::Max(AfterburnDamagePerSecond, Profile.AfterburnDamagePerSecond * Scale);
	LastFire = Fire;
	if (bCaughtFire) { OnCaughtFire.Broadcast(Fire); }
	return true;
}

void UBurnStatusComponent::Expose(const FFireDamageProfile& Profile, AActor* Fire, float HoldSeconds)
{
	if (!Start(Profile, Fire)) { return; }
	FExposure* Exposure = Exposures.FindByPredicate([Fire](const FExposure& Entry) { return Entry.Fire == Fire; });
	if (!Exposure) { Exposure = &Exposures.AddDefaulted_GetRef(); }
	const float Scale = Profile.Starter.IsValid() && Profile.Starter.Get() == GetOwner() ? FMath::Clamp(Profile.StarterDamageScale, 0.f, 1.f) : 1.f;
	Exposure->Fire = Fire;
	Exposure->DamagePerSecond = Profile.DamagePerSecond * Scale;
	Exposure->SecondsLeft = HoldSeconds;
}

void UBurnStatusComponent::Ignite(const FFireDamageProfile& Profile, AActor* Fire)
{
	Start(Profile, Fire);
}

void UBurnStatusComponent::Extinguish()
{
	bBurning = false;
	Exposures.Reset();
	LastFire.Reset();
	SetComponentTickEnabled(false);
	// Not Deactivate: the last particles would burn on for seconds.
	for (UNiagaraComponent* Flame : Flames) { if (IsValid(Flame)) { Flame->DestroyComponent(); } }
	Flames.Reset();
	if (IsValid(LoopSound)) { LoopSound->FadeOut(0.4f, 0.f); }
	LoopSound = nullptr;
	if (ScreenMaterial)
	{
		const ACharacterPlayer* Player = Cast<ACharacterPlayer>(GetOwner());
		if (Player && Player->GetCameraComponent()) { Player->GetCameraComponent()->RemoveBlendable(ScreenMaterial); }
		ScreenMaterial = nullptr;
	}
	ScreenAmount = 0.f;
}

void UBurnStatusComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBurning) { return; }

	const IDamageableInterface* Damageable = Cast<IDamageableInterface>(GetOwner());
	const float BurnRate = UFireSubsystem::GetBurnRate(GetWorld(), GetOwner()->GetActorLocation());
	if (!Damageable || Damageable->IsDead() || BurnRate <= 0.f) { Extinguish(); return; }

	float InFire = 0.f;
	for (const FExposure& Exposure : Exposures) { InFire = FMath::Max(InFire, Exposure.DamagePerSecond); }
	const bool bInFire = !Exposures.IsEmpty();
	if (!bInFire) { AfterburnLeft -= DeltaTime * BurnRate; }

	SinceDamage += DeltaTime;
	if (SinceDamage + KINDA_SMALL_NUMBER >= DamageInterval || (!bInFire && AfterburnLeft <= 0.f))
	{
		const float Seconds = SinceDamage;
		SinceDamage = 0.f;
		DealDamage(bInFire ? FMath::Max(InFire, AfterburnDamagePerSecond) : AfterburnDamagePerSecond, Seconds);
		if (!bBurning) { return; }
	}
	for (FExposure& Exposure : Exposures) { Exposure.SecondsLeft -= DeltaTime; }
	Exposures.RemoveAll([](const FExposure& Exposure) { return Exposure.SecondsLeft <= 0.f; });
	if (!bInFire && AfterburnLeft <= 0.f) { Extinguish(); return; }
	UpdateEffects(DeltaTime);
}

void UBurnStatusComponent::DealDamage(float DamagePerSecond, float Seconds)
{
	if (DamagePerSecond <= 0.f) { return; }
	FDamageParams Damage;
	Damage.DamageAmount = DamagePerSecond * Seconds;
	Damage.DamageType = EGameDamageType::Fire;
	Damage.ImpactPoint = GetOwner()->GetActorLocation();
	// The fire, never the one who lit it: an Enemy must not learn from it where the player is.
	Damage.DamageCauser = LastFire.Get();
	Cast<IDamageableInterface>(GetOwner())->ReceiveDamage(Damage);
}

#pragma region Effects
void UBurnStatusComponent::StartEffects()
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	const UFireSettings* Settings = GetDefault<UFireSettings>();
	if (USoundBase* Sound = Settings->BurnLoopSound.LoadSynchronous()) { LoopSound = UGameplayStatics::SpawnSoundAttached(Sound, GetOwner()->GetRootComponent()); }

	if (const ACharacterPlayer* Player = Cast<ACharacterPlayer>(GetOwner()))
	{
		// On the player's own camera, so CCTV pictures do not show it.
		UMaterialInterface* Material = Player->IsLocallyControlled() ? Settings->BurnScreenMaterial.LoadSynchronous() : nullptr;
		if (Material && Player->GetCameraComponent())
		{
			ScreenMaterial = UMaterialInstanceDynamic::Create(Material, this);
			ScreenMaterial->SetScalarParameterValue(TEXT("Amount"), 0.f);
			Player->GetCameraComponent()->AddOrUpdateBlendable(ScreenMaterial, 1.f);
		}
		return;
	}
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		// Around the body at three heights. In the middle of a big Enemy its own mesh would hide them.
		float Radius, HalfHeight;
		Character->GetSimpleCollisionCylinder(Radius, HalfHeight);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (UNiagaraComponent* Flame = UFireVisualLibrary::StartFire(Character->GetRootComponent(), nullptr, EFireVisualPreset::SmallBurn, 1.4f * HalfHeight / 88.f))
			{
				Flame->SetRelativeLocation(FRotator(0.f, 120.f * Index, 0.f).RotateVector(FVector(0.9f * Radius, 0.f, (0.45f * Index - 0.65f) * HalfHeight)));
				Flames.Add(Flame);
			}
		}
	}
}

void UBurnStatusComponent::UpdateEffects(float DeltaTime)
{
	if (!ScreenMaterial) { return; }
	const float Goal = IsInFire() ? 1.f : FMath::GetMappedRangeValueClamped(FVector2f(0.f, 1.f), FVector2f(0.f, 0.6f), AfterburnLeft);
	ScreenAmount = FMath::FInterpTo(ScreenAmount, Goal, DeltaTime, 6.f);
	ScreenMaterial->SetScalarParameterValue(TEXT("Amount"), ScreenAmount);
}
#pragma endregion
