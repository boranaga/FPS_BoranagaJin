#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "PoolableActorInterface.generated.h"

class UObjectPoolSubsystem;

UINTERFACE()
class FPS_BORANAGAJIN_API UPoolableActorInterface : public UInterface
{
	GENERATED_BODY()
};

class FPS_BORANAGAJIN_API IPoolableActorInterface
{
	GENERATED_BODY()

public:
	virtual void SetOwningPool(UObjectPoolSubsystem* NewPool) {}

	virtual void OnActivateFromPool() {}

	virtual void OnDeactivateToPool() {}

	virtual bool IsActiveInPool() const { return false; }

	// true면 풀에 반환될 때 비활성화한 뒤 제거한다. 다시 꺼내 쓰지 않는 액터가 쌓이지 않게 한다.
	virtual bool ShouldDestroyOnReturn() const { return false; }
};