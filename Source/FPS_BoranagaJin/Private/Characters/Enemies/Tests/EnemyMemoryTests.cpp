#include "Characters/Enemies/Cognition/EnemyEvidence.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace EnemyMemoryTests
{
	constexpr EAutomationTestFlags MemoryTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FEnemyEvidence Heard(const FVector& Where, float Confidence, double At, FName Correlation = NAME_None)
	{
		FEnemyEvidence Evidence = FEnemyEvidence::At(EEnemyEvidenceKind::Hearing, Where, Confidence, 300.f);
		Evidence.ObservedAt = At;
		Evidence.CorrelationId = Correlation;
		return Evidence;
	}
}

using namespace EnemyMemoryTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMemoryDecayTest, "FPS.EnemyAI.Memory.Decay", MemoryTestFlags)

bool FEnemyMemoryDecayTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("No age"), EnemyEvidenceMath::DecayedConfidence(0.8f, 0.0, 4.f), 0.8f);
	TestEqual(TEXT("One half-life"), EnemyEvidenceMath::DecayedConfidence(0.8f, 4.0, 4.f), 0.4f, 1e-4f);
	TestEqual(TEXT("Two half-lives"), EnemyEvidenceMath::DecayedConfidence(0.8f, 8.0, 4.f), 0.2f, 1e-4f);
	TestEqual(TEXT("Clamped input"), EnemyEvidenceMath::DecayedConfidence(3.f, 0.0, 4.f), 1.f);
	TestFalse(TEXT("Zero half-life is not NaN"), FMath::IsNaN(EnemyEvidenceMath::DecayedConfidence(1.f, 5.0, 0.f)));

	UEnemyMemoryComponent* Memory = NewObject<UEnemyMemoryComponent>();
	Memory->AddEvidence(Heard(FVector(100.f, 0.f, 0.f), 0.8f, 10.0));
	const FEnemyEvidence& Stored = Memory->GetAllEvidence()[0];
	const float HalfLife = Memory->GetDecay(EEnemyEvidenceKind::Hearing).HalfLifeSeconds;
	TestEqual(TEXT("Uses kind half-life"), Memory->GetConfidenceAt(Stored, 10.0 + HalfLife), 0.4f, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMemoryMergeTest, "FPS.EnemyAI.Memory.CorrelationMerge", MemoryTestFlags)

bool FEnemyMemoryMergeTest::RunTest(const FString& Parameters)
{
	UEnemyMemoryComponent* Memory = NewObject<UEnemyMemoryComponent>();
	const FName Burst(TEXT("Gunshot"), 1);

	const uint32 First = Memory->AddEvidence(Heard(FVector(0.f, 0.f, 0.f), 0.9f, 0.0, Burst));
	const uint32 Second = Memory->AddEvidence(Heard(FVector(50.f, 0.f, 0.f), 0.3f, 1.0, Burst));

	// One source, one entry: the burst refines it instead of stacking (M05).
	TestEqual(TEXT("Same id"), static_cast<int64>(Second), static_cast<int64>(First));
	TestEqual(TEXT("One entry"), Memory->GetAllEvidence().Num(), 1);
	const FEnemyEvidence& Merged = Memory->GetAllEvidence()[0];
	TestTrue(TEXT("Keeps the stronger confidence"), Merged.Confidence > 0.3f);
	TestEqual(TEXT("Time refreshed"), Merged.ObservedAt, 1.0);
	TestEqual(TEXT("Position refreshed"), Merged.ObservedPosition.X, 50.0);

	const uint32 Other = Memory->AddEvidence(Heard(FVector::ZeroVector, 0.5f, 2.0, FName(TEXT("Gunshot"), 2)));
	TestTrue(TEXT("New burst is new evidence"), Other != First);
	TestEqual(TEXT("Two entries"), Memory->GetAllEvidence().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMemoryCapacityTest, "FPS.EnemyAI.Memory.CapacityBound", MemoryTestFlags)

bool FEnemyMemoryCapacityTest::RunTest(const FString& Parameters)
{
	UEnemyMemoryComponent* Memory = NewObject<UEnemyMemoryComponent>();
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Memory->AddEvidence(Heard(FVector(Index, 0.f, 0.f), 0.5f, Index));
	}
	TestEqual(TEXT("Per-kind cap"), Memory->CountKind(EEnemyEvidenceKind::Hearing), Memory->MaxEvidencePerKind);
	TestEqual(TEXT("Oldest dropped first"), Memory->GetAllEvidence()[0].ObservedPosition.X, 12.0);

	for (int32 KindIndex = 0; KindIndex < EnemyEvidenceKindCount; ++KindIndex)
	{
		for (int32 Index = 0; Index < 20; ++Index)
		{
			FEnemyEvidence Evidence = Heard(FVector::ZeroVector, 0.5f, 100.0 + Index);
			Evidence.Kind = static_cast<EEnemyEvidenceKind>(KindIndex);
			Memory->AddEvidence(Evidence);
		}
	}
	TestTrue(TEXT("Total cap"), Memory->GetAllEvidence().Num() <= Memory->MaxEvidenceTotal);
	TestTrue(TEXT("Ids are unique and increasing"),
		Memory->GetAllEvidence().Last().EvidenceId > Memory->GetAllEvidence()[0].EvidenceId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMemoryExpiryTest, "FPS.EnemyAI.Memory.Expiry", MemoryTestFlags)

bool FEnemyMemoryExpiryTest::RunTest(const FString& Parameters)
{
	UEnemyMemoryComponent* Memory = NewObject<UEnemyMemoryComponent>();
	const float HearingTTL = Memory->GetDecay(EEnemyEvidenceKind::Hearing).TimeToLiveSeconds;

	Memory->AddEvidence(Heard(FVector(1.f, 0.f, 0.f), 0.8f, 0.0));
	FEnemyEvidence Blood = FEnemyEvidence::At(EEnemyEvidenceKind::BloodTrace, FVector(2.f, 0.f, 0.f), 1.f, 0.f);
	Blood.ObservedAt = 0.0;
	Memory->AddEvidence(Blood);
	FEnemyEvidence Damage = FEnemyEvidence::Toward(EEnemyEvidenceKind::Damage, FVector(1.f, 0.f, 0.f), 1.f);
	Damage.ObservedAt = 0.0;
	Memory->AddEvidence(Damage);

	FEnemyEvidence Best;
	TestTrue(TEXT("Best clue exists"), Memory->GetBestClue(1.0, 0.1f, Best));
	TestTrue(TEXT("Blood outranks the older faded sound"), Best.Kind == EEnemyEvidenceKind::BloodTrace);

	// Past the sound TTL (M03): the sound goes, the slower blood trace stays.
	Memory->PruneExpired(HearingTTL + 0.5);
	TestEqual(TEXT("Sound expired"), Memory->CountKind(EEnemyEvidenceKind::Hearing), 0);
	TestEqual(TEXT("Blood kept"), Memory->CountKind(EEnemyEvidenceKind::BloodTrace), 1);
	TestEqual(TEXT("Damage expired"), Memory->CountKind(EEnemyEvidenceKind::Damage), 0);

	FEnemyEvidence LastVisual;
	TestFalse(TEXT("No visual memory"), Memory->GetLastVisual(LastVisual));
	TestFalse(TEXT("Nothing above a high bar"), Memory->GetBestClue(HearingTTL + 0.5, 0.95f, Best));

	Memory->PruneExpired(1000.0);
	TestEqual(TEXT("Everything expired"), Memory->GetAllEvidence().Num(), 0);
	return true;
}

#endif
