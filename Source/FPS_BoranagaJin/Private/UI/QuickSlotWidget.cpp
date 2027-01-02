#include "UI/QuickSlotWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySlot.h"
#include "Items/Item.h"
#include "Items/QuickSlot.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/Weapon.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UI/WheelPainter.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	TAutoConsoleVariable<int32> CVarQuickSlotStyle(
		TEXT("fps.QuickSlotStyle"), -1,
		TEXT("퀵슬롯 디자인. 0: 휠 스타일 가로 바, 1: 세로 무기 목록, 2: 미니멀, 3: 모서리 호, -1: WBP_QuickSlot의 Style을 따른다."));

	TAutoConsoleVariable<int32> CVarQuickSlotAmmoStyle(
		TEXT("fps.QuickSlotAmmoStyle"), -1,
		TEXT("퀵슬롯의 탄약 표시. 0: 숫자, 1: 숫자 + 막대, 2: 숫자 + 탄알, 3: 모든 칸에 숫자, -1: WBP_QuickSlot의 AmmoStyle을 따른다."));

	constexpr int32 MaxDrawnRounds = 60;
	constexpr float BarHeight = 4.f, RoundHeight = 9.f;
	const FLinearColor GaugeBackground(1.f, 1.f, 1.f, 0.18f);

	/** 지금 번호를 강조하지 않은 글자의 색. */
	const FLinearColor DimText(0.44f, 0.48f, 0.54f, 1.f);
	constexpr float EmptyOpacity = 0.45f;

	FString SlotNumber(int32 Index) { return FString::FromInt(Index + 1); }
	/** 사실상 무한인 예비 탄약(샷건의 9999999 등)이 칸을 넘지 않게 줄인다. */
	FString AmmoCountText(int32 Count) { return Count > 999 ? FString(TEXT("999+")) : FString::FromInt(Count); }
}

UQuickSlotWidget::UQuickSlotWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Silhouette(TEXT("/Game/BORANAGA/UI/QuickSlot/M_QuickSlotSilhouette.M_QuickSlotSilhouette"));
	SilhouetteMaterial = Silhouette.Get();
}

void UQuickSlotWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (IsDesignTime()) { ShowDesignPreview(); }
}

#pragma region Slots
void UQuickSlotWidget::UpdateQuickSlots(const TArray<FQuickSlot>& QuickSlots, int32 CurrIdx)
{
	bool bChanged = false;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const AItem* Item = QuickSlots.IsValidIndex(Index) ? QuickSlots[Index].GetItem() : nullptr;
		FEntry New;
		New.Expand = Entries[Index].Expand;
		if (IsValid(Item))
		{
			New.Item = Item;
			New.bHasItem = true;
			New.ItemName = Item->GetItemName();
			New.Name = Item->GetItemDisplayName().ToString();
			// 겹칠 수 없는 아이템(무기, 손전등 등)은 수량을 표시하지 않는다.
			const int32 Count = Item->GetStackItemNum();
			if (Count > 1 && FInventorySlot::CanRepresentStack(Item)) { New.Count = FString::FromInt(Count); }
			New.Ammo = ReadAmmo(Item);
			AddIcon(New.ItemName, Item->ItemImage);
		}
		FEntry& Old = Entries[Index];
		bChanged |= Old.Item != New.Item || Old.bHasItem != New.bHasItem || Old.Count != New.Count;
		Old = MoveTemp(New);
	}
	const int32 NewSelected = CurrIdx >= 0 && CurrIdx < SlotCount && Entries[CurrIdx].bHasItem ? CurrIdx : INDEX_NONE;
	// 내용이 같은 갱신은 자주 오므로 흐려진 퀵슬롯을 다시 켜지 않는다.
	if (bChanged || NewSelected != SelectedIndex) { WakeUp(); }
	SelectedIndex = NewSelected;
}

FQuickSlotAmmo UQuickSlotWidget::ReadAmmo(const AItem* Item)
{
	FQuickSlotAmmo Ammo;
	if (const AWeapon* Weapon = Cast<AWeapon>(Item))
	{
		Ammo.Current = Weapon->GetLeftAmmoInCurrentMag();
		Ammo.Reserve = FMath::Max(Weapon->GetTotalAmmo(), 0);
		Ammo.Max = Weapon->GetMaxAmmoPerMag();
	}
	else if (const AThrowableWeapon* Throwable = Cast<AThrowableWeapon>(Item))
	{
		Ammo.Current = Throwable->GetTotalAmmo();
		Ammo.Max = Throwable->GetMaxAmmo();
	}
	return Ammo;
}

void UQuickSlotWidget::AddIcon(EItemName ItemName, UTexture2D* FallbackTexture)
{
	if (IconBrushes.Contains(ItemName)) { return; }
	const TObjectPtr<UTexture2D>* Found = ItemIcons.Find(ItemName);
	UTexture2D* Texture = Found && *Found ? Found->Get() : FallbackTexture;
	if (!Texture) { return; }

	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = FVector2f(FMath::Max(Texture->GetSizeX(), 1), FMath::Max(Texture->GetSizeY(), 1));
	Brush.SetResourceObject(Texture);
	IconBrushes.Add(ItemName, Brush);
	if (SilhouetteMaterial)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(SilhouetteMaterial, this);
		Material->SetTextureParameterValue(TEXT("Icon"), Texture);
		Brush.SetResourceObject(Material);
	}
	SilhouetteBrushes.Add(ItemName, Brush);
}

void UQuickSlotWidget::ShowDesignPreview()
{
	const TTuple<EItemName, const TCHAR*, const TCHAR*> Samples[SlotCount] = {
		{ EItemName::ItemName_Rifle, TEXT("Rifle"), TEXT("") }, { EItemName::ItemName_ShotGun, TEXT("ShotGun"), TEXT("") },
		{ EItemName::ItemName_Pistol, TEXT("Pistol"), TEXT("") }, { EItemName::ItemName_Grenade, TEXT("Grenade"), TEXT("") },
		{ EItemName::ItemName_FlashLight, TEXT("FlashLight"), TEXT("") }, { EItemName::ItemName_None, TEXT(""), TEXT("") } };
	const FQuickSlotAmmo Ammo[SlotCount] = { { 27, 200, 40 }, { 8, 40, 8 }, { 12, 60, 12 }, { 3, INDEX_NONE, 5 }, {}, {} };
	IconBrushes.Reset();
	SilhouetteBrushes.Reset();
	SelectedIndex = 0;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		FEntry& Entry = Entries[Index];
		Entry.ItemName = Samples[Index].Get<0>();
		Entry.bHasItem = Entry.ItemName != EItemName::ItemName_None;
		Entry.Name = Samples[Index].Get<1>();
		Entry.Count = Samples[Index].Get<2>();
		Entry.Ammo = Ammo[Index];
		Entry.Expand = Index == SelectedIndex ? 1.f : 0.f;
		if (Entry.bHasItem) { AddIcon(Entry.ItemName, nullptr); }
	}
}
#pragma endregion

void UQuickSlotWidget::SetStyle(EQuickSlotStyle NewStyle)
{
	Style = NewStyle;
	WakeUp();
}

EQuickSlotStyle UQuickSlotWidget::GetActiveStyle() const
{
	const int32 Override = IsDesignTime() ? INDEX_NONE : CVarQuickSlotStyle.GetValueOnGameThread();
	return Override >= 0 && Override < static_cast<int32>(EQuickSlotStyle::Count) ? static_cast<EQuickSlotStyle>(Override) : Style;
}

void UQuickSlotWidget::SetAmmoStyle(EQuickSlotAmmoStyle NewStyle)
{
	AmmoStyle = NewStyle;
	WakeUp();
}

EQuickSlotAmmoStyle UQuickSlotWidget::GetActiveAmmoStyle() const
{
	const int32 Override = IsDesignTime() ? INDEX_NONE : CVarQuickSlotAmmoStyle.GetValueOnGameThread();
	return Override >= 0 && Override < static_cast<int32>(EQuickSlotAmmoStyle::Count) ? static_cast<EQuickSlotAmmoStyle>(Override) : AmmoStyle;
}

float UQuickSlotWidget::GetAwakeAlpha() const
{
	if (!bFadeWhenIdle || IsDesignTime()) { return 1.f; }
	if (IdleFadeTime <= 0.f) { return IdleTime < IdleDelay ? 1.f : 0.f; }
	return 1.f - FMath::Clamp((IdleTime - IdleDelay) / IdleFadeTime, 0.f, 1.f);
}

void UQuickSlotWidget::PlayEmptyEffect()
{
	EmptyEffectLeft = EmptyEffectTime;
	WakeUp();
}

float UQuickSlotWidget::GetEmptyEffectAlpha() const
{
	return EmptyEffectTime > 0.f ? FMath::Clamp(EmptyEffectLeft / EmptyEffectTime, 0.f, 1.f) : 0.f;
}

FLinearColor UQuickSlotWidget::Flash(const FLinearColor& Color) const
{
	return FMath::Lerp(Color, EmptyFlashColor, GetEmptyEffectAlpha());
}

void UQuickSlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	IdleTime += InDeltaTime;
	EmptyEffectLeft = FMath::Max(EmptyEffectLeft - InDeltaTime, 0.f);
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		Entries[Index].Expand = FMath::FInterpTo(Entries[Index].Expand, Index == SelectedIndex ? 1.f : 0.f, InDeltaTime, 16.f);
		// 발사와 재장전은 퀵슬롯에 알리지 않으므로 값을 직접 읽는다.
		if (const AItem* Item = Entries[Index].Item.Get()) { Entries[Index].Ammo = ReadAmmo(Item); }
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

#pragma region Paint
int32 UQuickSlotWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const float DrawScale = FMath::Max(Scale, 0.1f);
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize()) / DrawScale;
	const FGeometry Geometry = AllottedGeometry.MakeChild(Size, FSlateLayoutTransform(DrawScale));
	// HUD 불투명도 설정은 InWidgetStyle로 들어온다.
	FWheelPainter Painter{ Geometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A, Size };
	switch (GetActiveStyle())
	{
	case EQuickSlotStyle::WheelBar: PaintWheelBar(Painter, Size); break;
	case EQuickSlotStyle::Minimal: PaintMinimal(Painter, Size); break;
	case EQuickSlotStyle::CornerArc: PaintCornerArc(Painter, Size); break;
	default: PaintWeaponList(Painter, Size); break;
	}
	return Painter.Layer;
}

void UQuickSlotWidget::PaintIcon(const FWheelPainter& Painter, const FEntry& Entry, const FVector2f& Center, const FVector2f& Box, bool bSilhouette, float Opacity) const
{
	const FSlateBrush* Brush = Entry.bHasItem ? (bSilhouette ? SilhouetteBrushes : IconBrushes).Find(Entry.ItemName) : nullptr;
	if (!Brush) { return; }
	const FVector2f Image(Brush->ImageSize);
	const FVector2f Extent = Image * FMath::Min(Box.X / Image.X, Box.Y / Image.Y);
	Painter.Box(Center - Extent * 0.5f, Extent, Brush, FLinearColor(1.f, 1.f, 1.f, Opacity));
}

void UQuickSlotWidget::PaintBattery(const FWheelPainter& Painter, const FEntry& Entry, const FVector2f& Position, float Width) const
{
	const AFlashlightItem* Light = Cast<AFlashlightItem>(Entry.Item.Get());
	if (!Light || !Light->NeedsBatteryReplacement()) { return; }
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float Charge = Light->GetMaxBatteryCharge() > 0.f ? FMath::Clamp(Light->GetCurrentBatteryCharge() / Light->GetMaxBatteryCharge(), 0.f, 1.f) : 0.f;
	// 다 쓴 배터리는 막대 전체를 빨갛게 표시한다.
	Painter.Box(Position, FVector2f(Width, 3.f), White, Light->IsDepleted() ? FLinearColor(0.75f, 0.06f, 0.04f, 0.9f) : FLinearColor(1.f, 1.f, 1.f, 0.15f));
	if (!Light->IsDepleted()) { Painter.Box(Position, FVector2f(FMath::Max(Width * Charge, 3.f), 3.f), White, FLinearColor(0.87f, 0.35f, 0.03f)); }
}

FLinearColor UQuickSlotWidget::GetAmmoColor(const FQuickSlotAmmo& Ammo) const
{
	if (Ammo.Current <= 0) { return EmptyAmmoColor; }
	// 투척 무기는 최대로 들고 다니는 일이 드물어 비율 대신 마지막 하나일 때 알린다.
	const bool bLow = Ammo.IsThrowable() ? Ammo.Current == 1 : Ammo.GetRatio() <= LowAmmoRatio;
	return bLow ? LowAmmoColor : FLinearColor::White;
}

bool UQuickSlotWidget::HasAmmoGauge(const FQuickSlotAmmo& Ammo) const
{
	const EQuickSlotAmmoStyle Active = GetActiveAmmoStyle();
	return Ammo.IsValid() && (Active == EQuickSlotAmmoStyle::NumberAndBar || Active == EQuickSlotAmmoStyle::NumberAndRounds);
}

bool UQuickSlotWidget::ShowsRounds(const FQuickSlotAmmo& Ammo) const
{
	return GetActiveAmmoStyle() == EQuickSlotAmmoStyle::NumberAndRounds && Ammo.Max <= MaxDrawnRounds;
}

FString UQuickSlotWidget::GetUnselectedAmmoText(const FQuickSlotAmmo& Ammo, bool bTotalOnly) const
{
	if (!Ammo.IsValid() || GetActiveAmmoStyle() != EQuickSlotAmmoStyle::AllSlots) { return FString(); }
	if (Ammo.IsThrowable()) { return FString::Printf(TEXT("x%d"), Ammo.Current); }
	return bTotalOnly ? AmmoCountText(Ammo.Current + Ammo.Reserve) : FString::Printf(TEXT("%d / %s"), Ammo.Current, *AmmoCountText(Ammo.Reserve));
}

namespace
{
	struct FAmmoText
	{
		FAmmoText(const FQuickSlotAmmo& Ammo, int32 InFontSize)
			: FontSize(InFontSize), SmallFontSize(FMath::RoundToInt(InFontSize * 0.5f))
			, Current(Ammo.IsThrowable() ? FString::Printf(TEXT("x%d"), Ammo.Current) : FString::FromInt(Ammo.Current))
			, Reserve(Ammo.IsThrowable() ? FString() : TEXT("/ ") + AmmoCountText(Ammo.Reserve))
			, CurrentWidth(FWheelPainter::TextWidth(Current, FontSize, "Bold"))
			, Width(CurrentWidth + (Reserve.IsEmpty() ? 0.f : 5.f + FWheelPainter::TextWidth(Reserve, SmallFontSize)))
		{
		}

		int32 FontSize;
		int32 SmallFontSize;
		FString Current;
		FString Reserve;
		float CurrentWidth;
		float Width;
	};
}

void UQuickSlotWidget::PaintAmmoNumber(const FWheelPainter& Painter, const FQuickSlotAmmo& Ammo, const FVector2f& Position, float AlignX, int32 FontSize, float Opacity) const
{
	if (!Ammo.IsValid()) { return; }
	const FAmmoText Text(Ammo, FontSize);
	const float Left = Position.X - Text.Width * AlignX;
	const float Empty = GetEmptyEffectAlpha();
	// 빨간 칸 위에서 숫자가 읽히도록 번쩍이는 동안은 흰색에 가깝다.
	FLinearColor Color = WheelStyle::ToBrushColor(FMath::Lerp(GetAmmoColor(Ammo), FLinearColor::White, Empty));
	Color.A = Opacity;
	// 좌우로 세 번 흔들린다. 숫자는 예비 탄약을 가리지 않도록 왼쪽으로만 커진다.
	const float NumberScale = FMath::Lerp(1.f, FMath::Max(EmptyNumberScale, 1.f), Empty * Empty);
	const FVector2f Pivot(Left + Text.CurrentWidth, Position.Y);
	const FVector2f Shake(EmptyShakeDistance * Empty * FMath::Sin((1.f - Empty) * 3.f * UE_TWO_PI), 0.f);
	const FGeometry Geometry = Painter.Geometry.MakeChild(FVector2f(Painter.Geometry.GetLocalSize()), FSlateLayoutTransform(NumberScale, Pivot * (1.f - NumberScale) + Shake));
	const FWheelPainter Number{ Geometry, Painter.Elements, Painter.Layer, Painter.Opacity, Painter.Center };
	Number.Text(Text.Current, FVector2f(Left, Position.Y), 0.f, Text.FontSize, Color, "Bold");
	const float SmallY = Position.Y + FWheelPainter::TextBaseline(Text.FontSize, "Bold") - FWheelPainter::TextBaseline(Text.SmallFontSize);
	Painter.Text(Text.Reserve, FVector2f(Left + Text.Width, SmallY) + Shake, 1.f, Text.SmallFontSize, FLinearColor(0.58f, 0.64f, 0.71f, Opacity));
}

void UQuickSlotWidget::PaintAmmoGauge(const FWheelPainter& Painter, const FQuickSlotAmmo& Ammo, const FVector2f& Position, float Width) const
{
	if (!HasAmmoGauge(Ammo)) { return; }
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FLinearColor Color = WheelStyle::ToBrushColor(GetAmmoColor(Ammo));
	if (!ShowsRounds(Ammo))
	{
		const FVector2f At = Position - FVector2f(0.f, BarHeight);
		Painter.Box(At, FVector2f(Width, BarHeight), White, WheelStyle::ToBrushColor(Flash(GaugeBackground)));
		Painter.Box(At, FVector2f(Width * Ammo.GetRatio(), BarHeight), White, Color);
		return;
	}
	const float Step = FMath::Min(Width / Ammo.Max, 16.f);
	for (int32 Round = 0; Round < Ammo.Max; ++Round)
	{
		Painter.Box(Position + FVector2f(Round * Step, -RoundHeight), FVector2f(FMath::Max(Step - 2.f, 1.f), RoundHeight), White, Round < Ammo.Current ? Color : WheelStyle::ToBrushColor(Flash(GaugeBackground)));
	}
}

void UQuickSlotWidget::PaintWheelBar(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Width = 96.f, Height = 68.f, Gap = 6.f, Bottom = 34.f;
	const float Awake = GetAwakeAlpha();
	const float HudOpacity = Painter.Opacity;
	const float BaseOpacity = HudOpacity * FMath::Lerp(IdleOpacity, 1.f, Awake);
	const FVector2f Start((Size.X - Width * SlotCount - Gap * (SlotCount - 1)) * 0.5f, Size.Y - Bottom - Height);
	const int32 BaseLayer = Painter.Layer;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const FEntry& Entry = Entries[Index];
		const bool bSelected = Index == SelectedIndex;
		const FVector2f At = Start + FVector2f(Index * (Width + Gap), 0.f);
		Painter.Opacity = BaseOpacity * (Entry.bHasItem ? 1.f : EmptyOpacity);
		Painter.Layer = BaseLayer;
		const FLinearColor Outline = Painter.Fade(bSelected ? WheelStyle::ToBrushColor(Flash(EquippedColor)) : FLinearColor(1.f, 1.f, 1.f, 0.11f));
		const FSlateRoundedBoxBrush Brush(FLinearColor::White, 5.f, Outline, bSelected ? 2.f : 1.f);
		Painter.Box(At, FVector2f(Width, Height), &Brush, WheelStyle::ToBrushColor(bSelected ? Flash(HighlightColor) : SlotColor));
		++Painter.Layer;
		PaintIcon(Painter, Entry, At + FVector2f(Width * 0.5f, Height * 0.5f + 3.f), FVector2f(76.f, 48.f), false);
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), At + FVector2f(7.f, 12.f), 0.f, 10, bSelected ? FLinearColor::White : DimText, "Bold");
		Painter.Text(Entry.Count, At + FVector2f(Width - 7.f, Height - 13.f), 1.f, 11, FLinearColor::White, "Bold");
		if (!bSelected) { Painter.Text(GetUnselectedAmmoText(Entry.Ammo, true), At + FVector2f(Width - 7.f, Height - 11.f), 1.f, 10, FLinearColor::White, "Bold"); }
		PaintBattery(Painter, Entry, At + FVector2f(7.f, Height - 8.f), Width - 14.f);
	}
	if (SelectedIndex == INDEX_NONE) { return; }

	const FEntry& Entry = Entries[SelectedIndex];
	const float Middle = Size.X * 0.5f;
	if (!Entry.Ammo.IsValid())
	{
		// 이름은 흐려지면 사라진다.
		Painter.Opacity = BaseOpacity * Awake;
		Painter.Text(Entry.Name, FVector2f(Middle, Start.Y - 20.f), 0.5f, 14, FLinearColor::White, "Bold");
		return;
	}
	// 탄약은 흐려지지 않는다. 이름이 사라지는 만큼 탄약이 가운데로 온다.
	constexpr int32 AmmoSize = 24;
	constexpr float NameGap = 14.f;
	const bool bRounds = ShowsRounds(Entry.Ammo);
	const float AmmoWidth = FAmmoText(Entry.Ammo, AmmoSize).Width;
	const float NameSpace = (FWheelPainter::TextWidth(Entry.Name, 14, "Bold") + NameGap) * Awake;
	const float Left = Middle - (NameSpace + AmmoWidth) * 0.5f;
	const float TextY = Start.Y - (bRounds ? 38.f : 22.f);
	Painter.Opacity = HudOpacity;
	PaintAmmoNumber(Painter, Entry.Ammo, FVector2f(Left + NameSpace, TextY), 0.f, AmmoSize);
	if (bRounds)
	{
		const float RoundsWidth = FMath::Min(330.f, Entry.Ammo.Max * 16.f);
		PaintAmmoGauge(Painter, Entry.Ammo, FVector2f(Middle - RoundsWidth * 0.5f, Start.Y - 9.f), RoundsWidth);
	}
	else { PaintAmmoGauge(Painter, Entry.Ammo, Start + FVector2f(SelectedIndex * (Width + Gap) + 7.f, Height - 5.f), Width - 14.f); }
	Painter.Opacity = HudOpacity * Awake;
	const float NameY = TextY + FWheelPainter::TextBaseline(AmmoSize, "Bold") - FWheelPainter::TextBaseline(14, "Bold");
	Painter.Text(Entry.Name, FVector2f(Left, NameY), 0.f, 14, FLinearColor::White, "Bold");
}

void UQuickSlotWidget::PaintWeaponList(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Right = 36.f, Bottom = 40.f, Gap = 5.f;
	const float Awake = GetAwakeAlpha();
	const float BaseOpacity = Painter.Opacity;
	const int32 BaseLayer = Painter.Layer;
	float Y = Size.Y - Bottom;
	for (int32 Index = SlotCount - 1; Index >= 0; --Index)
	{
		const FEntry& Entry = Entries[Index];
		const bool bSelected = Index == SelectedIndex;
		// 쉬는 동안에는 선택하지 않은 칸이 접히고 선택한 칸이 맨 아래로 내려온다.
		const float Shown = bSelected ? 1.f : Awake;
		if (Shown <= 0.f) { continue; }
		const bool bGauge = bSelected && HasAmmoGauge(Entry.Ammo);
		const FString AmmoText = bSelected ? FString() : GetUnselectedAmmoText(Entry.Ammo, false);
		const FVector2f Row(FMath::Lerp(AmmoText.IsEmpty() ? 170.f : 215.f, 345.f, Entry.Expand), FMath::Lerp(40.f, bGauge ? 94.f : 84.f, Entry.Expand) * Shown);
		const FVector2f At(Size.X - Right - Row.X, Y - Row.Y);
		Y -= Row.Y + Gap * Shown;
		const float Middle = At.Y + Row.Y * 0.5f - (bGauge ? 6.f * Entry.Expand : 0.f);
		const float End = At.X + Row.X;

		Painter.Opacity = BaseOpacity * Shown * (Entry.bHasItem ? 1.f : EmptyOpacity);
		Painter.Layer = BaseLayer;
		Painter.FadeInBox(At, Row, 0.45f, bSelected ? Flash(HighlightColor) : SlotColor);
		if (bSelected) { Painter.Box(FVector2f(End - 4.f, At.Y), FVector2f(4.f, Row.Y), FCoreStyle::Get().GetBrush("WhiteBrush"), WheelStyle::ToBrushColor(Flash(EquippedColor))); }
		++Painter.Layer;
		const FVector2f IconBox(FMath::Lerp(84.f, 150.f, Entry.Expand), FMath::Lerp(28.f, 60.f, Entry.Expand) * Shown);
		const FVector2f IconCenter(End - 40.f - IconBox.X * 0.5f, Middle);
		PaintIcon(Painter, Entry, IconCenter, IconBox, true, FMath::Lerp(0.72f, 1.f, Entry.Expand));
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), FVector2f(End - 20.f, Middle), 0.5f, bSelected ? 14 : 11, bSelected ? FLinearColor::White : DimText, "Bold");
		if (!Entry.Count.IsEmpty()) { Painter.Text(TEXT("x") + Entry.Count, FVector2f(End - 46.f - IconBox.X, Middle), 1.f, 11, FLinearColor::White, "Bold"); }
		Painter.Text(AmmoText, FVector2f(End - 46.f - IconBox.X, Middle), 1.f, 11, FLinearColor::White, "Bold");
		if (bSelected)
		{
			// 탄약이 있으면 이름을 위로 올리고 그 아래에 탄약을 쓴다.
			const float NameY = Entry.Ammo.IsValid() ? At.Y + 18.f : At.Y + Row.Y - 18.f;
			Painter.Text(Entry.Name, FVector2f(At.X + 30.f, NameY), 0.f, 13, FLinearColor(1.f, 1.f, 1.f, Entry.Expand), "Bold");
			PaintAmmoNumber(Painter, Entry.Ammo, FVector2f(At.X + 30.f, At.Y + 50.f), 0.f, 24, Entry.Expand);
			if (Entry.Expand > 0.9f) { PaintAmmoGauge(Painter, Entry.Ammo, FVector2f(At.X + 30.f, At.Y + Row.Y - 6.f), Row.X - 46.f); }
		}
		PaintBattery(Painter, Entry, FVector2f(IconCenter.X - IconBox.X * 0.5f, At.Y + Row.Y - 5.f), IconBox.X);
	}
}

void UQuickSlotWidget::PaintMinimal(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Bottom = 30.f, Width = 30.f, Gap = 9.f;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float HudOpacity = Painter.Opacity;
	const float BaseOpacity = HudOpacity * GetAwakeAlpha();
	// 탄약은 다른 내용이 사라져도 남는다.
	const bool bAmmo = SelectedIndex != INDEX_NONE && Entries[SelectedIndex].Ammo.IsValid();
	if (BaseOpacity <= 0.f && !bAmmo) { return; }
	const float NumberY = Size.Y - Bottom - 9.f;
	const float StartX = (Size.X - Width * SlotCount - Gap * (SlotCount - 1)) * 0.5f;
	++Painter.Layer;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const bool bSelected = Index == SelectedIndex;
		const float X = StartX + Index * (Width + Gap);
		Painter.Opacity = BaseOpacity * (bSelected ? 1.f : Entries[Index].bHasItem ? 0.7f : 0.25f);
		Painter.Box(FVector2f(X, NumberY - 17.f), FVector2f(Width, 3.f), White, bSelected ? WheelStyle::ToBrushColor(Flash(EquippedColor)) : FLinearColor(1.f, 1.f, 1.f, 0.65f));
		Painter.Text(SlotNumber(Index), FVector2f(X + Width * 0.5f, NumberY), 0.5f, 11, FLinearColor::White, "Bold");
		if (!bSelected) { Painter.Text(GetUnselectedAmmoText(Entries[Index].Ammo, true), FVector2f(X + Width * 0.5f, NumberY + 17.f), 0.5f, 9, FLinearColor::White, "Bold"); }
	}
	if (SelectedIndex == INDEX_NONE) { return; }
	const FEntry& Entry = Entries[SelectedIndex];
	float AmmoHeight = 0.f;
	if (bAmmo)
	{
		const bool bGauge = HasAmmoGauge(Entry.Ammo);
		AmmoHeight = bGauge ? 50.f : 36.f;
		Painter.Opacity = HudOpacity;
		const float Empty = GetEmptyEffectAlpha();
		if (Empty > 0.f)
		{
			// 이 디자인에는 칸의 배경이 없어 숫자 뒤에 잠깐 빨간 판을 놓는다.
			const FSlateRoundedBoxBrush Plate(FLinearColor::White, 6.f);
			FLinearColor PlateColor = WheelStyle::ToBrushColor(EmptyFlashColor);
			PlateColor.A *= Empty;
			const FVector2f PlateSize(190.f, 42.f);
			Painter.Box(FVector2f((Size.X - PlateSize.X) * 0.5f, NumberY - (bGauge ? 51.f : 37.f) - PlateSize.Y * 0.5f), PlateSize, &Plate, PlateColor);
			++Painter.Layer;
		}
		PaintAmmoNumber(Painter, Entry.Ammo, FVector2f(Size.X * 0.5f, NumberY - (bGauge ? 51.f : 37.f)), 0.5f, 24);
		const float GaugeWidth = ShowsRounds(Entry.Ammo) ? FMath::Min(330.f, Entry.Ammo.Max * 16.f) : 190.f;
		PaintAmmoGauge(Painter, Entry.Ammo, FVector2f((Size.X - GaugeWidth) * 0.5f, NumberY - 24.f), GaugeWidth);
	}
	Painter.Opacity = BaseOpacity;
	const FVector2f Center(Size.X * 0.5f, NumberY - 87.f - AmmoHeight);
	PaintIcon(Painter, Entry, Center, FVector2f(170.f, 64.f), true);
	PaintBattery(Painter, Entry, Center + FVector2f(-60.f, 36.f), 120.f);
	++Painter.Layer;
	Painter.Text(Entry.Count.IsEmpty() ? Entry.Name : FString::Printf(TEXT("%s  x%s"), *Entry.Name, *Entry.Count), FVector2f(Size.X * 0.5f, NumberY - 35.f - AmmoHeight), 0.5f, 13, FLinearColor::White, "Bold");
}

void UQuickSlotWidget::PaintCornerArc(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Inner = 300.f, Outer = 430.f, Step = 90.f / SlotCount, HalfGap = 0.45f;
	const float Awake = GetAwakeAlpha();
	const float HudOpacity = Painter.Opacity;
	const float BaseOpacity = HudOpacity * FMath::Lerp(IdleOpacity, 1.f, Awake);
	const int32 BaseLayer = Painter.Layer;
	Painter.Center = Size;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const FEntry& Entry = Entries[Index];
		const bool bSelected = Index == SelectedIndex;
		// 1번이 맨 위이고 시계 반대 방향으로 내려간다.
		const float Start = -Step * (Index + 1) + HalfGap, End = -Step * Index - HalfGap;
		const FVector2f Direction = FWheelPainter::Direction((Start + End) * 0.5f);
		const FVector2f Middle = Painter.Center + Direction * (Inner + Outer) * 0.5f;
		Painter.Opacity = BaseOpacity * (Entry.bHasItem ? 1.f : EmptyOpacity);
		Painter.Layer = BaseLayer;
		Painter.Arc(Inner, Outer, Start, End, bSelected ? Flash(HighlightColor) : SlotColor);
		if (bSelected) { Painter.Arc(Outer + 3.f, Outer + 9.f, Start, End, Flash(EquippedColor)); }
		++Painter.Layer;
		const FString AmmoText = bSelected ? FString() : GetUnselectedAmmoText(Entry.Ammo, true);
		PaintIcon(Painter, Entry, Middle - FVector2f(0.f, AmmoText.IsEmpty() ? 0.f : 8.f), FVector2f(76.f, AmmoText.IsEmpty() ? 54.f : 44.f), false);
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), Painter.Center + Direction * (Inner - 16.f), 0.5f, 11, bSelected ? FLinearColor::White : DimText, "Bold");
		Painter.Text(Entry.Count, Middle + FVector2f(36.f, 30.f), 0.5f, 11, FLinearColor::White, "Bold");
		Painter.Text(AmmoText, Middle + FVector2f(0.f, 27.f), 0.5f, 11, FLinearColor::White, "Bold");
		PaintBattery(Painter, Entry, Middle + FVector2f(-30.f, 32.f), 60.f);
	}
	if (SelectedIndex == INDEX_NONE) { return; }

	const FEntry& Entry = Entries[SelectedIndex];
	Painter.Opacity = BaseOpacity * Awake;
	Painter.Text(Entry.Name, Size - FVector2f(30.f, Entry.Ammo.IsValid() ? 98.f : 70.f), 1.f, 17, FLinearColor::White, "Bold");
	Painter.Opacity = HudOpacity;
	PaintAmmoNumber(Painter, Entry.Ammo, Size - FVector2f(30.f, 58.f), 1.f, 30);
	if (!HasAmmoGauge(Entry.Ammo)) { return; }
	// 호의 안쪽을 따라 왼쪽 아래에서 위로 채운다.
	constexpr float GaugeStart = -88.5f, GaugeEnd = -1.5f, GaugeRadius = 258.f;
	const FLinearColor Color = GetAmmoColor(Entry.Ammo);
	if (ShowsRounds(Entry.Ammo))
	{
		const float RoundStep = FMath::Min((GaugeEnd - GaugeStart) / Entry.Ammo.Max, 6.f);
		for (int32 Round = 0; Round < Entry.Ammo.Max; ++Round)
		{
			const float From = GaugeStart + Round * RoundStep;
			Painter.Arc(GaugeRadius - 6.f, GaugeRadius + 6.f, From, From + RoundStep - 0.6f, Round < Entry.Ammo.Current ? Color : Flash(GaugeBackground));
		}
		return;
	}
	Painter.Arc(GaugeRadius - 3.f, GaugeRadius + 3.f, GaugeStart, GaugeEnd, Flash(GaugeBackground));
	if (Entry.Ammo.Current > 0) { Painter.Arc(GaugeRadius - 3.f, GaugeRadius + 3.f, GaugeStart, FMath::Lerp(GaugeStart, GaugeEnd, Entry.Ammo.GetRatio()), Color); }
}
#pragma endregion
