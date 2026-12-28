#include "Objects/FireVisualLibrary.h"
#include "Components/SceneComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace FireVisuals
{
    struct FLook
    {
        const TCHAR* Source;
        FLinearColor Flame;
        FLinearColor Smoke;
        float Size;
        float Heat;
        float Density;
        float Sparks;
    };

    static const FLook Looks[] = {
        {TEXT("Fire/Loop/NS_Sub_FireSmall_Loop_001"), {1.f,.46f,.12f,1.f}, {.21f,.19f,.17f,1.f}, .80f, 1.05f, .50f, .35f},
        {TEXT("Fire/Loop/NS_Sub_FireMid_Loop_001"), {1.f,.32f,.07f,1.f}, {.15f,.16f,.18f,1.f}, .95f, 1.15f, .78f, .65f},
        {TEXT("Fire/Loop/NS_Sub_FireLarge_Loop_004"), {1.f,.22f,.04f,1.f}, {.09f,.10f,.12f,1.f}, 1.08f, 1.25f, 1.05f, .90f},
        {TEXT("EXP/NS_Sub_EXP_Small_002"), {1.f,.66f,.27f,1.f}, {.24f,.23f,.21f,1.f}, .85f, 1.35f, .45f, .45f},
        {TEXT("EXP/NS_Sub_EXP_Mid_002_02"), {1.f,.47f,.14f,1.f}, {.20f,.19f,.18f,1.f}, .97f, 1.20f, .75f, .85f},
        {TEXT("EXP/NS_Sub_EXP_Large_001_01"), {1.f,.28f,.06f,1.f}, {.12f,.11f,.10f,1.f}, 1.10f, 1.30f, 1.05f, 1.f}
    };
    static_assert(UE_ARRAY_COUNT(Looks) == static_cast<int32>(EFireVisualPreset::TankBlast) + 1);

    static int32 Apply(UNiagaraSystem* System, UNiagaraComponent* Component, EFireVisualPreset Preset, float SizeScale = 1.f)
    {
        const FLook& Look = Looks[static_cast<uint8>(Preset)];
        auto& Defaults = System->GetExposedParameters();
        auto& Target = Component ? Component->GetOverrideParameters() : Defaults;
        TArray<FNiagaraVariable> Vars;
        Defaults.GetParameters(Vars);
        int32 Count = 0;
        for (const FNiagaraVariable& Var : Vars)
        {
            FString Key = Var.GetName().ToString();
            Key.RemoveFromStart(TEXT("User."));
            Key.ReplaceInline(TEXT(" "), TEXT("_"));
            const auto& Type = Var.GetType();
            auto Set = [&](const auto& Value)
            {
                if (Target.SetParameterValue(Value, Var, Component != nullptr)) ++Count;
            };
            if (Key == TEXT("Flame_Color") || Key == TEXT("Smoke_Color") || Key == TEXT("Spark_Color"))
            {
                const FLinearColor Color = Key == TEXT("Smoke_Color") ? Look.Smoke :
                    (Key == TEXT("Spark_Color") ? FLinearColor(1.f,.58f,.17f,1.f) : Look.Flame);
                if (Type == FNiagaraTypeDefinition::GetColorDef()) Set(Color);
                else if (Type == FNiagaraTypeDefinition::GetVec3Def()) Set(FVector3f(Color.R, Color.G, Color.B));
                else if (Type == FNiagaraTypeDefinition::GetVec4Def()) Set(FVector4f(Color.R, Color.G, Color.B, Color.A));
                continue;
            }
            float Factor;
            if (Key == TEXT("Flame_Intensity")) Factor = Look.Heat;
            else if (Key == TEXT("Smoke_Intensity")) Factor = Look.Density;
            else if (Key == TEXT("Spark_Rate") || Key == TEXT("Spark_Spawn")) Factor = Look.Sparks;
            else if (Key == TEXT("Flame_Size") || Key == TEXT("Smoke_Size") ||
                     Key == TEXT("EXP_Size") || Key == TEXT("Glow_Size")) Factor = Look.Size * SizeScale;
            else continue;

            if (Type == FNiagaraTypeDefinition::GetFloatDef()) Set(Defaults.GetParameterValue<float>(Var) * Factor);
            else if (Type == FNiagaraTypeDefinition::GetIntDef()) Set(FMath::RoundToInt(Defaults.GetParameterValue<int32>(Var) * Factor));
            else if (Type == FNiagaraTypeDefinition::GetVec2Def()) Set(Defaults.GetParameterValue<FVector2f>(Var) * Factor);
        }
        return Count;
    }

    static UNiagaraSystem* Resolve(UNiagaraSystem* Assigned, EFireVisualPreset& Preset, bool& Tune)
    {
        // Respect custom assets and already baked systems. Only match source assets of the same kind.
        if (Assigned)
        {
            const FString Path = Assigned->GetOutermost()->GetName();
            const int32 First = Preset <= EFireVisualPreset::HeavyBurn ? 0 : 3;
            for (int32 i = First; i < First + 3; ++i)
            {
                if (Path == UFireVisualLibrary::GetFireSource(static_cast<EFireVisualPreset>(i)))
                {
                    Preset = static_cast<EFireVisualPreset>(i);
                    Tune = true;
                    break;
                }
            }
            return Assigned;
        }
        Tune = true;
        const FString Path = UFireVisualLibrary::GetFireSource(Preset);
        return Path.IsEmpty() ? nullptr : LoadObject<UNiagaraSystem>(nullptr, *(Path + TEXT(".") + FPaths::GetCleanFilename(Path)));
    }
}

FString UFireVisualLibrary::GetFireSource(EFireVisualPreset Preset)
{
    const int32 Index = static_cast<uint8>(Preset);
    if (Index >= UE_ARRAY_COUNT(FireVisuals::Looks)) return FString();
    return FString(TEXT("/Game/Fire_EXP_Vol01_Free/Niagara/")) + FireVisuals::Looks[Index].Source;
}

int32 UFireVisualLibrary::BakeFirePreset(UNiagaraSystem* Destination, EFireVisualPreset Preset)
{
#if WITH_EDITOR
    if (Destination && GetFireSource(Preset).Len() &&
        Destination->GetOutermost()->GetName().StartsWith(TEXT("/Game/BORANAGA/Effect/Fire/NS_BJ_")))
    {
        Destination->Modify();
        const int32 Count = FireVisuals::Apply(Destination, nullptr, Preset);
        Destination->PostEditChange();
        return Count;
    }
#endif
    return 0;
}

UNiagaraComponent* UFireVisualLibrary::StartFire(USceneComponent* Parent, UNiagaraSystem* Assigned, EFireVisualPreset Preset, float SizeScale)
{
    if (!IsValid(Parent)) return nullptr;
    bool Tune = false;
    UNiagaraSystem* System = FireVisuals::Resolve(Assigned, Preset, Tune);
    if (!System) return nullptr;
    UNiagaraComponent* FX = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Parent, NAME_None,
        FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, false);
    if (FX)
    {
        if (Tune) FireVisuals::Apply(System, FX, Preset, SizeScale);
        FX->Activate(true);
    }
    return FX;
}

void UFireVisualLibrary::Blast(const UObject* Context, FVector Location, UNiagaraSystem* Assigned, EFireVisualPreset Preset)
{
    bool Tune = false;
    UNiagaraSystem* System = FireVisuals::Resolve(Assigned, Preset, Tune);
    if (!System) return;
    UNiagaraComponent* FX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Context, System, Location,
        FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
    if (FX)
    {
        if (Tune) FireVisuals::Apply(System, FX, Preset);
        FX->Activate(true);
    }
}
