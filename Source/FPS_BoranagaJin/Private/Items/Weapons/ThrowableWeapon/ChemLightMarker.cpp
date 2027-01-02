#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/ThrowableWeaponProjectileData.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightSubsystem.h"

namespace ChemLightMarker
{
	constexpr float SupportInterval = 0.25f;
	constexpr float GlowHeight = 10.f;
	constexpr float MaxFall = 10000.f;
}

void FChemLightSettings::TurnOn(UPointLightComponent& Light, UMeshComponent& Stick) const
{
	Light.SetCastShadows(false);
	Light.SetAttenuationRadius(LightRadius);
	Light.SetLightColor(LightColor);
	Light.SetSourceRadius(3.f);
	Light.SetSpecularScale(0.05f);
	Light.SetIntensity(LightIntensity);
	Light.MaxDrawDistance = FMath::Max(LightFadeStart, LightFadeEnd);
	Light.MaxDistanceFadeRange = FMath::Max(0.f, LightFadeEnd - LightFadeStart);
	Light.MarkRenderStateDirty();
	Light.SetVisibility(true);
	if (GlowMaterial) { Stick.SetMaterial(0, GlowMaterial); }
}

AChemLightMarker::AChemLightMarker()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = ChemLightMarker::SupportInterval;
	ItemName = EItemName::ItemName_ChemLight;
	NumAmmo = 1;
	bIsDestructible = false;
	bCanBurn = false;

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(SceneRoot);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, ChemLightMarker::GlowHeight));
	Glow->SetCastShadows(false);
	Glow->SetVisibility(false);
}

FTransform AChemLightMarker::MakeRestingTransform(const FHitResult& Ground, const FVector& Along)
{
	const FVector Normal = Ground.ImpactNormal;
	return FTransform(FRotationMatrix::MakeFromZX(Normal, Along).Rotator(), Ground.ImpactPoint + Normal * StickRadius);
}

FVector AChemLightMarker::GetGlowLocation() const { return Glow->GetComponentLocation(); }

void AChemLightMarker::BeginPlay()
{
	Super::BeginPlay();
	if (!IsHidden()) { StartGlowing(); }
}

void AChemLightMarker::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopGlowing();
	Super::EndPlay(EndPlayReason);
}

void AChemLightMarker::OnAfterLoad()
{
	bRestored = true;
	Super::OnAfterLoad();
}

void AChemLightMarker::OnActivateFromPool()
{
	Super::OnActivateFromPool();
	StartGlowing();
}

void AChemLightMarker::OnDeactivateToPool()
{
	StopGlowing();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bRestored = false;
	Super::OnDeactivateToPool();
}

void AChemLightMarker::StartGlowing()
{
	if (const FThrowableWeaponProjectileData* Row = SettingsRow.GetRow<FThrowableWeaponProjectileData>(TEXT("ChemLight"))) { Row->ChemLight.TurnOn(*Glow, *IntactMesh); }
	bFalling = false;
	SetActorTickInterval(ChemLightMarker::SupportInterval);
	if (UChemLightSubsystem* Sticks = GetWorld()->GetSubsystem<UChemLightSubsystem>()) { Sticks->Add(this); }
}

void AChemLightMarker::StopGlowing()
{
	Glow->SetVisibility(false);
	if (UChemLightSubsystem* Sticks = GetWorld() ? GetWorld()->GetSubsystem<UChemLightSubsystem>() : nullptr) { Sticks->Remove(this); }
}

void AChemLightMarker::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bFalling) { UpdateSupport(); return; }

	FallSpeed += 980.f * DeltaTime;
	const float Step = FallSpeed * DeltaTime;
	FHitResult Ground;
	if (!FindGround(Step, Ground))
	{
		AddActorWorldOffset(FVector(0.f, 0.f, -Step));
		return;
	}
	bFalling = false;
	SetActorTickInterval(ChemLightMarker::SupportInterval);
	SetActorTransform(MakeRestingTransform(Ground, GetActorForwardVector()));
	UpdateSupport();
}

bool AChemLightMarker::FindGround(float Distance, FHitResult& OutGround) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChemLightSupport), false, this);
	const FVector Start = GetActorLocation() + FVector(0.f, 0.f, 5.f);
	const FVector End = GetActorLocation() - FVector(0.f, 0.f, Distance + StickRadius + 1.f);
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	// The channel of the thrown stick: what stopped it holds it.
	return GetWorld()->LineTraceSingleByChannel(OutGround, Start, End, ECC_GameTraceChannel3, Params, Response) && !Cast<APawn>(OutGround.GetActor());
}

void AChemLightMarker::UpdateSupport()
{
	FHitResult Ground;
	if (FindGround(5.f, Ground))
	{
		UPrimitiveComponent* Base = Ground.GetComponent();
		const bool bRide = Base && Base->Mobility == EComponentMobility::Movable;
		if (bRide && RootComponent->GetAttachParent() != Base) { AttachToComponent(Base, FAttachmentTransformRules::KeepWorldTransform); }
		return;
	}
	if (RootComponent->GetAttachParent()) { DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); }
	// Without any floor below it stays where it is instead of falling out of the level.
	if (!FindGround(ChemLightMarker::MaxFall, Ground)) { return; }
	bFalling = true;
	FallSpeed = 0.f;
	SetActorTickInterval(0.f);
}
