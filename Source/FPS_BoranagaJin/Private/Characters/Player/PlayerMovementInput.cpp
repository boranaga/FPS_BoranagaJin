#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Items/InventorySystemComponent.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"

void UPlayerMovementComponent::SetMovementInputVector(const FVector2D& InMovementInputVector)
{
	MovementInputVector = InMovementInputVector;
}

void UPlayerMovementComponent::SetJumpPressed(bool bPressed)
{
	if (bJumpPressed == bPressed) return;
	bJumpPressed = bPressed;
	if (bPressed) InputRuntime.bJumpPressPending = true;
	else InputRuntime.bJumpReleasePending = true;
}

void UPlayerMovementComponent::SetShiftPressed(bool bPressed)
{
	if (bShiftPressed == bPressed) return;
	bShiftPressed = bPressed;
	if (bPressed) InputRuntime.bShiftPressPending = true;
	else InputRuntime.bShiftReleasePending = true;
}

void UPlayerMovementComponent::SetCrouchPressed(bool bPressed)
{
	if (bCrouchPressed == bPressed) return;
	bCrouchPressed = bPressed;
	if (bPressed) InputRuntime.bCrouchPressPending = true;
	else InputRuntime.bCrouchReleasePending = true;
}

bool UPlayerMovementComponent::CanAcceptLeanInput() const
{
	if (!IsValid(CharacterPlayer) || !IsValid(CharacterPlayer->GetController()) ||
		ResetRuntime.bRuntimeResetRequested || ResetRuntime.bResettingMovement || IsGameplayActionBlocked())
	{
		return false;
	}
	const UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent();
	return !IsValid(Inventory) || !Inventory->IsGameplayItemInputBlocked();
}

bool UPlayerMovementComponent::CanLean() const
{
	// Lean is a camera-only action, not a locomotion mode. Allow idle, walk and crouch.
	return CanAcceptLeanInput() && LocomotionMode == EPlayerLocomotionMode::Grounded &&
		!bIsDashing && !bIsRunning && !bIsProne;
}

bool UPlayerMovementComponent::CanEnterProne() const
{
	if (!ProneSettings.bEnableProne || !IsValid(CharacterPlayer) || !IsValid(CharacterPlayer->GetController()) ||
		ResetRuntime.bRuntimeResetRequested || ResetRuntime.bResettingMovement || IsGameplayActionBlocked())
	{
		return false;
	}
	// Only from the ground: no prone in the air, out of a slide, a dash, a wall run or a mantle.
	return CurrentMovementState == EMovementState::EMS_Move && LocomotionMode == EPlayerLocomotionMode::Grounded &&
		ActionState == EPlayerActionState::Normal && !DamageRuntime.bDownedDamage && !bIsDashing;
}

bool UPlayerMovementComponent::SetProneWanted(bool bWanted)
{
	if (bWanted == bProneWanted) return bProneWanted;
	if (bWanted && !CanEnterProne()) return bProneWanted;
	bProneWanted = bWanted;
	// The prone code takes over the capsule now; crawl speed and the blocks start at once.
	bProneTransition = true;
	if (bWanted)
	{
		bIsProne = true;
		bIsRunning = false;
	}
	return bProneWanted;
}

void UPlayerMovementComponent::SetLeanLeftPressed(bool bPressed)
{
	InputRuntime.bLeanLeftHeld = bPressed && CanAcceptLeanInput();
}

void UPlayerMovementComponent::SetLeanRightPressed(bool bPressed)
{
	InputRuntime.bLeanRightHeld = bPressed && CanAcceptLeanInput();
}

void UPlayerMovementComponent::ResetLeanInput()
{
	InputRuntime.bLeanLeftHeld = false;
	InputRuntime.bLeanRightHeld = false;
}

float UPlayerMovementComponent::GetLeanInputDirection() const
{
	if (!CanLean()) return 0.f;
	return (InputRuntime.bLeanRightHeld ? 1.f : 0.f) - (InputRuntime.bLeanLeftHeld ? 1.f : 0.f);
}

void UPlayerMovementComponent::ClearMovementInput()
{
	MovementInputVector = FVector2D::ZeroVector;
	ConsumeInputVector();
	Input.MovementInput2D = FVector2D::ZeroVector;
	Input.WorldInputDir = FVector::ZeroVector;
	Input.MoveMagnitude = 0.f;
}

void UPlayerMovementComponent::ResetInputState()
{
	ResetLeanInput();
	ClearMovementInput();
	Input = FCachedInput();


	bJumpPressed = bShiftPressed = bCrouchPressed = false;
	InputRuntime.bJumpPressPending = InputRuntime.bJumpReleasePending = InputRuntime.bShiftPressPending = InputRuntime.bShiftReleasePending = false;
	InputRuntime.bCrouchPressPending = InputRuntime.bCrouchReleasePending = false;
	ClearJumpBuffer();
	JumpRuntime.bCanExtendJump = false;
	JumpRuntime.CurrJumpHoldTime = 0.f;
	JumpRuntime.JumpBoostWindowRemaining = 0.f;
}

void UPlayerMovementComponent::CacheInput()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_CacheInput);
	if (!CanAcceptLeanInput()) ResetLeanInput();
	const bool bPreviousJump = Input.bJumpPressed;
	const bool bPreviousShift = Input.bShiftPressed;
	const bool bPreviousCrouch = Input.bCrouchHeld;
	FVector Raw = ConsumeInputVector();
	if (Raw.ContainsNaN()) Raw = FVector::ZeroVector;
	Input.WorldInputDir = Raw.GetSafeNormal2D();
	Input.MoveMagnitude = FMath::Clamp(static_cast<float>(Raw.Size2D()), 0.f, 1.f);
	Input.MovementInput2D = MovementInputVector;
	Input.bJumpPressed = bJumpPressed;
	Input.bShiftPressed = bShiftPressed;
	Input.bCrouchHeld = bCrouchPressed;


	Input.bJumpHeld = Input.bJumpPressed;
	Input.bShiftHeld = Input.bShiftPressed;
	Input.bJumpJustPressed = InputRuntime.bJumpPressPending || (!bPreviousJump && Input.bJumpPressed);
	Input.bJumpJustReleased = InputRuntime.bJumpReleasePending || (bPreviousJump && !Input.bJumpPressed);
	Input.bShiftJustPressed = InputRuntime.bShiftPressPending || (!bPreviousShift && Input.bShiftPressed);
	Input.bShiftJustReleased = InputRuntime.bShiftReleasePending || (bPreviousShift && !Input.bShiftPressed);
	Input.bCrouchJustPressed = InputRuntime.bCrouchPressPending || (!bPreviousCrouch && Input.bCrouchHeld);
	Input.bCrouchJustReleased = InputRuntime.bCrouchReleasePending || (bPreviousCrouch && !Input.bCrouchHeld);
	InputRuntime.bJumpPressPending = InputRuntime.bJumpReleasePending = InputRuntime.bShiftPressPending = InputRuntime.bShiftReleasePending = false;
	InputRuntime.bCrouchPressPending = InputRuntime.bCrouchReleasePending = false;
	if (Input.bJumpJustPressed)
	{
		JumpRuntime.bJumpBuffered = true;
		JumpRuntime.JumpBufferExpiresAt = GetMovementTime() + JumpBuffer;
	}
	else if (JumpRuntime.bJumpBuffered && GetMovementTime() > JumpRuntime.JumpBufferExpiresAt) ClearJumpBuffer();
}

bool UPlayerMovementComponent::HasBufferedJump() const
{
	return JumpRuntime.bJumpBuffered && GetWorld() && GetMovementTime() <= JumpRuntime.JumpBufferExpiresAt;
}

void UPlayerMovementComponent::ClearJumpBuffer()
{
	JumpRuntime.bJumpBuffered = false;
	JumpRuntime.JumpBufferExpiresAt = 0.0;
}
