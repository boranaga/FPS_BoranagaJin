#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Objects/Repair/RepairTypes.h"
#include "PlayerRepairComponent.generated.h"

class ACharacterPlayer;
class ADestructibleObject;
class APlayerController;
class UMaterialInterface;
class UPlayerUISubsystem;
class URepairWidget;
class USoundBase;
class UStaticMeshComponent;
struct FDamageParams;
struct FMinimalViewInfo;

/**
 * Repairs destructible objects: a short press of the interact key interacts as before, holding it works on the object in view.
 * While working the player stands still and the view goes to the place that is repaired, like the screen focus of AMonitor.
 */
UCLASS(ClassGroup = (Custom))
class FPS_BORANAGAJIN_API UPlayerRepairComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerRepairComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The interact key. Passes the press on to UInteractionComponent when there is nothing to hold it for. */
	void HandleInteractPressed();
	void HandleInteractReleased();

	/** Blows and shots end the work. Cold, thin air and the like do not. */
	void NotifyDamage(const FDamageParams& Damage);

	/** Working: the player stands still, looks at the object and cannot use anything else. */
	UFUNCTION(BlueprintPure, Category = "Repair")
	bool IsRepairing() const { return Phase == EPhase::Working; }

	/** What holding the interact key would repair, or repairs now. */
	UFUNCTION(BlueprintPure, Category = "Repair")
	ADestructibleObject* GetRepairTarget() const { return Target.Get(); }

	UFUNCTION(BlueprintCallable, Category = "Repair")
	bool StartRepair();
	/** The progress stays with the object. */
	UFUNCTION(BlueprintCallable, Category = "Repair")
	void StopRepair();

	/** Moves only the final view, so that the player's own view is unchanged afterwards. */
	void ApplyFocusView(FMinimalViewInfo& View) const;

	const FText& GetPromptTitle() const { return PromptTitle; }
	const FText& GetPromptDetail() const { return PromptDetail; }

protected:
	/** A press shorter than this is a normal interaction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair", meta = (ClampMin = "0.05", Units = "s"))
	float HoldDelay = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus", meta = (ClampMin = "0.0", Units = "s"))
	float FocusBlendTime = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus", meta = (ClampMin = "20.0", ClampMax = "120.0"))
	float FocusFOV = 60.f;

	/** The view comes no closer to the place than this. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus", meta = (ClampMin = "10.0", Units = "cm"))
	float MinFocusDistance = 55.f;

	/** The view goes at least this close, also when the object does not fit into it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus", meta = (ClampMin = "10.0", Units = "cm"))
	float MaxFocusDistance = 100.f;

	/** For a destroyed object, which is seen as a whole while it comes back. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus", meta = (ClampMin = "10.0", Units = "cm"))
	float MaxDestroyedFocusDistance = 160.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus")
	bool bHideHUD = true;

	/** Shows the shape of a destroyed object while it is repaired. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Focus")
	TObjectPtr<UMaterialInterface> GhostMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Sound")
	TObjectPtr<USoundBase> WorkSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Sound")
	TObjectPtr<USoundBase> DoneSound;

	/** Between two work sounds. Enemies hear each of them. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair|Sound", meta = (ClampMin = "0.2", Units = "s"))
	float WorkSoundInterval = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Repair")
	TSubclassOf<URepairWidget> WidgetClass;

private:
	enum class EPhase : uint8 { None, Working, Leaving };

	ACharacterPlayer* GetPlayer() const;
	UPlayerUISubsystem* GetUI() const;
	void GetView(FVector& OutLocation, FVector& OutDirection) const;
	bool CanLookForTarget() const;
	void UpdateTarget();
	int32 GetOwnedKits(const ADestructibleObject& Object) const;
	/** False with the reason for the player. */
	bool CanStart(const ADestructibleObject& Object, FText& OutReason) const;
	bool IsWorkValid() const;
	void Work(float DeltaTime);
	void FinishWork();
	void PlayWorkSound();
	void SetGhostVisible(bool bVisible);
	void UpdatePresentation();
	void ClearPresentation();
	void UpdateWidget();
	void ShowNotice(const FText& Text) const;

	TWeakObjectPtr<ADestructibleObject> Target;
	EDestructibleRepairState WorkState = EDestructibleRepairState::None;
	EPhase Phase = EPhase::None;
	bool bHeld = false;
	/** The press may still become a normal interaction. */
	bool bTapPending = false;
	float HeldTime = 0.f;
	float SearchTime = 0.f;
	float SoundTime = 0.f;

	float FocusAlpha = 0.f;
	FVector FocusPoint = FVector::ZeroVector;
	FVector FocusLocation = FVector::ZeroVector;
	FVector ArmsBaseLocation = FVector::ZeroVector;
	TWeakObjectPtr<APlayerController> FocusController;
	TArray<TWeakObjectPtr<AActor>> HiddenFromPlayer;

	FText PromptTitle;
	FText PromptDetail;

	UPROPERTY(Transient)
	TObjectPtr<URepairWidget> Widget;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ghost;
};
