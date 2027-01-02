#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	FEnemyEvidenceDecay MakeDecay(float HalfLife, float TimeToLive)
	{
		FEnemyEvidenceDecay Decay;
		Decay.HalfLifeSeconds = HalfLife;
		Decay.TimeToLiveSeconds = TimeToLive;
		return Decay;
	}

	bool IsPositionalClue(EEnemyEvidenceKind Kind)
	{
		// Damage carries a direction only; ClearSearch says where the player is NOT.
		return Kind != EEnemyEvidenceKind::Damage && Kind != EEnemyEvidenceKind::ClearSearch;
	}

	FColor ColorFor(EEnemyEvidenceKind Kind)
	{
		switch (Kind)
		{
		case EEnemyEvidenceKind::SightConfirmed:      return FColor::Red;
		case EEnemyEvidenceKind::SightLost:           return FColor::Magenta;
		case EEnemyEvidenceKind::Hearing:             return FColor::Cyan;
		case EEnemyEvidenceKind::LightCue:            return FColor::Yellow;
		case EEnemyEvidenceKind::BloodTrace:          return FColor(150, 0, 0);
		case EEnemyEvidenceKind::EnvironmentalChange: return FColor::Orange;
		case EEnemyEvidenceKind::DetectorCue:         return FColor::Purple;
		case EEnemyEvidenceKind::Damage:              return FColor::White;
		case EEnemyEvidenceKind::ClearSearch:         return FColor::Green;
		case EEnemyEvidenceKind::MarkerSeen:          return FColor(80, 255, 140);
		default:                                      return FColor::Silver;
		}
	}
}

UEnemyMemoryComponent::UEnemyMemoryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;

	// Starting values from EnemyAI_Design.md 3.2 (legacy windows as reference).
	DecayByKind.Add(EEnemyEvidenceKind::SightConfirmed, MakeDecay(4.f, 30.f));
	DecayByKind.Add(EEnemyEvidenceKind::SightLost, MakeDecay(6.f, 30.f));
	DecayByKind.Add(EEnemyEvidenceKind::Hearing, MakeDecay(4.f, 10.f));
	DecayByKind.Add(EEnemyEvidenceKind::LightCue, MakeDecay(3.f, 7.f));
	DecayByKind.Add(EEnemyEvidenceKind::BloodTrace, MakeDecay(10.f, 25.f));
	DecayByKind.Add(EEnemyEvidenceKind::EnvironmentalChange, MakeDecay(30.f, 90.f));
	DecayByKind.Add(EEnemyEvidenceKind::DetectorCue, MakeDecay(5.f, 15.f));
	DecayByKind.Add(EEnemyEvidenceKind::Damage, MakeDecay(3.f, 10.f));
	DecayByKind.Add(EEnemyEvidenceKind::ClearSearch, MakeDecay(10.f, 30.f));
	DecayByKind.Add(EEnemyEvidenceKind::MarkerSeen, MakeDecay(10.f, 30.f));
}

void UEnemyMemoryComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PruneTimerHandle, this,
			&UEnemyMemoryComponent::PruneOnTimer, 1.f, true);
	}
}

void UEnemyMemoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownAI();
	ResetBelief();
	Super::EndPlay(EndPlayReason);
}

void UEnemyMemoryComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawMemory())
	{
		DrawDebugMemory();
	}
#endif
}

double UEnemyMemoryComponent::GetNow() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

const FEnemyEvidenceDecay& UEnemyMemoryComponent::GetDecay(EEnemyEvidenceKind Kind) const
{
	static const FEnemyEvidenceDecay Fallback;
	const FEnemyEvidenceDecay* Found = DecayByKind.Find(Kind);
	return Found ? *Found : Fallback;
}

float UEnemyMemoryComponent::GetConfidenceAt(const FEnemyEvidence& Entry, double Now) const
{
	return EnemyEvidenceMath::DecayedConfidence(Entry.Confidence, Now - Entry.ObservedAt,
		GetDecay(Entry.Kind).HalfLifeSeconds);
}

FName UEnemyMemoryComponent::FindRoomIdAt(const FVector& Location) const
{
	const UWorld* World = GetWorld();
	if (!World) { return NAME_None; }

	// Room graph node first (rooms and search zones), else the gas room registry.
	if (UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>())
	{
		const FName NodeId = Tactics->FindNodeAt(Location);
		if (!NodeId.IsNone()) { return NodeId; }
	}
	const UGasSystemSubsystem* Rooms = World->GetSubsystem<UGasSystemSubsystem>();
	const ARoom* Room = Rooms ? Rooms->FindRoomAt(Location) : nullptr;
	return Room ? Room->GetFName() : NAME_None;
}

bool UEnemyMemoryComponent::GetGraph(TMap<FName, TArray<FName>>& OutGraph) const
{
	OutGraph.Reset();
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics) { return false; }
	Tactics->GetAdjacency(OutGraph);
	return !OutGraph.IsEmpty();
}

bool UEnemyMemoryComponent::NoteObjectSeen(AActor* Actor, FName NodeId, double Now)
{
	if (!IsValid(Actor)) { return false; }

	FEnemyKnownObject* Known = KnownObjects.Find(Actor);
	const bool bFirstLook = Known == nullptr;
	if (bFirstLook)
	{
		Known = &KnownObjects.Add(Actor);
		Known->Actor = Actor;
	}
	const bool bWasOn = Known->bLightOn;
	const bool bWasOpen = Known->bDoorOpen;
	const bool bWasPowered = Known->bPowered;
	EnemyEnvironment::ReadObservedState(Actor, *Known);
	Known->NodeId = NodeId;
	Known->LastSeenTime = static_cast<float>(Now);
	Known->bPowerChanged = !bFirstLook && Known->bPowered != bWasPowered;

	// Without power the switch cannot be read: the position seen before counts.
	bool bSwitched = false;
	if (Known->bIsMachine && (Known->MachineState == EPowerSwitchState::On || Known->MachineState == EPowerSwitchState::Off))
	{
		const bool bOn = Known->MachineState == EPowerSwitchState::On;
		bSwitched = Known->SwitchSeenOn.IsSet() && Known->SwitchSeenOn.GetValue() != bOn;
		Known->SwitchSeenOn = bOn;
		if (bOn) { Known->bOffByOther = false; }
	}
	return !bFirstLook && (Known->bLightOn != bWasOn || Known->bDoorOpen != bWasOpen || bSwitched);
}

FEnemyKnownObject* UEnemyMemoryComponent::FindKnownObject(const AActor* Actor)
{
	return KnownObjects.Find(Actor);
}

void UEnemyMemoryComponent::NoteObjectFailed(const AActor* Actor, float Until)
{
	if (FEnemyKnownObject* Known = KnownObjects.Find(Actor)) { Known->FailedUntil = Until; }
}

void UEnemyMemoryComponent::NoteObjectChangedBySelf(const AActor* Actor, float Until)
{
	if (FEnemyKnownObject* Known = KnownObjects.Find(Actor)) { Known->SelfChangedUntil = Until; }
}

void UEnemyMemoryComponent::NoteNodeHazard(FName NodeId, float Hazard01, double Now)
{
	if (NodeId.IsNone()) { return; }
	FEnemyNodeHazard& Hazard = NodeHazards.FindOrAdd(NodeId);
	Hazard.Hazard01 = FMath::Clamp(Hazard01, 0.f, 1.f);
	Hazard.ObservedTime = static_cast<float>(Now);
}

float UEnemyMemoryComponent::GetNodeHazard01(FName NodeId, double Now) const
{
	const FEnemyNodeHazard* Hazard = NodeHazards.Find(NodeId);
	if (!Hazard) { return 0.f; }
	const float Age = FMath::Max(0.f, static_cast<float>(Now) - Hazard->ObservedTime);
	return Hazard->Hazard01 * FMath::Exp(-Age / FMath::Max(1.f, HazardMemorySeconds));
}

void UEnemyMemoryComponent::ResetBelief()
{
	RoomBelief.Reset();
	LocationConfidence = 0.f;
}

void UEnemyMemoryComponent::AdvanceBelief(float DeltaSeconds)
{
	if (RoomBelief.IsEmpty() || DeltaSeconds <= 0.f) { return; }

	TMap<FName, TArray<FName>> Graph;
	GetGraph(Graph);
	EnemyBeliefMath::Predict(RoomBelief, Graph, DeltaSeconds, BeliefMoveRate);

	LocationConfidence *= FMath::Pow(2.f, -DeltaSeconds / FMath::Max(1.f, LocationConfidenceHalfLife));
	if (LocationConfidence < BeliefDropConfidence)
	{
		// The lead has gone cold: no room is better than any other any more.
		ResetBelief();
	}
}

void UEnemyMemoryComponent::ApplyEvidenceToBelief(const FEnemyEvidence& NewEvidence)
{
	if (!NewEvidence.bHasPosition) { return; }

	TMap<FName, TArray<FName>> Graph;
	if (!GetGraph(Graph)) { return; }

	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	const FName Node = NewEvidence.RoomId;
	const float C = FMath::Clamp(NewEvidence.Confidence, 0.f, 1.f);

	switch (NewEvidence.Kind)
	{
	case EEnemyEvidenceKind::SightConfirmed:
		EnemyBeliefMath::InitializeAt(RoomBelief, Graph, Node, 1.f);
		LocationConfidence = 1.f;
		return;

	case EEnemyEvidenceKind::SightLost:
		EnemyBeliefMath::InitializeAt(RoomBelief, Graph, Node, 0.8f);
		LocationConfidence = 1.f;
		return;

	case EEnemyEvidenceKind::ClearSearch:
	{
		// Looked and found nothing: that room becomes less likely, never impossible.
		if (RoomBelief.IsEmpty() || Node.IsNone()) { return; }
		TMap<FName, float> Likelihood;
		Likelihood.Add(Node, FMath::Clamp(FMath::Lerp(1.f, ClearedRoomLikelihood, C), ClearedRoomLikelihood, 1.f));
		if (!EnemyBeliefMath::Update(RoomBelief, Likelihood))
		{
			LocationConfidence *= 0.5f;
		}
		return;
	}

	case EEnemyEvidenceKind::Damage:
		return;

	default:
		break;
	}

	// A positional clue: rooms near it explain it better. Weak clues change little.
	if (RoomBelief.IsEmpty())
	{
		EnemyBeliefMath::MakeUniform(RoomBelief, Graph);
	}

	const float Sigma = FMath::Max(250.f, NewEvidence.ErrorRadiusCm);
	TMap<FName, float> Likelihood;
	for (const TPair<FName, float>& Pair : RoomBelief)
	{
		const float Distance = Tactics ? Tactics->GetDistanceToNode(Pair.Key, NewEvidence.ObservedPosition) : 0.f;
		const float Raw = Pair.Key == Node ? 1.f :
			FMath::Max(0.05f, FMath::Exp(-(Distance * Distance) / (2.f * Sigma * Sigma)));
		Likelihood.Add(Pair.Key, 1.f - C + C * Raw);
	}
	if (!EnemyBeliefMath::Update(RoomBelief, Likelihood))
	{
		LocationConfidence *= 0.5f;
	}

	// Bayes alone can never raise a room the belief had ruled out (prior 0), but the
	// player may have slipped past. A located clue also re-anchors part of the belief on its room.
	if (!Node.IsNone() && RoomBelief.Contains(Node))
	{
		TMap<FName, float> Anchor;
		EnemyBeliefMath::InitializeAt(Anchor, Graph, Node, 0.8f);
		EnemyBeliefMath::MixWithPrior(RoomBelief, Anchor, 0.5f * C);
	}
	LocationConfidence = FMath::Max(LocationConfidence, C);
}

uint32 UEnemyMemoryComponent::AddEvidence(FEnemyEvidence NewEvidence)
{
	if (bShutDown) { return 0; }

	if (NewEvidence.ObservedAt < 0.0)
	{
		NewEvidence.ObservedAt = GetNow();
	}
	NewEvidence.Confidence = FMath::Clamp(NewEvidence.Confidence, 0.f, 1.f);
	if (NewEvidence.bHasPosition && NewEvidence.RoomId.IsNone())
	{
		NewEvidence.RoomId = FindRoomIdAt(NewEvidence.ObservedPosition);
	}

	// Events of one source (a gunshot burst, one light) refine one entry instead of
	// counting as independent evidence (EnemyAI_Design.md 3.3, M05).
	if (!NewEvidence.CorrelationId.IsNone())
	{
		for (FEnemyEvidence& Existing : Evidence)
		{
			if (Existing.Kind != NewEvidence.Kind || Existing.CorrelationId != NewEvidence.CorrelationId)
			{
				continue;
			}

			const float Remaining = GetConfidenceAt(Existing, NewEvidence.ObservedAt);
			const uint32 KeptId = Existing.EvidenceId;
			const FName KeptRoom = NewEvidence.RoomId.IsNone() ? Existing.RoomId : NewEvidence.RoomId;
			NewEvidence.Confidence = FMath::Max(Remaining, NewEvidence.Confidence);
			Existing = NewEvidence;
			Existing.EvidenceId = KeptId;
			Existing.RoomId = KeptRoom;
			// Same source: the belief already counted it once; do not multiply it again.
			return KeptId;
		}
	}

	EnforceCapacity(NewEvidence.Kind);

	NewEvidence.EvidenceId = NextEvidenceId++;
	if (NextEvidenceId == 0) { NextEvidenceId = 1; }
	Evidence.Add(NewEvidence);
	ApplyEvidenceToBelief(NewEvidence);
	return NewEvidence.EvidenceId;
}

void UEnemyMemoryComponent::EnforceCapacity(EEnemyEvidenceKind NewKind)
{
	// Evidence is appended in time order, so the first match is the oldest.
	if (CountKind(NewKind) >= FMath::Max(1, MaxEvidencePerKind))
	{
		const int32 Oldest = Evidence.IndexOfByPredicate([NewKind](const FEnemyEvidence& Entry)
			{
				return Entry.Kind == NewKind;
			});
		if (Oldest != INDEX_NONE) { Evidence.RemoveAt(Oldest); }
	}

	while (Evidence.Num() >= FMath::Max(1, MaxEvidenceTotal))
	{
		Evidence.RemoveAt(0);
	}
}

int32 UEnemyMemoryComponent::CountKind(EEnemyEvidenceKind Kind) const
{
	int32 Count = 0;
	for (const FEnemyEvidence& Entry : Evidence)
	{
		Count += Entry.Kind == Kind ? 1 : 0;
	}
	return Count;
}

void UEnemyMemoryComponent::PruneExpired(double Now)
{
	Evidence.RemoveAll([this, Now](const FEnemyEvidence& Entry)
		{
			const double Age = Now - Entry.ObservedAt;
			return Age > GetDecay(Entry.Kind).TimeToLiveSeconds ||
				GetConfidenceAt(Entry, Now) < MinimumConfidence;
		});
}

void UEnemyMemoryComponent::PruneOnTimer()
{
	const double Now = GetNow();
	PruneExpired(Now);
	AdvanceBelief(1.f);
	for (auto It = KnownObjects.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || (!It.Value().bIsMachine && Now - It.Value().LastSeenTime > ObjectMemorySeconds)) { It.RemoveCurrent(); }
	}
}

bool UEnemyMemoryComponent::GetBestClue(double Now, float MinConfidence, FEnemyEvidence& OutEvidence) const
{
	float BestConfidence = -1.f;
	for (const FEnemyEvidence& Entry : Evidence)
	{
		if (!Entry.bHasPosition || !IsPositionalClue(Entry.Kind)) { continue; }
		if (Now - Entry.ObservedAt > GetDecay(Entry.Kind).TimeToLiveSeconds) { continue; }

		const float Current = GetConfidenceAt(Entry, Now);
		// Ties go to the newer entry.
		if (Current >= MinConfidence && Current >= BestConfidence)
		{
			BestConfidence = Current;
			OutEvidence = Entry;
		}
	}
	return BestConfidence >= 0.f;
}

bool UEnemyMemoryComponent::GetBestClue(float MinConfidence, FEnemyEvidence& OutEvidence) const
{
	return GetBestClue(GetNow(), MinConfidence, OutEvidence);
}

bool UEnemyMemoryComponent::GetLastVisual(FEnemyEvidence& OutEvidence) const
{
	for (int32 Index = Evidence.Num() - 1; Index >= 0; --Index)
	{
		const FEnemyEvidence& Entry = Evidence[Index];
		if (Entry.Kind == EEnemyEvidenceKind::SightConfirmed || Entry.Kind == EEnemyEvidenceKind::SightLost)
		{
			OutEvidence = Entry;
			return true;
		}
	}
	return false;
}

void UEnemyMemoryComponent::ShutdownAI()
{
	bShutDown = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PruneTimerHandle);
	}
	SetComponentTickEnabled(false);
}

void UEnemyMemoryComponent::DrawDebugMemory() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner) { return; }

	const double Now = GetNow();
	const FVector OwnerLocation = Owner->GetActorLocation();
	const UEnum* KindEnum = StaticEnum<EEnemyEvidenceKind>();

	for (const FEnemyEvidence& Entry : Evidence)
	{
		const FColor Color = ColorFor(Entry.Kind);
		const float Current = GetConfidenceAt(Entry, Now);
		const FString Label = FString::Printf(TEXT("%s %.2f %.1fs"),
			KindEnum ? *KindEnum->GetNameStringByValue(static_cast<int64>(Entry.Kind)) : TEXT("?"),
			Current, Now - Entry.ObservedAt);

		if (Entry.bHasPosition)
		{
			DrawDebugSphere(World, Entry.ObservedPosition, 20.f + 30.f * Current, 8, Color, false, 0.f);
			if (Entry.ErrorRadiusCm > 1.f)
			{
				DrawDebugCircle(World, Entry.ObservedPosition + FVector(0.f, 0.f, 5.f), Entry.ErrorRadiusCm,
					32, Color, false, 0.f, 0, 1.5f, FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), false);
			}
			DrawDebugString(World, Entry.ObservedPosition + FVector(0.f, 0.f, 60.f), Label, nullptr, Color, 0.f, true);
		}
		else if (Entry.bHasDirection)
		{
			const FVector From = OwnerLocation + FVector(0.f, 0.f, 90.f);
			DrawDebugDirectionalArrow(World, From, From + Entry.ObservedDirection * 200.f, 40.f, Color, false, 0.f, 0, 2.f);
			DrawDebugString(World, From + Entry.ObservedDirection * 220.f, Label, nullptr, Color, 0.f, true);
		}
	}

	// Room belief: brighter = more likely. Text shows P and the overall confidence.
	if (UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>())
	{
		for (const TPair<FName, float>& Pair : RoomBelief)
		{
			const FEnemyTacticalNode* Node = Tactics->GetNode(Pair.Key);
			if (!Node) { continue; }
			const uint8 Level = static_cast<uint8>(FMath::Clamp(Pair.Value, 0.f, 1.f) * 255.f);
			const FColor Color(255, 255 - Level, 255 - Level);
			DrawDebugString(World, Node->Center + FVector(0.f, 0.f, 120.f),
				FString::Printf(TEXT("%s P=%.2f (conf %.2f)"), *GetNameSafe(Owner), Pair.Value, LocationConfidence),
				nullptr, Color, 0.f, true);
		}
	}
#endif
}
