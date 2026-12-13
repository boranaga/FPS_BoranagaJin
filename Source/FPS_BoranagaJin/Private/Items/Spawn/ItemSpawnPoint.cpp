#include "Items/Spawn/ItemSpawnPoint.h"
#include "Items/Spawn/ItemSpawnSubsystem.h"
#include "Items/Item.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "EngineUtils.h"
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#endif

#define LOCTEXT_NAMESPACE "ItemSpawnPoint"

AItemSpawnPoint::AItemSpawnPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	SetHidden(true);
	SetActorEnableCollision(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

#if WITH_EDITORONLY_DATA
	// World Partition에서도 맵 전체의 박스를 한 번에 수집할 수 있어야 한다.
	bIsSpatiallyLoaded = false;

	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		SpriteComponent->SetupAttachment(RootComponent);
		SpriteComponent->bIsScreenSizeScaled = true;
	}
	ArrowComponent = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (ArrowComponent)
	{
		ArrowComponent->SetupAttachment(RootComponent);
		ArrowComponent->ArrowSize = 0.5f;
		ArrowComponent->bIsScreenSizeScaled = true;
	}
	LabelComponent = CreateEditorOnlyDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	if (LabelComponent)
	{
		LabelComponent->SetupAttachment(RootComponent);
		LabelComponent->SetRelativeLocation(FVector(0.f, 0.f, 40.f));
		LabelComponent->SetHorizontalAlignment(EHTA_Center);
		LabelComponent->SetWorldSize(16.f);
		LabelComponent->SetHiddenInGame(true);
		LabelComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
#endif
}

void AItemSpawnPoint::BeginPlay()
{
	Super::BeginPlay();
	if (UItemSpawnSubsystem* Subsystem = GetWorld()->GetSubsystem<UItemSpawnSubsystem>()) Subsystem->RegisterSpawnPoint(this);
}

void AItemSpawnPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UItemSpawnSubsystem* Subsystem = World->GetSubsystem<UItemSpawnSubsystem>()) Subsystem->UnregisterSpawnPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}

FTransform AItemSpawnPoint::GetSpawnTransform() const
{
	FTransform Base(GetActorQuat(), GetActorLocation());
	if (bSnapToGround)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ItemSpawnPointGround), false, this);
		const FVector Start = GetActorLocation() + FVector(0.f, 0.f, 10.f);
		const FVector End = GetActorLocation() - FVector(0.f, 0.f, 500.f);
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Hit.bStartPenetrating)
			Base.SetLocation(Hit.ImpactPoint);
	}
	return FTransform(SpawnOffset.GetRotation(), SpawnOffset.GetLocation()) * Base;
}

void AItemSpawnPoint::MarkResolved(TSubclassOf<AItem> ItemClass, bool bGuaranteed)
{
	bResolved = true;
	ResolvedItemClass = ItemClass.Get();
	bResolvedAsGuaranteed = bGuaranteed;
}

void AItemSpawnPoint::ResetResolved()
{
	bResolved = false;
	ResolvedItemClass.Reset();
	bResolvedAsGuaranteed = false;
}

void AItemSpawnPoint::PostActorCreated()
{
	Super::PostActorCreated();
	if (!IsTemplate() && !InstanceID.IsValid()) InstanceID = FGuid::NewGuid();
}

void AItemSpawnPoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITORONLY_DATA
	if (LabelComponent)
	{
		LabelComponent->SetText(FText::FromString(CategoryClass ? CategoryClass->GetName() : TEXT("Random Item")));
		LabelComponent->SetTextRenderColor(CategoryClass ? FColor::Orange : FColor::Cyan);
	}
#endif
}

#if WITH_EDITOR
void AItemSpawnPoint::PostEditImport()
{
	Super::PostEditImport();
	if (!IsTemplate()) InstanceID = FGuid::NewGuid();
}

void AItemSpawnPoint::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	if (DuplicateMode == EDuplicateMode::Normal && !IsTemplate()) InstanceID = FGuid::NewGuid();
}

void AItemSpawnPoint::CheckForErrors()
{
	Super::CheckForErrors();
	const auto Report = [this](const FText& Message)
	{
		FMessageLog(TEXT("MapCheck")).Warning()
			->AddToken(FUObjectToken::Create(this))
			->AddToken(FTextToken::Create(Message));
	};

	if (!InstanceID.IsValid()) Report(LOCTEXT("InvalidID", "InstanceID가 없어 생성 상태를 저장할 수 없습니다. 박스를 다시 배치하세요."));

	TArray<AItemSpawnPoint*> Points;
	for (TActorIterator<AItemSpawnPoint> It(GetWorld()); It; ++It)
	{
		Points.Add(*It);
		if (*It != this && InstanceID.IsValid() && It->InstanceID == InstanceID)
			Report(LOCTEXT("DuplicateID", "다른 생성 박스와 InstanceID가 같아 생성 상태를 저장할 수 없습니다. 박스를 다시 배치하세요."));
	}

	// 맵 전체 검사는 첫 번째 박스에서 한 번만 실행한다.
	if (Points.IsEmpty() || Points[0] != this) return;
	TArray<FText> Problems;
	UItemSpawnSubsystem::ValidateSpawnPoints(*GetWorld(), Points, Problems);
	for (const FText& Problem : Problems) Report(Problem);
}
#endif

#undef LOCTEXT_NAMESPACE
