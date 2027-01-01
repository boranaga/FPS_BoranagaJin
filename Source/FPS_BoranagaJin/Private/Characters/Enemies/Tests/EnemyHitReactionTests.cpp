// FPS.EnemyAI.HitReaction.*: which part a bullet hits and what the Enemy does (Docs/EnemyAI_Design.md 12.28).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/EnemyAnimInstance.h"
#include "Characters/DamageParams.h"
#include "Characters/HealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Items/Projectile/Projectile.h"

#define HIT_REACTION_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.HitReaction." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace HitReactionTests
{
	using namespace ThrowableTests;

	/** The Enemy of the game, with its mesh, facing the player. */
	AEnemyBase* SpawnMonster(const FScope& Scope, const FVector& Location)
	{
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")),
			FTransform(FRotator(0.f, 180.f, 0.f), Location));
		if (Enemy) { Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; Enemy->GetMesh()->bEnableUpdateRateOptimizations = false; }
		return Enemy;
	}

	FString PartName(EEnemyBodyPart Part) { return StaticEnum<EEnemyBodyPart>()->GetNameStringByValue(static_cast<int64>(Part)); }

	/** A bullet from From toward the bone. Damage of 1, like the guns. */
	void Shoot(const FScope& Scope, AEnemyBase* Enemy, FName Bone, const FVector& Direction = FVector::ForwardVector)
	{
		FDamageParams Damage;
		Damage.DamageAmount = 1.f;
		Damage.DamageType = EGameDamageType::Melee;
		Damage.DamageCauser = Scope.Player;
		Damage.HitBoneName = Bone;
		Damage.HitDirection = Direction;
		Damage.ImpactPoint = Enemy->GetMesh()->GetBoneLocation(Bone);
		Enemy->ReceiveDamage(Damage);
	}

	/** Goes past FindHitBone, so that the part does not depend on the pose. */
	void ShootPart(AEnemyBase* Enemy, FName Bone, int32 Times = 1)
	{
		for (int32 Index = 0; Index < Times; ++Index) { Enemy->GetStateMachineComponent()->NotifyBodyPartHit(Bone, FVector::ForwardVector); }
	}

	UEnemyStateMachineComponent* Chase(const FScope& Scope, AEnemyBase* Enemy, EEnemyStateType NewState = EEnemyStateType::Chase)
	{
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(State) = false;
		*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
		State->SetTarget(Scope.Player);
		State->OnTargetFound();
		State->RequestStateTransition(NewState, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		return State;
	}

	void KeepSeeing(UEnemyStateMachineComponent* State) { if (!State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); } }
}

HIT_REACTION_TEST(FEnemyHitReactionPartsTest, "Parts")
bool FEnemyHitReactionPartsTest::RunTest(const FString& Parameters)
{
	using namespace HitReactionTests;
	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	AEnemyBase* Enemy = SpawnMonster(Scope, FVector(0.f, 0.f, 80.f));
	if (!TestNotNull(TEXT("Enemy"), Enemy)) { return false; }
	Scope.Tick(1.f);

	struct FCase { const TCHAR* Bone; EEnemyBodyPart Part; };
	const FCase Cases[] = { { TEXT("head"), EEnemyBodyPart::Head }, { TEXT("spine_03"), EEnemyBodyPart::Torso }, { TEXT("spine_01"), EEnemyBodyPart::Torso },
		{ TEXT("upperarm_l"), EEnemyBodyPart::ArmLeft }, { TEXT("upperarm_r"), EEnemyBodyPart::ArmRight }, { TEXT("lowerarm_l"), EEnemyBodyPart::ArmLeft },
		{ TEXT("lowerarm_r"), EEnemyBodyPart::ArmRight }, { TEXT("hand_r"), EEnemyBodyPart::ArmRight }, { TEXT("u_hand_l_001"), EEnemyBodyPart::ArmLeft },
		{ TEXT("u_hand_r_001"), EEnemyBodyPart::ArmRight }, { TEXT("thigh_l"), EEnemyBodyPart::LegLeft }, { TEXT("calf_l"), EEnemyBodyPart::LegLeft }, { TEXT("calf_r"), EEnemyBodyPart::LegRight }, { TEXT("foot_r"), EEnemyBodyPart::LegRight } };
	const TPair<const TCHAR*, FVector> Directions[] = { { TEXT("front"), FVector(1.f, 0.f, 0.f) }, { TEXT("back"), FVector(-1.f, 0.f, 0.f) },
		{ TEXT("side"), FVector(0.f, 1.f, 0.f) }, { TEXT("other side"), FVector(0.f, -1.f, 0.f) } };
	for (const FCase& Case : Cases)
	{
		TestEqual(FString::Printf(TEXT("Part of %s"), Case.Bone), PartName(Enemy->GetBodyPart(Case.Bone)), PartName(Case.Part));
		// Only SK_Monster_B has the small arms on the back.
		if (FString(Case.Bone).StartsWith(TEXT("u_")) && !Enemy->GetMesh()->GetBodyInstance(Case.Bone)) { continue; }
		int32 Right = 0;
		FString Line = Case.Bone;
		for (const TPair<const TCHAR*, FVector>& Direction : Directions)
		{
			// The way of a real bullet: the first thing it touches, mostly the capsule.
			FVector Bone = Enemy->GetMesh()->GetBoneLocation(Case.Bone);
			if (FName(Case.Bone) == TEXT("thigh_l")) { Bone = (Bone + Enemy->GetMesh()->GetBoneLocation(TEXT("calf_l"))) * 0.5f; } // The joint itself lies in the hip.
			FHitResult Hit;
			const bool bHit = Scope.World->SweepSingleByProfile(Hit, Bone - Direction.Value * 400.f, Bone + Direction.Value * 10.f, FQuat::Identity, TEXT("PlayerProjectile"), FCollisionShape::MakeSphere(5.f));
			const EEnemyBodyPart Part = bHit ? Enemy->GetBodyPart(Enemy->FindHitBone(Hit.ImpactPoint, Direction.Value, Hit.BoneName)) : EEnemyBodyPart::None;
			Line += FString::Printf(TEXT(", %s: %s %s -> %s"), Direction.Key, Hit.GetComponent() == Enemy->GetMesh() ? TEXT("mesh") : TEXT("capsule"), *Hit.BoneName.ToString(), *PartName(Part));
			Right += Part == Case.Part ? 1 : 0;
		}
		AddInfo(Line);
		// Another part may be in front from some sides.
		TestTrue(FString::Printf(TEXT("Hits %s"), Case.Bone), Right >= 2);
	}
	return true;
}

HIT_REACTION_TEST(FEnemyHitReactionBulletTest, "Bullet")
bool FEnemyHitReactionBulletTest::RunTest(const FString& Parameters)
{
	using namespace HitReactionTests;
	UClass* Class = LoadClass<AProjectile>(nullptr, TEXT("/Game/BORANAGA/Weapons/Projectile/BP_Projectile_Pistol.BP_Projectile_Pistol_C"));
	for (const int32 Penetrable : { 0, 8 })
	{
		for (const TPair<const TCHAR*, float>& Case : { TPair<const TCHAR*, float>(TEXT("head"), 21.f), TPair<const TCHAR*, float>(TEXT("spine_02"), 1.f), TPair<const TCHAR*, float>(TEXT("calf_l"), 1.f) })
		{
			const FScope Scope(FVector::ZeroVector);
			AEnemyBase* Enemy = SpawnMonster(Scope, FVector(1500.f, 0.f, 80.f));
			Scope.Tick(0.5f);
			const float Before = Enemy->GetCurrentHealth();
			const FVector Target = Enemy->GetMesh()->GetBoneLocation(Case.Key);
			const FVector Muzzle = Target - FVector(1200.f, 0.f, 0.f);
			AProjectile* Bullet = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AProjectile>(Class, Muzzle, FRotator::ZeroRotator);
			if (!TestNotNull(TEXT("Bullet"), Bullet)) { return false; }
			Bullet->InitProjectile(Scope.Player, nullptr, 0.f, 0.f, Penetrable);
			Bullet->LaunchProjectile(Muzzle, FRotator::ZeroRotator);
			Scope.Tick(1.f, 0.02f);
			const UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance());
			AddInfo(FString::Printf(TEXT("%s, penetrates %d: %.0f damage"), Case.Key, Penetrable, Before - Enemy->GetCurrentHealth()));
			if (Penetrable == 0) { TestEqual(FString::Printf(TEXT("Damage at %s"), Case.Key), Before - Enemy->GetCurrentHealth(), Case.Value); }
			TestNotNull(TEXT("Animation instance"), Anim);
			// One bullet never causes the reaction to several.
			TestEqual(TEXT("No big reaction"), Enemy->GetStateMachineComponent()->DescribeHitReaction().Contains(TEXT("stagger")), false);
		}
	}
	return true;
}

HIT_REACTION_TEST(FEnemyHitReactionBigTest, "Big")
bool FEnemyHitReactionBigTest::RunTest(const FString& Parameters)
{
	using namespace HitReactionTests;
	struct FCase { const TCHAR* Name; FName Bone; int32 Hits; float Stagger; float LegScale; float Cooldown; };
	const FCase Cases[] = { { TEXT("head"), TEXT("head"), 2, 0.5f, 1.f, 1.f }, { TEXT("torso"), TEXT("spine_02"), 8, 0.4f, 1.f, 1.f },
		{ TEXT("arm"), TEXT("hand_l"), 5, 0.f, 1.f, 1.5f }, { TEXT("leg"), TEXT("calf_r"), 5, 0.7f, 0.6f, 1.f } };
	for (const FCase& Case : Cases)
	{
		const FScope Scope(FVector::ZeroVector);
		BuildNavigation(Scope);
		AEnemyBase* Enemy = SpawnMonster(Scope, FVector(4000.f, 0.f, 80.f));
		TickWithNavigation(Scope, 0.5f, [] {});
		UEnemyStateMachineComponent* State = Chase(Scope, Enemy);
		TickWithNavigation(Scope, 1.f, [&] { KeepSeeing(State); });

		// Not quite enough hits. 0.1 s apart, so that they are not pellets of one shot.
		for (int32 Hit = 1; Hit < Case.Hits; ++Hit)
		{
			ShootPart(Enemy, Case.Bone);
			TickWithNavigation(Scope, 0.1f, [&] { KeepSeeing(State); });
		}
		TestFalse(FString::Printf(TEXT("%s: not yet"), Case.Name), State->IsHitStaggering());
		TestEqual(FString::Printf(TEXT("%s: attacks as usual"), Case.Name), State->GetAttackCooldown(), Enemy->AttackCooldown);
		ShootPart(Enemy, Case.Bone);
		TestEqual(FString::Printf(TEXT("%s: staggers"), Case.Name), State->IsHitStaggering(), Case.Stagger > 0.f);
		TestEqual(FString::Printf(TEXT("%s: attack wait"), Case.Name), State->GetAttackCooldown(), Enemy->AttackCooldown * Case.Cooldown);
		TestEqual(FString::Printf(TEXT("%s: walk"), Case.Name), State->GetLegHitSpeedScale(), Case.LegScale);

		// Goes on hitting the part every 0.1 s: no second stagger during the cooldown.
		float Time = 0.f, Staggered = 0.f, Fastest = 0.f, SpeedAfter = 0.f;
		int32 Staggers = Case.Stagger > 0.f ? 1 : 0;
		bool bWas = State->IsHitStaggering();
		TickWithNavigation(Scope, 5.f, [&]
		{
			KeepSeeing(State);
			Time += 0.05f;
			if (Time < 3.f) { ShootPart(Enemy, Case.Bone); }
			const bool bNow = State->IsHitStaggering();
			if (bNow) { Staggered += 0.05f; if (Staggered > 0.3f) { Fastest = FMath::Max(Fastest, Enemy->GetVelocity().Size2D()); } }
			if (bNow && !bWas) { ++Staggers; }
			bWas = bNow;
			if (Time < 3.f && Time > 1.5f) { SpeedAfter = FMath::Max(SpeedAfter, Enemy->GetVelocity().Size2D()); }
		});
		AddInfo(FString::Printf(TEXT("%s: %.2f s staggering, %.0f cm/s during it, up to %.0f cm/s after it, %d staggers, %s"), Case.Name, Staggered, Fastest, SpeedAfter, Staggers, *StateName(Enemy)));
		TestTrue(FString::Printf(TEXT("%s: lasts as long as set"), Case.Name), FMath::Abs(Staggered - Case.Stagger) <= 0.11f);
		TestTrue(FString::Printf(TEXT("%s: stands"), Case.Name), Fastest < 30.f);
		TestEqual(FString::Printf(TEXT("%s: only once"), Case.Name), Staggers, Case.Stagger > 0.f ? 1 : 0);
		TestTrue(FString::Printf(TEXT("%s: goes on"), Case.Name), SpeedAfter > 100.f);
		TickWithNavigation(Scope, 2.f, [&] { KeepSeeing(State); });
		TestEqual(FString::Printf(TEXT("%s: recovered"), Case.Name), State->DescribeHitReaction(), FString());
	}
	return true;
}

HIT_REACTION_TEST(FEnemyHitReactionRulesTest, "Rules")
bool FEnemyHitReactionRulesTest::RunTest(const FString& Parameters)
{
	using namespace HitReactionTests;
	const TCHAR* const CaseNames[] = { TEXT("pellets of one shot"), TEXT("hits too far apart"), TEXT("fleeing"), TEXT("flash"), TEXT("turned off"), TEXT("explosion"), TEXT("real hits on the head"), TEXT("dies"), TEXT("one shot on a leg") };
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(CaseNames); ++Case)
	{
		const FScope Scope(FVector::ZeroVector);
		BuildNavigation(Scope);
		AEnemyBase* Enemy = SpawnMonster(Scope, FVector(3000.f, 0.f, 80.f));
		TickWithNavigation(Scope, 0.5f, [] {});
		UEnemyStateMachineComponent* State = Chase(Scope, Enemy, Case == 2 ? EEnemyStateType::Flee : EEnemyStateType::Chase);
		TickWithNavigation(Scope, 0.2f, [&] { KeepSeeing(State); });
		switch (Case)
		{
		case 0:
			ShootPart(Enemy, TEXT("calf_l"), 8);
			TestFalse(TEXT("Eight pellets are three hits"), State->IsHitStaggering());
			break;
		case 1:
			ShootPart(Enemy, TEXT("head"));
			TickWithNavigation(Scope, 3.2f, [&] { KeepSeeing(State); });
			ShootPart(Enemy, TEXT("head"));
			TestFalse(TEXT("Forgets old hits"), State->IsHitStaggering());
			break;
		case 2:
			ShootPart(Enemy, TEXT("head"), 2);
			TestFalse(TEXT("Does not stop while fleeing"), State->IsHitStaggering());
			for (int32 Hit = 0; Hit < 5; ++Hit) { ShootPart(Enemy, TEXT("calf_l")); TickWithNavigation(Scope, 0.1f, [] {}); }
			TestFalse(TEXT("Not for a leg"), State->IsHitStaggering());
			TestEqual(TEXT("But limps"), State->GetLegHitSpeedScale(), 0.6f);
			TestEqual(TEXT("Still flees"), StateName(Enemy), FString(TEXT("Flee")));
			break;
		case 3:
			ShootPart(Enemy, TEXT("head"), 2);
			TestTrue(TEXT("Staggers"), State->IsHitStaggering());
			State->ApplyFlashBlind(1.f, true);
			TestFalse(TEXT("The flash takes over"), State->IsHitStaggering());
			ShootPart(Enemy, TEXT("spine_02"), 8);
			TestFalse(TEXT("No stagger while stunned"), State->IsHitStaggering());
			break;
		case 4:
			FindFProperty<FStructProperty>(State->GetClass(), TEXT("HitReaction"))->ContainerPtrToValuePtr<FEnemyHitReactionSettings>(State)->bEnabled = false;
			ShootPart(Enemy, TEXT("head"), 5);
			TestEqual(TEXT("Nothing"), State->DescribeHitReaction(), FString());
			break;
		case 5:
		{
			FDamageParams Damage;
			Damage.DamageAmount = 1.f;
			Damage.DamageType = EGameDamageType::Explosion;
			Damage.HitDirection = FVector::ForwardVector;
			Damage.HitBoneName = TEXT("head");
			Damage.ImpactPoint = Enemy->GetMesh()->GetBoneLocation(TEXT("head"));
			for (int32 Hit = 0; Hit < 4; ++Hit) { Enemy->ReceiveDamage(Damage); }
			TestEqual(TEXT("Not a bullet"), State->DescribeHitReaction(), FString());
			break;
		}
		case 6:
			Shoot(Scope, Enemy, TEXT("head"));
			Shoot(Scope, Enemy, TEXT("head"));
			TestTrue(TEXT("Through ReceiveDamage"), State->IsHitStaggering());
			break;
		case 7:
			ShootPart(Enemy, TEXT("head"), 2);
			Enemy->GetHealthComponent()->ApplyDamage(1000000.f);
			TickWithNavigation(Scope, 0.1f, [] {});
			TestFalse(TEXT("Ends with death"), State->IsHitStaggering());
			ShootPart(Enemy, TEXT("head"), 2);
			TestFalse(TEXT("Stays down"), State->IsHitStaggering());
			break;
		case 8:
			ShootPart(Enemy, TEXT("thigh_r"));
			TestEqual(TEXT("A little slower"), State->GetLegHitSpeedScale(), 0.8f);
			TickWithNavigation(Scope, 1.1f, [&] { KeepSeeing(State); });
			TestEqual(TEXT("Not for long"), State->GetLegHitSpeedScale(), 1.f);
			break;
		default: break;
		}
		AddInfo(FString::Printf(TEXT("%s: %s, [%s]"), CaseNames[Case], *StateName(Enemy), *State->DescribeHitReaction()));
	}
	return true;
}

HIT_REACTION_TEST(FEnemyHitReactionPoseTest, "Pose")
bool FEnemyHitReactionPoseTest::RunTest(const FString& Parameters)
{
	using namespace HitReactionTests;
	const FScope Scope(FVector::ZeroVector);
	AEnemyBase* Enemy = SpawnMonster(Scope, FVector(1500.f, 0.f, 80.f));
	// Another one that is not hit shows how the body would be. Both stand idle.
	AEnemyBase* Twin = SpawnMonster(Scope, FVector(1500.f, 1000.f, 80.f));
	Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
	Twin->GetStateMachineComponent()->SetComponentTickEnabled(false);
	Scope.Tick(4.f); // Until both do the same
	USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("Animation instance"), Anim)) { return false; }

	// Bone that moves, a bone that stays, and the hit. The bullet flies along +X.
	struct FCase { FName Hit; FName Moves; FName Stays; };
	for (const FCase& Case : { FCase{ TEXT("head"), TEXT("clavicle_l"), TEXT("calf_l") }, FCase{ TEXT("spine_03"), TEXT("neck_01"), TEXT("calf_l") }, FCase{ TEXT("upperarm_l"), TEXT("hand_l"), TEXT("hand_r") },
		FCase{ TEXT("u_hand_r_001"), TEXT("u_hand_r_001"), TEXT("hand_r") }, FCase{ TEXT("calf_r"), TEXT("foot_r"), TEXT("hand_l") } })
	{
		for (const FVector& Direction : { FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f) })
		{
			Scope.Tick(1.f);
			Anim->AddHitFlinch(Enemy->GetBodyPart(Case.Hit), Case.Hit, Direction, 1.f);
			Scope.Tick(0.05f, 0.05f);
			const auto Shift = [&](FName Bone) { return (Mesh->GetBoneLocation(Bone) - Enemy->GetActorLocation()) - (Twin->GetMesh()->GetBoneLocation(Bone) - Twin->GetActorLocation()); };
			const FVector Moved = Shift(Case.Moves);
			const float Angle = FMath::RadiansToDegrees(Twin->GetMesh()->GetBoneQuaternion(Case.Moves).AngularDistance(Mesh->GetBoneQuaternion(Case.Moves)));
			const float Still = Shift(Case.Stays).Size();
			AddInfo(FString::Printf(TEXT("%s, bullet %s: %s moves %s cm, turns %.0f deg, %s %.1f cm"), *Case.Hit.ToString(), *Direction.ToCompactString(), *Case.Moves.ToString(), *Moved.ToCompactString(), Angle, *Case.Stays.ToString(), Still));
			TestTrue(TEXT("Turns"), Angle >= 10.f && Angle <= 60.f);
			if (Case.Moves != Case.Hit) { TestTrue(TEXT("Along the bullet"), FVector::DotProduct(Moved, Direction) > 5.f); } // Otherwise it turns more than it moves.
			TestTrue(TEXT("The rest stays"), Still < 0.5f);
			Scope.Tick(0.6f);
			TestTrue(TEXT("Returns"), Anim->GetHitFlinches().IsEmpty() && Shift(Case.Moves).Size() < 0.5f);
		}
	}

	// The clip of the stagger plays over the whole body, facing the way the Enemy does.
	for (const TCHAR* const Clip : { TEXT("Damage"), TEXT("Damage2") })
	{
		Scope.Tick(1.f);
		Anim->PlayHitStagger(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_%s.Anim_Monster_10_%s"), Clip, Clip)), 0.5f);
		const auto Yaw = [](const AEnemyBase* Who) { const FVector Hips = Who->GetMesh()->GetBoneLocation(TEXT("thigh_l")) - Who->GetMesh()->GetBoneLocation(TEXT("thigh_r")); return Hips.Rotation().Yaw; };
		float Turned = 0.f, Moved = 0.f;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			Scope.Tick(0.05f, 0.05f);
			Turned = FMath::Max(Turned, FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw(Enemy), Yaw(Twin))));
			Moved = FMath::Max(Moved, FVector::Dist(Mesh->GetBoneLocation(TEXT("hand_l")) - Enemy->GetActorLocation(), Twin->GetMesh()->GetBoneLocation(TEXT("hand_l")) - Twin->GetActorLocation()));
		}
		AddInfo(FString::Printf(TEXT("%s: hips turn up to %.0f deg, hand moves up to %.0f cm"), Clip, Turned, Moved));
		TestTrue(TEXT("Faces the same way"), Turned < 35.f);
		TestTrue(TEXT("Moves"), Moved > 15.f);
		Scope.Tick(0.5f);
		TestTrue(TEXT("Ends"), Anim->GetHitStagger().Animation == nullptr);
	}
	return true;
}

#endif
