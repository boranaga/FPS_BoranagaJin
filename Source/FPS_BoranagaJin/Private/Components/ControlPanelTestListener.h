#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ControlPanelTestListener.generated.h"

class UControlPanelButtonComponent;

/** Counts presses in the control panel tests. Dynamic delegates need a UFUNCTION. */
UCLASS(Transient, NotBlueprintable, NotBlueprintType)
class UControlPanelTestListener : public UObject
{
	GENERATED_BODY()
public:
	UFUNCTION()
	void HandlePressed(UControlPanelButtonComponent* Button, AActor* Presser)
	{
		++Count;
		Last = Button;
	}

	int32 Count = 0;
	TWeakObjectPtr<UControlPanelButtonComponent> Last;
};
