#include "UI/ThrowableWeaponInventoryWidget.h"

#include "Algo/Count.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Data/ItemData.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Items/InventorySlot.h"
#include "Items/Item.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "UI/InventorySlotWidget.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "ThrowableWeaponWheel"

/** 휠을 그리는 데 필요한 도형과 글자. 좌표는 위젯의 로컬 좌표다. */
struct FThrowableWheelPainter
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	int32 Layer;
	float Opacity;
	FVector2f Center;

	FLinearColor Fade(FLinearColor Color) const
	{
		Color.A *= Opacity;
		return Color;
	}

	static FVector2f Direction(float Degrees)
	{
		// 0도가 위쪽이고 시계 방향으로 늘어난다.
		const float Radians = FMath::DegreesToRadians(Degrees);
		return FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians));
	}

	/** 안쪽과 바깥쪽 가장자리를 화면의 한 픽셀만큼 흐리게 해서 계단 모양이 보이지 않게 한다. */
	void Arc(float Inner, float Outer, float Start, float End, const FLinearColor& Color) const
	{
		const float Edge = 1.f / FMath::Max(Geometry.GetAccumulatedLayoutTransform().GetScale(), KINDA_SMALL_NUMBER);
		const float Radii[4] = { FMath::Max(Inner - Edge, 0.f), Inner, Outer, Outer + Edge };
		const FColor Solid = Fade(Color).ToFColor(false);
		const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt((End - Start) / 2.f));

		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve((Steps + 1) * 4);
		Indices.Reserve(Steps * 18);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector2f Dir = Direction(FMath::Lerp(Start, End, static_cast<float>(Step) / Steps));
			for (int32 Ring = 0; Ring < 4; ++Ring)
			{
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
					Center + Dir * Radii[Ring], FVector2f(0.5f, 0.5f), Ring == 0 || Ring == 3 ? Clear : Solid));
			}
			if (Step == Steps) { break; }
			for (int32 Ring = 0; Ring < 3; ++Ring)
			{
				const SlateIndex A = Step * 4 + Ring;
				for (const SlateIndex Index : { A, SlateIndex(A + 1), SlateIndex(A + 4), SlateIndex(A + 4), SlateIndex(A + 1), SlateIndex(A + 5) })
				{
					Indices.Add(Index);
				}
			}
		}
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}

	void Line(const FVector2f& From, const FVector2f& To, const FLinearColor& Color, float Thickness) const
	{
		FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{ From, To }, ESlateDrawEffect::None, Fade(Color), true, Thickness);
	}

	void Box(const FVector2f& Position, const FVector2f& Size, const FSlateBrush* Brush, const FLinearColor& Color) const
	{
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Brush, ESlateDrawEffect::None, Fade(Color));
	}

	/** AlignX: 0이면 X가 왼쪽 끝, 0.5면 가운데, 1이면 오른쪽 끝. Y는 글자의 세로 가운데다. */
	void Text(const FString& String, const FVector2f& Position, float AlignX, int32 Size, const FLinearColor& Color, const ANSICHAR* Typeface = "Regular") const
	{
		if (String.IsEmpty()) { return; }
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		const FVector2f Extent(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, Font));
		const FVector2f At = Position - FVector2f(Extent.X * AlignX, Extent.Y * 0.5f);
		// 밝은 배경에서도 읽히도록 그림자를 먼저 그린다.
		const TPair<float, FLinearColor> Passes[] = { { 1.5f, FLinearColor(0.f, 0.f, 0.f, 0.7f * Color.A) }, { 0.f, Color } };
		for (const TPair<float, FLinearColor>& Pass : Passes)
		{
			FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2f(Pass.Key, Pass.Key))),
				String, Font, ESlateDrawEffect::None, Fade(Pass.Value));
		}
	}
};

UThrowableWeaponInventoryWidget::UThrowableWeaponInventoryWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// DT_Item의 수류탄과 연막탄 그림은 흰 배경이나 워터마크가 있어 휠에서 쓰기 어렵다.
	static ConstructorHelpers::FObjectFinder<UTexture2D> GrenadeIcon(TEXT("/Game/BORANAGA/UI/GrenadeWheelImg.GrenadeWheelImg"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmokeIcon(TEXT("/Game/BORANAGA/UI/SmokeGrenadeWheelImg.SmokeGrenadeWheelImg"));
	const auto Add = [this](const TCHAR* ItemID, const FText& Description, UTexture2D* Icon = nullptr)
	{
		FThrowableWheelWeapon& Weapon = SectorLayout.AddDefaulted_GetRef().Weapons.AddDefaulted_GetRef();
		Weapon.ItemID = ItemID;
		Weapon.Description = Description;
		Weapon.Icon = Icon;
	};
	Add(TEXT("Grenade"), LOCTEXT("Grenade", "폭발로 넓은 범위에\n피해를 준다"), GrenadeIcon.Object);
	Add(TEXT("Flashbang"), LOCTEXT("Flashbang", "강한 빛으로 적의 시야를\n빼앗고 멈추게 한다"));
	Add(TEXT("SmokeGrenade"), LOCTEXT("SmokeGrenade", "연기로 적의 시야를\n가린다"), SmokeIcon.Object);
	Add(TEXT("Molotov"), LOCTEXT("Molotov", "깨진 자리에 불을 질러\n계속 피해를 준다"));
	Add(TEXT("Flare"), LOCTEXT("Flare", "타는 동안 주위를 밝히고\n적의 접근을 막는다"));
	Add(TEXT("ChemLight"), LOCTEXT("ChemLight", "길을 표시하는 약한 빛\n다시 주울 수 있다"));
}

bool UThrowableWeaponInventoryWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	if (IsDesignTime() || !WidgetTree) { return true; }
	// WBP에 남아 있는 이전 격자 레이아웃 대신 배경만 둔다. 나머지는 NativePaint가 그린다.
	BackgroundBlur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	BackgroundBlur->SetVisibility(ESlateVisibility::HitTestInvisible);
	BackgroundBlur->SetBlurStrength(0.f);
	WidgetTree->RootWidget = BackgroundBlur;
	return true;
}

void UThrowableWeaponInventoryWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	SetUIType(EUIType::ThrowableWeaponInventory);
}

#pragma region Inventory
void UThrowableWeaponInventoryWidget::CreateInventorySlots(int32 InventorySlotCount)
{
	Owned.Reset();
	RebuildSectors();
}

void UThrowableWeaponInventoryWidget::UpdateInventorySlots(const TArray<FInventorySlot>& Inventory)
{
	Owned.Reset();
	for (int32 Index = 0; Index < Inventory.Num(); ++Index)
	{
		const FInventorySlot& InventorySlot = Inventory[Index];
		if (InventorySlot.IsEmpty()) { continue; }
		FOwnedWeapon& Weapon = Owned.AddDefaulted_GetRef();
		Weapon.ItemID = InventorySlot.ItemID;
		Weapon.SlotIndex = Index;
		Weapon.Count = InventorySlot.Count();
		Weapon.Item = InventorySlot.GetItem();
	}
	RebuildSectors();
}

void UThrowableWeaponInventoryWidget::RebuildSectors()
{
	Sectors.Reset();
	TSet<FName> Placed;
	for (const FThrowableWheelSector& Layout : SectorLayout)
	{
		Sectors.AddDefaulted_GetRef().Weapons = Layout.Weapons;
		for (const FThrowableWheelWeapon& Weapon : Layout.Weapons) { Placed.Add(Weapon.ItemID); }
	}
	for (const FOwnedWeapon& Weapon : Owned)
	{
		if (Placed.Contains(Weapon.ItemID)) { continue; }
		Placed.Add(Weapon.ItemID);
		Sectors.AddDefaulted_GetRef().Weapons.AddDefaulted_GetRef().ItemID = Weapon.ItemID;
	}
	for (int32 Index = 0; Index < Sectors.Num(); ++Index)
	{
		FSector& Sector = Sectors[Index];
		const FName* Last = LastShown.Find(Index);
		const int32 LastIndex = Last ? Sector.Weapons.IndexOfByPredicate([Last](const FThrowableWheelWeapon& Weapon) { return Weapon.ItemID == *Last; }) : INDEX_NONE;
		const int32 FirstOwned = Sector.Weapons.IndexOfByPredicate([this](const FThrowableWheelWeapon& Weapon) { return FindOwned(Weapon.ItemID) != nullptr; });
		// 마지막으로 보여준 무기를 다 썼으면 가지고 있는 다른 무기를 보여준다.
		const bool bKeepLast = LastIndex != INDEX_NONE && (FirstOwned == INDEX_NONE || FindOwned(*Last));
		Sector.Shown = FMath::Max(bKeepLast ? LastIndex : FirstOwned, 0);
	}
	if (!Sectors.IsValidIndex(HighlightedSector)) { HighlightedSector = INDEX_NONE; }
	LoadIcons();
}

void UThrowableWeaponInventoryWidget::LoadIcons()
{
	const UInventorySlotWidget* SlotDefault = InventorySlotWidgetClass ? InventorySlotWidgetClass.GetDefaultObject() : nullptr;
	const UDataTable* Table = SlotDefault ? SlotDefault->ItemDataTable.LoadSynchronous() : nullptr;
	for (const FSector& Sector : Sectors)
	{
		for (const FThrowableWheelWeapon& Weapon : Sector.Weapons)
		{
			if (IconBrushes.Contains(Weapon.ItemID)) { continue; }
			UTexture2D* Texture = Weapon.Icon;
			if (!Texture && Table)
			{
				const FItemData* Row = Table->FindRow<FItemData>(Weapon.ItemID, TEXT("ThrowableWeaponWheel"), false);
				Texture = Row ? Row->ItemImage : nullptr;
			}
			FSlateBrush& Brush = IconBrushes.Add(Weapon.ItemID);
			Brush.DrawAs = Texture ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
			Brush.SetResourceObject(Texture);
		}
	}
}

const UThrowableWeaponInventoryWidget::FOwnedWeapon* UThrowableWeaponInventoryWidget::FindOwned(FName ItemID) const
{
	return Owned.FindByPredicate([ItemID](const FOwnedWeapon& Weapon) { return Weapon.ItemID == ItemID; });
}

const FThrowableWheelWeapon* UThrowableWeaponInventoryWidget::GetShownWeapon(int32 SectorIndex) const
{
	if (!Sectors.IsValidIndex(SectorIndex)) { return nullptr; }
	const FSector& Sector = Sectors[SectorIndex];
	return Sector.Weapons.IsValidIndex(Sector.Shown) ? &Sector.Weapons[Sector.Shown] : nullptr;
}

int32 UThrowableWeaponInventoryWidget::CountOwned(const FSector& Sector) const
{
	return Algo::CountIf(Sector.Weapons, [this](const FThrowableWheelWeapon& Weapon) { return FindOwned(Weapon.ItemID) != nullptr; });
}

FText UThrowableWeaponInventoryWidget::GetWeaponName(FName ItemID) const
{
	const FOwnedWeapon* Weapon = FindOwned(ItemID);
	if (const AItem* Item = Weapon ? Weapon->Item.Get() : nullptr) { return Item->GetItemDisplayName(); }
	return FText::FromName(ItemID);
}

#pragma endregion

#pragma region Selection
void UThrowableWeaponInventoryWidget::BeginSelection(const AItem* SelectedItem, bool bInUseCursor)
{
	bUseCursor = bInUseCursor;
	CenterCursorFrames = bUseCursor ? 2 : 0;
	LastCursorOffset = FVector2D::ZeroVector;
	EquippedItem = SelectedItem;
	PointerOffset = FVector2D::ZeroVector;
	OpenTime = 0.f;
	HighlightedSector = INDEX_NONE;
	RestartInfoFade();
	if (BackgroundBlur) { BackgroundBlur->SetBlurStrength(0.f); }

	const FOwnedWeapon* Selected = SelectedItem ? Owned.FindByPredicate([SelectedItem](const FOwnedWeapon& Weapon) { return Weapon.Item == SelectedItem; }) : nullptr;
	if (!Selected) { return; }
	for (int32 Index = 0; Index < Sectors.Num(); ++Index)
	{
		const int32 WeaponIndex = Sectors[Index].Weapons.IndexOfByPredicate([Selected](const FThrowableWheelWeapon& Weapon) { return Weapon.ItemID == Selected->ItemID; });
		if (WeaponIndex == INDEX_NONE) { continue; }
		Sectors[Index].Shown = WeaponIndex;
		LastShown.Add(Index, Selected->ItemID);
		HighlightedSector = Index;
		return;
	}
}

void UThrowableWeaponInventoryWidget::ConfirmSelection()
{
	const FThrowableWheelWeapon* Shown = GetShownWeapon(HighlightedSector);
	const FOwnedWeapon* Weapon = Shown ? FindOwned(Shown->ItemID) : nullptr;
	if (!Weapon || (Weapon->Item.IsValid() && Weapon->Item == EquippedItem)) { return; }
	RequestEquipSlot(Weapon->SlotIndex);
}

void UThrowableWeaponInventoryWidget::CancelSelection()
{
	// 커서가 칸 위에 남아 있으면 바로 다시 선택되므로 가운데로 옮긴다.
	CenterCursorFrames = bUseCursor ? 1 : 0;
	PointerOffset = FVector2D::ZeroVector;
	SetHighlightedSector(INDEX_NONE);
}

int32 UThrowableWeaponInventoryWidget::DirectionToSector(const FVector2D& Direction, int32 SectorCount)
{
	if (SectorCount <= 0 || Direction.IsNearlyZero()) { return INDEX_NONE; }
	const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(Direction.X, Direction.Y));
	return (FMath::RoundToInt32(Degrees * SectorCount / 360.0) + SectorCount) % SectorCount;
}

void UThrowableWeaponInventoryWidget::AddPointerInput(const FVector2D& Delta)
{
	if (Delta.IsZero()) { return; }
	PointerOffset = (PointerOffset + Delta).GetClampedToMaxSize(FMath::Max(PointerRadius, PointerDeadZone));
	if (PointerOffset.Size() >= PointerDeadZone) { SetHighlightedSector(DirectionToSector(PointerOffset, Sectors.Num())); }
}

void UThrowableWeaponInventoryWidget::SetCursorOffset(const FVector2D& Offset)
{
	if (Offset.Equals(LastCursorOffset, 0.5)) { return; }
	LastCursorOffset = Offset;
	if (Offset.Size() >= InnerRadius) { SetHighlightedSector(DirectionToSector(Offset, Sectors.Num())); }
}

void UThrowableWeaponInventoryWidget::ReadCursor(const FGeometry& MyGeometry)
{
	const FVector2D Center = MyGeometry.GetLocalSize() * 0.5;
	if (CenterCursorFrames > 0)
	{
		--CenterCursorFrames;
		FSlateApplication::Get().SetCursorPos(MyGeometry.LocalToAbsolute(Center));
		LastCursorOffset = FVector2D::ZeroVector;
		return;
	}
	const FVector2D Offset = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()) - Center;
	SetCursorOffset(FVector2D(Offset.X, -Offset.Y));
}

void UThrowableWeaponInventoryWidget::SetHighlightedSector(int32 SectorIndex)
{
	if (HighlightedSector == SectorIndex) { return; }
	HighlightedSector = SectorIndex;
	RestartInfoFade();
	if (SectorIndex != INDEX_NONE) { PlayUISound(ESoundID::UI_Hover); }
}

void UThrowableWeaponInventoryWidget::CycleWeapon(int32 Direction)
{
	if (Direction == 0 || !Sectors.IsValidIndex(HighlightedSector)) { return; }
	FSector& Sector = Sectors[HighlightedSector];
	const int32 Count = Sector.Weapons.Num();
	for (int32 Step = 1; Step < Count; ++Step)
	{
		const int32 Next = ((Sector.Shown + FMath::Sign(Direction) * Step) % Count + Count) % Count;
		if (!FindOwned(Sector.Weapons[Next].ItemID)) { continue; }
		Sector.Shown = Next;
		LastShown.Add(HighlightedSector, Sector.Weapons[Next].ItemID);
		RestartInfoFade();
		PlayUISound(ESoundID::UI_Hover);
		return;
	}
}

int32 UThrowableWeaponInventoryWidget::GetHighlightedSlotIndex() const
{
	const FOwnedWeapon* Weapon = FindOwned(GetHighlightedItemID());
	return Weapon ? Weapon->SlotIndex : INDEX_NONE;
}

FName UThrowableWeaponInventoryWidget::GetHighlightedItemID() const
{
	const FThrowableWheelWeapon* Weapon = GetShownWeapon(HighlightedSector);
	return Weapon ? Weapon->ItemID : NAME_None;
}

void UThrowableWeaponInventoryWidget::RequestEquipSlot(int32 SlotIndex)
{
	if (SlotIndex == INDEX_NONE) { return; }
	OnThrowableWeaponEquipRequested.Broadcast(SlotIndex);
}
#pragma endregion

void UThrowableWeaponInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (bUseCursor) { ReadCursor(MyGeometry); }
	const APlayerController* PlayerController = GetOwningPlayer();
	if (const UPlayerInput* Input = PlayerController ? PlayerController->PlayerInput : nullptr)
	{
		// 커서를 쓰지 않을 때는 게임 화면이 마우스를 잡고 있으므로 이동량을 읽는다. 마우스 감도와 상하 반전 설정은 적용되지 않는다.
		if (!bUseCursor) { AddPointerInput(FVector2D(Input->GetRawKeyValue(EKeys::MouseX), Input->GetRawKeyValue(EKeys::MouseY))); }
		if (Input->WasJustPressed(EKeys::MouseScrollUp)) { CycleWeapon(-1); }
		if (Input->WasJustPressed(EKeys::MouseScrollDown)) { CycleWeapon(1); }
		if (Input->WasJustPressed(EKeys::RightMouseButton)) { CancelSelection(); }
	}

	OpenTime += InDeltaTime;
	InfoTime += InDeltaTime;
	if (BackgroundBlur)
	{
		const float Alpha = BackgroundFadeTime > 0.f ? FMath::Clamp(OpenTime / BackgroundFadeTime, 0.f, 1.f) : 1.f;
		BackgroundBlur->SetBlurStrength(BackgroundBlurStrength * Alpha);
	}

	Invalidate(EInvalidateWidgetReason::Paint);
}

#pragma region Paint
int32 UThrowableWeaponInventoryWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (IsDesignTime()) { return LayerId; }

	const FVector2f Size(AllottedGeometry.GetLocalSize());
	FThrowableWheelPainter Painter{ AllottedGeometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A, Size * 0.5f };
	const float Alpha = BackgroundFadeTime > 0.f ? FMath::Clamp(OpenTime / BackgroundFadeTime, 0.f, 1.f) : 1.f;
	Painter.Box(FVector2f::ZeroVector, Size, FCoreStyle::Get().GetBrush("WhiteBrush"), FLinearColor(0.f, 0.f, 0.f, BackgroundDarkness * Alpha));
	PaintWheel(Painter);
	PaintInfo(Painter);
	return Painter.Layer;
}

void UThrowableWeaponInventoryWidget::PaintWheel(FThrowableWheelPainter& Painter) const
{
	if (Sectors.IsEmpty()) { return; }
	const float Step = 360.f / Sectors.Num();
	++Painter.Layer;
	Painter.Arc(InnerRadius, OuterRadius, 0.f, 360.f, RingColor);
	++Painter.Layer;
	if (HighlightedSector != INDEX_NONE)
	{
		FLinearColor Color = HighlightColor;
		// 없는 무기는 고를 수 없으므로 약하게 표시한다.
		if (GetHighlightedSlotIndex() == INDEX_NONE) { Color = FLinearColor(1.f, 1.f, 1.f, 0.06f); }
		Painter.Arc(InnerRadius, OuterRadius, (HighlightedSector - 0.5f) * Step, (HighlightedSector + 0.5f) * Step, Color);
	}
	++Painter.Layer;
	for (int32 Index = 0; Index < Sectors.Num() && Sectors.Num() > 1; ++Index)
	{
		const FVector2f Direction = FThrowableWheelPainter::Direction((Index + 0.5f) * Step);
		Painter.Line(Painter.Center + Direction * InnerRadius, Painter.Center + Direction * OuterRadius, DividerColor, 1.5f);
	}
	++Painter.Layer;
	for (int32 Index = 0; Index < Sectors.Num(); ++Index)
	{
		const FThrowableWheelWeapon* Shown = GetShownWeapon(Index);
		if (!Shown) { continue; }
		const FOwnedWeapon* Weapon = FindOwned(Shown->ItemID);
		if (Weapon && Weapon->Item.IsValid() && Weapon->Item == EquippedItem)
		{
			Painter.Arc(OuterRadius + 4.f, OuterRadius + 12.f, (Index - 0.5f) * Step + 0.5f, (Index + 0.5f) * Step - 0.5f, EquippedColor);
		}
		const FVector2f Middle = Painter.Center + FThrowableWheelPainter::Direction(Index * Step) * (InnerRadius + OuterRadius) * 0.5f;
		if (const FSlateBrush* Icon = IconBrushes.Find(Shown->ItemID); Icon && Icon->DrawAs != ESlateBrushDrawType::NoDrawType)
		{
			const FVector2f Extent(IconSize, IconSize);
			Painter.Box(Middle - Extent * 0.5f - FVector2f(0.f, 10.f), Extent, Icon, FLinearColor(1.f, 1.f, 1.f, Weapon ? 1.f : 0.25f));
		}
		if (Weapon) { Painter.Text(FString::FromInt(Weapon->Count), Middle + FVector2f(0.f, IconSize * 0.5f + 4.f), 0.5f, 15, FLinearColor::White, "Bold"); }
	}
}

void UThrowableWeaponInventoryWidget::PaintInfo(FThrowableWheelPainter& Painter) const
{
	const FThrowableWheelWeapon* Shown = GetShownWeapon(HighlightedSector);
	if (!Shown) { return; }
	++Painter.Layer;
	const bool bOwned = FindOwned(Shown->ItemID) != nullptr;
	const FVector2f Center = Painter.Center;
	Painter.Text(GetWeaponName(Shown->ItemID).ToString(), Center + FVector2f(0.f, -46.f), 0.5f, 20, bOwned ? FLinearColor::White : FLinearColor(1.f, 1.f, 1.f, 0.45f), "Bold");
	if (!bOwned)
	{
		Painter.Text(LOCTEXT("NotOwned", "보유하지 않음").ToString(), Center + FVector2f(0.f, 24.f), 0.5f, 13, FLinearColor(1.f, 1.f, 1.f, 0.45f));
		return;
	}

	const FSector& Sector = Sectors[HighlightedSector];
	if (const int32 Total = CountOwned(Sector); Total > 1)
	{
		int32 Position = 0;
		for (int32 Index = 0; Index <= Sector.Shown; ++Index) { Position += FindOwned(Sector.Weapons[Index].ItemID) ? 1 : 0; }
		Painter.Text(FString::Printf(TEXT("%d / %d"), Position, Total), Center + FVector2f(0.f, -12.f), 0.5f, 14, FLinearColor::White);
		Painter.Text(TEXT("<"), Center + FVector2f(-42.f, -12.f), 0.5f, 16, EquippedColor, "Bold");
		Painter.Text(TEXT(">"), Center + FVector2f(42.f, -12.f), 0.5f, 16, EquippedColor, "Bold");
	}

	// 칸을 빠르게 지나갈 때는 설명이 나오지 않는다.
	const float Alpha = FMath::Clamp((InfoTime - 0.1f) / 0.1f, 0.f, 1.f);
	TArray<FString> Lines;
	Shown->Description.ToString().ParseIntoArrayLines(Lines);
	for (int32 Index = 0; Index < Lines.Num() && Alpha > 0.f; ++Index)
	{
		Painter.Text(Lines[Index], Center + FVector2f(0.f, 24.f + Index * 24.f), 0.5f, 13, FLinearColor(0.85f, 0.85f, 0.85f, Alpha));
	}
}

#pragma endregion

#undef LOCTEXT_NAMESPACE
