#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"

#include "Components/ArrowComponent.h"
#include "Engine/World.h"

AEnemyTacticalPoint::AEnemyTacticalPoint()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	FacingArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("FacingArrow"));
	FacingArrow->SetupAttachment(Root);
	FacingArrow->ArrowColor = FColor(255, 170, 0);
	FacingArrow->ArrowSize = 1.2f;
	FacingArrow->SetHiddenInGame(true);
}

FVector AEnemyTacticalPoint::GetFacingDirection() const
{
	return IsValid(FacingArrow) ? FacingArrow->GetForwardVector().GetSafeNormal2D() : GetActorForwardVector();
}

void AEnemyTacticalPoint::BeginPlay()
{
	Super::BeginPlay();

	if (UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr)
	{
		Tactics->RegisterTacticalPoint(this);
	}
}

void AEnemyTacticalPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr)
	{
		Tactics->UnregisterTacticalPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}
