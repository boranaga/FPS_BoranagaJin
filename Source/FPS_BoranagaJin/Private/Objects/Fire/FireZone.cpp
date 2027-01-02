#include "Objects/Fire/FireZone.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ShapeComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleElevator.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/FireVisualLibrary.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundBase.h"

bool AFireZone::TraceStructure(const UWorld* World, const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* Ignored)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FireStructure), false, Ignored);
	for (int32 Step = 0; Step < 12; ++Step)
	{
		if (!World->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params)) { return false; }
		const AActor* Actor = OutHit.GetActor();
		const bool bLoose = Actor && (Actor->IsA<APawn>() || (Actor->IsA<ADestructibleObject>() &&
			!Actor->IsA<ADestructibleDoor>() && !Actor->IsA<ADestructibleWindow>() && !Actor->IsA<ADestructibleElevator>()));
		if (bLoose) { Params.AddIgnoredActor(Actor); }
		else if (OutHit.GetComponent() && OutHit.GetComponent()->IsA<UShapeComponent>()) { Params.AddIgnoredComponent(OutHit.GetComponent()); }
		else { return true; }
	}
	return true;
}

AFireZone::AFireZone()
{
	PrimaryActorTick.bCanEverTick = true;
	FireArea = CreateDefaultSubobject<UFireAreaComponent>(TEXT("FireArea"));
	RootComponent = FireArea;
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
	Light->SetCastShadows(false);
	Light->SetLightColor(FLinearColor(1.f, 0.42f, 0.12f));
	Light->SetAttenuationRadius(1100.f);
	Light->SetIntensity(0.f);
}

void AFireZone::GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = GetActorLocation() + FVector(0.f, 0.f, 120.f);
	OutRotation = GetActorRotation();
}

bool AFireZone::FindFloor(const UWorld* World, const FVector& From, float Depth, FVector& OutFloor)
{
	FHitResult Hit;
	if (!World || !TraceStructure(World, From, From - FVector(0.f, 0.f, Depth), Hit) || Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.7f) { return false; }
	OutFloor = Hit.ImpactPoint;
	return true;
}

AFireZone* AFireZone::Start(UWorld* World, const FVector& Floor, const FFireZoneParams& Params)
{
	if (!World || Params.Duration <= 0.f || !UFireSubsystem::CanBurnAt(World, Floor + FVector(0.f, 0.f, 50.f))) { return nullptr; }
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFireZone* Zone = World->SpawnActor<AFireZone>(Floor, FRotator::ZeroRotator, SpawnParams);
	if (Zone) { Zone->Burn(Params); }
	return Zone;
}

void AFireZone::Burn(const FFireZoneParams& Params)
{
	// Hexagonal grid. A flame only spreads to a free neighbour, so the fire takes the shape of the room.
	const FVector Center = GetActorLocation();
	const FVector2D Directions[] = { { 1.0, 0.0 }, { 0.5, 0.8660254 }, { -0.5, 0.8660254 }, { -1.0, 0.0 }, { -0.5, -0.8660254 }, { 0.5, -0.8660254 } };
	const FVector Up(0.f, 0.f, 50.f);
	FlameLocations = { Center };
	for (int32 Index = 0; Index < FlameLocations.Num() && FlameLocations.Num() < 64; ++Index)
	{
		const FVector From = FlameLocations[Index];
		for (const FVector2D& Direction : Directions)
		{
			const FVector To = From + FVector(Direction * FlameSpacing, 0.f);
			if (FVector::Dist2D(To, Center) > Params.Radius + 1.f ||
				FlameLocations.ContainsByPredicate([&To](const FVector& Flame) { return FVector::DistSquared2D(Flame, To) < 100.f; })) { continue; }
			FHitResult Hit;
			FVector Floor;
			if (TraceStructure(GetWorld(), From + Up, To + Up, Hit) || !FindFloor(GetWorld(), To + Up, Up.Z + MaxStepHeight, Floor) ||
				FMath::Abs(Floor.Z - From.Z) > MaxStepHeight) { continue; }
			FlameLocations.Add(Floor);
		}
	}
	FlameLocations.StableSort([&Center](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Center) < FVector::DistSquared2D(B, Center); });
	for (const FVector& Flame : FlameLocations)
	{
		FlameDelays.Add(FMath::Max(0.f, Params.SpreadTime) * FVector::Dist2D(Flame, Center) / FMath::Max(1.f, Params.Radius));
	}

	SecondsLeft = Params.Duration;
	LightScale = Params.LightScale;
	bBurning = true;
	FireArea->SetFlames(FlameLocations, Params.Radius, Params.Damage);
	FireArea->ActivateFireArea(this);
	LightFlame(0);
	if (Params.LoopSound) { LoopSound = UGameplayStatics::SpawnSoundAttached(Params.LoopSound, RootComponent); }

	if (UMaterialInterface* Scorch = GetDefault<UFireSettings>()->ScorchDecal.LoadSynchronous())
	{
		const float Size = 60.f + 45.f * FMath::Sqrt(static_cast<float>(FlameLocations.Num()));
		if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(this, Scorch, FVector(20.f, Size, Size), Center, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), 45.f))
		{
			Decal->SetFadeOut(35.f, 10.f, false);
		}
	}
}

void AFireZone::LightFlame(int32 Index)
{
	FireArea->LightFlame(Index);
	LitFlames = FMath::Max(LitFlames, Index + 1);
	if (GetNetMode() == NM_DedicatedServer) { return; }
	// Big and small flames in turns, large enough to close the gaps between them.
	if (UNiagaraComponent* Effect = UFireVisualLibrary::StartFire(RootComponent, nullptr, Index % 2 == 0 ? EFireVisualPreset::CargoBurn : EFireVisualPreset::SmallBurn, 1.8f))
	{
		Effect->SetWorldLocationAndRotation(FlameLocations[Index], FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
		Effects.Add(Effect);
	}
}

void AFireZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	if (bBurning)
	{
		while (LitFlames < FlameLocations.Num() && FlameDelays[LitFlames] <= Age) { LightFlame(LitFlames); }
		const float BurnRate = UFireSubsystem::GetBurnRate(GetWorld(), FireArea->GetFireCenter());
		SecondsLeft = BurnRate > 0.f ? SecondsLeft - DeltaTime * BurnRate : FMath::Min(SecondsLeft, 0.5f) - DeltaTime;
		if (SecondsLeft <= 0.f) { GoOut(); }
	}

	else
	{
		// The flames go out one after the other, the edge first. A particle system that is only stopped burns on
		// for seconds, where there is no fire any more.
		FadeLeft = FMath::Max(0.f, FadeLeft - DeltaTime);
		while (Effects.Num() > FMath::CeilToInt(FlameLocations.Num() * FadeLeft / FadeTime))
		{
			if (UNiagaraComponent* Effect = Effects.Pop()) { Effect->DestroyComponent(); }
		}
	}

	const float Goal = bBurning ? static_cast<float>(LitFlames) / FlameLocations.Num() : 0.f;
	Brightness = FMath::FInterpConstantTo(Brightness, Goal, DeltaTime, bBurning ? 2.f : 1.f / FadeTime);
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	const float Flicker = Settings && Settings->bReduceFlashes ? 1.f : 1.f + 0.18f * FMath::PerlinNoise1D(Age * 7.f) + 0.1f * FMath::PerlinNoise1D(Age * 17.f + 50.f);
	Light->SetIntensity(4500.f * LightScale * Brightness * Flicker);
}

void AFireZone::GoOut()
{
	if (!bBurning) { return; }
	bBurning = false;
	FireArea->DeactivateFireArea();
	FadeLeft = FadeTime;
	if (IsValid(LoopSound)) { LoopSound->FadeOut(FadeTime, 0.f); }
	SetLifeSpan(FadeTime + 2.f);
}

void AFireZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bBurning = false;
	if (IsValid(LoopSound)) { LoopSound->Stop(); }
	Super::EndPlay(EndPlayReason);
}
