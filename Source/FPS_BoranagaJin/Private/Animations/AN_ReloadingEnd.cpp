


#include "Animations/AN_ReloadingEnd.h"
#include "Items/Weapons/WeaponInterface.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Weapons/Weapon.h"
#include "Characters/Player/CharacterPlayer.h"

namespace
{
	void TryCallReloadingEnd(UObject* Object)
	{
		if (!Object) return;
		IWeaponInterface* WeaponInterface = Cast<IWeaponInterface>(Object);
		if (WeaponInterface) { WeaponInterface->ReloadingEnd(); }
	}
}

void UAN_ReloadingEnd::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!MeshComp) return;

	AActor* Owner = MeshComp->GetOwner();
	TryCallReloadingEnd(Owner);

	ACharacterPlayer* Player = Cast<ACharacterPlayer>(Owner);
	if (!Player) return;

	UInventorySystemComponent* WeaponSystem = Player->GetInventorySystemComponent();
	if (!WeaponSystem) return;

	// 손에 들고 있지 않은 마지막 무기에는 전달하지 않는다.
	TryCallReloadingEnd(WeaponSystem->GetCurrentItem());
}