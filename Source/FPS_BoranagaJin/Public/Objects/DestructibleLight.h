#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "DestructibleLight.generated.h"

class ULightComponent;
class UPointLightComponent;
class USpotLightComponent;
class URectLightComponent;
class USceneComponent;
class UMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class USoundBase;

UENUM(BlueprintType)
enum class EDestructibleLightType : uint8
{
	Point	UMETA(DisplayName = "Point Light"),
	Spot	UMETA(DisplayName = "Spot Light"),
	Rect	UMETA(DisplayName = "Rect Light"),
	None UMETA(DisplayName = "Material Only")
};

/** Mutually exclusive destruction behavior for destructible lights. */
UENUM(BlueprintType)
enum class EDestructibleLightBreakMode : uint8
{
	Default UMETA(DisplayName = "Default (Existing Destruction)"),
	KeepIntactMesh UMETA(DisplayName = "Keep Intact Mesh (Light Off Only)"),
	BrokenMeshWithoutPhysics UMETA(DisplayName = "Broken Mesh Without Physics")
};

USTRUCT(BlueprintType)
struct FLightEmissiveMaterial
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	int32 MaterialIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material", meta = (ClampMin = "0.0"))
	float EmissiveIntensity = 20.f;
	/** Set this slot's emissive color. Off = keep the material's own color (or LightColor, see bEmissiveColorFollowsLightColor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material", meta = (InlineEditConditionToggle))
	bool bOverrideEmissiveColor = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material", meta = (EditCondition = "bOverrideEmissiveColor"))
	FLinearColor EmissiveColor = FLinearColor::White;
	/** Color parameter of this slot's material. None = use EmissiveColorParameterName of the light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	FName ColorParameterNameOverride = NAME_None;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial = nullptr;
};

/** Light-only runtime state not represented by existing SaveGame properties.
 *  Health, destruction, fire, transforms and durability belong to the base class.
 *  The malfunction flag itself is derived from the restored health/settings.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FDestructibleLightRuntimeSaveState
{
	GENERATED_BODY()

	// Zero means that the save predates the light flicker snapshot.
	UPROPERTY(SaveGame)
	int32 Version = 0;

	UPROPERTY(SaveGame)
	bool bFlickerOutputEnabled = true;

	// -1 means no timer was pending (off, unpowered, destroyed or healthy).
	UPROPERTY(SaveGame)
	float FlickerTimeRemaining = -1.f;
};

UCLASS()
class FPS_BORANAGAJIN_API ADestructibleLight : public ADestructibleObject
{
	GENERATED_BODY()
public:
	ADestructibleLight();
	virtual float ReceiveDamage(const FDamageParams& DamageData) override;
	virtual void RestoreDestructibleObject() override;
protected:
	virtual void HandleDamageRepaired() override;
public:

#pragma region SaveableActorInterface
	// Inherited ISaveableActorInterface: do not add another interface or GUID.
	virtual void OnBeforeSave() override;
	virtual void OnAfterLoad() override;
	virtual void Serialize(FArchive& Ar) override;
#pragma endregion
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	virtual bool ShouldKeepIntactMeshAfterBreak() const override;
	virtual EDestructionMeshType GetEffectiveDestructionMeshType() const override;
	virtual bool ShouldSimulateBrokenStaticMesh() const override;

	/** Authored per light; the same policy is used for gameplay and Save/Load. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Destruction",
		meta = (EditCondition = "bIsDestructible"))
	EDestructibleLightBreakMode LightBreakMode = EDestructibleLightBreakMode::Default;

	/** Warn when the fixed broken-mesh mode must fall back to the intact mesh. */
	void ValidateLightBreakMode() const;

#pragma region LightControl
public:
	UFUNCTION(BlueprintCallable, Category = "Light")
	void TurnOnLight();
	UFUNCTION(BlueprintCallable, Category = "Light")
	void TurnOffLight();
	UFUNCTION(BlueprintCallable, Category = "Light")
	void ToggleLight();
	UFUNCTION(BlueprintCallable, Category = "Light")
	void SetLightEnabled(bool bEnabled);
	UFUNCTION(BlueprintCallable, Category = "Light")
	void SetLightIntensity(float NewIntensity);
	UFUNCTION(BlueprintCallable, Category = "Light")
	void SetLightColor(const FLinearColor& NewColor);
	/** Override the emissive color of every EmissiveMaterials slot at runtime. */
	UFUNCTION(BlueprintCallable, Category = "Light|Material")
	void SetEmissiveColor(const FLinearColor& NewColor);
	UFUNCTION(BlueprintPure, Category = "Light")
	bool IsLightOn() const;
	UFUNCTION(BlueprintPure, Category = "Light")
	ULightComponent* GetActiveLightComponent() const;
#pragma endregion

#pragma region ExternalPower
public:
	UFUNCTION(BlueprintCallable, Category = "Light|Power")
	void SetExternalPowerAvailable(bool bAvailable);
	UFUNCTION(BlueprintPure, Category = "Light|Power")
	bool HasExternalPower() const { return bHasExternalPower; }
#pragma endregion

#pragma region LightSettings
protected:
	void UpdateLightSettings();
	void UpdateActiveLightType();
	void ApplyCommonLightSettings();
	void ApplyPointLightSettings();
	void ApplySpotLightSettings();
	void ApplyRectLightSettings();
#pragma endregion

#pragma region Malfunction
protected:
	bool ShouldMalfunction() const;
	void EvaluateMalfunctionState();
	void StartMalfunctionFlicker();
	void StopMalfunctionFlicker();
	void UpdateMalfunctionFlicker();
	void ScheduleNextFlicker();
	void RefreshLightOutputAndFlicker();
	void ClearMalfunctionFlickerTimer();
#pragma endregion

#pragma region Sparks
public:
	/** Broken, flickering or destroyed, and there is current in it. */
	UFUNCTION(BlueprintPure, Category = "Light|Sparks")
	bool ShouldSpark() const;
protected:
	/** The current reaches the fixture, also when the lamp itself is gone. */
	virtual bool HasCurrentForSparks() const { return bLightEnabled && bHasExternalPower; }
	/** Starts or stops the sparks to match the current state. Call it after the state changed. */
	void RefreshSparks();
	void StopSparks();
	void ScheduleNextSpark();
	void Spark();
	void UpdateSparkFlash();
	/** A place on the underside of the fixture, and the way the sparks go: down, or up when it lies on the floor. */
	void FindSparkPlace(FVector& OutPoint, FVector& OutDirection) const;
	void HurtWithSparks(const FVector& Point, const FVector& End);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks")
	bool bEnableSparks = true;
	/** Time between two bursts while the light flickers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", Units = "s"))
	FVector2f DamagedSparkInterval = FVector2f(2.f, 8.f);
	/** Time between two bursts after the light was destroyed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", Units = "s"))
	FVector2f DestroyedSparkInterval = FVector2f(4.f, 15.f);
	/** Damage of a burst to the player and Enemies below the light. 0 = only a look. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", ClampMin = "0.0"))
	float SparkDamage = 0.f;
	/** Sparks explode leaked gas, by the rules of the project setting Fire and of the room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks"))
	bool bSparksIgniteGas = false;
	/** How far the falling sparks hurt and ignite gas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", ClampMin = "0.0", Units = "cm"))
	float SparkReach = 200.f;
	/** Half of the width of the shower, for damage and gas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", ClampMin = "0.0", Units = "cm"))
	float SparkRadius = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks", ClampMin = "0.0"))
	float SparkLightIntensity = 350.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks"))
	TObjectPtr<UNiagaraSystem> SparkEffect;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks"))
	TObjectPtr<UNiagaraSystem> SparkSmokeEffect;
	/** One of them is played for each burst. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Sparks", meta = (EditCondition = "bEnableSparks"))
	TArray<TObjectPtr<USoundBase>> SparkSounds;

private:
	/** Made for the first burst: most lights never break. */
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> SparkLight;
	FTimerHandle SparkTimerHandle;
	FTimerHandle SparkFlashTimerHandle;
	float SparkFlashLeft = 0.f;
	/** The flickering lamp is dark for a moment while it sparks. */
	bool bDarkFromSpark = false;
	bool bSparksOfDestroyed = false;
#pragma endregion

#pragma region Output
protected:
	/**
	 * 실제 조명 출력을 제어합니다.
	 *
	 * LightComponent + Emissive Material을 동시에 처리합니다.
	 */
	void SetLightOutputEnabled(bool bEnabled);
	void SetLightComponentOutputEnabled(bool bEnabled);
	void SetEmissiveOutputEnabled(bool bEnabled);
	bool CanProduceLight() const;
#pragma endregion


#pragma region Material
protected:
	void InitializeEmissiveMaterials();
	void UpdateEmissiveMaterials();
	void ApplyEmissiveColors();
	UMeshComponent* GetEmissiveTargetMesh() const;
#pragma endregion

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Component")
	TObjectPtr<USceneComponent> LightRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Component")
	TObjectPtr<UPointLightComponent> PointLightComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Component")
	TObjectPtr<USpotLightComponent> SpotLightComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Component")
	TObjectPtr<URectLightComponent> RectLightComponent;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Settings")
	EDestructibleLightType LightType = EDestructibleLightType::Point;
	UPROPERTY(EditAnywhere, SaveGame, BlueprintReadWrite, Category = "Light|Settings")
	bool bStartsEnabled = true;
	UPROPERTY(VisibleAnywhere, SaveGame, BlueprintReadOnly, Category = "Light|Settings")
	bool bLightEnabled = true;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Light|Settings", meta = (ClampMin = "0.0"))
	float LightIntensity = 5000.f;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Light|Settings")
	FLinearColor LightColor = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Settings", meta = (ClampMin = "0.0", Units = "cm"))
	float AttenuationRadius = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Settings")
	bool bCastShadows = true;

protected:
	// <Point Light>
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Point", meta = (EditCondition = "LightType == EDestructibleLightType::Point", EditConditionHides, ClampMin = "0.0"))
	float PointSourceRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Point", meta = (EditCondition = "LightType == EDestructibleLightType::Point", EditConditionHides, ClampMin = "0.0"))
	float PointSoftSourceRadius = 0.f;

protected:
	// <Spot Light>
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Spot", meta = (EditCondition = "LightType == EDestructibleLightType::Spot", EditConditionHides, ClampMin = "0.0", ClampMax = "80.0"))
	float InnerConeAngle = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Spot", meta = (EditCondition = "LightType == EDestructibleLightType::Spot", EditConditionHides, ClampMin = "0.0", ClampMax = "80.0"))
	float OuterConeAngle = 45.f;

protected:
	// <Rect Light>
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Rect", meta = (EditCondition = "LightType == EDestructibleLightType::Rect", EditConditionHides, ClampMin = "0.0"))
	float RectSourceWidth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Rect", meta = (EditCondition = "LightType == EDestructibleLightType::Rect", EditConditionHides, ClampMin = "0.0"))
	float RectSourceHeight = 100.f;

#pragma region MaterialSettings
protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	bool bUseEmissiveMaterial = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	FName EmissiveIntensityParameterName = TEXT("LightIntensity");
	/** Vector parameter that holds the emissive color. Most project light materials use "Light Color". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	FName EmissiveColorParameterName = TEXT("Light Color");
	/** Slots without bOverrideEmissiveColor take LightColor, so the glow matches the light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	bool bEmissiveColorFollowsLightColor = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Material")
	TArray<FLightEmissiveMaterial> EmissiveMaterials;
#pragma endregion


#pragma region Power
protected:
	UPROPERTY(SaveGame, VisibleInstanceOnly, BlueprintReadOnly, Category = "Light|Power")
	bool bHasExternalPower = true;
#pragma endregion


protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Malfunction", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MalfunctionHealthRatio = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Malfunction")
	bool bEnableMalfunctionFlicker = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Malfunction", meta = (ClampMin = "0.01", Units = "s"))
	float MinFlickerInterval = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light|Malfunction", meta = (ClampMin = "0.01", Units = "s"))
	float MaxFlickerInterval = 0.5f;

	/*
	 * 한 번 깜빡일 때 조명이 꺼질 확률입니다.
	 *
	 * 0.7이면 실행될 때마다 70% 확률로 꺼집니다.
	 */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Light|Malfunction",
		meta = (
			EditCondition = "bEnableMalfunctionFlicker",
			ClampMin = "0.0",
			ClampMax = "1.0"
			)
	)
	float FlickerOffProbability = 0.6f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Light|Malfunction",
		meta = (
			EditCondition = "bEnableMalfunctionFlicker",
			ClampMin = "0.01",
			Units = "s"
			)
	)
	float MinFlickerOnDuration = 0.05f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Light|Malfunction",
		meta = (
			EditCondition = "bEnableMalfunctionFlicker",
			ClampMin = "0.01",
			Units = "s"
			)
	)
	float MaxFlickerOnDuration = 0.4f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Light|Malfunction",
		meta = (
			EditCondition = "bEnableMalfunctionFlicker",
			ClampMin = "0.01",
			Units = "s"
			)
	)
	float MinFlickerOffDuration = 0.02f;

	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category = "Light|Malfunction",
		meta = (
			EditCondition = "bEnableMalfunctionFlicker",
			ClampMin = "0.01",
			Units = "s"
			)
	)
	float MaxFlickerOffDuration = 0.2f;


	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Light|Malfunction")
	bool bIsMalfunctioning = false;

private:
	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Light|Save")
	FDestructibleLightRuntimeSaveState SavedLightRuntimeState;

	FTimerHandle MalfunctionFlickerTimerHandle;
	bool bFlickerOutputEnabled = true;
};
