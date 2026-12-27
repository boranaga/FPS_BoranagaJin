#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"

namespace EnemyBeliefMath
{
	void MakeUniform(FBelief& Belief, const FAdjacency& Graph)
	{
		Belief.Reset();
		if (Graph.IsEmpty()) { return; }
		const float Share = 1.f / static_cast<float>(Graph.Num());
		for (const TPair<FName, TArray<FName>>& Pair : Graph)
		{
			Belief.Add(Pair.Key, Share);
		}
	}

	bool Normalize(FBelief& Belief)
	{
		if (Belief.IsEmpty()) { return false; }

		double Sum = 0.0;
		bool bValid = true;
		for (const TPair<FName, float>& Pair : Belief)
		{
			if (!FMath::IsFinite(Pair.Value) || Pair.Value < 0.f) { bValid = false; break; }
			Sum += Pair.Value;
		}

		if (!bValid || Sum <= UE_KINDA_SMALL_NUMBER)
		{
			const float Share = 1.f / static_cast<float>(Belief.Num());
			for (TPair<FName, float>& Pair : Belief) { Pair.Value = Share; }
			return false;
		}

		for (TPair<FName, float>& Pair : Belief)
		{
			Pair.Value = static_cast<float>(Pair.Value / Sum);
		}
		return true;
	}

	void Predict(FBelief& Belief, const FAdjacency& Graph, float DeltaSeconds, float MoveRate)
	{
		if (Belief.IsEmpty()) { return; }

		const float Move = FMath::Clamp(MoveRate * FMath::Max(0.f, DeltaSeconds), 0.f, 0.9f);
		if (Move <= 0.f) { return; }

		FBelief Next;
		Next.Reserve(Belief.Num());
		for (const TPair<FName, float>& Pair : Belief) { Next.Add(Pair.Key, 0.f); }

		for (const TPair<FName, float>& Pair : Belief)
		{
			const TArray<FName>* Neighbors = Graph.Find(Pair.Key);
			TArray<FName, TInlineAllocator<8>> Known;
			if (Neighbors)
			{
				for (const FName& Neighbor : *Neighbors)
				{
					if (Next.Contains(Neighbor)) { Known.Add(Neighbor); }
				}
			}

			if (Known.IsEmpty())
			{
				Next[Pair.Key] += Pair.Value;
				continue;
			}

			Next[Pair.Key] += Pair.Value * (1.f - Move);
			const float Share = Pair.Value * Move / static_cast<float>(Known.Num());
			for (const FName& Neighbor : Known) { Next[Neighbor] += Share; }
		}

		Belief = MoveTemp(Next);
		Normalize(Belief);
	}

	bool Update(FBelief& Belief, const TMap<FName, float>& Likelihood)
	{
		if (Belief.IsEmpty()) { return false; }

		for (TPair<FName, float>& Pair : Belief)
		{
			const float* L = Likelihood.Find(Pair.Key);
			const float Factor = L && FMath::IsFinite(*L) ? FMath::Max(0.f, *L) : 1.f;
			Pair.Value *= Factor;
		}
		return Normalize(Belief);
	}

	void MixWithPrior(FBelief& Belief, const FBelief& Prior, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		for (TPair<FName, float>& Pair : Belief)
		{
			const float* P = Prior.Find(Pair.Key);
			Pair.Value = (1.f - A) * Pair.Value + A * (P ? *P : 0.f);
		}
		Normalize(Belief);
	}

	void InitializeAt(FBelief& Belief, const FAdjacency& Graph, FName LastNode, float KeepRatio)
	{
		Belief.Reset();
		for (const TPair<FName, TArray<FName>>& Pair : Graph) { Belief.Add(Pair.Key, 0.f); }
		if (Belief.IsEmpty()) { return; }

		if (!Belief.Contains(LastNode))
		{
			MakeUniform(Belief, Graph);
			return;
		}

		const TArray<FName>* Neighbors = Graph.Find(LastNode);
		const int32 NeighborCount = Neighbors ? Neighbors->Num() : 0;
		const float Keep = NeighborCount > 0 ? FMath::Clamp(KeepRatio, 0.f, 1.f) : 1.f;
		Belief[LastNode] = Keep;
		if (NeighborCount > 0)
		{
			const float Share = (1.f - Keep) / static_cast<float>(NeighborCount);
			for (const FName& Neighbor : *Neighbors)
			{
				if (float* Value = Belief.Find(Neighbor)) { *Value += Share; }
			}
		}
		Normalize(Belief);
	}

	FName GetMostLikely(const FBelief& Belief, float* OutProbability)
	{
		FName Best = NAME_None;
		float BestValue = -1.f;
		for (const TPair<FName, float>& Pair : Belief)
		{
			if (Pair.Value > BestValue)
			{
				BestValue = Pair.Value;
				Best = Pair.Key;
			}
		}
		if (OutProbability) { *OutProbability = FMath::Max(0.f, BestValue); }
		return Best;
	}
}
