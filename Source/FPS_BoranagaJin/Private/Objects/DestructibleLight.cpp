#include "Objects/DestructibleLight.h"
#include "Objects/FireAreaComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Characters/DamageParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Serialization/Archive.h"

ADestructibleLight::ADestructibleLight()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(2.f, 1, 4.f, 1);
	RepairSettings.Reach = 350.f;
	PrimaryActorTick.bCanEverTick = false;

	LightRoot = CreateDefaultSubobject<USceneComponent>(TEXT("LightRoot"));
	LightRoot->SetupAttachment(SceneRoot);

	PointLightComponent = CreateDefaultSubobject<UPointLightComponent>(TEXT("PointLightComponent"));
	PointLightComponent->SetupAttachment(LightRoot);
	PointLightComponent->SetMobility(EComponentMobility::Movable);

	SpotLightComponent = CreateDefaultSubobject<USpotLightComponent>(TEXT("SpotLightComponent"));
	SpotLightComponent->SetupAttachment(LightRoot);
	SpotLightComponent->SetMobility(EComponentMobility::Movable);

	RectLightComponent = CreateDefaultSubobject<URectLightComponent>(TEXT("RectLightComponent"));
	RectLightComponent->SetupAttachment(LightRoot);
	RectLightComponent->SetMobility(EComponentMobility::Movable);

	FireAreaComponent->SetVisibility(false);

	// Here and not in the Blueprints: every light and emergency light gets them.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SparkFinder(TEXT("/Game/BORANAGA/Effect/Light/NS_LightSpark.NS_LightSpark"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SmokeFinder(TEXT("/Game/BORANAGA/Effect/Light/NS_LightSparkSmoke.NS_LightSparkSmoke"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SoundFinder1(TEXT("/Game/BORANAGA/Sound/Light/SW_Light_Spark1.SW_Light_Spark1"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SoundFinder2(TEXT("/Game/BORANAGA/Sound/Light/SW_Light_Spark2.SW_Light_Spark2"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SoundFinder3(TEXT("/Game/BORANAGA/Sound/Light/SW_Light_Spark3.SW_Light_Spark3"));
	SparkEffect = SparkFinder.Object;
	SparkSmokeEffect = SmokeFinder.Object;
	for (USoundBase* Sound : { SoundFinder1.Object.Get(), SoundFinder2.Object.Get(), SoundFinder3.Object.Get() })
	{
		if (Sound) { SparkSounds.Add(Sound); }
	}
}

float ADestructibleLight::ReceiveDamage(const FDamageParams& DamageData)
{
	const float AppliedDamage = Super::ReceiveDamage(DamageData);

	/*
	 * 부모 ReceiveDamage에서 파괴되었을 수도 있으므로
	 * 파괴되지 않은 경우에만 고장 상태를 검사합니다.
	 */
	if (!bDestroyed)
	{
		EvaluateMalfunctionState();
	}

	return AppliedDamage;
}

void ADestructibleLight::BeginPlay()
{
	Super::BeginPlay();

	bLightEnabled = bStartsEnabled;

	InitializeEmissiveMaterials();

	UpdateLightSettings();
	EvaluateMalfunctionState();
}

void ADestructibleLight::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	/*
	 * 에디터에서 설정을 변경했을 때 즉시 조명에 반영합니다.
	 *
	 * 게임 실행 전에는 bStartsEnabled를 기준으로 미리보기합니다.
	 */
	if (!HasActorBegunPlay())
	{
		bLightEnabled = bStartsEnabled;
	}

	UpdateLightSettings();
}

void ADestructibleLight::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	if (bDestroyed) { return; }

	ValidateLightBreakMode();
	ClearMalfunctionFlickerTimer();
	bIsMalfunctioning = false;
	bFlickerOutputEnabled = true;
	SetLightOutputEnabled(false);

	// Preserve the user's switch setting. The base owns destruction and health.
	Super::BreakObject(HitLocation, HitDirection);
	RefreshSparks();
}

bool ADestructibleLight::ShouldKeepIntactMeshAfterBreak() const
{
	// A missing broken asset must not make the fixture disappear. The
	// fallback also skips debris cleanup, just like the explicit keep mode.
	return LightBreakMode == EDestructibleLightBreakMode::KeepIntactMesh ||
		(LightBreakMode == EDestructibleLightBreakMode::BrokenMeshWithoutPhysics &&
			(!IsValid(BrokenMesh) || !BrokenMesh->GetStaticMesh()));
}

EDestructionMeshType ADestructibleLight::GetEffectiveDestructionMeshType() const
{
	// The fixed-mesh option explicitly uses BrokenMesh, never Chaos.
	return LightBreakMode == EDestructibleLightBreakMode::BrokenMeshWithoutPhysics
		? EDestructionMeshType::StaticMesh : Super::GetEffectiveDestructionMeshType();
}

bool ADestructibleLight::ShouldSimulateBrokenStaticMesh() const
{
	return LightBreakMode != EDestructibleLightBreakMode::BrokenMeshWithoutPhysics &&
		Super::ShouldSimulateBrokenStaticMesh();
}

void ADestructibleLight::ValidateLightBreakMode() const
{
	if (LightBreakMode == EDestructibleLightBreakMode::BrokenMeshWithoutPhysics &&
		ShouldKeepIntactMeshAfterBreak())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("%s: Broken Mesh Without Physics requires a BrokenMesh asset. Keeping IntactMesh instead."),
			*GetName());
	}
}

void ADestructibleLight::InitializeEmissiveMaterials()
{
	UMeshComponent* TargetMesh = GetEmissiveTargetMesh();
	if (!bUseEmissiveMaterial || !IsValid(TargetMesh)) { return; }

	for (FLightEmissiveMaterial& MaterialData : EmissiveMaterials)
	{
		if (MaterialData.MaterialIndex < 0 || MaterialData.MaterialIndex >= TargetMesh->GetNumMaterials())
		{
			MaterialData.DynamicMaterial = nullptr;
			UE_LOG(LogTemp, Warning, TEXT("Invalid emissive material index. Actor=%s Index=%d"),
				*GetName(), MaterialData.MaterialIndex);
			continue;
		}

		// OnAfterLoad may run repeatedly in the same world. Do not create a
		// new MID for a slot that is already using our cached MID.
		if (IsValid(MaterialData.DynamicMaterial.Get()) &&
			TargetMesh->GetMaterial(MaterialData.MaterialIndex) == MaterialData.DynamicMaterial.Get())
		{
			continue;
		}

		MaterialData.DynamicMaterial =
			TargetMesh->CreateAndSetMaterialInstanceDynamic(MaterialData.MaterialIndex);
	}

	ApplyEmissiveColors();
	UpdateEmissiveMaterials();
}

void ADestructibleLight::ApplyEmissiveColors()
{
	// Color does not change with on/off, so it is set once here; intensity does the switching.
	for (const FLightEmissiveMaterial& MaterialData : EmissiveMaterials)
	{
		UMaterialInstanceDynamic* Material = MaterialData.DynamicMaterial.Get();
		if (!IsValid(Material)) { continue; }
		if (!MaterialData.bOverrideEmissiveColor && !bEmissiveColorFollowsLightColor) { continue; }

		const FName ParameterName = MaterialData.ColorParameterNameOverride.IsNone()
			? EmissiveColorParameterName : MaterialData.ColorParameterNameOverride;
		FLinearColor Current;
		if (!Material->GetVectorParameterValue(FHashedMaterialParameterInfo(ParameterName), Current))
		{
			UE_LOG(LogTemp, Warning, TEXT("Emissive color parameter not found. Actor=%s Index=%d Parameter=%s"),
				*GetName(), MaterialData.MaterialIndex, *ParameterName.ToString());
			continue;
		}
		Material->SetVectorParameterValue(ParameterName,
			MaterialData.bOverrideEmissiveColor ? MaterialData.EmissiveColor : LightColor);
	}
}

void ADestructibleLight::SetEmissiveColor(const FLinearColor& NewColor)
{
	if (!FMath::IsFinite(NewColor.R) || !FMath::IsFinite(NewColor.G) ||
		!FMath::IsFinite(NewColor.B) || !FMath::IsFinite(NewColor.A)) {
		return;
	}
	for (FLightEmissiveMaterial& MaterialData : EmissiveMaterials)
	{
		MaterialData.bOverrideEmissiveColor = true;
		MaterialData.EmissiveColor = NewColor;
	}
	ApplyEmissiveColors();
}

void ADestructibleLight::UpdateEmissiveMaterials()
{
	SetEmissiveOutputEnabled(CanProduceLight() && !bDarkFromSpark &&
		(!bIsMalfunctioning || bFlickerOutputEnabled));
}

UMeshComponent* ADestructibleLight::GetEmissiveTargetMesh() const
{
	return IntactMesh;
}

bool ADestructibleLight::CanProduceLight() const
{
	return bLightEnabled && bHasExternalPower && !bDestroyed;
}

void ADestructibleLight::SetLightOutputEnabled(bool bEnabled)
{
	const bool bOutput = bEnabled && CanProduceLight();
	SetLightComponentOutputEnabled(bOutput);
	SetEmissiveOutputEnabled(bOutput);
}

void ADestructibleLight::SetLightComponentOutputEnabled(bool bEnabled)
{
	if (PointLightComponent)
	{
		const bool bEnable = bEnabled && LightType == EDestructibleLightType::Point;
		PointLightComponent->SetVisibility(bEnable, true);
	}

	if (SpotLightComponent)
	{
		const bool bEnable = bEnabled && LightType == EDestructibleLightType::Spot;
		SpotLightComponent->SetVisibility(bEnable, true);
	}

	if (RectLightComponent)
	{
		const bool bEnable = bEnabled && LightType == EDestructibleLightType::Rect;
		RectLightComponent->SetVisibility(bEnable, true);
	}
}

void ADestructibleLight::SetEmissiveOutputEnabled(bool bEnabled)
{
	for (FLightEmissiveMaterial& MaterialData : EmissiveMaterials)
	{
		if (!IsValid(MaterialData.DynamicMaterial.Get())) { continue; }

		const float TargetIntensity = bEnabled && bUseEmissiveMaterial
			? MaterialData.EmissiveIntensity : 0.f;
		MaterialData.DynamicMaterial->SetScalarParameterValue(EmissiveIntensityParameterName, TargetIntensity);
	}
}


void ADestructibleLight::TurnOnLight()
{
	SetLightEnabled(true);
}

void ADestructibleLight::TurnOffLight()
{
	SetLightEnabled(false);
}

void ADestructibleLight::ToggleLight()
{
	SetLightEnabled(!bLightEnabled);
}

void ADestructibleLight::SetLightEnabled(bool bEnabled)
{
	if (bDestroyed && bEnabled) { return; }

	bLightEnabled = bEnabled;
	EvaluateMalfunctionState();
}

void ADestructibleLight::SetLightIntensity(float NewIntensity)
{
	if (!FMath::IsFinite(NewIntensity)) { return; }
	LightIntensity = FMath::Max(0.f, NewIntensity);
	ApplyCommonLightSettings();
}

void ADestructibleLight::SetLightColor(const FLinearColor& NewColor)
{
	if (!FMath::IsFinite(NewColor.R) || !FMath::IsFinite(NewColor.G) ||
		!FMath::IsFinite(NewColor.B) || !FMath::IsFinite(NewColor.A)) {
		return;
	}
	LightColor = NewColor;
	ApplyCommonLightSettings();
	if (bEmissiveColorFollowsLightColor) { ApplyEmissiveColors(); }
}

bool ADestructibleLight::IsLightOn() const
{
	//return bLightEnabled && !bDestroyed;
	return CanProduceLight();
}

ULightComponent*
ADestructibleLight::GetActiveLightComponent() const
{
	switch (LightType)
	{
	case EDestructibleLightType::Point:
		return PointLightComponent;

	case EDestructibleLightType::Spot:
		return SpotLightComponent;

	case EDestructibleLightType::Rect:
		return RectLightComponent;

	case EDestructibleLightType::None:
	default:
		return nullptr;
	}
}

void ADestructibleLight::SetExternalPowerAvailable(bool bAvailable)
{
	// A Generator may synchronize power before or after our OnAfterLoad.
	// Honor the latest notification, including repeated same-value updates.
	bHasExternalPower = bAvailable;
	EvaluateMalfunctionState();
}

void ADestructibleLight::UpdateLightSettings()
{
	ApplyCommonLightSettings();
	ApplyPointLightSettings();
	ApplySpotLightSettings();
	ApplyRectLightSettings();

	UpdateActiveLightType();
}

void ADestructibleLight::UpdateActiveLightType()
{
	// Switch intent, external power, destruction and flicker phase all gate
	// both the actual light and the emissive material.
	SetLightOutputEnabled(CanProduceLight() && !bDarkFromSpark &&
		(!bIsMalfunctioning || bFlickerOutputEnabled));
}

void ADestructibleLight::ApplyCommonLightSettings()
{
	ULightComponent* LightComponents[] =
	{
		PointLightComponent,
		SpotLightComponent,
		RectLightComponent
	};

	for (ULightComponent* LightComponent : LightComponents)
	{
		if (!LightComponent)
		{
			continue;
		}

		LightComponent->SetIntensity(LightIntensity);
		LightComponent->SetLightColor(LightColor);
		LightComponent->SetCastShadows(bCastShadows);
	}

	if (PointLightComponent)
	{
		PointLightComponent->SetAttenuationRadius(AttenuationRadius);
	}

	if (SpotLightComponent)
	{
		SpotLightComponent->SetAttenuationRadius(AttenuationRadius);
	}

	if (RectLightComponent)
	{
		RectLightComponent->SetAttenuationRadius(AttenuationRadius);
	}
}

void ADestructibleLight::ApplyPointLightSettings()
{
	if (!PointLightComponent)
	{
		return;
	}

	PointLightComponent->SetSourceRadius(PointSourceRadius);
	PointLightComponent->SetSoftSourceRadius(PointSoftSourceRadius);
}

void ADestructibleLight::ApplySpotLightSettings()
{
	if (!SpotLightComponent)
	{
		return;
	}

	const float ValidOuterConeAngle = FMath::Max(InnerConeAngle, OuterConeAngle);

	SpotLightComponent->SetInnerConeAngle(InnerConeAngle);
	SpotLightComponent->SetOuterConeAngle(ValidOuterConeAngle);
}

void ADestructibleLight::ApplyRectLightSettings()
{
	if (!RectLightComponent)
	{
		return;
	}

	RectLightComponent->SetSourceWidth(RectSourceWidth);
	RectLightComponent->SetSourceHeight(RectSourceHeight);
}

void ADestructibleLight::EvaluateMalfunctionState()
{
	if (ShouldMalfunction())
	{
		StartMalfunctionFlicker();
	}
	else
	{
		StopMalfunctionFlicker();
	}
	RefreshSparks();
}

void ADestructibleLight::StartMalfunctionFlicker()
{
	if (!ShouldMalfunction()) { StopMalfunctionFlicker(); return; }
	if (!bIsMalfunctioning)
	{
		bIsMalfunctioning = true;
		bFlickerOutputEnabled = true;
	}

	RefreshLightOutputAndFlicker();
}

void ADestructibleLight::StopMalfunctionFlicker()
{
	ClearMalfunctionFlickerTimer();
	bIsMalfunctioning = false;
	bFlickerOutputEnabled = true;
	// Repair/recovery must not turn a manually switched-off light back on.
	UpdateActiveLightType();
}

void ADestructibleLight::UpdateMalfunctionFlicker()
{
	if (!ShouldMalfunction()) { StopMalfunctionFlicker(); return; }
	if (!bIsMalfunctioning || !CanProduceLight())
	{
		RefreshLightOutputAndFlicker();
		return;
	}

	bFlickerOutputEnabled = !bFlickerOutputEnabled;
	UpdateActiveLightType();
	ScheduleNextFlicker();
}

void ADestructibleLight::ScheduleNextFlicker()
{
	if (!GetWorld() || !HasActorBegunPlay() || !bIsMalfunctioning || !CanProduceLight()) { return; }

	const float ValidMinInterval = FMath::IsFinite(MinFlickerInterval)
		? FMath::Max(0.01f, MinFlickerInterval) : 0.05f;
	const float ValidMaxInterval = FMath::IsFinite(MaxFlickerInterval)
		? FMath::Max(ValidMinInterval, MaxFlickerInterval) : ValidMinInterval;
	const float NextFlickerDelay = FMath::FRandRange(ValidMinInterval, ValidMaxInterval);

	GetWorldTimerManager().SetTimer(MalfunctionFlickerTimerHandle, this,
		&ADestructibleLight::UpdateMalfunctionFlicker, NextFlickerDelay, false);
}

bool ADestructibleLight::ShouldMalfunction() const
{
	return bEnableMalfunctionFlicker && !bDestroyed && MaxHealth > 0.f &&
		(CurrentHealth / MaxHealth <= MalfunctionHealthRatio);
}

void ADestructibleLight::ClearMalfunctionFlickerTimer()
{
	if (GetWorld()) { GetWorldTimerManager().ClearTimer(MalfunctionFlickerTimerHandle); }
}

void ADestructibleLight::RefreshLightOutputAndFlicker()
{
	if (!bIsMalfunctioning || !CanProduceLight())
	{
		ClearMalfunctionFlickerTimer();
		// Switching off or losing power ends the old flicker cycle. On power
		// restoration the first phase is ON, followed by the normal interval.
		bFlickerOutputEnabled = true;
	}
	else if (GetWorld() && HasActorBegunPlay() &&
		!GetWorldTimerManager().TimerExists(MalfunctionFlickerTimerHandle))
	{
		ScheduleNextFlicker();
	}

	UpdateActiveLightType();
}

void ADestructibleLight::Serialize(FArchive& Ar)
{
	if (Ar.IsSaveGame() && Ar.IsLoading())
	{
		// Missing fields in legacy saves must not reuse a newer flicker
		// snapshot left by a previous in-place load or save.
		SavedLightRuntimeState = FDestructibleLightRuntimeSaveState();
	}
	Super::Serialize(Ar);
}

void ADestructibleLight::OnBeforeSave()
{
	Super::OnBeforeSave();

	SavedLightRuntimeState = FDestructibleLightRuntimeSaveState();
	SavedLightRuntimeState.Version = 1;
	if (ShouldMalfunction() && bIsMalfunctioning && CanProduceLight())
	{
		SavedLightRuntimeState.bFlickerOutputEnabled = bFlickerOutputEnabled;
		if (GetWorld())
		{
			const float Remaining = GetWorldTimerManager().GetTimerRemaining(MalfunctionFlickerTimerHandle);
			SavedLightRuntimeState.FlickerTimeRemaining = FMath::IsFinite(Remaining) && Remaining >= 0.f
				? Remaining : -1.f;
		}
	}
}

void ADestructibleLight::OnAfterLoad()
{
	// Clear the previous light timer before restoring parent state.
	ClearMalfunctionFlickerTimer();
	StopSparks();
	bIsMalfunctioning = false;
	bFlickerOutputEnabled = true;

	// The base restores health, destruction, transform, fire and debris ONCE.
	// Do not call BreakObject(), ReceiveDamage() or RestoreDestructibleObject().
	if (bDestroyed) { ValidateLightBreakMode(); }
	Super::OnAfterLoad();

	// Recompute malfunction using the restored parent health, not a second
	// serialized health or malfunction flag. Preserve the deserialized switch
	// and power settings; a Generator's later power notification still wins.
	bIsMalfunctioning = ShouldMalfunction();
	const bool bCanResumeFlicker = bIsMalfunctioning && CanProduceLight();
	const bool bHasSnapshot = SavedLightRuntimeState.Version >= 1;
	if (bCanResumeFlicker && bHasSnapshot)
	{
		bFlickerOutputEnabled = SavedLightRuntimeState.bFlickerOutputEnabled;
	}

	InitializeEmissiveMaterials();
	UpdateLightSettings();
	RefreshSparks();

	if (!bCanResumeFlicker || !GetWorld() || !HasActorBegunPlay()) { return; }

	const float Remaining = SavedLightRuntimeState.FlickerTimeRemaining;
	if (bHasSnapshot && FMath::IsFinite(Remaining) && Remaining >= 0.f)
	{
		// SetTimer with zero clears a timer; use a tiny positive delay for
		// a transition that was due exactly at the save boundary.
		GetWorldTimerManager().SetTimer(MalfunctionFlickerTimerHandle, this,
			&ADestructibleLight::UpdateMalfunctionFlicker,
			FMath::Max(KINDA_SMALL_NUMBER, Remaining), false);
	}
	else
	{
		// Legacy save or no pending timer: start a fresh flicker interval.
		ScheduleNextFlicker();
	}
}

void ADestructibleLight::HandleDamageRepaired()
{
	Super::HandleDamageRepaired();
	EvaluateMalfunctionState();
}

void ADestructibleLight::RestoreDestructibleObject()
{
	ClearMalfunctionFlickerTimer();
	bIsMalfunctioning = false;
	bFlickerOutputEnabled = true;
	Super::RestoreDestructibleObject();
	InitializeEmissiveMaterials();
	UpdateLightSettings();
	EvaluateMalfunctionState();
}

void ADestructibleLight::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearMalfunctionFlickerTimer();
	StopSparks();
	Super::EndPlay(EndPlayReason);
}

#pragma region Sparks
namespace
{
	/** How long sparks pour out, and the light of a burst. */
	constexpr float SparkPourTime = 0.3f;
	constexpr float SparkFlashTime = 0.45f;
	constexpr float SparkDarkTime = 0.15f;
	constexpr float SparkFlashStep = 0.03f;
}

bool ADestructibleLight::ShouldSpark() const
{
	return bEnableSparks && HasActorBegunPlay() && (bDestroyed || bIsMalfunctioning) && HasCurrentForSparks();
}

void ADestructibleLight::RefreshSparks()
{
	if (!ShouldSpark()) { StopSparks(); return; }
	// A hit or a switch must not start the waiting time again, only the other interval does.
	if (!GetWorldTimerManager().IsTimerActive(SparkTimerHandle) || bSparksOfDestroyed != bDestroyed) { ScheduleNextSpark(); }
}

void ADestructibleLight::StopSparks()
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(SparkTimerHandle);
		GetWorldTimerManager().ClearTimer(SparkFlashTimerHandle);
	}
	SparkFlashLeft = 0.f;
	if (SparkLight) { SparkLight->SetVisibility(false); }
	if (bDarkFromSpark)
	{
		bDarkFromSpark = false;
		UpdateActiveLightType();
	}
}

void ADestructibleLight::ScheduleNextSpark()
{
	bSparksOfDestroyed = bDestroyed;
	const FVector2f& Interval = bDestroyed ? DestroyedSparkInterval : DamagedSparkInterval;
	const float Shortest = FMath::Max(0.1f, Interval.X);
	GetWorldTimerManager().SetTimer(SparkTimerHandle, this, &ADestructibleLight::Spark, FMath::FRandRange(Shortest, FMath::Max(Shortest, Interval.Y)), false);
}

void ADestructibleLight::FindSparkPlace(FVector& OutPoint, FVector& OutDirection) const
{
	OutPoint = LightRoot->GetComponentLocation();
	OutDirection = FVector::DownVector;
	if (!IntactMesh || !IntactMesh->GetStaticMesh()) { return; }

	// The hidden mesh of a destroyed light still is where the fixture hung.
	const FTransform& Transform = IntactMesh->GetComponentTransform();
	const FBox Box = IntactMesh->GetStaticMesh()->GetBoundingBox();
	const FVector Extent = Box.GetExtent();
	const FVector Inside = Extent * FVector(FMath::FRandRange(-0.7, 0.7), FMath::FRandRange(-0.7, 0.7), FMath::FRandRange(-0.7, 0.7));
	const auto GetSurface = [&](const FVector& Direction)
	{
		// Out of the box of the mesh, which can be turned in any way.
		const FVector Local = Transform.InverseTransformVector(Direction);
		double Way = UE_BIG_NUMBER;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (!FMath::IsNearlyZero(Local[Axis])) { Way = FMath::Min(Way, (FMath::Sign(Local[Axis]) * Extent[Axis] - Inside[Axis]) / Local[Axis]); }
		}
		return Transform.TransformPosition(Box.GetCenter() + Inside) + Direction * (Way + 1.0);
	};
	OutPoint = GetSurface(FVector::DownVector);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(LightSparkPlace), false, this);
	if (GetWorld()->LineTraceTestByChannel(OutPoint + FVector(0.0, 0.0, 1.0), OutPoint - FVector(0.0, 0.0, 10.0), ECC_Visibility, Params))
	{
		OutDirection = FVector::UpVector;
		OutPoint = GetSurface(OutDirection);
	}
}

void ADestructibleLight::Spark()
{
	if (!ShouldSpark()) { StopSparks(); return; }
	ScheduleNextSpark();

	FVector Point, Direction;
	FindSparkPlace(Point, Direction);
	for (UNiagaraSystem* System : { SparkEffect.Get(), SparkSmokeEffect.Get() })
	{
		if (!System) { continue; }
		if (UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, Point, Direction.Rotation()))
		{
			// The effect emits as long as it is active.
			FTimerHandle Timer;
			GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Effect, [Effect] { Effect->Deactivate(); }), SparkPourTime, false);
		}
	}
	if (!SparkSounds.IsEmpty())
	{
		if (USoundBase* Sound = SparkSounds[FMath::RandHelper(SparkSounds.Num())]) { UGameplayStatics::PlaySoundAtLocation(this, Sound, Point, 1.f, FMath::FRandRange(0.93f, 1.07f)); }
	}

	if (!SparkLight)
	{
		SparkLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		SparkLight->SetMobility(EComponentMobility::Movable);
		SparkLight->SetupAttachment(SceneRoot);
		SparkLight->SetIntensityUnits(ELightUnits::Unitless);
		SparkLight->SetAttenuationRadius(450.f);
		SparkLight->SetLightColor(FLinearColor(1.f, 0.33f, 0.07f));
		SparkLight->SetCastShadows(false);
		SparkLight->SetVisibility(false);
		SparkLight->RegisterComponent();
	}
	SparkLight->SetWorldLocation(Point + Direction * 35.0);
	SparkFlashLeft = SparkFlashTime;
	bDarkFromSpark = bIsMalfunctioning;
	UpdateActiveLightType();
	GetWorldTimerManager().SetTimer(SparkFlashTimerHandle, this, &ADestructibleLight::UpdateSparkFlash, SparkFlashStep, true);
	UpdateSparkFlash();

	// Last: an explosion can repair, reload or remove anything.
	FHitResult Hit;
	FVector End = Point + Direction * SparkReach;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(LightSparkReach), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Point, End, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllStaticObjects), Params)) { End = Hit.ImpactPoint; }
	if (SparkDamage > 0.f) { HurtWithSparks(Point, End); }
	if (bSparksIgniteGas && HasAuthority())
	{
		if (UFireSubsystem* Fire = GetWorld()->GetSubsystem<UFireSubsystem>())
		{
			Fire->IgniteGas(this, Point, [this, Point, End](const FVector& Gas, float Radius) { return FMath::PointDistToSegment(Gas, Point, End) <= SparkRadius + Radius; });
		}
	}
}

void ADestructibleLight::UpdateSparkFlash()
{
	SparkFlashLeft -= SparkFlashStep;
	if (bDarkFromSpark && SparkFlashLeft <= SparkFlashTime - SparkDarkTime)
	{
		bDarkFromSpark = false;
		UpdateActiveLightType();
	}
	if (SparkFlashLeft <= 0.f)
	{
		GetWorldTimerManager().ClearTimer(SparkFlashTimerHandle);
		SparkLight->SetVisibility(false);
		return;
	}
	const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
	const float Limit = UserSettings && UserSettings->bReduceFlashes ? 0.25f : 1.f;
	SparkLight->SetIntensity(SparkLightIntensity * Limit * SparkFlashLeft / SparkFlashTime * FMath::FRandRange(0.35f, 1.f));
	SparkLight->SetVisibility(true);
}

void ADestructibleLight::HurtWithSparks(const FVector& Point, const FVector& End)
{
	if (!HasAuthority()) { return; }
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Player
	TArray<FOverlapResult> Hits;
	const double Length = FVector::Dist(Point, End);
	const FCollisionShape Shower = FCollisionShape::MakeCapsule(SparkRadius, FMath::Max<double>(SparkRadius, Length * 0.5));
	GetWorld()->OverlapMultiByObjectType(Hits, (Point + End) * 0.5, FQuat::Identity, Objects, Shower, FCollisionQueryParams(SCENE_QUERY_STAT(LightSparkPawns), false, this));
	TArray<APawn*> Pawns;
	for (const FOverlapResult& Hit : Hits)
	{
		if (APawn* Pawn = Cast<APawn>(Hit.GetActor())) { Pawns.AddUnique(Pawn); }
	}
	for (APawn* Pawn : Pawns)
	{
		IDamageableInterface* Victim = Cast<IDamageableInterface>(Pawn);
		if (!Victim || Victim->IsDead()) { continue; }
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LightSparkWall), false, this);
		Params.AddIgnoredActor(Pawn);
		if (GetWorld()->LineTraceTestByChannel(Point, Pawn->GetActorLocation(), ECC_Visibility, Params)) { continue; }
		FDamageParams Damage;
		Damage.DamageAmount = SparkDamage;
		Damage.DamageType = EGameDamageType::Electric;
		Damage.DamageCauser = this;
		Damage.ImpactPoint = Point;
		Damage.HitDirection = Damage.ImpulseDirection = (End - Point).GetSafeNormal();
		Victim->ReceiveDamage(Damage);
	}
}
#pragma endregion
