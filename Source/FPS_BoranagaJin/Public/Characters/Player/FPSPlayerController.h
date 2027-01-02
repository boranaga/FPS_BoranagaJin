#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UI/PickupNoticeWidget.h"
#include "FPSPlayerController.generated.h"

class UPauseMenuWidget;
class UGameOverWidget;
class UHealthWidget;
class UStaminaWidget;
class UPlayerDisplayWidget; //Inventory Widget
class UThrowableWeaponInventoryWidget;
class UQuickSlotWidget;
class UInteractionWidget;
class UControlPanelAimWidget;
class ACharacterPlayer;

class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS(abstract, config = "Game")
class FPS_BORANAGAJIN_API AFPSPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AFPSPlayerController();
protected:
	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* aPawn) override;
	virtual void OnUnPossess() override;
	virtual void OnRep_Pawn() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
public:
	//void InitUIManager(); //MEMO: Legacy
	void InitPlayerUISubsystem();
	void ReleasePlayerUISubsystem(const ACharacterPlayer* ExpectedCharacter);

private:
	void HandlePauseInput();
	void HandleEnemyInfoPanelKey(FKey Key, FInputActionValue Value);
	void HandleEnemyOverheadKey(FKey Key, FInputActionValue Value);
	void OpenInventory();
	void CloseInventory();
	void OnTabToggled();
	void ToggleVitalBars();
	void OpenThrowableWeaponInventory();
	void CloseThrowableWeaponInventory();

private:
	TWeakObjectPtr<ACharacterPlayer> InitializedUICharacter;

private:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> IA_Pause;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> IA_Tab = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> IA_V = nullptr;
	// 체력 바와 스태미나 바 켜기 / 끄기
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> IA_ToggleVitalBars = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UPauseMenuWidget> PauseMenuWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UGameOverWidget> GameOverWidgetClass;

	//-----------------------------------------
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UHealthWidget> HealthBarWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UStaminaWidget> StaminaWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInteractionWidget> InteractionWidgetClass;

	// 줍기에 실패한 이유를 표시할 위치
	UPROPERTY(EditDefaultsOnly, Category = "UI|Pickup Notice")
	EPickupNoticeStyle PickupNoticeStyle = EPickupNoticeStyle::Screen;
	// 비워 두면 C++ 기본 위젯을 사용한다.
	UPROPERTY(EditDefaultsOnly, Category = "UI|Pickup Notice")
	TSubclassOf<UPickupNoticeWidget> PickupNoticeWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI|Pickup Notice", meta = (ClampMin = "0.1", Units = "s"))
	float PickupNoticeDuration = 2.f;

	// 조작 패널을 볼 때 화면 중앙에 표시할 점. 비워 두면 C++ 기본 위젯을 사용한다.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UControlPanelAimWidget> ControlPanelAimWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "UI") //MEMO: Inventory
		TSubclassOf<UPlayerDisplayWidget> PlayerDisplayWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UThrowableWeaponInventoryWidget> ThrowableWeaponInventoryWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UQuickSlotWidget> QuickSlotWidgetClass;
};

