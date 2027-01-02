#include "Characters/Enemies/EnemyAITypes.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY(LogEnemyAI);

namespace
{
	TAutoConsoleVariable<int32> CVarEnemyStrategicAI(
		TEXT("ai.Enemy.StrategicAI"), 1,
		TEXT("0: force the legacy Enemy FSM. 1: use each Enemy's bEnableStrategicAI setting."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarEnemyLogTransitions(
		TEXT("ai.Enemy.LogTransitions"), 0,
		TEXT("1: log every Enemy state transition with its reason and priority."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyLogDecisions(
		TEXT("ai.Enemy.LogDecisions"), 0,
		TEXT("1: log Enemy strategy decisions (chosen strategy, scores, exclusions)."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDebug(
		TEXT("ai.Enemy.Debug"), 0,
		TEXT("1: draw the Enemy strategy overlay (strategy, plan, top scores)."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDrawMemory(
		TEXT("ai.Enemy.DrawMemory"), 0,
		TEXT("1: draw Enemy evidence memory and room belief."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDrawRoomGraph(
		TEXT("ai.Enemy.DrawRoomGraph"), 0,
		TEXT("1: draw the tactical room graph used by Enemy search."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDrawTacticalPoints(
		TEXT("ai.Enemy.DrawTacticalPoints"), 0,
		TEXT("1: draw Enemy tactical points and their reservations."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyInfoPanel(
		TEXT("ai.Enemy.InfoPanel"), 1,
		TEXT("1: show the Enemy strategy and state panel on the left of the screen (N key)."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDrawOverhead(
		TEXT("ai.Enemy.DrawOverhead"), 1,
		TEXT("0: hide everything Enemies draw in the world, whatever the other ai.Enemy.Draw* variables say (M key). 1: draw State / HP / ST above Enemies, the hide-location search shapes and what else is turned on."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyLadderPursuit(
		TEXT("ai.Enemy.LadderPursuit"), -1,
		TEXT("When the chased player is on a ladder. -1: setting of the Enemy. 0: wait for the player. 1: climb behind and attack."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemySurfacePathMode(
		TEXT("ai.Enemy.SurfacePathMode"), -1,
		TEXT("Ways over walls and ceilings (not built yet). -1: setting of the Enemy. 0: planned. 1: free crawl."),
		ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnemyDrawTraversal(
		TEXT("ai.Enemy.DrawTraversal"), 0,
		TEXT("1: draw the planned way of an Enemy over a ladder."),
		ECVF_Cheat);
}

void FEnemyTransitionLog::Add(const FEnemyTransitionRecord& Record)
{
	Records[NextIndex] = Record;
	NextIndex = (NextIndex + 1) % Capacity;
	Count = FMath::Min(Count + 1, Capacity);
}

void FEnemyTransitionLog::Reset()
{
	NextIndex = 0;
	Count = 0;
}

const FEnemyTransitionRecord* FEnemyTransitionLog::GetRecent(int32 IndexFromNewest) const
{
	if (IndexFromNewest < 0 || IndexFromNewest >= Count) { return nullptr; }
	const int32 Index = (NextIndex - 1 - IndexFromNewest + Capacity * 2) % Capacity;
	return &Records[Index];
}

namespace EnemyAIConsole
{
	bool ShouldDrawOverhead() { return CVarEnemyDrawOverhead.GetValueOnGameThread() != 0; }
	bool IsStrategicAIAllowed() { return CVarEnemyStrategicAI.GetValueOnGameThread() != 0; }
	bool ShouldLogTransitions() { return CVarEnemyLogTransitions.GetValueOnGameThread() != 0; }
	bool ShouldLogDecisions() { return CVarEnemyLogDecisions.GetValueOnGameThread() != 0; }
	bool ShouldDrawStrategyDebug() { return ShouldDrawOverhead() && CVarEnemyDebug.GetValueOnGameThread() != 0; }
	bool ShouldDrawMemory() { return ShouldDrawOverhead() && CVarEnemyDrawMemory.GetValueOnGameThread() != 0; }
	bool ShouldDrawRoomGraph() { return ShouldDrawOverhead() && CVarEnemyDrawRoomGraph.GetValueOnGameThread() != 0; }
	bool ShouldDrawTacticalPoints() { return ShouldDrawOverhead() && CVarEnemyDrawTacticalPoints.GetValueOnGameThread() != 0; }
	bool ShouldDrawInfoPanel() { return CVarEnemyInfoPanel.GetValueOnGameThread() != 0; }

	int32 GetLadderPursuitOverride() { return FMath::Clamp(CVarEnemyLadderPursuit.GetValueOnGameThread(), -1, 1); }
	int32 GetSurfacePathModeOverride() { return FMath::Clamp(CVarEnemySurfacePathMode.GetValueOnGameThread(), -1, 1); }
	bool ShouldDrawTraversal() { return ShouldDrawOverhead() && CVarEnemyDrawTraversal.GetValueOnGameThread() != 0; }

	void ToggleInfoPanel()
	{
		CVarEnemyInfoPanel->Set(ShouldDrawInfoPanel() ? 0 : 1, ECVF_SetByConsole);
	}

	void ToggleOverhead(const UWorld* World)
	{
		CVarEnemyDrawOverhead->Set(ShouldDrawOverhead() ? 0 : 1, ECVF_SetByConsole);
#if ENABLE_DRAW_DEBUG
		// The search shapes live for up to 10 seconds.
		if (!ShouldDrawOverhead() && World) { FlushPersistentDebugLines(World); }
#endif
	}
}

namespace EnemyAIText
{
	FString StateName(EEnemyStateType State)
	{
		const UEnum* Enum = StaticEnum<EEnemyStateType>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(State)) : TEXT("Unknown");
	}

	FString ReasonName(EEnemyTransitionReason Reason)
	{
		const UEnum* Enum = StaticEnum<EEnemyTransitionReason>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Reason)) : TEXT("Unknown");
	}
}
