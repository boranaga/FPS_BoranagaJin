#include "Characters/Enemies/Debug/EnemyDebugPanelSubsystem.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "SoundSystem/EnemyBreathingComponent.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** The panel has room for this many Enemies; the nearest ones are shown. */
	constexpr int32 MaxPanelEnemies = 3;

	/** The transition that led to the current state, or nullptr when it left the ring buffer. */
	const FEnemyTransitionRecord* FindCurrentStateRecord(const UEnemyStateMachineComponent& StateMachine)
	{
		const FEnemyTransitionLog& Log = StateMachine.GetTransitionLog();
		for (int32 Index = 0; Index < Log.Num(); ++Index)
		{
			const FEnemyTransitionRecord* Record = Log.GetRecent(Index);
			if (Record->bAccepted && (Record->From != Record->To || Record->Reason == EEnemyTransitionReason::Initial))
			{
				return Record;
			}
		}
		return nullptr;
	}
}

bool UEnemyDebugPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UEnemyDebugPanelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if ENABLE_DRAW_DEBUG
	PostRenderHandle = AHUD::OnHUDPostRender.AddUObject(this, &UEnemyDebugPanelSubsystem::HandleHUDPostRender);
#endif
}

void UEnemyDebugPanelSubsystem::Deinitialize()
{
	AHUD::OnHUDPostRender.Remove(PostRenderHandle);
	Super::Deinitialize();
}

void UEnemyDebugPanelSubsystem::DescribeEnemy(const AEnemyBase& Enemy, TArray<FString>& OutLines)
{
	const UEnemyStateMachineComponent* StateMachine = Enemy.GetStateMachineComponent();
	if (!StateMachine) { return; }

	FString StateLine = FString::Printf(TEXT("State     %s"), *EnemyAIText::StateName(StateMachine->GetCurrentState()));
	if (const FEnemyTransitionRecord* Record = FindCurrentStateRecord(*StateMachine))
	{
		const float Now = Enemy.GetWorld() ? Enemy.GetWorld()->GetTimeSeconds() : Record->Time;
		StateLine += FString::Printf(TEXT("  %.1fs"), Now - Record->Time);
		OutLines.Add(StateLine);
		OutLines.Add(Record->Reason == EEnemyTransitionReason::Initial
			? FString(TEXT("From      (start)"))
			: FString::Printf(TEXT("From      %s  (%s)"), *EnemyAIText::StateName(Record->From), *EnemyAIText::ReasonName(Record->Reason)));
	}
	else
	{
		OutLines.Add(StateLine);
	}

	if (const FString Way = StateMachine->DescribeTraversal(); !Way.IsEmpty()) { OutLines.Add(TEXT("Climb     ") + Way); }
	if (const FString Look = StateMachine->DescribeCabinetSearch(); !Look.IsEmpty()) { OutLines.Add(TEXT("Cabinet   ") + Look); }
	if (const FString Blow = StateMachine->DescribeAttack(); !Blow.IsEmpty()) { OutLines.Add(TEXT("Attack    ") + Blow); }
	if (const FString Machine = StateMachine->DescribeMachineAction(); !Machine.IsEmpty()) { OutLines.Add(TEXT("Machine   ") + Machine); }
	if (StateMachine->IsOpeningDoor()) { OutLines.Add(TEXT("Door      ") + StateMachine->DescribeDoorOpen()); }
	if (StateMachine->IsGasBlind() || StateMachine->IsGasPanicking()) { OutLines.Add(StateMachine->IsGasPanicking() ? TEXT("Gas       panic") : TEXT("Gas       blind")); }
	if (const FString Hurt = StateMachine->DescribeHitReaction(); !Hurt.IsEmpty()) { OutLines.Add(TEXT("Hit       ") + Hurt); }
	if (StateMachine->IsAimDodging()) { OutLines.Add(TEXT("Aim       dodging")); }
	else if (StateMachine->GetAimNotice() > 0.f) { OutLines.Add(FString::Printf(TEXT("Aim       noticed %.0f%%"), StateMachine->GetAimNotice() * 100.f)); }

	if (StateMachine->IsTargetCurrentlyVisible() && StateMachine->IsStrategicModeActive())
	{
		OutLines.Add(FString::Printf(TEXT("Gaze      %.0f deg  %s"), StateMachine->GetGaze().Angle, *StateMachine->DescribeCreep()));
	}

	const UHealthComponent* Health = Enemy.FindComponentByClass<UHealthComponent>();
	const UStaminaComponent* Stamina = Enemy.FindComponentByClass<UStaminaComponent>();
	if (Health && Stamina)
	{
		OutLines.Add(FString::Printf(TEXT("HP / ST   %.0f/%.0f   %.0f/%.0f"), Health->GetCurrentHealth(), Health->GetMaxHealth(),
			Stamina->GetCurrentStamina(), Stamina->GetMaxStamina()));
	}

	if (const UEnemyBreathingComponent* Breathing = Enemy.GetBreathingComponent())
	{
		OutLines.Add(TEXT("Breath    ") + Breathing->DescribeBreath());
	}

	if (!StateMachine->IsStrategicModeActive())
	{
		OutLines.Add(TEXT("Strategy  off (basic state machine)"));
		return;
	}

	// The plan the state machine really runs, not only the last choice.
	const FEnemyActionIntent& Intent = StateMachine->GetActiveIntent();
	OutLines.Add(Intent.IsValid()
		? FString::Printf(TEXT("Strategy  %s  (plan %d)"), *EnemyStrategyText::Name(Intent.Strategy), Intent.PlanId)
		: FString(TEXT("Strategy  no active plan")));

	if (const UEnemyDecisionComponent* Decision = Enemy.FindComponentByClass<UEnemyDecisionComponent>())
	{
		const FString Top = Decision->DescribeTopScores();
		OutLines.Add(FString::Printf(TEXT("Last pick %s"), Top.IsEmpty() ? TEXT("-") : *Top));
		OutLines.Add(FString::Printf(TEXT("Mind      conf %.2f  susp %.2f  frus %.2f"),
			Decision->GetConfidence(), Decision->GetSuspicion(), Decision->GetFrustration()));
	}
	if (const UEnemyMemoryComponent* Memory = Enemy.FindComponentByClass<UEnemyMemoryComponent>())
	{
		OutLines.Add(FString::Printf(TEXT("Player    location known %.0f%%, %d clues"),
			Memory->GetLocationConfidence() * 100.f, Memory->GetAllEvidence().Num()));
	}
}

void UEnemyDebugPanelSubsystem::HandleHUDPostRender(AHUD* HUD, UCanvas* Canvas)
{
#if ENABLE_DRAW_DEBUG
	if (!HUD || !Canvas || HUD->GetWorld() != GetWorld() || !EnemyAIConsole::ShouldDrawInfoPanel()) { return; }

	const APlayerController* Player = HUD->GetOwningPlayerController();
	if (!Player) { return; }
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);

	TArray<const AEnemyBase*> Enemies;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It) { Enemies.Add(*It); }
	if (Enemies.IsEmpty()) { return; }
	Enemies.Sort([&ViewLocation](const AEnemyBase& A, const AEnemyBase& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), ViewLocation) < FVector::DistSquared(B.GetActorLocation(), ViewLocation);
	});

	struct FLine { FString Text; FLinearColor Color; };
	const FLinearColor TitleColor(1.f, 0.8f, 0.3f);
	const FLinearColor NameColor(0.3f, 0.9f, 1.f);
	const int32 Shown = FMath::Min(MaxPanelEnemies, Enemies.Num());
	TArray<FLine> Lines;
	Lines.Add({ FString::Printf(TEXT("ENEMY AI  nearest %d of %d   [N] hide"), Shown, Enemies.Num()), TitleColor });
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		const AEnemyBase& Enemy = *Enemies[Index];
		Lines.Add({ FString::Printf(TEXT("%s  %.1f m"), *Enemy.GetName(),
			FVector::Dist(Enemy.GetActorLocation(), ViewLocation) / 100.f), NameColor });
		TArray<FString> Details;
		DescribeEnemy(Enemy, Details);
		for (const FString& Detail : Details) { Lines.Add({ TEXT("  ") + Detail, FLinearColor::White }); }
	}

	const UFont* Font = GEngine->GetSmallFont();
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float LineHeight = Font->GetMaxCharHeight() * Scale * 1.15f;
	float Width = 0.f;
	for (const FLine& Line : Lines)
	{
		float LineWidth = 0.f, Unused = 0.f;
		Canvas->TextSize(Font, Line.Text, LineWidth, Unused, Scale, Scale);
		Width = FMath::Max(Width, LineWidth);
	}

	const float Padding = 8.f * Scale;
	const float Height = LineHeight * Lines.Num();
	const float X = Canvas->ClipX * 0.015f;
	const float Y = FMath::Max(Padding, (Canvas->ClipY - Height) * 0.5f);

	FCanvasTileItem Background(FVector2D(X, Y - Padding), FVector2D(Width + Padding * 2.f, Height + Padding * 2.f),
		FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Background.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Background);

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		FCanvasTextItem Text(FVector2D(X + Padding, Y + LineHeight * Index), FText::FromString(Lines[Index].Text), Font, Lines[Index].Color);
		Text.Scale = FVector2D(Scale);
		Canvas->DrawItem(Text);
	}
#endif
}
