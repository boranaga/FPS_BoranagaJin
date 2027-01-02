// FPS.EnemyAI.HeadLook: the head turns to the player the Enemy sees (Docs/EnemyAI_Design.md 12.39).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/EnemyAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyHeadLookTest, ThrowableTests::FTestBase, "FPS.EnemyAI.HeadLook", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyHeadLookTest::RunTest(const FString& Parameters)
{
	using namespace ThrowableTests;
	const FScope Scope(FVector(-600.f, 0.f, 0.f));
	const auto SpawnMonster = [&](const FVector& Location)
	{
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, 180.f, 0.f), Location));
		Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
		Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
		return Enemy;
	};
	AEnemyBase* Enemy = SpawnMonster(FVector(0.f, 0.f, 25.f));
	// Shows how the body would be.
	AEnemyBase* Twin = SpawnMonster(FVector(0.f, 3000.f, 25.f));
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	const UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("Animation instance"), Anim)) { return false; }

	bool bSees = false;
	float Fastest = 0.f;
	const auto Run = [&](float Seconds)
	{
		FVector Last = Mesh->GetBoneAxis(TEXT("head"), EAxis::Y);
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			if (bSees) { State->SetTarget(Scope.Player); State->OnTargetFound(); }
			else { State->OnTargetMissed(); }
			Scope.Tick(0.05f);
			const FVector Now = Mesh->GetBoneAxis(TEXT("head"), EAxis::Y);
			Fastest = FMath::Max(Fastest, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Now | Last, -1.0, 1.0))) / 0.05f);
			Last = Now;
		}
	};
	// The player stands this far to the side of where the body faces (degrees), and this much higher.
	const auto Place = [&](float Side, float Up = 0.f) { Scope.Player->SetActorLocation(Enemy->GetActorLocation() + FRotator(0.f, 180.f + Side, 0.f).Vector() * 500.f + FVector(0.f, 0.f, Up)); Scope.Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false); };
	const auto GetMiss = [&]
	{
		const FVector Eyes = Mesh->GetBoneLocation(TEXT("head"));
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Mesh->GetBoneAxis(TEXT("head"), EAxis::Y) | (Scope.Player->GetCameraComponent()->GetComponentLocation() - Eyes).GetSafeNormal(), -1.0, 1.0))));
	};
	const auto GetTurn = [&](FName Bone) { return static_cast<float>(FMath::RadiansToDegrees(Mesh->GetBoneQuaternion(Bone).AngularDistance(Twin->GetMesh()->GetBoneQuaternion(Bone)))); };

	Place(40.f);
	Run(4.f);
	AddInfo(FString::Printf(TEXT("not seen: weight %.2f, head turned %.1f deg"), Anim->GetHeadLook().Weight, GetTurn(TEXT("head"))));
	TestTrue(TEXT("Does not look at a player it does not see"), Anim->GetHeadLook().Weight == 0.f && GetTurn(TEXT("head")) < 1.f);

	bSees = true;
	Fastest = 0.f;
	struct FCase { float Side; float Up; bool bLooks; bool bReaches; };
	for (const FCase& Case : { FCase{ 40.f, 0.f, true, true }, FCase{ -40.f, 0.f, true, true }, FCase{ 0.f, 200.f, true, true }, FCase{ 60.f, -60.f, true, true }, FCase{ 85.f, 0.f, true, false }, FCase{ 100.f, 0.f, true, false }, FCase{ 150.f, 0.f, false, false }, FCase{ 100.f, 0.f, false, false } })
	{
		Place(Case.Side, Case.Up);
		Run(1.5f);
		AddInfo(FString::Printf(TEXT("player %.0f deg to the side, %.0f cm up: weight %.2f, yaw %.0f, pitch %.0f, misses by %.1f deg, neck turned %.0f, head %.0f"), Case.Side, Case.Up, Anim->GetHeadLook().Weight, Anim->GetHeadLook().Yaw, Anim->GetHeadLook().Pitch, GetMiss(), GetTurn(TEXT("neck_01")), GetTurn(TEXT("head"))));
		TestEqual(TEXT("Looks"), Anim->GetHeadLook().Weight, Case.bLooks ? 1.f : 0.f);
		if (Case.bReaches) { TestTrue(TEXT("At the face of the player"), GetMiss() < 5.f); }
		TestTrue(TEXT("Never farther than a neck turns"), FMath::Abs(Anim->GetHeadLook().Yaw) <= 65.1f && GetTurn(TEXT("head")) < 90.f);
		TestTrue(TEXT("The body stays"), GetTurn(TEXT("spine_03")) < 1.f && GetTurn(TEXT("hand_l")) < 1.f);
		if (!Case.bLooks) { TestTrue(TEXT("The head is back"), GetTurn(TEXT("head")) < 1.f); }
	}
	AddInfo(FString::Printf(TEXT("fastest turn %.0f deg/s"), Fastest));
	TestTrue(TEXT("Turns smoothly"), Fastest < 900.f);

	// Crouched, the back lies almost level.
	Place(30.f);
	Cast<UEnemyMovementComponent>(Enemy->GetCharacterMovement())->SetCrouchedHalfHeight(70.f);
	Enemy->Crouch();
	Run(1.5f);
	AddInfo(FString::Printf(TEXT("crouched: misses by %.1f deg"), GetMiss()));
	TestTrue(TEXT("Looks at the player when crouched"), GetMiss() < 5.f);

	bSees = false;
	Run(1.f);
	TestEqual(TEXT("Looks away when it loses sight"), Anim->GetHeadLook().Weight, 0.f);
	return true;
}

#endif
