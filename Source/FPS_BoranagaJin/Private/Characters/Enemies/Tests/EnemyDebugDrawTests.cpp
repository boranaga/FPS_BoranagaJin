// FPS.EnemyAI.DebugDraw.*: the M key hides everything Enemies draw in the world (Docs/EnemyAI_DebugLog_Map.md 1.0).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS && ENABLE_DRAW_DEBUG

#include "Characters/Enemies/EnemyAITypes.h"
#include "Components/LineBatchComponent.h"
#include "HAL/IConsoleManager.h"

namespace EnemyDebugDrawTests
{
	using namespace ThrowableTests;

	/** Sets a console variable and puts the old value back. */
	struct FVariable
	{
		IConsoleVariable* Variable;
		const int32 Old;
		FVariable(const TCHAR* Name, int32 Value) : Variable(IConsoleManager::Get().FindConsoleVariable(Name)), Old(Variable->GetInt()) { Variable->Set(Value, ECVF_SetByConsole); }
		~FVariable() { Variable->Set(Old, ECVF_SetByConsole); }
	};

	int32 CountLines(const UWorld* World)
	{
		return World->GetLineBatcher(UWorld::ELineBatcherType::World)->BatchedLines.Num() + World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent)->BatchedLines.Num();
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyDebugDrawToggleTest, ThrowableTests::FTestBase, "FPS.EnemyAI.DebugDraw.Toggle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyDebugDrawToggleTest::RunTest(const FString& Parameters)
{
	using namespace EnemyDebugDrawTests;
	const FScope Scope;
	const FVariable Master(TEXT("ai.Enemy.DrawOverhead"), 1);
	const FVariable Others[] = { { TEXT("ai.Enemy.Debug"), 1 }, { TEXT("ai.Enemy.DrawMemory"), 1 }, { TEXT("ai.Enemy.DrawRoomGraph"), 1 }, { TEXT("ai.Enemy.DrawTacticalPoints"), 1 }, { TEXT("ai.Enemy.DrawTraversal"), 1 } };
	bool (*const Questions[])() = { &EnemyAIConsole::ShouldDrawOverhead, &EnemyAIConsole::ShouldDrawStrategyDebug, &EnemyAIConsole::ShouldDrawMemory, &EnemyAIConsole::ShouldDrawRoomGraph, &EnemyAIConsole::ShouldDrawTacticalPoints, &EnemyAIConsole::ShouldDrawTraversal };

	AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FVector(0.f, 0.f, 25.f)));
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	// Shapes that had no switch before: the place of a shot, and of an impact it runs from.
	State->NotifyGunshotHeard(FVector(1500.f, 0.f, 0.f), 1.f, 5000.f);
	State->RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::Survival);

	for (const bool bOn : { true, false, true })
	{
		if (EnemyAIConsole::ShouldDrawOverhead() != bOn) { EnemyAIConsole::ToggleOverhead(Scope.World); }
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Questions); ++Index) { TestEqual(FString::Printf(TEXT("Switch %d follows the key"), Index), Questions[Index](), bOn); }
		for (const UWorld::ELineBatcherType Type : { UWorld::ELineBatcherType::World, UWorld::ELineBatcherType::WorldPersistent }) { Scope.World->GetLineBatcher(Type)->Flush(); }
		State->DrawDebug();
		TestEqual(FString::Printf(TEXT("Lines drawn with the key %s"), bOn ? TEXT("on") : TEXT("off")), CountLines(Scope.World) > 0, bOn);
	}
	return true;
}

#endif
