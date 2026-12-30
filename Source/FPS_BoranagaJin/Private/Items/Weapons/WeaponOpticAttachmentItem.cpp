#include "Items/Weapons/WeaponOpticAttachmentItem.h"

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Items/NightVisionCameraModifier.h"
#include "Items/Weapons/Weapon.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // The picture appears while the weapon is raised, not already at the hip.
    constexpr float ImageStartAlpha = 0.05f;
    constexpr float ImageFullAlpha = 0.6f;
}

AWeaponOpticAttachmentItem::AWeaponOpticAttachmentItem()
{
    SlotType = EWeaponAttachmentSlot::Optic;
    ItemID = TEXT("RedDotSight");
    Rarity = EItemRarity::Uncommon;

    // After the camera update, so the picture belongs to the same frame as the view.
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    ImageCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("ImageCapture"));
    ImageCapture->SetupAttachment(AttachmentMesh);
    ImageCapture->SetUsingAbsoluteLocation(true);
    ImageCapture->SetUsingAbsoluteRotation(true);
    ImageCapture->SetUsingAbsoluteScale(true);
    ImageCapture->bCaptureEveryFrame = false;
    ImageCapture->bCaptureOnMovement = false;

    // Linear light at a fixed exposure: the lens is part of the view, and the view applies its own exposure,
    // color grading and night vision to it.
    ImageCapture->CaptureSource = SCS_FinalColorHDR;
    FPostProcessSettings& Post = ImageCapture->PostProcessSettings;
    Post.bOverride_AutoExposureMethod = true;
    Post.AutoExposureMethod = AEM_Manual;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Post.AutoExposureApplyPhysicalCameraExposure = false;
    Post.bOverride_AutoExposureBias = true;
    Post.AutoExposureBias = 0.f;
}

FTransform AWeaponOpticAttachmentItem::GetSightTransform() const
{
    const FTransform& Mesh = AttachmentMesh->GetComponentTransform();
    return FTransform(Mesh.GetRotation(), Mesh.TransformPosition(SightOffset));
}

float AWeaponOpticAttachmentItem::GetImageFOV(float LensRadius, float EyeDistance, float Magnification)
{
    const float LensTangent = FMath::Max(LensRadius, 0.01f) / FMath::Max(EyeDistance, 0.01f);
    return FMath::RadiansToDegrees(2.f * FMath::Atan(LensTangent / FMath::Max(Magnification, 1.f)));
}

void AWeaponOpticAttachmentItem::OnMountPresentationChanged()
{
    const bool bNeedsTick = IsMagnified() && IsValid(GetMountedWeapon());
    SetActorTickEnabled(bNeedsTick);
    if (!bNeedsTick) StopImage();
}

float AWeaponOpticAttachmentItem::GetAimAlpha(ACharacterPlayer*& OutPlayer) const
{
    const AWeapon* Weapon = GetMountedWeapon();
    OutPlayer = IsValid(Weapon) ? Cast<ACharacterPlayer>(Weapon->GetAttachParentActor()) : nullptr;
    const UInventorySystemComponent* Inventory = OutPlayer ? OutPlayer->GetInventorySystemComponent() : nullptr;
    if (!Inventory || Weapon->IsHidden() || Inventory->GetHeldWeapon() != Weapon || !OutPlayer->GetArmMesh()) return 0.f;
    const UPlayerCharacterAnimInstance* Anim = Cast<UPlayerCharacterAnimInstance>(OutPlayer->GetArmMesh()->GetAnimInstance());
    return Anim ? Anim->GetAdsAlpha() : 0.f;
}

void AWeaponOpticAttachmentItem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    ACharacterPlayer* Player = nullptr;
    const float AimAlpha = GetAimAlpha(Player);
    const UCameraComponent* Camera = Player ? Player->GetCameraComponent() : nullptr;
    if (AimAlpha < ImageStartAlpha || !Camera)
    {
        StopImage();
        return;
    }
    if (!bShowingImage) StartImage(*Player);
    if (!bShowingImage) return;

    // Projectiles start here too, so the centre of the reticle is where they go, also while the weapon sways.
    ImageCapture->SetWorldLocationAndRotation(Camera->GetComponentLocation(), Camera->GetComponentQuat());

    const APlayerController* Controller = Cast<APlayerController>(Player->GetController());
    APlayerCameraManager* CameraManager = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
    const UNightVisionCameraModifier* NightVision = CameraManager
        ? Cast<UNightVisionCameraModifier>(CameraManager->FindCameraModifierByClass(UNightVisionCameraModifier::StaticClass())) : nullptr;
    static_assert(UNightVisionCameraModifier::InfraredViewChannelMask == 1 << 1);
    const bool bNightVision = NightVision && NightVision->IsOn();
    ImageCapture->ViewLightingChannels.bViewChannel1 = bNightVision;
    // A lit reticle disappears in the bright green picture, a black one does not.
    LensInstance->SetScalarParameterValue(TEXT("ReticleLight"), bNightVision ? 0.f : 1.f);

    LensInstance->SetScalarParameterValue(TEXT("ImageAmount"), FMath::SmoothStep(ImageStartAlpha, ImageFullAlpha, AimAlpha));
}

int32 AWeaponOpticAttachmentItem::GetImageSize(const ACharacterPlayer& Player) const
{
    int32 ViewWidth = 0, ViewHeight = 0;
    if (const APlayerController* Controller = Cast<APlayerController>(Player.GetController())) Controller->GetViewportSize(ViewWidth, ViewHeight);
    if (ViewWidth <= 0) return MaxImageSize;

    const float ViewTangent = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Player.GetCameraComponent()->FieldOfView, 5.f, 170.f) * 0.5f));
    const float LensTangent = LensRadius * AttachmentMesh->GetComponentScale().GetAbsMax() / FMath::Max(EyeDistance, 1.f);
    return FMath::Clamp(FMath::CeilToInt32(ViewWidth * LensTangent / ViewTangent), 128, FMath::Max(MaxImageSize, 128));
}

void AWeaponOpticAttachmentItem::StartImage(const ACharacterPlayer& Player)
{
    if (!LensMaterial) return;
    if (!LensInstance) LensInstance = AttachmentMesh->CreateDynamicMaterialInstance(LensMaterialIndex, LensMaterial);
    if (!LensInstance) return;

    const int32 Size = GetImageSize(Player);
    if (!ImageTarget)
    {
        ImageTarget = NewObject<UTextureRenderTarget2D>(this);
        ImageTarget->RenderTargetFormat = RTF_RGBA16f;
        ImageTarget->ClearColor = FLinearColor::Black;
        ImageTarget->AddressX = ImageTarget->AddressY = TA_Clamp;
        ImageTarget->InitAutoFormat(Size, Size);
        ImageTarget->UpdateResourceImmediate(true);
    }
    LensInstance->SetTextureParameterValue(TEXT("ScopeImage"), ImageTarget);

    // The arms, the weapon and everything on it would fill the picture.
    ImageCapture->HiddenActors.Reset();
    TArray<AActor*> Hidden;
    Player.GetAttachedActors(Hidden, true, true);
    for (AActor* Actor : Hidden) ImageCapture->HiddenActors.Add(Actor);
    ImageCapture->HiddenActors.Add(const_cast<ACharacterPlayer*>(&Player));

    // Effects that the view adds to the lens itself.
    FEngineShowFlags& Flags = ImageCapture->ShowFlags;
    Flags.SetMotionBlur(false);
    Flags.SetBloom(false);
    Flags.SetVignette(false);
    Flags.SetLensFlares(false);
    Flags.SetDepthOfField(false);
    Flags.SetColorGrading(false);
    Flags.SetGrain(false);
    Flags.SetLocalExposure(false);

    FPostProcessSettings& Post = ImageCapture->PostProcessSettings;
    Post.bOverride_DynamicGlobalIlluminationMethod = bIndirectLightInImage;
    Post.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
    Post.bOverride_ReflectionMethod = bIndirectLightInImage;
    Post.ReflectionMethod = EReflectionMethod::Lumen;

    const float Scale = AttachmentMesh->GetComponentScale().GetAbsMax();
    ImageCapture->FOVAngle = GetImageFOV(LensRadius * Scale, EyeDistance, Magnification);
    ImageCapture->TextureTarget = ImageTarget;
    ImageCapture->bCaptureEveryFrame = true;
    ImageCapture->SetVisibility(true);
    bShowingImage = true;
}

void AWeaponOpticAttachmentItem::StopImage()
{
    if (LensInstance) LensInstance->SetScalarParameterValue(TEXT("ImageAmount"), 0.f);
    if (!bShowingImage) return;
    bShowingImage = false;
    // Also frees the render state and the picture: a stored scope costs nothing.
    ImageCapture->bCaptureEveryFrame = false;
    ImageCapture->SetVisibility(false);
    ImageCapture->TextureTarget = nullptr;
    ImageCapture->HiddenActors.Reset();
    ImageTarget = nullptr;
}
