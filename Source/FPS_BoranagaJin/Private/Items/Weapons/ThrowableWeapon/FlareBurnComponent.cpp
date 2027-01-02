#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"

#include "AI/NavigationModifier.h"
#include "AI/Navigation/NavigationRelevantData.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Items/Weapons/ThrowableWeapon/FlareSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Fire/FireZone.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundBase.h"

const FName UFlareBurnComponent::TipSocket(TEXT("FlareTip"));

namespace
{
	constexpr float IgniteTime = 0.5f;
	/** Gas, movement and the NavMesh are checked this often. */
	constexpr float StepInterval = 0.25f;
	/** Height of the light above the flame. Lower, it would only graze the floor, or burn out the picture of the hand that holds it. */
	constexpr float RestingLightLift = 40.f;
	/** Reach of the flame into leaked gas. */
	constexpr float FlameReach = 15.f;
	/** The marks are made again when the lit radius has shrunk by this much. */
	constexpr float MarkStep = 100.f;
}

UNavArea_FlareLight::UNavArea_FlareLight()
{
	DefaultCost = 20.f;
	DrawColor = FColor(255, 0, 60);
}

UFlareBurnComponent::UFlareBurnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	InitSphereRadius(500.f);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(true);
	// The mesh in the hand is a small copy.
	SetUsingAbsoluteScale(true);
}

void UFlareBurnComponent::Ignite(const FFlareSettings& InSettings, UNiagaraSystem* FlameEffect)
{
	Extinguish();
	Settings = InSettings;
	SecondsBurnt = 0.f;
	SecondsLeft = Settings.BurnTime;
	FadeSeconds = FMath::Max(0.1f, Settings.FadeTime);
	FadeFrom = 1.f;
	bFading = false;
	LightScale = bHeld ? Settings.HeldLightScale : 1.f;
	Start(FlameEffect);
	if (Settings.IgniteSound) { UGameplayStatics::SpawnSoundAttached(Settings.IgniteSound, this); }
}

void UFlareBurnComponent::TakeOver(UFlareBurnComponent& Other)
{
	Extinguish();
	if (!Other.bBurning) { return; }
	Settings = Other.Settings;
	SecondsBurnt = Other.SecondsBurnt;
	SecondsLeft = Other.SecondsLeft;
	FadeSeconds = Other.FadeSeconds;
	FadeFrom = Other.FadeFrom;
	bFading = Other.bFading;
	LightScale = Other.LightScale;
	// First: two flares would count for the limit.
	Other.Extinguish();
	Start(Other.FlameSystem);
}

void UFlareBurnComponent::Start(UNiagaraSystem* FlameEffect)
{
	UWorld* World = GetWorld();
	if (!World || SecondsLeft <= 0.f) { return; }
	bBurning = true;
	MinimumSecondsLeft = 0.f;
	LightLift = 0.f;
	StepTime = 0.f;
	bStill = false;
	FlameSystem = FlameEffect;
	FlameLocation = LastStepLocation = GetComponentLocation();
	SetSphereRadius(FMath::Max(1.f, Settings.AvoidRadius), false);

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (!Light)
		{
			Light = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
			Light->SetupAttachment(this);
			Light->SetMobility(EComponentMobility::Movable);
			// Without shadows it would light the next room through the wall.
			Light->SetCastShadows(true);
			Light->RegisterComponent();
		}
		Light->SetAttenuationRadius(Settings.LightRadius);
		Light->SetLightColor(Settings.LightColor);
		Light->SetSourceRadius(3.f);
		// Polished floors would show a white spot instead of red light.
		Light->SetSpecularScale(0.2f);
		Light->SetIntensity(0.f);
		Light->SetVisibility(true);
		if (FlameEffect)
		{
			Flame = UNiagaraFunctionLibrary::SpawnSystemAttached(FlameEffect, this, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
		}
		if (Settings.LoopSound) { LoopSound = UGameplayStatics::SpawnSoundAttached(Settings.LoopSound, this); }
	}
	SetComponentTickEnabled(true);
	UpdateFlame(0.f);
	if (UFlareSubsystem* Flares = World->GetSubsystem<UFlareSubsystem>()) { Flares->AddFlare(this); }
}

void UFlareBurnComponent::Extinguish()
{
	if (!bBurning) { return; }
	bBurning = false;
	SetComponentTickEnabled(false);
	if (UFlareSubsystem* Flares = GetWorld() ? GetWorld()->GetSubsystem<UFlareSubsystem>() : nullptr) { Flares->RemoveFlare(this); }
	if (IsValid(Light)) { Light->SetVisibility(false); }
	// Only stopped, a particle system would burn on for seconds.
	if (IsValid(Flame)) { Flame->DestroyComponent(); }
	Flame = nullptr;
	if (IsValid(LoopSound)) { LoopSound->Stop(); }
	LoopSound = nullptr;
	SetMarks({});
}

void UFlareBurnComponent::FadeOut(float Seconds)
{
	if (!bBurning || SecondsLeft <= Seconds) { return; }
	FadeFrom = GetBrightness();
	FadeSeconds = SecondsLeft = FMath::Max(0.1f, Seconds);
	SecondsBurnt = FMath::Max(SecondsBurnt, IgniteTime);
	bFading = true;
}

float UFlareBurnComponent::GetBrightness() const
{
	return bBurning ? FMath::Min(1.f, SecondsBurnt / IgniteTime) * FadeFrom * FMath::Clamp(SecondsLeft / FadeSeconds, 0.f, 1.f) : 0.f;
}

FVector UFlareBurnComponent::GetLightLocation() const
{
	return FlameLocation + FVector(0.f, 0.f, LightLift);
}

bool UFlareBurnComponent::ReachesFloorPoint(const FVector& Point, float Margin) const
{
	const float Radius = GetAvoidRadius();
	if (Radius <= 0.f) { return false; }
	const FVector Source = GetLightLocation();
	const FVector Low = Point + FVector(0.f, 0.f, 50.f);
	if (FVector::DistSquared2D(Point, Source) > FMath::Square(Radius + Margin) || FMath::Abs(Low.Z - Source.Z) > Radius + Margin) { return false; }
	// A table hides the legs, not the head.
	FHitResult Hit;
	return !AFireZone::TraceStructure(GetWorld(), Source, Low, Hit, GetOwner()) ||
		!AFireZone::TraceStructure(GetWorld(), Source, Point + FVector(0.f, 0.f, 150.f), Hit, GetOwner());
}

void UFlareBurnComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBurning) { return; }

	SecondsBurnt += DeltaTime;
	SecondsLeft = FMath::Max(SecondsLeft - DeltaTime, MinimumSecondsLeft);
	if (SecondsLeft <= 0.f)
	{
		if (Settings.EndSound) { UGameplayStatics::PlaySoundAtLocation(this, Settings.EndSound, FlameLocation); }
		Extinguish();
		OnBurntOut.Broadcast();
		return;
	}
	UpdateFlame(DeltaTime);

	StepTime += DeltaTime;
	if (StepTime < StepInterval) { return; }
	StepTime = 0.f;
	bStill = FVector::DistSquared(FlameLocation, LastStepLocation) < 4.f;
	LastStepLocation = FlameLocation;
	UpdateMarks();

	// Last: the explosion can kill the holder and put this flare away. A flare burns without air, the gas does not.
	UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	if (Fires && UFireSubsystem::CanBurnAt(GetWorld(), FlameLocation))
	{
		const FVector Tip = FlameLocation;
		Fires->IgniteGas(GetOwner(), Tip, [Tip](const FVector& Point, float Radius) { return FVector::DistSquared(Point, Tip) <= FMath::Square(Radius + FlameReach); });
	}
}

void UFlareBurnComponent::UpdateFlame(float DeltaTime)
{
	FlameLocation = GetComponentLocation();
	FHitResult Hit;
	if (Anchor.IsValid() && AFireZone::TraceStructure(GetWorld(), Anchor->GetComponentLocation(), FlameLocation, Hit, GetOwner()) && !Hit.bStartPenetrating)
	{
		FlameLocation = Hit.ImpactPoint + Hit.ImpactNormal * 3.f;
	}

	float Lift = 0.f;
	if (bHeld || bStill)
	{
		const FVector Up(0.f, 0.f, RestingLightLift + 10.f);
		Lift = AFireZone::TraceStructure(GetWorld(), FlameLocation, FlameLocation + Up, Hit, GetOwner()) && !Hit.bStartPenetrating ? FMath::Max(0.f, Hit.Distance - 10.f) : RestingLightLift;
	}
	LightLift = FMath::FInterpConstantTo(LightLift, Lift, DeltaTime, 120.f);
	LightScale = FMath::FInterpConstantTo(LightScale, bHeld ? Settings.HeldLightScale : 1.f, DeltaTime, 2.f);

	const float Brightness = GetBrightness();
	if (IsValid(Light))
	{
		// Only the strength flickers. A light that moves draws its shadows again.
		const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
		const float Flicker = UserSettings && UserSettings->bReduceFlashes ? 1.f : 1.f + 0.07f * FMath::PerlinNoise1D(SecondsBurnt * 9.f) + 0.03f * FMath::PerlinNoise1D(SecondsBurnt * 23.f + 50.f);
		Light->SetIntensity(Settings.LightIntensity * Brightness * LightScale * Flicker);
		Light->SetWorldLocation(GetLightLocation());
	}
	if (IsValid(LoopSound)) { LoopSound->SetVolumeMultiplier(FMath::Max(0.05f, Brightness)); }
	if (IsValid(Flame))
	{
		Flame->SetWorldLocation(FlameLocation);
		Flame->SetWorldScale3D(FVector((bHeld ? 0.6f : 1.f) * FMath::Lerp(0.35f, 1.f, Brightness)));
	}
}

void UFlareBurnComponent::UpdateMarks()
{
	const float Radius = GetAvoidRadius();
	if (bHeld || Radius < MarkSpacing * 0.5f)
	{
		SetMarks({});
		return;
	}
	const bool bMoved = FVector::DistSquared(FlameLocation, MarkCenter) > FMath::Square(50.f);
	if (!bStill)
	{
		if (bMoved) { SetMarks({}); }
		return;
	}
	if (!Marks.IsEmpty() && !bMoved && MarkRadius - Radius < MarkStep) { return; }

	const int32 Steps = FMath::CeilToInt(Radius / MarkSpacing);
	TArray<FVector> Found;
	for (int32 X = -Steps; X <= Steps; ++X)
	{
		for (int32 Y = -Steps; Y <= Steps; ++Y)
		{
			const FVector Offset(X * MarkSpacing, Y * MarkSpacing, 0.f);
			FVector Floor;
			if (Offset.SizeSquared() <= FMath::Square(Radius) && AFireZone::FindFloor(GetWorld(), GetLightLocation() + Offset, 250.f, Floor) && ReachesFloorPoint(Floor)) { Found.Add(Floor); }
		}
	}
	MarkCenter = FlameLocation;
	MarkRadius = Radius;
	SetMarks(MoveTemp(Found));
}

void UFlareBurnComponent::SetMarks(TArray<FVector>&& NewMarks)
{
	if (Marks.IsEmpty() && NewMarks.IsEmpty()) { return; }
	Marks = MoveTemp(NewMarks);
	// The relevance is only read when a component registers.
	if (IsRegistered() && !IsBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown && GetOwner() && !GetOwner()->IsActorBeingDestroyed()) { ReregisterComponent(); }
}

void UFlareBurnComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	for (const FVector& Mark : Marks)
	{
		Data.Modifiers.Add(FAreaNavModifier(FVector(MarkSpacing * 0.5f, MarkSpacing * 0.5f, 80.f), FTransform(Mark), UNavArea_FlareLight::StaticClass()));
	}
}

void UFlareBurnComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Extinguish();
	Super::EndPlay(EndPlayReason);
}
