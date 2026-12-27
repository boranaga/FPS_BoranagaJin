#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UIType.h"
#include "SoundSystem/SoundID.h"
#include "BaseUIWidget.generated.h"

class UUIManagerComponent;
class UButton;

UCLASS()
class FPS_BORANAGAJIN_API UBaseUIWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetUIType(EUIType NewUIType = EUIType::Base);
	virtual EUIType GetUIType() const { return EUIType::Base; }
protected:
	EUIType UIType = EUIType::Base;
public:
	//void SetOwnerUIManager(UUIManagerComponent* InUIManager) { OwnerUIManager = InUIManager; }
	//UUIManagerComponent* GetOwnerUIManager() const { return OwnerUIManager; }
protected:
	//UUIManagerComponent* OwnerUIManager = nullptr;
protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    void BindUIHoverSound(UButton* Button);
    UFUNCTION(BlueprintCallable, Category = "UI|Audio")
	void PlayUISound(ESoundID SoundID) const;
private:
    UFUNCTION()
    void HandleUIHoverSound();
    TArray<TWeakObjectPtr<UButton>> SoundHoverButtons;
};
