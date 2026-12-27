#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "ItemActionWidget.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnItemActionClicked);

class UButton;
class UTextBlock;

UCLASS()
class FPS_BORANAGAJIN_API UItemActionWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual EUIType GetUIType() const override { return EUIType::Inventory; }
public:
	FOnItemActionClicked OnItemActionClicked;
	void SetActionText(const FText& NewText);
protected:
	UPROPERTY(EditAnyWhere, BlueprintReadWrite, meta = (BindWidget))
	UButton* ButtonItemAction;
	UPROPERTY(EditAnyWhere, BlueprintReadWrite, meta = (BindWidget))
	UTextBlock* TxtTextBlock;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItemAction")
	FText ActionText;
protected:
	UFUNCTION()
	void OnButtonClicked();
};
