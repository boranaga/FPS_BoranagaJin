#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RepairWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 * Prompt and progress of a repair, below the middle of the screen.
 * The layout is made in C++. For another look use a Blueprint child with widgets of these names.
 */
UCLASS()
class FPS_BORANAGAJIN_API URepairWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;
	void ShowRepair(const FText& Title, const FText& Detail, bool bProblem, float Progress);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Repair", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category = "Repair", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;

	UPROPERTY(BlueprintReadOnly, Category = "Repair", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ProgressBar;
};
