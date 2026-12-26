#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EnemyDebugPanelSubsystem.generated.h"

class AEnemyBase;
class AHUD;
class UCanvas;

/**
 * Developer panel at the middle left of the player's screen: state, strategy, scores
 * and inner values of the nearest Enemies. Toggled with N (ai.Enemy.InfoPanel).
 * Draws nothing in Shipping builds.
 */
UCLASS()
class FPS_BORANAGAJIN_API UEnemyDebugPanelSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Text lines of one Enemy, without its header line. */
	static void DescribeEnemy(const AEnemyBase& Enemy, TArray<FString>& OutLines);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void HandleHUDPostRender(AHUD* HUD, UCanvas* Canvas);

	FDelegateHandle PostRenderHandle;
};
