#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/WheelStyle.h"
#include "ThrowableWeaponInventoryWidget.generated.h"

class AItem;
class UBackgroundBlur;
class UInventorySlotWidget;
class UTexture2D;

struct FInventorySlot;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnThrowableWeaponEquipRequested, int32);

/** 휠의 한 칸에 들어가는 무기 하나. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowableWheelWeapon
{
	GENERATED_BODY()

	/** 인벤토리의 ItemID이자 DT_Item의 행 이름. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel")
	FName ItemID;

	/** 휠 가운데에 나오는 설명. 줄은 자동으로 바뀌지 않으므로 직접 나눈다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel", meta = (MultiLine = true))
	FText Description;

	/** 휠에서만 쓰는 아이콘. 비우면 DT_Item의 ItemImage를 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel")
	TObjectPtr<UTexture2D> Icon = nullptr;
};

/** 휠의 한 칸. 무기가 여러 개면 마우스 휠로 넘긴다. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowableWheelSector
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel")
	TArray<FThrowableWheelWeapon> Weapons;
};

/**
 * 투척 무기 휠. 여는 키를 누르는 동안 칸을 고르고, 키를 떼면 고른 무기를 장착한다.
 * 칸은 마우스를 움직인 방향이나 커서 위치로 고른다. 플레이어 설정 UFPSGameUserSettings::ThrowableWheelInput을 따른다.
 * 화면은 NativePaint에서 직접 그리므로 WBP의 디자이너 레이아웃은 쓰지 않는다. 모양은 클래스 기본값에서 바꾼다.
 * Docs/ThrowableWeaponWheel.md
 */
UCLASS()
class FPS_BORANAGAJIN_API UThrowableWeaponInventoryWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	UThrowableWeaponInventoryWidget(const FObjectInitializer& ObjectInitializer);

	virtual bool Initialize() override;
	virtual void NativePreConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	virtual EUIType GetUIType() const override { return EUIType::ThrowableWeaponInventory; }

	FOnThrowableWeaponEquipRequested OnThrowableWeaponEquipRequested;

	UFUNCTION()
	void CreateInventorySlots(int32 InventorySlotCount);
	UFUNCTION()
	void UpdateInventorySlots(const TArray<FInventorySlot>& Inventory);
	void RequestEquipSlot(int32 SlotIndex);

	/** 휠을 연 상태로 초기화한다. 선택된 퀵슬롯의 아이템이 휠에 있으면 그 칸부터 시작한다. */
	void BeginSelection(const AItem* SelectedItem, bool bInUseCursor = false);
	/** 고른 무기의 장착을 요청한다. 고르지 않았거나 이미 선택된 무기면 아무 일도 하지 않는다. */
	void ConfirmSelection();
	/** 선택을 지운다. 마우스를 다시 움직이면 새로 고를 수 있다. */
	void CancelSelection();
	/** 마우스 이동량. 오른쪽과 위쪽이 양수다. */
	void AddPointerInput(const FVector2D& Delta);
	/** 휠 중심에서 커서까지의 거리. 오른쪽과 위쪽이 양수다. 가운데 빈 곳에서는 선택이 바뀌지 않는다. */
	void SetCursorOffset(const FVector2D& Offset);
	/** 고른 칸 안에서 가지고 있는 다른 무기로 넘긴다. */
	void CycleWeapon(int32 Direction);

	int32 GetSectorCount() const { return Sectors.Num(); }
	int32 GetHighlightedSector() const { return HighlightedSector; }
	/** 고른 무기의 인벤토리 슬롯 번호. 없으면 INDEX_NONE. */
	int32 GetHighlightedSlotIndex() const;
	FName GetHighlightedItemID() const;
	/** 0번 칸이 맨 위이고 시계 방향으로 늘어난다. */
	static int32 DirectionToSector(const FVector2D& Direction, int32 SectorCount);

	/** 휠의 칸 배치. 여기에 없는 투척 무기는 가지고 있을 때만 맨 뒤에 칸이 추가된다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel")
	TArray<FThrowableWheelSector> SectorLayout;

	/** 아이콘을 찾을 DT_Item을 이 위젯의 기본값에서 가져온다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "InventorySlotWidget")
	TSubclassOf<UInventorySlotWidget> InventorySlotWidgetClass;

	// ---- 마우스 방향으로 고를 때의 입력. 단위는 마우스가 보낸 이동량이다.
	/** 이만큼 움직이기 전에는 선택이 바뀌지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Input", meta = (ClampMin = "1.0"))
	float PointerDeadZone = 40.f;
	/** 작을수록 반대쪽 칸으로 빨리 넘어간다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Input", meta = (ClampMin = "1.0"))
	float PointerRadius = 160.f;

	// ---- 모양. 단위는 UI 배율이 적용되기 전의 픽셀이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "1.0"))
	float InnerRadius = 165.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "1.0"))
	float OuterRadius = 310.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "1.0"))
	float IconSize = 88.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look")
	FLinearColor RingColor = FLinearColor(0.035f, 0.04f, 0.048f, 0.78f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look")
	FLinearColor HighlightColor = WheelStyle::Highlight;
	/** 칸 사이의 선. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look")
	FLinearColor DividerColor = FLinearColor(0.6f, 0.65f, 0.7f, 0.3f);
	/** 지금 선택된 무기를 나타내는 바깥쪽 호. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look")
	FLinearColor EquippedColor = WheelStyle::Equipped;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float BackgroundBlurStrength = WheelStyle::BlurStrength;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BackgroundDarkness = WheelStyle::BackgroundDarkness;
	/** 배경이 흐려지는 시간. 0이면 바로 흐려진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheel|Look", meta = (ClampMin = "0.0", Units = "s"))
	float BackgroundFadeTime = WheelStyle::BackgroundFadeTime;

private:
	struct FOwnedWeapon
	{
		FName ItemID;
		int32 SlotIndex = INDEX_NONE;
		int32 Count = 0;
		TWeakObjectPtr<const AItem> Item;
	};
	struct FSector
	{
		/** 배치에 있는 무기, 또는 배치에 없어서 따로 추가한 무기 하나. */
		TArray<FThrowableWheelWeapon> Weapons;
		int32 Shown = 0;
	};

	const FOwnedWeapon* FindOwned(FName ItemID) const;
	const FThrowableWheelWeapon* GetShownWeapon(int32 SectorIndex) const;
	int32 CountOwned(const FSector& Sector) const;
	void RebuildSectors();
	void LoadIcons();
	void SetHighlightedSector(int32 SectorIndex);
	void ReadCursor(const FGeometry& MyGeometry);
	void RestartInfoFade() { InfoTime = 0.f; }
	FText GetWeaponName(FName ItemID) const;

	void PaintWheel(struct FThrowableWheelPainter& Painter) const;
	void PaintInfo(struct FThrowableWheelPainter& Painter) const;

	TArray<FOwnedWeapon> Owned;
	TArray<FSector> Sectors;
	/** 아이콘은 그리는 동안 유지되어야 한다. */
	UPROPERTY(Transient)
	TMap<FName, FSlateBrush> IconBrushes;
	/** 무기가 여러 개인 칸이 마지막으로 보여준 무기. */
	TMap<int32, FName> LastShown;

	UPROPERTY(Transient)
	TObjectPtr<UBackgroundBlur> BackgroundBlur;

	TWeakObjectPtr<const AItem> EquippedItem;
	int32 HighlightedSector = INDEX_NONE;
	FVector2D PointerOffset = FVector2D::ZeroVector;
	bool bUseCursor = false;
	/** 0보다 크면 커서를 휠 중심으로 옮긴다. 게임 화면이 마우스를 놓으면서 커서를 되돌리므로 두 프레임 동안 한다. */
	int32 CenterCursorFrames = 0;
	FVector2D LastCursorOffset = FVector2D::ZeroVector;
	float OpenTime = 0.f;
	float InfoTime = 0.f;
};
