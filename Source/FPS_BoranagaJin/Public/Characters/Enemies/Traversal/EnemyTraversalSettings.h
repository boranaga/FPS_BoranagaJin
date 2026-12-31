#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Traversal/EnemyTraversalTypes.h"
#include "EnemyTraversalSettings.generated.h"

class UAnimSequence;

/** Part of FEnemyStateMachineSettings (DT_EnemyStateMachine). Docs/EnemyTraversal_Design.md chapter 7. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyTraversalSettings
{
	GENERATED_BODY()

	/** ai.Enemy.LadderPursuit overrides it for tests. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder")
	EEnemyLadderPursuit LadderPursuit = EEnemyLadderPursuit::WaitForPlayer;

	/** For ceilings. ai.Enemy.SurfacePathMode overrides it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Surface")
	EEnemySurfacePathMode SurfacePathMode = EEnemySurfacePathMode::Planned;

	/** Off: never uses ladders, like before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder")
	bool bEnableLadder = true;

	/** Middle of the body to the rungs. At least the radius of the capsule + 5. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "42.0", ClampMax = "90.0", Units = "cm"))
	float LadderStandOff = 50.f;

	/** The player climbs at about 47 cm/s, with the sprint key at about 71 cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "10.0", ClampMax = "300.0", Units = "cm/s"))
	float LadderChaseSpeed = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "10.0", ClampMax = "300.0", Units = "cm/s"))
	float LadderSpeed = 40.f;

	/** Waits this long for an occupied ladder, then looks for another way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "0.0", Units = "s"))
	float LadderWaitTime = 5.f;
	/** Starts this long after the player got off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "0.0", Units = "s"))
	float LadderFollowDelay = 0.5f;

	/** Attacks feet that are at most this far above its head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "0.0", ClampMax = "200.0", Units = "cm"))
	float LadderAttackReach = 40.f;

	/** The player it followed let go: jumps down when its feet are at most this high, otherwise it climbs to the nearer end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ladder", meta = (ClampMin = "0.0", Units = "cm"))
	float LadderJumpOffHeight = 300.f;

	/** Off: never climbs over anything. The places are set by AEnemyTraversalLink in the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Mantle")
	bool bEnableMantle = true;
	/** Highest box or wall, from the lower one of the two floors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Mantle", meta = (ClampMin = "46.0", ClampMax = "300.0", Units = "cm"))
	float MantleMaxHeight = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump")
	bool bEnableJump = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump", meta = (ClampMin = "50.0", ClampMax = "1000.0", Units = "cm"))
	float JumpMaxDistance = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump", meta = (ClampMin = "0.0", ClampMax = "1500.0", Units = "cm"))
	float JumpMaxDrop = 500.f;
	/** The other side may be this much higher. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump", meta = (ClampMin = "0.0", ClampMax = "300.0", Units = "cm"))
	float JumpMaxRise = 100.f;
	/** Goes down into the knees before the jump: the player can see it coming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump", meta = (ClampMin = "0.0", ClampMax = "3.0", Units = "s"))
	float JumpWindUp = 0.25f;
	/** Stands still after the landing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump", meta = (ClampMin = "0.0", ClampMax = "3.0", Units = "s"))
	float JumpRecovery = 0.3f;
	/** Loops while it is in the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Jump")
	TSoftObjectPtr<UAnimSequence> JumpAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_Jump_Loop.Anim_Monster_10_Jump_Loop")));

	/** Off: never crouches and gets stuck where the way is lower than its body, like before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crouch")
	bool bEnableCrouch = true;
	/** Height of the crouched body. The NavMesh leads through places from about 144 cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crouch", meta = (ClampMin = "92.0", ClampMax = "230.0", Units = "cm"))
	float CrouchHeight = 140.f;
	/** Speed under a low ceiling. While it sneaks, the speed of the state counts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crouch", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float CrouchSpeedScale = 0.6f;
	/** Also crouches in the open while it stalks the player or creeps up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crouch")
	bool bCrouchToSneak = true;

	/** Off: never climbs walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Surface")
	bool bEnableSurface = true;
	/** Speed on a wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Surface", meta = (ClampMin = "20.0", ClampMax = "600.0", Units = "cm/s"))
	float ClimbSpeed = 200.f;

	/** Off: never uses ceilings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling")
	bool bEnableCeiling = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "20.0", ClampMax = "600.0", Units = "cm/s"))
	float CeilingSpeed = 180.f;
	/** Only ceilings between these heights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "280.0", ClampMax = "600.0", Units = "cm"))
	float CeilingMinHeight = 320.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "280.0", ClampMax = "1500.0", Units = "cm"))
	float CeilingMaxHeight = 600.f;
	/** Sneaks over the ceiling only to goals that are at least this far away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "300.0", ClampMax = "5000.0", Units = "cm"))
	float CeilingTravelMinDistance = 600.f;
	/** Not again for this long after it came down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "0.0", ClampMax = "600.0", Units = "s"))
	float CeilingTravelCooldown = 15.f;
	/** From the sound that warns the player to the drop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "0.0", ClampMax = "3.0", Units = "s"))
	float CeilingDropDelay = 0.4f;
	/** No blow for this long after it landed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling", meta = (ClampMin = "0.0", ClampMax = "5.0", Units = "s"))
	float CeilingAttackDelay = 0.5f;

	/** Also climbs while it chases a player it sees, but only if the way on the floor is blocked by fire or light or is a long detour, or a gun points at it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling Chase")
	bool bUseCeilingInChase = true;
	/** Only with the player between these distances. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling Chase", meta = (ClampMin = "400.0", ClampMax = "5000.0", Units = "cm"))
	float CeilingChaseMinDistance = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling Chase", meta = (ClampMin = "400.0", ClampMax = "5000.0", Units = "cm"))
	float CeilingChaseMaxDistance = 2000.f;
	/** Not again for this long after it came down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling Chase", meta = (ClampMin = "0.0", ClampMax = "600.0", Units = "s"))
	float CeilingChaseCooldown = 15.f;
	/** Drops after this long on the ceiling, wherever it is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Ceiling Chase", meta = (ClampMin = "0.5", ClampMax = "60.0", Units = "s"))
	float CeilingChaseMaxTime = 8.f;

	/** FreeCrawl: distance of the places it looks at on walls and ceilings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Surface", meta = (ClampMin = "60.0", ClampMax = "200.0", Units = "cm"))
	float SurfaceNodeSpacing = 100.f;
	/** FreeCrawl: looks for a new way over the ceiling this often while the player it chases moves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Surface", meta = (ClampMin = "0.1", ClampMax = "10.0", Units = "s"))
	float SurfaceRepathInterval = 0.5f;

	/** Off: never crawls through vents. The vents are AEnemyCrawlPassage actors in the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crawl")
	bool bEnableCrawl = true;
	/** Speed in a vent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crawl", meta = (ClampMin = "20.0", ClampMax = "600.0", Units = "cm/s"))
	float CrawlSpeed = 180.f;
	/** While it chases or flees, or the player is in the same vent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Crawl", meta = (ClampMin = "20.0", ClampMax = "600.0", Units = "cm/s"))
	float CrawlChaseSpeed = 250.f;

	/** Falls after losing this share of its maximum health within FallDamageWindow. 0: never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Fall", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FallDamageThreshold = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Fall", meta = (ClampMin = "0.05", Units = "s"))
	float FallDamageWindow = 1.f;
	/** Staggers after a fall caused by damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Fall", meta = (ClampMin = "0.0", Units = "s"))
	float FallStaggerTime = 0.6f;
	/** Pulled or pushed faster than this, it falls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal|Fall", meta = (ClampMin = "10.0", Units = "cm/s"))
	float FallPullSpeed = 150.f;

	/** A way that did not work is not used again for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal", meta = (ClampMin = "0.0", Units = "s"))
	float FailureCooldown = 20.f;

	/** Replaces values outside the editor ranges (or NaN) with the defaults. */
	void Validate();
};
