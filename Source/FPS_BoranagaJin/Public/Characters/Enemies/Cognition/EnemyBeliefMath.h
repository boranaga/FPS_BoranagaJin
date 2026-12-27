#pragma once

#include "CoreMinimal.h"

/**
 * Room belief: P(player in node i | evidence) over the room graph
 * (EnemyAI_Design.md 3.3, Step 2-5). Pure functions so they can be tested alone.
 */
namespace EnemyBeliefMath
{
	using FBelief = TMap<FName, float>;
	using FAdjacency = TMap<FName, TArray<FName>>;

	/** Spread evenly over every node in the adjacency. */
	FPS_BORANAGAJIN_API void MakeUniform(FBelief& Belief, const FAdjacency& Graph);

	/**
	 * Scale to sum 1. NaN, negative or all-zero input falls back to uniform over the
	 * belief's own keys. Returns false when it had to fall back.
	 */
	FPS_BORANAGAJIN_API bool Normalize(FBelief& Belief);

	/**
	 * Time step: each node keeps (1 - m) and passes m evenly to its neighbors,
	 * where m = clamp(MoveRate * DeltaSeconds, 0, 0.9). Nodes without neighbors keep all.
	 * The transition matrix rows sum to 1, so the total is preserved.
	 */
	FPS_BORANAGAJIN_API void Predict(FBelief& Belief, const FAdjacency& Graph, float DeltaSeconds, float MoveRate);

	/**
	 * Bayes update p'_j = L_j p_j / sum_k L_k p_k. Nodes missing from Likelihood use 1.
	 * Returns false (and leaves a uniform belief) when nothing could explain the evidence.
	 */
	FPS_BORANAGAJIN_API bool Update(FBelief& Belief, const TMap<FName, float>& Likelihood);

	/** (1 - Alpha) * Belief + Alpha * Prior, then normalized. Keeps guesses from hardening. */
	FPS_BORANAGAJIN_API void MixWithPrior(FBelief& Belief, const FBelief& Prior, float Alpha);

	/** Last-seen start: LastNode gets KeepRatio, its neighbors share the rest. */
	FPS_BORANAGAJIN_API void InitializeAt(FBelief& Belief, const FAdjacency& Graph, FName LastNode, float KeepRatio = 0.8f);

	/** Highest probability node (None for an empty belief). */
	FPS_BORANAGAJIN_API FName GetMostLikely(const FBelief& Belief, float* OutProbability = nullptr);
}
