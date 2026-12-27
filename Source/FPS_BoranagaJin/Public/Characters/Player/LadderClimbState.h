#pragma once

#include "CoreMinimal.h"

struct FPlayerLadderSettings;

/** What the climber is doing on the ladder. */
enum class ELadderPhase : uint8
{
	None,
	Mount,		// getting on from below
	TopEntry,	// getting on from the upper floor
	Climb,		// hanging on a rung or moving by one
	TopExit		// climbing onto the upper floor
};

/** Moments for sounds, AI noise and the breath. */
enum class ELadderEvent : uint8
{
	Grab,		// got hold of the ladder
	HandPlant,	// a hand holds its new rung
	FootStep,	// the body has arrived on the next rung
	Release,	// let go, leapt off or fell
	TopReached	// stands on the upper floor
};

/**
 * Measures of a ladder. Ladder space: origin on the lower floor under the middle of the rungs, X = the direction the climber
 * looks, Z up, cm. The climber is at negative X.
 */
struct FPS_BORANAGAJIN_API FLadderGeometry
{
	int32 RungCount = 10;
	float RungSpacing = 35.f;
	float FirstRungHeight = 20.f;
	/** Between the middles of the two rails. */
	float Width = 45.f;
	/** The rails go on above the last rung, which is level with the upper floor. */
	float RailExtension = 110.f;

	float GetRungHeight(int32 Rung) const { return FirstRungHeight + Rung * RungSpacing; }
	/** Height of the upper floor = the last rung. */
	float GetTopHeight() const { return GetRungHeight(RungCount - 1); }
	float GetRailTop() const { return GetTopHeight() + RailExtension; }

	/** Rungs from the feet up to the lower resting hand. The upper hand holds the next one. */
	int32 GetHandOffset(const FPlayerLadderSettings& Settings) const;
	/** The highest rung to stand on: the upper hand still finds a rung or the rails. */
	int32 GetHighestBodyRung(const FPlayerLadderSettings& Settings) const;
	/** Where a hand holds: on the rung, or on the rail at the same height above the last rung. */
	FVector GetGrip(int32 Rung, bool bRight) const;
	bool IsRailGrip(int32 Rung) const { return Rung >= RungCount; }
};

/** One hand between two grips. */
struct FLadderHandState
{
	int32 FromRung = 0;
	int32 ToRung = 0;
	/** 0 = holds FromRung, 1 = holds ToRung. */
	float Alpha = 1.f;
	bool IsMoving() const { return Alpha > 0.f && Alpha < 1.f; }
};

/**
 * Climbing by whole rungs. Pure: no world, tested by FPS.Ladder.
 *
 * The hands hold the rungs Rung + offset (lower) and Rung + offset + 1 (upper). Going up the lower hand passes the other one
 * and travels two rungs, going down the upper one does. Which hand is the upper one follows from the parity of the rung, so
 * they always alternate and nothing has to be stored.
 */
struct FPS_BORANAGAJIN_API FLadderClimbState
{
	int32 Rung = 0;
	/** +1 up, -1 down, 0 = at rest on Rung. */
	int32 Direction = 0;
	/** Of the step from Rung to Rung + Direction. */
	float Progress = 0.f;

	/** Starts a step, only at rest and inside [0, HighestRung]. */
	bool Start(int32 InDirection, int32 HighestRung);
	/** Moves the step on. Returns the time left over after the end of the step (0 while it runs). */
	float Advance(float DeltaTime, const FPlayerLadderSettings& Settings);

	/** 0..1 of the body between the two rungs. The speed is 0 at both ends. */
	static float GetBodyAlpha(int32 InDirection, float InProgress, const FPlayerLadderSettings& Settings);
	/** Fractional rung of the feet. */
	float GetBodyRung(const FPlayerLadderSettings& Settings) const;
	FLadderHandState GetHand(bool bRight, int32 HandOffset, const FPlayerLadderSettings& Settings) const;
	static bool IsRightHandUpper(int32 InRung) { return (InRung & 1) == 0; }
	/** The hand that moves in this step. */
	bool IsRightHandMoving() const { return Direction > 0 ? !IsRightHandUpper(Rung) : IsRightHandUpper(Rung); }

	/** Shares of the step at which the hand holds the new rung and the body arrives. */
	static float GetHandPlantProgress(int32 InDirection, const FPlayerLadderSettings& Settings);
	static float GetFootStepProgress(int32 InDirection, const FPlayerLadderSettings& Settings);
};
