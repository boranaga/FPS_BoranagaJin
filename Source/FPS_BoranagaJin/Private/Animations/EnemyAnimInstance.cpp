// Fill out your copyright notice in the Description page of Project Settings.


#include "Animations/EnemyAnimInstance.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	/** Draws the hit reactions over the pose of the animation blueprint, so that the blueprint needs no nodes for them. */
	struct FEnemyAnimInstanceProxy : public FAnimInstanceProxy
	{
		using FAnimInstanceProxy::FAnimInstanceProxy;

		virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
		{
			if (Flinches.IsEmpty() && Stagger.GetWeight() <= 0.f) { return false; }
			EvaluateAnimationNode_WithRoot(Output, InRootNode);
			ApplyStagger(Output);
			for (const FEnemyHitFlinch& Flinch : Flinches) { ApplyFlinch(Output.Pose, Flinch); }
			return true;
		}

		/** Copies for the worker thread that evaluates the pose. */
		TArray<FEnemyHitFlinch> Flinches;
		FEnemyHitStagger Stagger;

	private:
		void ApplyStagger(FPoseContext& Output)
		{
			const float Weight = Stagger.GetWeight();
			if (Weight <= 0.f) { return; }
			FPoseContext Clip(Output);
			FAnimationPoseData ClipData(Clip);
			Stagger.Animation->GetAnimationPose(ClipData, FAnimExtractContext(static_cast<double>(FMath::Min(Stagger.Age * Stagger.PlayRate, Stagger.Animation->GetPlayLength()))));
			// The clips were made standing sideways. Turns them to where the body faces now, but keeps the twist of the blow.
			FPoseContext Start(Output);
			FAnimationPoseData StartData(Start);
			Stagger.Animation->GetAnimationPose(StartData, FAnimExtractContext(0.0));
			const FCompactPoseBoneIndex Pelvis = FindBone(Clip.Pose, TEXT("pelvis"));
			if (Clip.Pose.IsValidIndex(Pelvis))
			{
				const FQuat Turn(FVector::UpVector, GetHipYaw(Output.Pose) - GetHipYaw(Start.Pose));
				Clip.Pose[Pelvis] = Clip.Pose[Pelvis] * FTransform(Turn); // Its parent is the root, which these clips leave at the origin.
				Clip.Pose[Pelvis].NormalizeRotation();
			}
			FPoseContext Base(Output);
			Base = Output;
			FAnimationPoseData Result(Output);
			FAnimationRuntime::BlendTwoPosesTogether(ClipData, FAnimationPoseData(Base), Weight, Result);
		}

		static FCompactPoseBoneIndex FindBone(const FCompactPose& Pose, FName Name)
		{
			const int32 MeshBone = Name.IsNone() ? INDEX_NONE : Pose.GetBoneContainer().GetPoseBoneIndexForBoneName(Name);
			return MeshBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
		}

		/** Direction from the right hip to the left one, seen from above (radians). */
		static float GetHipYaw(const FCompactPose& Pose)
		{
			const FCompactPoseBoneIndex Left = FindBone(Pose, TEXT("thigh_l")), Right = FindBone(Pose, TEXT("thigh_r")), Pelvis = FindBone(Pose, TEXT("pelvis"));
			if (!Pose.IsValidIndex(Left) || !Pose.IsValidIndex(Right) || !Pose.IsValidIndex(Pelvis)) { return 0.f; }
			const FVector Across = Pose[Pelvis].GetRotation().RotateVector(Pose[Left].GetTranslation() - Pose[Right].GetTranslation());
			return FMath::Atan2(Across.Y, Across.X);
		}

		static void ApplyFlinch(FCompactPose& Pose, const FEnemyHitFlinch& Flinch)
		{
			const float Weight = Flinch.GetWeight();
			const FBoneContainer& Bones = Pose.GetBoneContainer();
			FVector LastAlong = FVector::ZeroVector;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const FCompactPoseBoneIndex Bone = FindBone(Pose, Flinch.Bones[Index]);
				if (!Pose.IsValidIndex(Bone)) { continue; }
				FQuat Parent = FQuat::Identity;
				for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Bone); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) { Parent = Pose[Up].GetRotation() * Parent; }

				// Where the part points: to the next bone. The last one goes on like the one before.
				FVector Along = LastAlong;
				if (Index == 0 && !Flinch.Bones[1].IsNone())
				{
					const FCompactPoseBoneIndex Child = FindBone(Pose, Flinch.Bones[1]);
					if (Pose.IsValidIndex(Child)) { Along = (Parent * Pose[Bone].GetRotation()).RotateVector(Pose[Child].GetTranslation()).GetSafeNormal(); }
				}
				LastAlong = Along;
				const FVector Axis = FVector::CrossProduct(Along, Flinch.Direction).GetSafeNormal();
				if (Axis.IsNearlyZero()) { continue; }
				const FQuat Turn(Axis, FMath::DegreesToRadians(Flinch.Angles[Index] * Weight));
				Pose[Bone].SetRotation((Parent.Inverse() * Turn * Parent * Pose[Bone].GetRotation()).GetNormalized());
			}
		}
	};
}

FAnimInstanceProxy* UEnemyAnimInstance::CreateAnimInstanceProxy()
{
	return new FEnemyAnimInstanceProxy(this);
}

void UEnemyAnimInstance::AddHitFlinch(EEnemyBodyPart Part, FName HitBone, const FVector& Direction, float Scale)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh || Scale <= 0.f || Direction.IsNearlyZero()) { return; }
	const TCHAR* Side = Part == EEnemyBodyPart::ArmLeft || Part == EEnemyBodyPart::LegLeft ? TEXT("l") : TEXT("r");
	FEnemyHitFlinch Flinch;
	Flinch.Part = Part;
	switch (Part)
	{
	case EEnemyBodyPart::Head:
		// SK_Monster_B has no skin on the neck and the head, so the chest has to show it.
		Flinch.Bones[0] = TEXT("spine_03"); Flinch.Bones[1] = TEXT("neck_01");
		Flinch.Angles[0] = 18.f; Flinch.Angles[1] = 20.f;
		break;
	case EEnemyBodyPart::ArmLeft:
	case EEnemyBodyPart::ArmRight:
		if (HitBone.ToString().StartsWith(TEXT("u_"))) // The small arms on the back
		{
			Flinch.Bones[0] = *FString::Printf(TEXT("u_lowerarm_%s_001"), Side); Flinch.Bones[1] = *FString::Printf(TEXT("u_hand_%s_001"), Side);
		}
		else
		{
			Flinch.Bones[0] = *FString::Printf(TEXT("upperarm_%s"), Side); Flinch.Bones[1] = *FString::Printf(TEXT("lowerarm_%s"), Side);
		}
		Flinch.Angles[0] = 28.f; Flinch.Angles[1] = 14.f;
		break;
	case EEnemyBodyPart::LegLeft:
	case EEnemyBodyPart::LegRight:
		Flinch.Bones[0] = *FString::Printf(TEXT("thigh_%s"), Side); Flinch.Bones[1] = *FString::Printf(TEXT("calf_%s"), Side);
		Flinch.Angles[0] = 18.f; Flinch.Angles[1] = 10.f;
		break;
	default:
		Flinch.Bones[0] = TEXT("spine_02"); Flinch.Bones[1] = TEXT("spine_03");
		Flinch.Angles[0] = 7.f; Flinch.Angles[1] = 7.f;
		break;
	}
	Flinch.Angles[0] *= Scale;
	Flinch.Angles[1] *= Scale;
	Flinch.Direction = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Direction).GetSafeNormal();

	// The same part again: goes on from where it is, without a jump back.
	if (FEnemyHitFlinch* Old = HitFlinches.FindByPredicate([&Flinch](const FEnemyHitFlinch& Other) { return Other.Part == Flinch.Part && Other.Bones[0] == Flinch.Bones[0]; }))
	{
		Flinch.Age = Old->GetWeight() * FEnemyHitFlinch::Rise;
		*Old = Flinch;
		return;
	}
	HitFlinches.Add(Flinch);
}

void UEnemyAnimInstance::PlayHitStagger(UAnimSequence* Animation, float Duration)
{
	if (!Animation || Duration <= 0.f || !CurrentSkeleton || !CurrentSkeleton->IsCompatibleForEditor(Animation->GetSkeleton())) { return; }
	StaggerAnimation = Animation;
	HitStagger = FEnemyHitStagger();
	HitStagger.Animation = Animation;
	HitStagger.Duration = Duration;
	HitStagger.PlayRate = FMath::Clamp(Animation->GetPlayLength() / (Duration + FEnemyHitStagger::BlendOut), 0.7f, 1.6f);
}

void UEnemyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	EnemyCharacter = Cast<AEnemyBase>(TryGetPawnOwner());

	if (EnemyCharacter)
	{
		MovementComponent = EnemyCharacter->GetCharacterMovement();
	}
}

void UEnemyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!EnemyCharacter)
	{
		EnemyCharacter = Cast<AEnemyBase>(TryGetPawnOwner());
	}

	if (!EnemyCharacter)
	{
		return;
	}

	if (!MovementComponent)
	{
		MovementComponent = EnemyCharacter->GetCharacterMovement();
	}

	for (FEnemyHitFlinch& Flinch : HitFlinches) { Flinch.Age += DeltaSeconds; }
	HitFlinches.RemoveAll([](const FEnemyHitFlinch& Flinch) { return Flinch.Age >= FEnemyHitFlinch::Rise + FEnemyHitFlinch::Return; });
	if (HitStagger.Animation)
	{
		HitStagger.Age += DeltaSeconds;
		if (HitStagger.Age >= HitStagger.Duration + FEnemyHitStagger::BlendOut) { HitStagger = FEnemyHitStagger(); }
	}
	FEnemyAnimInstanceProxy& Proxy = GetProxyOnGameThread<FEnemyAnimInstanceProxy>();
	Proxy.Flinches = HitFlinches;
	Proxy.Stagger = HitStagger;

	const FVector Velocity = EnemyCharacter->GetVelocity();
	const FVector HorizontalVelocity(Velocity.X, Velocity.Y, 0.f);

	GroundSpeed = HorizontalVelocity.Size();

	bIsFalling = MovementComponent ? MovementComponent->IsFalling() : false;
	bIsDead = EnemyCharacter->IsDead();

	if (UEnemyStateMachineComponent* StateMachine = EnemyCharacter->GetStateMachineComponent())
	{
		EnemyState = StateMachine->GetCurrentState();
	}
}

void UEnemyAnimInstance::PlayAttackMontage(UAnimMontage* AttackMontage)
{
	if (!AttackMontage) return;
	if (Montage_IsPlaying(AttackMontage)) return;

	Montage_Play(AttackMontage);
}

void UEnemyAnimInstance::PlayHitReactMontage(UAnimMontage* HitReactMontage)
{
	if (!HitReactMontage) return;

	Montage_Play(HitReactMontage);
}

void UEnemyAnimInstance::PlayDeathMontage(UAnimMontage* DeathMontage)
{
	if (!DeathMontage) return;
	if (bIsDead && Montage_IsPlaying(DeathMontage)) return;

	Montage_Play(DeathMontage);
}
