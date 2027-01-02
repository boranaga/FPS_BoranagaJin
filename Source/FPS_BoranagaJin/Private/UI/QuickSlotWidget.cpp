#include "UI/QuickSlotWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Items/FlashlightItem.h"
#include "Items/Item.h"
#include "Items/QuickSlot.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UI/WheelPainter.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	TAutoConsoleVariable<int32> CVarQuickSlotStyle(
		TEXT("fps.QuickSlotStyle"), -1,
		TEXT("퀵슬롯 디자인. 0: 휠 스타일 가로 바, 1: 세로 무기 목록, 2: 미니멀, 3: 모서리 호, -1: WBP_QuickSlot의 Style을 따른다."));

	constexpr int32 ThrowableSlotIndex = 3;
	/** 지금 번호를 강조하지 않은 글자의 색. */
	const FLinearColor DimText(0.44f, 0.48f, 0.54f, 1.f);
	constexpr float EmptyOpacity = 0.45f;

	FString SlotNumber(int32 Index) { return FString::FromInt(Index + 1); }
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
			// 투척 무기는 남은 탄 수, 일반 아이템은 스택 수량을 반환한다.
			const int32 Count = Item->GetItemNum();
			if (Count > 1 || Index == ThrowableSlotIndex) { New.Count = FString::FromInt(Count); }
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
		{ EItemName::ItemName_Pistol, TEXT("Pistol"), TEXT("") }, { EItemName::ItemName_Grenade, TEXT("Grenade"), TEXT("3") },
		{ EItemName::ItemName_FlashLight, TEXT("FlashLight"), TEXT("") }, { EItemName::ItemName_None, TEXT(""), TEXT("") } };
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

float UQuickSlotWidget::GetAwakeAlpha() const
{
	if (!bFadeWhenIdle || IsDesignTime()) { return 1.f; }
	if (IdleFadeTime <= 0.f) { return IdleTime < IdleDelay ? 1.f : 0.f; }
	return 1.f - FMath::Clamp((IdleTime - IdleDelay) / IdleFadeTime, 0.f, 1.f);
}

void UQuickSlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	IdleTime += InDeltaTime;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		Entries[Index].Expand = FMath::FInterpTo(Entries[Index].Expand, Index == SelectedIndex ? 1.f : 0.f, InDeltaTime, 16.f);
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

void UQuickSlotWidget::PaintWheelBar(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Width = 96.f, Height = 68.f, Gap = 6.f, Bottom = 34.f;
	const float Awake = GetAwakeAlpha();
	const float BaseOpacity = Painter.Opacity * FMath::Lerp(IdleOpacity, 1.f, Awake);
	const FVector2f Start((Size.X - Width * SlotCount - Gap * (SlotCount - 1)) * 0.5f, Size.Y - Bottom - Height);
	const int32 BaseLayer = Painter.Layer;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const FEntry& Entry = Entries[Index];
		const bool bSelected = Index == SelectedIndex;
		const FVector2f At = Start + FVector2f(Index * (Width + Gap), 0.f);
		Painter.Opacity = BaseOpacity * (Entry.bHasItem ? 1.f : EmptyOpacity);
		Painter.Layer = BaseLayer;
		const FLinearColor Outline = Painter.Fade(bSelected ? WheelStyle::ToBrushColor(EquippedColor) : FLinearColor(1.f, 1.f, 1.f, 0.11f));
		const FSlateRoundedBoxBrush Brush(FLinearColor::White, 5.f, Outline, bSelected ? 2.f : 1.f);
		Painter.Box(At, FVector2f(Width, Height), &Brush, WheelStyle::ToBrushColor(bSelected ? HighlightColor : SlotColor));
		++Painter.Layer;
		PaintIcon(Painter, Entry, At + FVector2f(Width * 0.5f, Height * 0.5f + 3.f), FVector2f(76.f, 48.f), false);
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), At + FVector2f(7.f, 12.f), 0.f, 10, bSelected ? FLinearColor::White : DimText, "Bold");
		Painter.Text(Entry.Count, At + FVector2f(Width - 7.f, Height - 13.f), 1.f, 11, FLinearColor::White, "Bold");
		PaintBattery(Painter, Entry, At + FVector2f(7.f, Height - 8.f), Width - 14.f);
	}
	// 이름은 흐려지면 사라진다.
	Painter.Opacity = BaseOpacity * Awake;
	if (SelectedIndex != INDEX_NONE) { Painter.Text(Entries[SelectedIndex].Name, FVector2f(Size.X * 0.5f, Start.Y - 20.f), 0.5f, 14, FLinearColor::White, "Bold"); }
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
		const FVector2f Row(FMath::Lerp(170.f, 330.f, Entry.Expand), FMath::Lerp(40.f, 84.f, Entry.Expand) * Shown);
		const FVector2f At(Size.X - Right - Row.X, Y - Row.Y);
		Y -= Row.Y + Gap * Shown;
		const float Middle = At.Y + Row.Y * 0.5f;
		const float End = At.X + Row.X;

		Painter.Opacity = BaseOpacity * Shown * (Entry.bHasItem ? 1.f : EmptyOpacity);
		Painter.Layer = BaseLayer;
		Painter.FadeInBox(At, Row, 0.45f, bSelected ? HighlightColor : SlotColor);
		if (bSelected) { Painter.Box(FVector2f(End - 4.f, At.Y), FVector2f(4.f, Row.Y), FCoreStyle::Get().GetBrush("WhiteBrush"), WheelStyle::ToBrushColor(EquippedColor)); }
		++Painter.Layer;
		const FVector2f IconBox(FMath::Lerp(84.f, 150.f, Entry.Expand), FMath::Lerp(28.f, 60.f, Entry.Expand) * Shown);
		const FVector2f IconCenter(End - 40.f - IconBox.X * 0.5f, Middle);
		PaintIcon(Painter, Entry, IconCenter, IconBox, true, FMath::Lerp(0.72f, 1.f, Entry.Expand));
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), FVector2f(End - 20.f, Middle), 0.5f, bSelected ? 14 : 11, bSelected ? FLinearColor::White : DimText, "Bold");
		if (!Entry.Count.IsEmpty()) { Painter.Text(TEXT("x") + Entry.Count, FVector2f(End - 46.f - IconBox.X, Middle), 1.f, 11, FLinearColor::White, "Bold"); }
		if (bSelected) { Painter.Text(Entry.Name, FVector2f(At.X + 30.f, At.Y + Row.Y - 18.f), 0.f, 13, FLinearColor(1.f, 1.f, 1.f, Entry.Expand), "Bold"); }
		PaintBattery(Painter, Entry, FVector2f(IconCenter.X - IconBox.X * 0.5f, At.Y + Row.Y - 5.f), IconBox.X);
	}
}

void UQuickSlotWidget::PaintMinimal(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Bottom = 30.f, Width = 30.f, Gap = 9.f;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float BaseOpacity = Painter.Opacity * GetAwakeAlpha();
	if (BaseOpacity <= 0.f) { return; }
	const float NumberY = Size.Y - Bottom - 9.f;
	const float StartX = (Size.X - Width * SlotCount - Gap * (SlotCount - 1)) * 0.5f;
	++Painter.Layer;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const bool bSelected = Index == SelectedIndex;
		const float X = StartX + Index * (Width + Gap);
		Painter.Opacity = BaseOpacity * (bSelected ? 1.f : Entries[Index].bHasItem ? 0.7f : 0.25f);
		Painter.Box(FVector2f(X, NumberY - 17.f), FVector2f(Width, 3.f), White, bSelected ? WheelStyle::ToBrushColor(EquippedColor) : FLinearColor(1.f, 1.f, 1.f, 0.65f));
		Painter.Text(SlotNumber(Index), FVector2f(X + Width * 0.5f, NumberY), 0.5f, 11, FLinearColor::White, "Bold");
	}
	if (SelectedIndex == INDEX_NONE) { return; }
	const FEntry& Entry = Entries[SelectedIndex];
	Painter.Opacity = BaseOpacity;
	const FVector2f Center(Size.X * 0.5f, NumberY - 87.f);
	PaintIcon(Painter, Entry, Center, FVector2f(170.f, 64.f), true);
	PaintBattery(Painter, Entry, Center + FVector2f(-60.f, 36.f), 120.f);
	++Painter.Layer;
	Painter.Text(Entry.Count.IsEmpty() ? Entry.Name : FString::Printf(TEXT("%s  x%s"), *Entry.Name, *Entry.Count), FVector2f(Size.X * 0.5f, NumberY - 35.f), 0.5f, 13, FLinearColor::White, "Bold");
}

void UQuickSlotWidget::PaintCornerArc(FWheelPainter& Painter, const FVector2f& Size) const
{
	constexpr float Inner = 300.f, Outer = 430.f, Step = 90.f / SlotCount, HalfGap = 0.45f;
	const float Awake = GetAwakeAlpha();
	const float BaseOpacity = Painter.Opacity * FMath::Lerp(IdleOpacity, 1.f, Awake);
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
		Painter.Arc(Inner, Outer, Start, End, bSelected ? HighlightColor : SlotColor);
		if (bSelected) { Painter.Arc(Outer + 3.f, Outer + 9.f, Start, End, EquippedColor); }
		++Painter.Layer;
		PaintIcon(Painter, Entry, Middle, FVector2f(76.f, 54.f), false);
		++Painter.Layer;
		Painter.Text(SlotNumber(Index), Painter.Center + Direction * (Inner - 16.f), 0.5f, 11, bSelected ? FLinearColor::White : DimText, "Bold");
		Painter.Text(Entry.Count, Middle + FVector2f(36.f, 30.f), 0.5f, 11, FLinearColor::White, "Bold");
		PaintBattery(Painter, Entry, Middle + FVector2f(-30.f, 32.f), 60.f);
	}
	Painter.Opacity = BaseOpacity * Awake;
	if (SelectedIndex != INDEX_NONE) { Painter.Text(Entries[SelectedIndex].Name, Size - FVector2f(30.f, 70.f), 1.f, 17, FLinearColor::White, "Bold"); }
}
#pragma endregion
