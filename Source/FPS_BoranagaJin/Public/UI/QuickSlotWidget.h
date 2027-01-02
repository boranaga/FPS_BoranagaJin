#pragma once

#include "CoreMinimal.h"
#include "Items/ItemName.h"
#include "Styling/SlateBrush.h"
#include "UI/BaseUIWidget.h"
#include "UI/WheelStyle.h"
#include "QuickSlotWidget.generated.h"

class AItem;
class UMaterialInterface;
class UTexture2D;

struct FQuickSlot;

/** 퀵슬롯의 디자인. */
UENUM(BlueprintType)
enum class EQuickSlotStyle : uint8
{
	/** 화면 아래 가운데의 가로 바. */
	WheelBar UMETA(DisplayName = "A. 휠 스타일 가로 바"),
	/** 오른쪽 아래의 실루엣 목록. 선택한 칸만 크다. */
	WeaponList UMETA(DisplayName = "B. 세로 무기 목록"),
	/** 화면 아래 가운데에 선택한 무기와 번호만 나온다. */
	Minimal UMETA(DisplayName = "C. 미니멀"),
	/** 오른쪽 아래 모서리의 호. 투척 무기 휠의 일부와 같은 모양이다. */
	CornerArc UMETA(DisplayName = "D. 모서리 호"),
	Count UMETA(Hidden)
};

/** 퀵슬롯에 넣는 탄약 표시의 디자인. 어느 퀵슬롯 디자인과도 함께 쓸 수 있다. */
UENUM(BlueprintType)
enum class EQuickSlotAmmoStyle : uint8
{
	/** 선택한 무기의 탄창 / 예비 탄약. */
	Number UMETA(DisplayName = "1. 숫자"),
	/** 숫자와 탄창의 남은 비율. */
	NumberAndBar UMETA(DisplayName = "2. 숫자 + 막대"),
	/** 숫자와 한 발에 한 칸인 탄알. */
	NumberAndRounds UMETA(DisplayName = "3. 숫자 + 탄알"),
	/** 들지 않은 무기의 탄약도 보여준다. */
	AllSlots UMETA(DisplayName = "4. 모든 칸에 숫자"),
	Count UMETA(Hidden)
};

/** 퀵슬롯에 표시하는 탄약. 총은 탄창과 예비 탄약, 투척 무기는 남은 수만 있다. */
struct FQuickSlotAmmo
{
	int32 Current = 0;
	/** 투척 무기는 INDEX_NONE이다. */
	int32 Reserve = INDEX_NONE;
	/** 탄창의 크기 또는 투척 무기의 최대 수. 0이면 탄약이 없는 아이템이다. */
	int32 Max = 0;

	bool IsValid() const { return Max > 0; }
	bool IsThrowable() const { return Reserve == INDEX_NONE; }
	float GetRatio() const { return Max > 0 ? FMath::Clamp(static_cast<float>(Current) / Max, 0.f, 1.f) : 0.f; }
};

/**
 * 퀵슬롯 HUD. 디자인은 WBP_QuickSlot의 클래스 기본값 Style에서 고른다. 디자이너 화면에 예시가 보인다.
 * 화면은 NativePaint에서 직접 그리므로 WBP의 디자이너 레이아웃은 쓰지 않는다.
 * 탄약 표시는 AmmoStyle에서 따로 고른다.
 * 실행 중에는 콘솔 변수 fps.QuickSlotStyle과 fps.QuickSlotAmmoStyle(0~3, -1이면 클래스 기본값을 따름)로 비교할 수 있다.
 * Docs/QuickSlot.md
 */
UCLASS()
class FPS_BORANAGAJIN_API UQuickSlotWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	UQuickSlotWidget(const FObjectInitializer& ObjectInitializer);

	virtual EUIType GetUIType() const override { return EUIType::QuickSlot; }

	void UpdateQuickSlots(const TArray<FQuickSlot>& QuickSlots, int32 CurrIdx);
	void HandleQuickSlotSelectionChanged(int32 PreviousIndex, int32 NewIndex) { WakeUp(); }

	UFUNCTION(BlueprintCallable, Category = "QuickSlot")
	void SetStyle(EQuickSlotStyle NewStyle);
	/** 지금 그리는 디자인. 콘솔 변수가 정해져 있으면 그 값이다. */
	UFUNCTION(BlueprintPure, Category = "QuickSlot")
	EQuickSlotStyle GetActiveStyle() const;
	UFUNCTION(BlueprintCallable, Category = "QuickSlot")
	void SetAmmoStyle(EQuickSlotAmmoStyle NewStyle);
	/** 지금 그리는 탄약 표시. 콘솔 변수가 정해져 있으면 그 값이다. */
	UFUNCTION(BlueprintPure, Category = "QuickSlot")
	EQuickSlotAmmoStyle GetActiveAmmoStyle() const;
	const FQuickSlotAmmo& GetAmmo(int32 Index) const { return Entries[Index].Ammo; }
	/** 흐려진 퀵슬롯을 다시 또렷하게 보여준다. */
	UFUNCTION(BlueprintCallable, Category = "QuickSlot")
	void WakeUp() { IdleTime = 0.f; }
	/** 탄약이 없는데 발사하려 했을 때 선택한 칸을 번쩍이고 탄약 숫자를 흔든다. 재생 중이면 처음부터 다시 한다. */
	UFUNCTION(BlueprintCallable, Category = "QuickSlot")
	void PlayEmptyEffect();
	/** 효과가 시작할 때 1이고 끝나면 0이다. */
	float GetEmptyEffectAlpha() const;
	/** 1이면 또렷한 상태, 0이면 완전히 흐려지거나 줄어든 상태. */
	float GetAwakeAlpha() const;
	/** 칸에 표시하는 개수. 표시하지 않으면 비어 있다. */
	const FString& GetCountText(int32 Index) const { return Entries[Index].Count; }

	static constexpr int32 SlotCount = 6;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "QuickSlot")
	EQuickSlotStyle Style = EQuickSlotStyle::WeaponList;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "QuickSlot|Ammo")
	EQuickSlotAmmoStyle AmmoStyle = EQuickSlotAmmoStyle::NumberAndBar;
	/** 켜면 퀵슬롯과 별개로 무기의 AmmoCounterWidget(이전 탄약 표시)도 보여준다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Ammo")
	bool bShowOldAmmoCounter = false;
	/** 탄창이 이 비율 이하로 남으면 LowAmmoColor로 바뀐다. 투척 무기는 마지막 하나일 때 바뀐다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Ammo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LowAmmoRatio = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Ammo")
	FLinearColor LowAmmoColor = FLinearColor(0.96f, 0.65f, 0.23f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Ammo")
	FLinearColor EmptyAmmoColor = FLinearColor(0.94f, 0.32f, 0.29f);

	/** 탄약이 없는데 발사하려 했을 때의 효과. 0이면 효과가 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Empty", meta = (ClampMin = "0.0", Units = "s"))
	float EmptyEffectTime = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Empty")
	FLinearColor EmptyFlashColor = FLinearColor(0.86f, 0.13f, 0.11f, 0.9f);
	/** 탄약 숫자가 좌우로 흔들리는 거리. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Empty", meta = (ClampMin = "0.0"))
	float EmptyShakeDistance = 9.f;
	/** 탄약 숫자가 커지는 배율. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Empty", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float EmptyNumberScale = 1.35f;

	/** 아이템이 바뀌지 않으면 흐려지거나 줄어든다. 끄면 항상 또렷하게 보인다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Idle")
	bool bFadeWhenIdle = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Idle", meta = (EditCondition = "bFadeWhenIdle", ClampMin = "0.0", Units = "s"))
	float IdleDelay = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Idle", meta = (EditCondition = "bFadeWhenIdle", ClampMin = "0.0", Units = "s"))
	float IdleFadeTime = 0.4f;
	/** A와 D가 흐려졌을 때의 불투명도. B는 선택한 칸만 남고, C는 사라진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Idle", meta = (EditCondition = "bFadeWhenIdle", ClampMin = "0.0", ClampMax = "1.0"))
	float IdleOpacity = 0.3f;

	/** 전체 크기 배율. 화면 가장자리를 기준으로 커진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Look", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float Scale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Look")
	FLinearColor SlotColor = FLinearColor(0.04f, 0.05f, 0.065f, 0.74f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Look")
	FLinearColor HighlightColor = FLinearColor(WheelStyle::Highlight.R, WheelStyle::Highlight.G, WheelStyle::Highlight.B, 0.62f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "QuickSlot|Look")
	FLinearColor EquippedColor = WheelStyle::Equipped;

	/** 퀵슬롯에서 쓰는 아이콘. 여백이 없는 그림이어야 칸을 채운다. 여기에 없는 아이템은 DT_Item의 ItemImage를 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "QuickSlot|Icons")
	TMap<EItemName, TObjectPtr<UTexture2D>> ItemIcons;
	/** B와 C의 흰 실루엣을 그리는 UI 머티리얼. 텍스처 파라미터 Icon의 알파를 쓴다. 비우면 원래 그림을 그린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "QuickSlot|Icons")
	TObjectPtr<UMaterialInterface> SilhouetteMaterial;

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FEntry
	{
		TWeakObjectPtr<const AItem> Item;
		bool bHasItem = false;
		EItemName ItemName = EItemName::ItemName_None;
		FString Name;
		/** 비어 있으면 개수를 표시하지 않는다. 겹칠 수 없는 아이템은 항상 비어 있다. */
		FString Count;
		FQuickSlotAmmo Ammo;
		/** B에서 커진 정도. 0이면 작은 칸, 1이면 선택한 칸. */
		float Expand = 0.f;
	};

	static FQuickSlotAmmo ReadAmmo(const AItem* Item);
	void AddIcon(EItemName ItemName, UTexture2D* FallbackTexture);
	void ShowDesignPreview();

	void PaintWheelBar(struct FWheelPainter& Painter, const FVector2f& Size) const;
	void PaintWeaponList(struct FWheelPainter& Painter, const FVector2f& Size) const;
	void PaintMinimal(struct FWheelPainter& Painter, const FVector2f& Size) const;
	void PaintCornerArc(struct FWheelPainter& Painter, const FVector2f& Size) const;
	/** 그림의 비율을 지키면서 상자 안 가운데에 그린다. */
	void PaintIcon(const struct FWheelPainter& Painter, const FEntry& Entry, const FVector2f& Center, const FVector2f& Box, bool bSilhouette, float Opacity = 1.f) const;
	/** 손전등의 배터리가 적거나 없을 때만 그린다. */
	void PaintBattery(const struct FWheelPainter& Painter, const FEntry& Entry, const FVector2f& Position, float Width) const;

	/** 탄약이 없을 때의 번쩍임을 섞은 색. 화면에 보이는 값이다. */
	FLinearColor Flash(const FLinearColor& Color) const;
	/** 숫자의 색. 화면에 보이는 값이므로 브러시와 글자에는 WheelStyle::ToBrushColor로 바꿔 쓴다. */
	FLinearColor GetAmmoColor(const FQuickSlotAmmo& Ammo) const;
	/** 선택한 무기의 탄약을 크게 쓴다. AlignX는 FWheelPainter::Text와 같다. */
	void PaintAmmoNumber(const struct FWheelPainter& Painter, const FQuickSlotAmmo& Ammo, const FVector2f& Position, float AlignX, int32 FontSize, float Opacity = 1.f) const;
	/** 막대나 탄알을 그린다. Position은 왼쪽 아래다. 숫자만 쓰는 디자인에서는 그리지 않는다. */
	void PaintAmmoGauge(const struct FWheelPainter& Painter, const FQuickSlotAmmo& Ammo, const FVector2f& Position, float Width) const;
	/** 선택하지 않은 칸의 짧은 탄약 글자. 모든 칸에 표시하는 디자인이 아니면 비어 있다. */
	FString GetUnselectedAmmoText(const FQuickSlotAmmo& Ammo, bool bTotalOnly) const;
	bool HasAmmoGauge(const FQuickSlotAmmo& Ammo) const;
	/** 칸이 너무 작아지는 큰 탄창은 탄알 대신 막대를 그린다. */
	bool ShowsRounds(const FQuickSlotAmmo& Ammo) const;

	FEntry Entries[SlotCount];
	int32 SelectedIndex = INDEX_NONE;
	float IdleTime = 0.f;
	/** 효과가 끝날 때까지 남은 시간. */
	float EmptyEffectLeft = 0.f;

	/** 브러시는 그리는 동안 유지되어야 한다. ImageSize는 원래 그림의 크기다. */
	UPROPERTY(Transient)
	TMap<EItemName, FSlateBrush> IconBrushes;
	UPROPERTY(Transient)
	TMap<EItemName, FSlateBrush> SilhouetteBrushes;
};
