// FPS.EnemyAI.Hearing.Gunshot: how far away the Enemy of the game hears shots and hits (Docs/EnemyAI_Design.md 3.4).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/Enemies/EnemyCombatNoiseLibrary.h"
#include "Items/Projectile/Projectile.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponSuppressorAttachmentItem.h"

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyGunshotHearingTest, ThrowableTests::FTestBase, "FPS.EnemyAI.Hearing.Gunshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyGunshotHearingTest::RunTest(const FString& Parameters)
{
	using namespace ThrowableTests;
	const AWeapon* Rifle = GetDefault<AWeapon>(LoadClass<AWeapon>(nullptr, TEXT("/Game/BORANAGA/Weapons/BP_Weapon_Rifle.BP_Weapon_Rifle_C")));
	const AProjectile* Bullet = GetDefault<AProjectile>(LoadClass<AProjectile>(nullptr, TEXT("/Game/BORANAGA/Weapons/Projectile/BP_Projectile_1.BP_Projectile_1_C")));
	const auto Value = [](const UObject* Object, const TCHAR* Name) { return *FindFProperty<FFloatProperty>(Object->GetClass(), Name)->ContainerPtrToValuePtr<float>(Object); };
	const float Loudness = Value(Rifle, TEXT("FiringSoundLoudness")), Range = Value(Rifle, TEXT("FiringSoundRange"));
	const float Suppressed = Loudness * GetDefault<AWeaponSuppressorAttachmentItem>()->NoiseLoudnessMultiplier;

	struct FCase { const TCHAR* Name; float Meters; int32 Kind; bool bWall; bool bHears; };
	const FCase Cases[] = { { TEXT("shot"), 68.f, 0, false, true }, { TEXT("shot"), 73.f, 0, false, false }, { TEXT("shot behind a wall"), 65.f, 0, true, true }, { TEXT("shot behind a wall"), 69.f, 0, true, false },
		{ TEXT("suppressed shot"), 13.f, 1, false, true }, { TEXT("suppressed shot"), 15.5f, 1, false, false }, { TEXT("bullet hit"), 45.f, 2, false, true }, { TEXT("bullet hit"), 49.f, 2, false, false } };
	for (const FCase& Case : Cases)
	{
		const FScope Scope(FVector(-4500.f, 4500.f, 0.f), 90.f);
		Scope.World->CreateAISystem();
		if (Case.bWall) { Scope.SpawnBox(FVector(-3000.f, 0.f, 0.f), FVector(20.f, 2000.f, 1000.f)); }
		BuildNavigation(Scope);
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, -90.f, 0.f), FVector(-4500.f, 0.f, 25.f)));
		if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
		TickWithNavigation(Scope, 0.5f, [] {});
		const FString Before = StateName(Enemy);
		const FVector Source = Enemy->GetActorLocation() + FVector(Case.Meters * 100.f, 0.f, 60.f);
		if (Case.Kind == 2) { UEnemyCombatNoiseLibrary::ReportProjectileImpact(Enemy, Source, Scope.Player, FVector::ForwardVector, Value(Bullet, TEXT("ProjectileHitNoiseLoudness")), Value(Bullet, TEXT("ProjectileHitNoiseRange")), true); }
		else { UEnemyCombatNoiseLibrary::ReportGunshot(Enemy, Source, Scope.Player, Case.Kind ? Suppressed : Loudness, Range); }
		bool bInvestigates = false;
		TickWithNavigation(Scope, 0.6f, [&] { bInvestigates |= State->GetCurrentState() == EEnemyStateType::Investigate; });
		AddInfo(FString::Printf(TEXT("%s at %.1f m: %s -> %s"), Case.Name, Case.Meters, *Before, *StateName(Enemy)));
		TestEqual(FString::Printf(TEXT("%s at %.1f m"), Case.Name, Case.Meters), bInvestigates, Case.bHears);
	}
	return true;
}

#endif
