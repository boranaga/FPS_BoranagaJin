#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FireVisualLibrary.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class EFireVisualPreset : uint8
{
    SmallBurn, CargoBurn, HeavyBurn, ProjectileBlast, GrenadeBlast, TankBlast
};

UCLASS()
class FPS_BORANAGAJIN_API UFireVisualLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="Fire|Visuals")
    static FString GetFireSource(EFireVisualPreset Preset);

    UFUNCTION(BlueprintCallable, Category="Fire|Visuals")
    static int32 BakeFirePreset(UNiagaraSystem* Destination, EFireVisualPreset Preset);

    /** SizeScale makes the flames bigger or smaller than the preset. Not for custom effects. */
    static UNiagaraComponent* StartFire(USceneComponent* Parent, UNiagaraSystem* Assigned, EFireVisualPreset Preset, float SizeScale = 1.f);
    static void Blast(const UObject* Context, FVector Location, UNiagaraSystem* Assigned, EFireVisualPreset Preset);
};
