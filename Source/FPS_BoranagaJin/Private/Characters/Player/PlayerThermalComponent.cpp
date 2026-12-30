#include "Characters/Player/PlayerThermalComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/DamageParams.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/GasMaskItem.h"
#include "Items/InventorySystemComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "TimerManager.h"

UPlayerThermalComponent::UPlayerThermalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UPlayerThermalComponent::BeginPlay()
{
	Super::BeginPlay();
	Player = Cast<ACharacterPlayer>(GetOwner());
	if (!Player) { SetComponentTickEnabled(false); return; }
	if (UPlayerBreathingComponent* Breathing = Player->GetBreathingComponent()) { Breathing->OnBreath.AddUObject(this, &UPlayerThermalComponent::HandleBreath); }
	QueryTemperature();
}

void UPlayerThermalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveScreen();
	if (Player && Player->GetBreathingComponent()) { Player->GetBreathingComponent()->OnBreath.RemoveAll(this); }
	Super::EndPlay(EndPlayReason);
}

void UPlayerThermalComponent::SetThermalLoad(float NewLoad)
{
	Load = FMath::IsFinite(NewLoad) ? FMath::Clamp(NewLoad, -1.f, 1.f) : 0.f;
	QueryTime = SinceDamage = 0.f;
	if (Player) { ApplyEffects(); }
}

FVector2f UPlayerThermalComponent::GetWeaponShiver() const
{
	return GetWorld() ? Settings.GetShiver(Load, GetWorld()->GetTimeSeconds()) : FVector2f::ZeroVector;
}

void UPlayerThermalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Player || Player->IsDead()) { return; }

	QueryTime -= DeltaTime;
	if (QueryTime <= 0.f)
	{
		QueryTime = 0.25f;
		QueryTemperature();
	}
	Load = Settings.Advance(Load, FeltTemperature, DeltaTime);
	ApplyEffects();
	UpdateScreen();
	DrawDebug();
	ApplyDamage(DeltaTime);
}

void UPlayerThermalComponent::QueryTemperature()
{
	const UTemperatureSettings* Rules = GetDefault<UTemperatureSettings>();
	const UCameraComponent* Camera = Player->GetCameraComponent();
	const FVector Point = IsValid(Camera) ? Camera->GetComponentLocation() : Player->GetActorLocation();
	const UGasSystemSubsystem* Rooms = GetWorld()->GetSubsystem<UGasSystemSubsystem>();
	const ARoom* Room = Rooms ? Rooms->FindTemperatureRoomAt(Point) : nullptr;
	AirTemperature = FeltTemperature = Room ? Room->GetTemperature() : Rules->ComfortTemperature;

	// A fire warms up a cold body, but only the room itself gets too hot.
	if (!Rules->bEnableTemperature || FeltTemperature >= Settings.HeatTemperatures.X) { return; }
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const float Warmth = Fires && Fires->HasFires() ? Fires->GetWarmth01(Point, Rules->FireWarmthRadius) : 0.f;
	FeltTemperature = FMath::Min(FeltTemperature + Rules->FireWarmth * Warmth, Settings.HeatTemperatures.X);
}

void UPlayerThermalComponent::ApplyEffects()
{
	if (UStaminaComponent* Stamina = Player->GetStaminaComponent()) { Stamina->SetRecoveryScale(Settings.GetStaminaRecovery(Load)); }
	if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent()) { Movement->SetThermalSpeedMultiplier(Settings.GetMoveSpeed(Load)); }
}

void UPlayerThermalComponent::ApplyDamage(float DeltaTime)
{
	const float DamagePerSecond = Settings.GetDamagePerSecond(Load);
	// Getting warm again stops the damage at once, not only below the stage.
	const bool bRecovering = FMath::Abs(Settings.GetTarget(FeltTemperature)) < FMath::Abs(Load);
	if (DamagePerSecond <= 0.f || bRecovering || !Player->HasAuthority()) { SinceDamage = 0.f; return; }
	SinceDamage += DeltaTime;
	if (SinceDamage < Settings.DamageInterval) { return; }

	FDamageParams Damage;
	Damage.DamageAmount = DamagePerSecond * SinceDamage;
	Damage.DamageType = Load < 0.f ? EGameDamageType::Cold : EGameDamageType::Heat;
	Damage.ImpactPoint = Player->GetActorLocation();
	SinceDamage = 0.f;
	Player->ReceiveDamage(Damage);
}

#pragma region Look
void UPlayerThermalComponent::HandleBreath(const FPlayerBreathEvent& Event)
{
	if (Event.bInhale || !Player || !Player->IsLocallyControlled() || !Player->GetCameraComponent()) { return; }
	if (AirTemperature >= Settings.VaporTemperature) { return; }
	const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
	if (IsValid(Inventory) && Inventory->IsHeadgearActuallyEquipped() && Cast<AGasMaskItem>(Inventory->GetEquippedHeadgear())) { return; }
	UNiagaraSystem* Vapor = GetDefault<UTemperatureSettings>()->BreathVapor.LoadSynchronous();
	if (!Vapor) { return; }
	// Left behind in the room, so the player walks through it.
	const FTransform& View = Player->GetCameraComponent()->GetComponentTransform();
	UNiagaraComponent* Breath = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Vapor, View.TransformPositionNoScale(Settings.VaporOffset), View.Rotator());
	if (!Breath) { return; }
	// The effect would go on forever. The clouds that are already there live on.
	FTimerHandle Timer;
	GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Breath, [Breath]() { Breath->Deactivate(); }), 0.5f, false);
}

void UPlayerThermalComponent::UpdateScreen()
{
	const float Frost = Settings.GetFrost01(Load);
	UCameraComponent* Camera = Player->GetCameraComponent();
	if (Frost <= 0.f || !Camera || !Player->IsLocallyControlled()) { RemoveScreen(); return; }
	if (!ScreenMaterial)
	{
		// On the player's own camera, so CCTV pictures do not show it.
		UMaterialInterface* Material = GetDefault<UTemperatureSettings>()->FrostScreenMaterial.LoadSynchronous();
		if (!Material) { return; }
		ScreenMaterial = UMaterialInstanceDynamic::Create(Material, this);
		Camera->AddOrUpdateBlendable(ScreenMaterial, 1.f);
	}
	ScreenMaterial->SetScalarParameterValue(TEXT("Amount"), Frost);
	// The material draws over the white (flashbang) or black (death, level change) screen of the engine, so it steps back.
	const APlayerController* Controller = Cast<APlayerController>(Player->GetController());
	const APlayerCameraManager* Manager = Controller ? Controller->PlayerCameraManager : nullptr;
	ScreenMaterial->SetScalarParameterValue(TEXT("ScreenFade"), Manager && Manager->bEnableFading ? FMath::Clamp(Manager->FadeAmount, 0.f, 1.f) : 0.f);
}

void UPlayerThermalComponent::RemoveScreen()
{
	if (ScreenMaterial && Player && Player->GetCameraComponent()) { Player->GetCameraComponent()->RemoveBlendable(ScreenMaterial); }
	ScreenMaterial = nullptr;
}
#pragma endregion

void UPlayerThermalComponent::DrawDebug() const
{
#if !UE_BUILD_SHIPPING
	static const IConsoleVariable* Debug = IConsoleManager::Get().FindConsoleVariable(TEXT("fps.Temperature.Debug"));
	if (!Debug || Debug->GetInt() == 0 || !GEngine) { return; }
	GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.f, FColor::Cyan, FString::Printf(
		TEXT("Temperature  air %.1f  felt %.1f  body %+.2f\nstamina recovery %.0f%%  speed %.0f%%  damage %.1f/s"), AirTemperature, FeltTemperature, Load,
		Settings.GetStaminaRecovery(Load) * 100.f, Settings.GetMoveSpeed(Load) * 100.f, Settings.GetDamagePerSecond(Load)));
#endif
}
