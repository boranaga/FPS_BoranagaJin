//#include "Misc/AutomationTest.h"
//
//#if WITH_DEV_AUTOMATION_TESTS
//
//#include "ActiveSound.h"
//#include "AudioDevice.h"
//#include "AudioThread.h"
//#include "Blueprint/WidgetTree.h"
//#include "Characters/Enemies/EnemyCombatNoiseSubsystem.h"
//#include "Characters/Player/CharacterPlayer.h"
//#include "Components/AudioComponent.h"
//#include "Components/SkeletalMeshComponent.h"
//#include "Engine/Engine.h"
//#include "Engine/World.h"
//#include "GameFramework/PlayerController.h"
//#include "GameFramework/WorldSettings.h"
//#include "Items/InventorySystemComponent.h"
//#include "Items/ItemPickUp.h"
//#include "Items/Weapons/Weapon.h"
//#include "Items/Weapons/WeaponLightAttachmentItem.h"
//#include "Items/Weapons/WeaponSuppressorAttachmentItem.h"
//#include "NiagaraComponent.h"
//#include "ObjectPoolSubsystem.h"
//#include "SaveSystem/SaveDataTypes.h"
//#include "Tickable.h"
//#include "UI/WeaponAttachmentSlotWidget.h"
//#include "UI/WeaponInventorySlotWidget.h"
//#include "UObject/UObjectGlobals.h"
//#include "UObject/UObjectIterator.h"
//
//namespace WeaponSuppressorTests
//{
//    const TCHAR* Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
//    const TCHAR* Pistol = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C");
//    const TCHAR* Shotgun = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
//    const TCHAR* Light = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_WeaponLight.BP_PickUp_WeaponLight_C");
//    const TCHAR* Suppressor = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Suppressor.BP_PickUp_Suppressor_C");
//    const FName Primary = TEXT("PrimaryWeaponInventory");
//    const FName Secondary = TEXT("SecondaryWeaponInventory");
//
//    // Game code logs errors in its normal flow, so only the checks decide.
//    class FTestBase : public FAutomationTestBase
//    {
//    public:
//        using FAutomationTestBase::FAutomationTestBase;
//        virtual bool SuppressLogErrors() override { return true; }
//        virtual bool SuppressLogWarnings() override { return true; }
//    };
//
//    /** A possessed player in an empty temporary world. */
//    struct FScope
//    {
//        UWorld* World = nullptr;
//        ACharacterPlayer* Player = nullptr;
//        UInventorySystemComponent* Inventory = nullptr;
//
//        FScope()
//        {
//            World = UWorld::CreateWorld(EWorldType::Game, false);
//            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
//            World->InitializeActorsForPlay(FURL());
//            World->BeginPlay();
//            World->GetWorldSettings()->NotifyBeginPlay();
//            Player = SpawnPlayer();
//            APlayerController* Controller = World->SpawnActor<APlayerController>();
//            if (!Player || !Controller) return;
//            Controller->SetAsLocalPlayerController();
//            Controller->Possess(Player);
//            Inventory = Player->GetInventorySystemComponent();
//        }
//
//        ~FScope()
//        {
//            GEngine->DestroyWorldContext(World);
//            World->DestroyWorld(false);
//        }
//
//        ACharacterPlayer* SpawnPlayer() const
//        {
//            FActorSpawnParameters Params;
//            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
//            return World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
//                TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
//        }
//
//        void Tick(float Seconds) const
//        {
//            FlushAsyncLoading(); // Weapon effects and sounds load asynchronously.
//            for (float Time = 0.f; Time < Seconds - 0.001f; Time += 0.05f)
//            {
//                ++GFrameCounter;
//                World->Tick(LEVELTICK_All, 0.05f);
//                FTickableGameObject::TickObjects(nullptr, LEVELTICK_All, false, 0.05f); // Runs the asset load callbacks.
//            }
//        }
//
//        bool Store(const TCHAR* Path) const
//        {
//            AItemPickUp* PickUp = World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
//                LoadClass<AItemPickUp>(nullptr, Path), Player->GetActorLocation(), FRotator::ZeroRotator, true);
//            return PickUp && Inventory->TryStorePickup(PickUp) == EPickupResult::Stored;
//        }
//
//        const TArray<FInventorySlot>& GetBag() const
//        {
//            return *FindFProperty<FArrayProperty>(UInventorySystemComponent::StaticClass(), TEXT("ItemInventory"))->ContainerPtrToValuePtr<TArray<FInventorySlot>>(Inventory);
//        }
//
//        /** Bag index of the first attachment for the slot. None = first empty index. */
//        int32 FindInBag(EWeaponAttachmentSlot Slot) const
//        {
//            return GetBag().IndexOfByPredicate([Slot](const FInventorySlot& Entry)
//            {
//                if (Slot == EWeaponAttachmentSlot::None) return Entry.IsEmpty();
//                const AWeaponAttachmentItem* Item = Cast<AWeaponAttachmentItem>(Entry.GetItem());
//                return Item && Item->GetAttachmentSlotType() == Slot;
//            });
//        }
//
//        bool Attach(FName WeaponInventory, int32 Index, EWeaponAttachmentSlot Slot) const
//        {
//            return Inventory->TryTransferWeaponAttachment(WeaponInventory, Index, Slot, FindInBag(Slot), true);
//        }
//
//        bool Detach(FName WeaponInventory, int32 Index, EWeaponAttachmentSlot Slot) const
//        {
//            return Inventory->TryTransferWeaponAttachment(WeaponInventory, Index, Slot, FindInBag(EWeaponAttachmentSlot::None), false);
//        }
//    };
//
//    FWeaponFireParams* GetFireParams(AWeapon* Weapon)
//    {
//        for (const TCHAR* Name : { TEXT("FireData_L"), TEXT("FireData_R") })
//        {
//            FWeaponFireParams* Params = FindFProperty<FStructProperty>(AWeapon::StaticClass(), Name)->ContainerPtrToValuePtr<FWeaponFireParams>(Weapon);
//            if (Params->ProjectileClass && Params->FireSound && Params->MuzzleFireEffect) return Params;
//        }
//        return nullptr;
//    }
//
//    struct FShot
//    {
//        FEnemyCombatNoiseEvent Noise;
//        TWeakObjectPtr<UAudioComponent> Audio;
//        TWeakObjectPtr<UNiagaraComponent> Flash;
//    };
//
//    /** Fires once and collects what the shot produced. */
//    FShot Fire(const FScope& Scope, AWeapon* Weapon, FWeaponFireParams* Params, int32 NoiseIndex)
//    {
//        TSet<UObject*> Old;
//        for (TObjectIterator<UAudioComponent> It; It; ++It) Old.Add(*It);
//        for (TObjectIterator<UNiagaraComponent> It; It; ++It) Old.Add(*It);
//        const FVector Muzzle = Weapon->GetWeaponMesh()->GetSocketLocation(TEXT("Muzzle"));
//
//        Weapon->FireSingleProjectile(Params);
//
//        FShot Shot;
//        Scope.World->GetSubsystem<UEnemyCombatNoiseSubsystem>()->ResolveNoise(
//            *FString::Printf(TEXT("CN_%04d"), NoiseIndex), Muzzle, Scope.Player, Shot.Noise);
//        for (TObjectIterator<UAudioComponent> It; It; ++It)
//            if (!Old.Contains(*It) && It->Sound == Params->FireSound) Shot.Audio = *It;
//        for (TObjectIterator<UNiagaraComponent> It; It; ++It)
//            if (!Old.Contains(*It) && It->GetAsset() == Params->MuzzleFireEffect) Shot.Flash = *It;
//        return Shot;
//    }
//
//    /** The filter lives in the playing sound, not in the component. 0 = off. */
//    float GetActiveLowPass(const UAudioComponent* Audio)
//    {
//        float Frequency = 0.f;
//        FAudioDevice* Device = Audio->GetAudioDevice();
//        FAudioThread::RunCommandOnAudioThread([&Frequency, Device, ID = Audio->GetAudioComponentID()]
//        {
//            const FActiveSound* Sound = Device ? Device->FindActiveSound(ID) : nullptr;
//            if (Sound && Sound->bEnableLowPassFilter) Frequency = Sound->LowPassFilterFrequency;
//        });
//        FAudioCommandFence Fence;
//        Fence.BeginFence();
//        Fence.Wait();
//        return Frequency;
//    }
//
//    /** Slot types of the attachment boxes in a weapon slot widget. */
//    TArray<EWeaponAttachmentSlot> GetWidgetSlots(const FScope& Scope, const AWeapon* Weapon)
//    {
//        TArray<EWeaponAttachmentSlot> Result;
//        const TSubclassOf<UWeaponInventorySlotWidget> Class = Weapon->GetInventorySlotWidgetOverride();
//        UWeaponInventorySlotWidget* Widget = Class ? CreateWidget<UWeaponInventorySlotWidget>(Scope.World, Class) : nullptr;
//        if (!Widget) return Result;
//        const FEnumProperty* Property = FindFProperty<FEnumProperty>(UWeaponAttachmentSlotWidget::StaticClass(), TEXT("SlotType"));
//        Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
//        {
//            if (Child->IsA<UWeaponAttachmentSlotWidget>()) Result.Add(*Property->ContainerPtrToValuePtr<EWeaponAttachmentSlot>(Child));
//        });
//        Result.Sort();
//        return Result;
//    }
//}
//
//#define SUPPRESSOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, WeaponSuppressorTests::FTestBase, "FPS.WeaponAttachment." Name, \
//    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
//
//SUPPRESSOR_TEST(FSuppressorSlotTest, "SuppressorSlots")
//bool FSuppressorSlotTest::RunTest(const FString& Parameters)
//{
//    using namespace WeaponSuppressorTests;
//    using ESlot = EWeaponAttachmentSlot;
//    FScope Scope;
//    if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
//    for (const TCHAR* Path : { Rifle, Shotgun, Pistol, Light, Suppressor })
//        if (!TestTrue(FString::Printf(TEXT("Stored %s"), Path), Scope.Store(Path))) return false;
//    Scope.Tick(1.f);
//
//    TestFalse(TEXT("Shotgun refuses it"), Scope.Attach(Primary, 1, ESlot::Muzzle));
//    TestFalse(TEXT("It does not fit the light slot"), Scope.Inventory->TryTransferWeaponAttachment(Primary, 0, ESlot::Light, Scope.FindInBag(ESlot::Muzzle), true));
//    TestTrue(TEXT("Still in the bag"), Scope.FindInBag(ESlot::Muzzle) != INDEX_NONE);
//
//    TestTrue(TEXT("Light on the rifle"), Scope.Attach(Primary, 0, ESlot::Light));
//    TestTrue(TEXT("Suppressor on the rifle"), Scope.Attach(Primary, 0, ESlot::Muzzle));
//    TestEqual(TEXT("Left the bag"), Scope.FindInBag(ESlot::Muzzle), static_cast<int32>(INDEX_NONE));
//    TestFalse(TEXT("Nothing to detach from the pistol"), Scope.Detach(Secondary, 0, ESlot::Muzzle));
//    TestTrue(TEXT("Off the rifle"), Scope.Detach(Primary, 0, ESlot::Muzzle));
//    TestTrue(TEXT("Suppressor on the pistol"), Scope.Attach(Secondary, 0, ESlot::Muzzle));
//    TestFalse(TEXT("The pistol has no light slot"), Scope.Inventory->TryTransferWeaponAttachment(Secondary, 0, ESlot::Light, 0, true));
//    return true;
//}
//
//SUPPRESSOR_TEST(FSuppressorShotTest, "SuppressorShot")
//bool FSuppressorShotTest::RunTest(const FString& Parameters)
//{
//    using namespace WeaponSuppressorTests;
//    const TPair<const TCHAR*, FName> Guns[] = { { Rifle, Primary }, { Pistol, Secondary } };
//    for (const auto& [Path, WeaponInventory] : Guns)
//    {
//        FScope Scope;
//        if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
//        TestTrue(TEXT("Gun stored"), Scope.Store(Path));
//        TestTrue(TEXT("Suppressor stored"), Scope.Store(Suppressor));
//        Scope.Tick(3.f);
//        AWeapon* Weapon = Scope.Inventory->GetHeldWeapon();
//        FWeaponFireParams* Params = Weapon ? GetFireParams(Weapon) : nullptr;
//        if (!TestNotNull(FString::Printf(TEXT("Fire data of %s"), Path), Params)) return false;
//
//        const FShot Loud = Fire(Scope, Weapon, Params, 0);
//        TestEqual(TEXT("Loudness"), Loud.Noise.Loudness, 2.f);
//
//        if (!TestTrue(TEXT("Attached"), Scope.Attach(WeaponInventory, 0, EWeaponAttachmentSlot::Muzzle))) return false;
//        const AWeaponSuppressorAttachmentItem* Item = Weapon->GetMountedSuppressor();
//        if (!TestNotNull(TEXT("Mounted"), Item)) return false;
//        const USkeletalMeshComponent* Mesh = Weapon->GetWeaponMesh();
//        const FVector Muzzle = Mesh->GetSocketLocation(TEXT("Muzzle"));
//        const FVector Forward = -Mesh->GetForwardVector(); // Both gun meshes point along -X.
//        const FVector ToTip = Item->GetMuzzleTipLocation() - Muzzle;
//        TestTrue(TEXT("Tip in front of the muzzle"), (ToTip | Forward) > 5.0 && (ToTip | Forward) < 20.0);
//        TestTrue(TEXT("Tip on the barrel axis"), (ToTip - (ToTip | Forward) * Forward).Size() < 1.0);
//
//        const FShot Quiet = Fire(Scope, Weapon, Params, 1);
//        TestEqual(TEXT("Suppressed loudness"), Quiet.Noise.Loudness, 0.5f);
//        TestEqual(TEXT("Same base range"), Quiet.Noise.MaxRange, Loud.Noise.MaxRange);
//        if (TestTrue(TEXT("Suppressed sound"), Quiet.Audio.IsValid()))
//        {
//            TestEqual(TEXT("Volume"), Quiet.Audio->VolumeMultiplier, Item->FireSoundVolumeMultiplier);
//            TestEqual(TEXT("Low pass"), GetActiveLowPass(Quiet.Audio.Get()), Item->FireSoundLowPassFrequency);
//        }
//        if (TestTrue(TEXT("Flash"), Loud.Flash.IsValid() && Quiet.Flash.IsValid()))
//        {
//            TestEqual(TEXT("Full size"), Loud.Flash->GetComponentScale(), FVector::OneVector);
//            TestEqual(TEXT("Small"), Quiet.Flash->GetComponentScale(), FVector(Item->MuzzleFlashScale));
//            TestTrue(TEXT("At the tip"), Quiet.Flash->GetComponentLocation().Equals(Item->GetMuzzleTipLocation(), 0.1));
//        }
//
//        TestTrue(TEXT("Detached"), Scope.Detach(WeaponInventory, 0, EWeaponAttachmentSlot::Muzzle));
//        TestEqual(TEXT("Loud again"), Fire(Scope, Weapon, Params, 2).Noise.Loudness, 2.f);
//    }
//    return true;
//}
//
//SUPPRESSOR_TEST(FSuppressorSaveTest, "SuppressorSurvivesSave")
//bool FSuppressorSaveTest::RunTest(const FString& Parameters)
//{
//    using namespace WeaponSuppressorTests;
//    FScope Scope;
//    if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
//    for (const TCHAR* Path : { Rifle, Light, Suppressor }) TestTrue(TEXT("Stored"), Scope.Store(Path));
//    Scope.Tick(3.f);
//    TestTrue(TEXT("Light"), Scope.Attach(Primary, 0, EWeaponAttachmentSlot::Light));
//    TestTrue(TEXT("Suppressor"), Scope.Attach(Primary, 0, EWeaponAttachmentSlot::Muzzle));
//
//    FPlayerSaveData Data;
//    Scope.Player->WritePlayerSaveData(Data);
//    ACharacterPlayer* Loaded = Scope.SpawnPlayer();
//    Loaded->LoadPlayerSaveData(Data);
//    const AWeapon* Weapon = Loaded->GetInventorySystemComponent()->GetCurrentWeapon();
//    if (!TestNotNull(TEXT("Restored rifle"), Weapon)) return false;
//    TestNotNull(TEXT("Restored suppressor"), Weapon->GetMountedSuppressor());
//    TestNotNull(TEXT("Restored light"), Cast<AWeaponLightAttachmentItem>(Weapon->GetMountedAttachment(EWeaponAttachmentSlot::Light)));
//    return true;
//}
//
//SUPPRESSOR_TEST(FSuppressorWidgetTest, "SuppressorWidgets")
//bool FSuppressorWidgetTest::RunTest(const FString& Parameters)
//{
//    using namespace WeaponSuppressorTests;
//    using ESlot = EWeaponAttachmentSlot;
//    FScope Scope;
//    if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
//    for (const TCHAR* Path : { Rifle, Suppressor }) TestTrue(TEXT("Stored"), Scope.Store(Path));
//    const AWeapon* RifleWeapon = Scope.Inventory->GetCurrentWeapon();
//    if (!TestNotNull(TEXT("Rifle"), RifleWeapon)) return false;
//    TestTrue(TEXT("Rifle boxes"), GetWidgetSlots(Scope, RifleWeapon) == TArray<ESlot>({ ESlot::Light, ESlot::Muzzle }));
//    const AWeapon* PistolDefaults = LoadClass<AWeapon>(nullptr, TEXT("/Game/BORANAGA/Weapons/BP_Weapon_Pistol.BP_Weapon_Pistol_C"))->GetDefaultObject<AWeapon>();
//    TestTrue(TEXT("Pistol boxes"), GetWidgetSlots(Scope, PistolDefaults) == TArray<ESlot>({ ESlot::Muzzle }));
//
//    UInventorySlotWidget* Slot = CreateWidget<UInventorySlotWidget>(Scope.World,
//        LoadClass<UInventorySlotWidget>(nullptr, TEXT("/Game/BORANAGA/UI/WBP_InventorySlot.WBP_InventorySlot_C")));
//    const AItem* Item = Scope.GetBag()[Scope.FindInBag(ESlot::Muzzle)].GetItem();
//    const UTexture2D* Icon = Slot->ResolveItemIcon(*Item);
//    TestTrue(TEXT("Own icon"), Icon && Icon->GetName() == TEXT("SuppressorIMG"));
//    return true;
//}
//
//#undef SUPPRESSOR_TEST
//
//#endif
