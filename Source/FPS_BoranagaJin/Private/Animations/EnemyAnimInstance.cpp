// Fill out your copyright notice in the Description page of Project Settings.


#include "Animations/EnemyAnimInstance.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"

namespace
{
	/** Draws the hit reactions over the pose of the animation blueprint, so that the blueprint needs no nodes for them. */
	struct FEnemyAnimInstanceProxy : public FAnimInstanceProxy
	{
		using FAnimInstanceProxy::FAnimInstanceProxy;

		virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
		{
			if (Flinches.IsEmpty() && Stagger.GetWeight() <= 0.f && Climb.Weight <= 0.f && Reach.Weight <= 0.f && Climb.Squat <= 0.f && Climb.Crouch <= 0.f && JumpWeight <= 0.f && Crawl.Weight <= 0.f && Look.Weight <= 0.f && Attack.Weight <= 0.f) { return false; }
			EvaluateAnimationNode_WithRoot(Output, InRootNode);
			ApplyJump(Output);
			ApplySquat(Output.Pose);
			ApplyLimbs(Output.Pose, Climb);
			ApplyLimbs(Output.Pose, Reach);
			ApplyAttack(Output.Pose);
			ApplyCrawl(Output.Pose);
			ApplyLook(Output.Pose);
			ApplyStagger(Output);
			for (const FEnemyHitFlinch& Flinch : Flinches) { ApplyFlinch(Output.Pose, Flinch); }
			return true;
		}

		/** Copies for the worker thread that evaluates the pose. */
		TArray<FEnemyHitFlinch> Flinches;
		FEnemyHitStagger Stagger;
		FEnemyClimbPose Climb;
		FEnemyClimbPose Reach;
		FEnemyCrawlPose Crawl;
		FEnemyHeadLook Look;
		FEnemyAttackPose Attack;
		UAnimSequence* Jump = nullptr;
		float JumpTime = 0.f;
		float JumpWeight = 0.f;

	private:
		void ApplyJump(FPoseContext& Output)
		{
			if (!Jump || JumpWeight <= 0.f) { return; }
			FPoseContext Clip(Output);
			FAnimationPoseData ClipData(Clip);
			Jump->GetAnimationPose(ClipData, FAnimExtractContext(static_cast<double>(FMath::Fmod(JumpTime, Jump->GetPlayLength()))));
			FPoseContext Base(Output);
			Base = Output;
			FAnimationPoseData Result(Output);
			FAnimationRuntime::BlendTwoPosesTogether(ClipData, FAnimationPoseData(Base), JumpWeight, Result);
		}

		/** Solves one limb so that its end is at Target. The joint bends towards JointTarget. */
		static void SolveLimb(FCSPose<FCompactPose>& Space, FCompactPoseBoneIndex Upper, FCompactPoseBoneIndex Lower, FCompactPoseBoneIndex End, const FVector& JointTarget, const FVector& Target, const FQuat* EndRotation = nullptr)
		{
			FTransform Root = Space.GetComponentSpaceTransform(Upper), Joint = Space.GetComponentSpaceTransform(Lower), Tip = Space.GetComponentSpaceTransform(End);
			AnimationCore::SolveTwoBoneIK(Root, Joint, Tip, JointTarget, Target, false, 1.0, 1.0);
			if (EndRotation) { Tip.SetRotation(*EndRotation); }
			TArray<FBoneTransform, TInlineAllocator<3>> Changed;
			Changed.Emplace(Upper, Root);
			Changed.Emplace(Lower, Joint);
			Changed.Emplace(End, Tip);
			Changed.Sort(FCompareBoneTransformIndex());
			Space.LocalBlendCSBoneTransforms(Changed, 1.f);
		}

		/** Height of the hips, in units of the mesh, which the monster scales up. A little of the movement of the clips stays. */
		static constexpr float CrouchHips = 20.f;
		static constexpr float CrouchBack = 15.f;

		void ApplySquat(FCompactPose& Pose) const
		{
			const FCompactPoseBoneIndex Pelvis = FindBone(Pose, TEXT("pelvis"));
			const float Crouch = FMath::SmoothStep(0.f, 1.f, Climb.Crouch);
			if ((Climb.Squat <= 0.f && Crouch <= 0.f) || !Pose.IsValidIndex(Pelvis)) { return; }
			FCSPose<FCompactPose> Space;
			Space.InitPose(Pose);
			struct FLeg { FCompactPoseBoneIndex Bones[3] = { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) }; FTransform Foot; FVector Knee; } Legs[2];
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const TCHAR* Side = Index ? TEXT("r") : TEXT("l");
				const TCHAR* Names[] = { TEXT("thigh"), TEXT("calf"), TEXT("foot") };
				for (int32 Bone = 0; Bone < 3; ++Bone)
				{
					Legs[Index].Bones[Bone] = FindBone(Pose, *FString::Printf(TEXT("%s_%s"), Names[Bone], Side));
					if (!Pose.IsValidIndex(Legs[Index].Bones[Bone])) { return; }
				}
				Legs[Index].Foot = Space.GetComponentSpaceTransform(Legs[Index].Bones[2]);
				Legs[Index].Knee = Space.GetComponentSpaceTransform(Legs[Index].Bones[1]).GetLocation();
			}
			FTransform Hips = Space.GetComponentSpaceTransform(Pelvis);
			// The hips go back a little, or the bent back would tip it over.
			Hips.AddToTranslation(FVector(0.0, -CrouchBack * Crouch, -FMath::Max(Climb.Squat, Crouch * FMath::Max(0.f, static_cast<float>(Hips.GetLocation().Z) - CrouchHips) * 0.85f)));
			TArray<FBoneTransform, TInlineAllocator<1>> Moved;
			Moved.Emplace(Pelvis, Hips);
			Space.LocalBlendCSBoneTransforms(Moved, 1.f);
			// Degrees forward.
			const auto Bend = [&](const TCHAR* Name, float Degrees, const TCHAR* Joint = nullptr)
			{
				const FCompactPoseBoneIndex Bone = FindBone(Pose, Name);
				if (!Pose.IsValidIndex(Bone) || Degrees == 0.f) { return; }
				FTransform Part = Space.GetComponentSpaceTransform(Bone);
				const FQuat Turn(FVector::ForwardVector, FMath::DegreesToRadians(-Degrees));
				Part.SetRotation(Turn * Part.GetRotation());
				if (const FCompactPoseBoneIndex Center = FindBone(Pose, Joint); Pose.IsValidIndex(Center))
				{
					const FVector Pivot = Space.GetComponentSpaceTransform(Center).GetLocation();
					Part.SetLocation(Pivot + Turn.RotateVector(Part.GetLocation() - Pivot));
				}
				TArray<FBoneTransform, TInlineAllocator<1>> Bent;
				Bent.Emplace(Bone, Part);
				Space.LocalBlendCSBoneTransforms(Bent, 1.f);
			};
			// Leans forward to keep the balance. Crouched, the back lies almost level and the head looks ahead.
			Bend(TEXT("spine_01"), FMath::Max(0.6f * Climb.Squat, 18.f * Crouch));
			Bend(TEXT("spine_02"), 10.f * Crouch);
			Bend(TEXT("spine_03"), 5.f * Crouch);
			Bend(TEXT("neck_01"), -15.f * Crouch);
			Bend(TEXT("head"), -15.f * Crouch);
			// The small arms on the back point ahead instead of up. Their shoulder has no bone of its own.
			Bend(TEXT("u_lowerarm_l_001"), 70.f * Crouch, TEXT("clavicle_l"));
			Bend(TEXT("u_lowerarm_r_001"), 70.f * Crouch, TEXT("clavicle_r"));
			for (const FLeg& Leg : Legs)
			{
				// The knees go forward: the front of the mesh is +Y.
				const FQuat Rotation = Leg.Foot.GetRotation();
				SolveLimb(Space, Leg.Bones[0], Leg.Bones[1], Leg.Bones[2], Leg.Knee + FVector(0.0, 60.0, 0.0), Leg.Foot.GetLocation(), &Rotation);
			}
			LiftHands(Pose, Space);
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(Space, Pose);
		}

		/** Long arms reach the floor when the body goes down. The hands then rest on it, and the elbows bend out. */
		static void LiftHands(const FCompactPose& Pose, FCSPose<FCompactPose>& Space)
		{
			for (const double Side : { 1.0, -1.0 })
			{
				const TCHAR* Letter = Side > 0.0 ? TEXT("l") : TEXT("r");
				const FCompactPoseBoneIndex Upper = FindBone(Pose, *FString::Printf(TEXT("upperarm_%s"), Letter)), Lower = FindBone(Pose, *FString::Printf(TEXT("lowerarm_%s"), Letter)), End = FindBone(Pose, *FString::Printf(TEXT("hand_%s"), Letter));
				if (!Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) || !Pose.IsValidIndex(End)) { continue; }
				const FTransform Hand = Space.GetComponentSpaceTransform(End);
				double Lowest = Hand.GetLocation().Z;
				for (const TCHAR* Finger : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") })
				{
					const FCompactPoseBoneIndex Before = FindBone(Pose, *FString::Printf(TEXT("%s_02_%s"), Finger, Letter)), Last = FindBone(Pose, *FString::Printf(TEXT("%s_03_%s"), Finger, Letter));
					if (!Pose.IsValidIndex(Before) || !Pose.IsValidIndex(Last)) { continue; }
					// The last bone is about as long as the one before it.
					const double Z = Space.GetComponentSpaceTransform(Last).GetLocation().Z;
					Lowest = FMath::Min(Lowest, Z + FMath::Min(0.0, Z - Space.GetComponentSpaceTransform(Before).GetLocation().Z));
				}
				if (Lowest >= 0.5) { continue; }
				const FQuat Rotation = Hand.GetRotation();
				const FVector Elbow = Space.GetComponentSpaceTransform(Lower).GetLocation() + FVector(Side * 25.0, -20.0, 15.0);
				SolveLimb(Space, Upper, Lower, End, Elbow, Hand.GetLocation() + FVector(0.0, 0.0, 0.5 - Lowest), &Rotation);
			}
		}

		static void ApplyLimbs(FCompactPose& Pose, const FEnemyClimbPose& Hold)
		{
			if (Hold.Weight <= 0.f) { return; }
			FCSPose<FCompactPose> Space;
			Space.InitPose(Pose);
			for (const FEnemyClimbPose::FLimb& Limb : Hold.Limbs)
			{
				const float Weight = Limb.Weight * Hold.Weight;
				const FCompactPoseBoneIndex Upper = FindBone(Pose, Limb.Bones[0]), Lower = FindBone(Pose, Limb.Bones[1]), End = FindBone(Pose, Limb.Bones[2]);
				if (Weight <= 0.f || !Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) || !Pose.IsValidIndex(End)) { continue; }
				const FTransform Root = Space.GetComponentSpaceTransform(Upper), Joint = Space.GetComponentSpaceTransform(Lower), Tip = Space.GetComponentSpaceTransform(End);
				const FVector Target = FMath::Lerp(Tip.GetLocation(), Limb.Target, Weight);
				const FVector JointTarget = FMath::Lerp(Joint.GetLocation(), (Root.GetLocation() + Target) * 0.5 + Limb.Pole * 100.0, Weight);
				SolveLimb(Space, Upper, Lower, End, JointTarget, Target);
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(Space, Pose);
		}

		/** Units of the mesh, which the monster scales up by 1.5. */
		static constexpr float CrawlHips = 27.f;
		static constexpr float CrawlHipsBack = -22.f;

		/** The bones of the body point along X to the next one and show their front with Y. */
		void ApplyCrawl(FCompactPose& Pose) const
		{
			if (Crawl.Weight <= 0.f) { return; }
			FCSPose<FCompactPose> Space;
			Space.InitPose(Pose);
			struct FPart { const TCHAR* Name; float Pitch; float Sway; };
			// Above the surface ahead (degrees). The head looks where it goes.
			const FPart Parts[] = { { TEXT("pelvis"), 2.f, -0.6f }, { TEXT("spine_01"), 0.f, -0.2f }, { TEXT("spine_02"), -2.f, 0.4f }, { TEXT("spine_03"), 0.f, 0.8f }, { TEXT("neck_01"), 25.f, 0.4f }, { TEXT("head"), 50.f, 0.f } };
			FQuat Before[UE_ARRAY_COUNT(Parts)];
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
			{
				const FCompactPoseBoneIndex Bone = FindBone(Pose, Parts[Index].Name);
				if (!Pose.IsValidIndex(Bone)) { return; }
				Before[Index] = Space.GetComponentSpaceTransform(Bone).GetRotation();
			}
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
			{
				const FCompactPoseBoneIndex Bone = FindBone(Pose, Parts[Index].Name);
				FTransform Part = Space.GetComponentSpaceTransform(Bone);
				const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Parts[Index].Sway * Crawl.Sway));
				const float Pitch = FMath::DegreesToRadians(FMath::Lerp(Parts[Index].Pitch, Index < 4 ? Parts[Index].Pitch : -8.f, Crawl.Limp));
				const FVector Along = Turn.RotateVector(FVector(0.0, FMath::Cos(Pitch), FMath::Sin(Pitch)));
				const FVector Front = Turn.RotateVector(FVector(0.0, FMath::Sin(Pitch), -FMath::Cos(Pitch)));
				Part.SetRotation(FQuat::Slerp(Before[Index], FRotationMatrix::MakeFromXY(Along, Front).ToQuat(), Crawl.Weight).GetNormalized());
				if (Index == 0) { Part.SetLocation(FMath::Lerp(Part.GetLocation(), FVector(0.0, CrawlHipsBack, CrawlHips - 14.0 * Crawl.Limp), Crawl.Weight)); }
				TArray<FBoneTransform, TInlineAllocator<1>> Moved;
				Moved.Emplace(Bone, Part);
				Space.LocalBlendCSBoneTransforms(Moved, 1.f);
			}
			for (int32 Index = 0; Index < 4; ++Index)
			{
				const bool bHand = Index < 2;
				const double Side = (Index & 1) ? -1.0 : 1.0; // The left side of the mesh is +X.
				const TCHAR* Letter = (Index & 1) ? TEXT("r") : TEXT("l");
				const FCompactPoseBoneIndex Upper = FindBone(Pose, *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("upperarm") : TEXT("thigh"), Letter));
				const FCompactPoseBoneIndex Lower = FindBone(Pose, *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("lowerarm") : TEXT("calf"), Letter));
				const FCompactPoseBoneIndex End = FindBone(Pose, *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("hand") : TEXT("foot"), Letter));
				if (!Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) || !Pose.IsValidIndex(End)) { continue; }
				const FTransform Root = Space.GetComponentSpaceTransform(Upper), Joint = Space.GetComponentSpaceTransform(Lower), Tip = Space.GetComponentSpaceTransform(End);
				const FEnemyCrawlPose::FLimb& Limb = Crawl.Limbs[Index];
				const FVector Target = FMath::Lerp(Tip.GetLocation(), Limb.Target, Crawl.Weight);
				// Elbows and knees stick out like those of a spider.
				const FVector Pole = FMath::Lerp(bHand ? FVector(Side * 0.9, -0.35, 0.6) : FVector(Side * 1.0, 0.5, 0.35), bHand ? FVector(Side * 0.35, -0.5, 0.7) : FVector(Side * 0.35, 0.2, 0.9), Crawl.Narrow);
				const FVector JointTarget = FMath::Lerp(Joint.GetLocation(), (Root.GetLocation() + Target) * 0.5 + Pole * 100.0, Crawl.Weight);
				// Palms and soles on the surface, fingers and toes ahead and outward. The bones of the right side are mirrored.
				const FVector Out = Limb.TargetNormal;
				const FVector Fingers = FVector::VectorPlaneProject(bHand ? FVector(Side * 0.25, 1.0, 0.0) : FVector(Side * 0.6, 0.8, 0.0), Out).GetSafeNormal();
				const FQuat Flat = bHand ? FRotationMatrix::MakeFromXY(Fingers * Side, Out * Side).ToQuat() : FRotationMatrix::MakeFromXY(Out * Side, Fingers * Side).ToQuat();
				const FQuat Rotation = FQuat::Slerp(Tip.GetRotation(), Flat, Crawl.Weight).GetNormalized();
				SolveLimb(Space, Upper, Lower, End, JointTarget, Target, &Rotation);
			}
			// The small arms fold back over the shoulders.
			for (const double Side : { 1.0, -1.0 })
			{
				const TCHAR* Letter = Side > 0.0 ? TEXT("l") : TEXT("r");
				const FCompactPoseBoneIndex Bones[] = { FindBone(Pose, *FString::Printf(TEXT("u_lowerarm_%s_001"), Letter)), FindBone(Pose, *FString::Printf(TEXT("u_hand_%s_001"), Letter)), FindBone(Pose, *FString::Printf(TEXT("u_middle_01_%s_001"), Letter)) };
				for (int32 Index = 0; Index < 2 && Crawl.Narrow > 0.f; ++Index)
				{
					if (!Pose.IsValidIndex(Bones[Index]) || !Pose.IsValidIndex(Bones[Index + 1])) { break; }
					FTransform Part = Space.GetComponentSpaceTransform(Bones[Index]);
					const FVector Points = (Space.GetComponentSpaceTransform(Bones[Index + 1]).GetLocation() - Part.GetLocation()).GetSafeNormal();
					const FQuat Fold = FQuat::FindBetweenNormals(Points, FVector(-0.35 * Side, -1.0, 0.12).GetSafeNormal());
					Part.SetRotation((FQuat::Slerp(FQuat::Identity, Fold, Crawl.Narrow * Crawl.Weight) * Part.GetRotation()).GetNormalized());
					TArray<FBoneTransform, TInlineAllocator<1>> Moved;
					Moved.Emplace(Bones[Index], Part);
					Space.LocalBlendCSBoneTransforms(Moved, 1.f);
				}
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(Space, Pose);
		}

		/** Turns the back, then leads both hands. */
		void ApplyAttack(FCompactPose& Pose) const
		{
			if (Attack.Weight <= 0.f) { return; }
			FCSPose<FCompactPose> Space;
			Space.InitPose(Pose);
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const TCHAR* Letter = Index ? TEXT("r") : TEXT("l");
				const FCompactPoseBoneIndex Upper = FindBone(Pose, *FString::Printf(TEXT("thigh_%s"), Letter)), Lower = FindBone(Pose, *FString::Printf(TEXT("calf_%s"), Letter)), End = FindBone(Pose, *FString::Printf(TEXT("foot_%s"), Letter));
				if (Attack.Feet[Index].IsNearlyZero() || !Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) || !Pose.IsValidIndex(End)) { continue; }
				const FTransform Foot = Space.GetComponentSpaceTransform(End);
				const FQuat Rotation = Foot.GetRotation();
				SolveLimb(Space, Upper, Lower, End, Space.GetComponentSpaceTransform(Lower).GetLocation() + FVector(0.0, 60.0, 0.0) + Attack.Feet[Index], Foot.GetLocation() + Attack.Feet[Index], &Rotation);
			}
			// The twist counts from a chest that faces the target. Clips like the idle one hold one shoulder back, and that arm would fall short.
			const FCompactPoseBoneIndex LeftArm = FindBone(Pose, TEXT("upperarm_l")), RightArm = FindBone(Pose, TEXT("upperarm_r"));
			if (!Pose.IsValidIndex(LeftArm) || !Pose.IsValidIndex(RightArm)) { return; }
			const FVector Shoulders = Space.GetComponentSpaceTransform(LeftArm).GetLocation() - Space.GetComponentSpaceTransform(RightArm).GetLocation();
			const float Twist = Attack.Twist - FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Shoulders.Y, Shoulders.X))), -45.f, 45.f);
			for (const TCHAR* Name : { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") })
			{
				const FCompactPoseBoneIndex Bone = FindBone(Pose, Name);
				if (!Pose.IsValidIndex(Bone)) { return; }
				FTransform Part = Space.GetComponentSpaceTransform(Bone);
				const float Share = FMath::DegreesToRadians(Attack.Weight / 3.f);
				Part.SetRotation((FQuat(FVector::UpVector, Twist * Share) * FQuat(FVector::ForwardVector, -Attack.Lean * Share) * Part.GetRotation()).GetNormalized());
				TArray<FBoneTransform, TInlineAllocator<1>> Moved;
				Moved.Emplace(Bone, Part);
				Space.LocalBlendCSBoneTransforms(Moved, 1.f);
			}
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const TCHAR* Letter = Index ? TEXT("r") : TEXT("l");
				const double Side = Index ? -1.0 : 1.0;
				const FCompactPoseBoneIndex Upper = FindBone(Pose, *FString::Printf(TEXT("upperarm_%s"), Letter)), Lower = FindBone(Pose, *FString::Printf(TEXT("lowerarm_%s"), Letter)), End = FindBone(Pose, *FString::Printf(TEXT("hand_%s"), Letter));
				if (!Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) || !Pose.IsValidIndex(End)) { continue; }
				const FTransform Root = Space.GetComponentSpaceTransform(Upper), Joint = Space.GetComponentSpaceTransform(Lower), Tip = Space.GetComponentSpaceTransform(End);
				const FVector Shoulder = Root.GetLocation(), ToAim = Attack.Aim - Shoulder;
				const double Length = FVector::Dist(Shoulder, Joint.GetLocation()) + FVector::Dist(Joint.GetLocation(), Tip.GetLocation());
				const FVector Ahead = ToAim.GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
				const FVector Out = FVector::CrossProduct(Ahead, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector) * Side;
				const FVector Up = FVector::CrossProduct(Out, Ahead) * Side;
				const auto ToMesh = [&](const FVector& Local) { return Out * Local.X + Ahead * Local.Y + Up * Local.Z; };
				const FEnemyAttackPose::FArm& Arm = Attack.Arms[Index];
				FVector Hand = ToMesh(Arm.Hand) * Length;
				// A player who stands close is not struck through.
				Hand = Hand.GetClampedToMaxSize(FMath::Lerp(Length * 0.98, FMath::Min(Length * 0.98, ToAim.Size()), static_cast<double>(Arm.Reach)));
				const FVector Target = FMath::Lerp(Tip.GetLocation(), Shoulder + Hand, static_cast<double>(Attack.Weight));
				const FVector Elbow = FMath::Lerp(Joint.GetLocation(), (Shoulder + Target) * 0.5 + ToMesh(Arm.Elbow) * 100.0, static_cast<double>(Attack.Weight));
				// The hand goes along with the forearm instead of keeping the direction of the clip.
				FTransform NewRoot = Root, NewJoint = Joint, NewTip = Tip;
				AnimationCore::SolveTwoBoneIK(NewRoot, NewJoint, NewTip, Elbow, Target, false, 1.0, 1.0);
				const FQuat Rotation = (NewJoint.GetRotation() * Joint.GetRotation().Inverse() * Tip.GetRotation()).GetNormalized();
				SolveLimb(Space, Upper, Lower, End, Elbow, Target, &Rotation);
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(Space, Pose);
		}

		/** Turns the neck and the head so that the face points along the look. Y of both bones is their front. */
		void ApplyLook(FCompactPose& Pose) const
		{
			const FCompactPoseBoneIndex Neck = FindBone(Pose, TEXT("neck_01")), Head = FindBone(Pose, TEXT("head"));
			if (Look.Weight <= 0.f || !Pose.IsValidIndex(Neck) || !Pose.IsValidIndex(Head)) { return; }
			FCSPose<FCompactPose> Space;
			Space.InitPose(Pose);
			// No neck turns farther, whatever the animation does.
			constexpr double MaxTurn = 85.0;
			FVector Axis;
			double Angle;
			FQuat::FindBetweenNormals(Space.GetComponentSpaceTransform(Head).GetRotation().GetAxisY(), Look.GetDirection()).ToAxisAndAngle(Axis, Angle);
			Angle = FMath::Min(Angle, FMath::DegreesToRadians(MaxTurn)) * FMath::SmoothStep(0.f, 1.f, Look.Weight);
			// The neck takes its part, and the head, which goes along with it, the rest.
			for (const TPair<FCompactPoseBoneIndex, double>& Part : { TPair<FCompactPoseBoneIndex, double>(Neck, 0.4), TPair<FCompactPoseBoneIndex, double>(Head, 0.6) })
			{
				FTransform Bone = Space.GetComponentSpaceTransform(Part.Key);
				Bone.SetRotation((FQuat(Axis, Angle * Part.Value) * Bone.GetRotation()).GetNormalized());
				TArray<FBoneTransform, TInlineAllocator<1>> Moved;
				Moved.Emplace(Part.Key, Bone);
				Space.LocalBlendCSBoneTransforms(Moved, 1.f);
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(Space, Pose);
		}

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
		// The chest goes along: SK_Monster_B has no skin on the neck and the head.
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
	UpdateClimbPose(DeltaSeconds);
	Proxy.Climb = ClimbPose;
	UpdateReachPose(DeltaSeconds);
	Proxy.Reach = ReachPose;
	Proxy.Climb.Squat += PressSquat;
	UpdateCrawlPose(DeltaSeconds);
	Proxy.Crawl = CrawlPose;
	UpdateAttackPose(DeltaSeconds);
	Proxy.Attack = AttackPose;
	Proxy.Climb.Squat += AttackPose.Squat;
	UpdateHeadLook(DeltaSeconds);
	Proxy.Look = HeadLook;
	Proxy.Jump = JumpAnimation;
	Proxy.JumpTime = JumpAge;
	Proxy.JumpWeight = JumpWeight;

	const FVector Velocity = EnemyCharacter->GetVelocity();
	const FVector HorizontalVelocity(Velocity.X, Velocity.Y, 0.f);

	GroundSpeed = HorizontalVelocity.Size();

	bIsFalling = MovementComponent ? MovementComponent->IsFalling() : false;
	bIsDead = EnemyCharacter->IsDead();

	if (UEnemyStateMachineComponent* StateMachine = EnemyCharacter->GetStateMachineComponent())
	{
		EnemyState = StateMachine->GetCurrentState();
		// The blueprint runs in every state of a fight. While it stands there and strikes, the legs have to stand too.
		const bool bFights = EnemyState == EEnemyStateType::Attack || EnemyState == EEnemyStateType::BreachDoor;
		FVector Button;
		bool bRight = false;
		if (StateMachine->IsStriking() || ((bFights || StateMachine->GetPressHand(Button, bRight)) && GroundSpeed < 10.f)) { EnemyState = EEnemyStateType::Idle; }
	}
}

void UEnemyAnimInstance::UpdateClimbPose(float DeltaSeconds)
{
	const UEnemyTraversalComponent* Traversal = EnemyCharacter->GetTraversalComponent();
	const FEnemyLadderPose Pose = Traversal ? Traversal->GetLadderPose() : FEnemyLadderPose();
	const FEnemyLinkPose Link = Traversal ? Traversal->GetLinkPose() : FEnemyLinkPose();
	ClimbPose.Squat = Link.Squat;
	const float CrouchStep = DeltaSeconds / FEnemyClimbPose::CrouchTime;
	ClimbPose.Crouch = FMath::Clamp(ClimbPose.Crouch + (EnemyCharacter->bIsCrouched && !EnemyCharacter->IsDead() ? CrouchStep : -CrouchStep), 0.f, 1.f);
	UpdateJumpPose(DeltaSeconds, Link.bInAir);
	const bool bEdge = Link.EdgeWeight > 0.f || Link.StepWeight > 0.f;
	const float Step = DeltaSeconds / FEnemyClimbPose::BlendTime;
	ClimbPose.Weight = FMath::Clamp(ClimbPose.Weight + (Pose.bActive || bEdge ? Step : -Step), 0.f, 1.f);
	if (bEdge)
	{
		// Both hands on the upper edge, then the left foot.
		const FTransform& MeshTransform = GetSkelMeshComponent()->GetComponentTransform();
		const FRotationMatrix Facing(FRotator(0.f, Link.Yaw, 0.f));
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FEnemyClimbPose::FLimb& Limb = ClimbPose.Limbs[Index];
			Limb.Weight = Index < 2 ? Link.EdgeWeight : Index == 2 ? Link.StepWeight : 0.f;
			if (Index == 2)
			{
				Limb.Bones[0] = TEXT("thigh_l");
				Limb.Bones[1] = TEXT("calf_l");
				Limb.Bones[2] = TEXT("foot_l");
				Limb.Target = MeshTransform.InverseTransformPosition(Link.Edge + Facing.TransformVector(FVector(22.0, -20.0, 27.0)));
				Limb.Pole = MeshTransform.InverseTransformVectorNoScale(Facing.TransformVector(FVector(0.8, -0.3, 0.5))).GetSafeNormal();
			}
			if (Index >= 2) { continue; }
			const TCHAR* Side = Index ? TEXT("r") : TEXT("l");
			const double Out = Index ? 1.0 : -1.0;
			Limb.Bones[0] = *FString::Printf(TEXT("upperarm_%s"), Side);
			Limb.Bones[1] = *FString::Printf(TEXT("lowerarm_%s"), Side);
			Limb.Bones[2] = *FString::Printf(TEXT("hand_%s"), Side);
			Limb.Target = MeshTransform.InverseTransformPosition(Link.Edge + Facing.TransformVector(FVector(2.0, Out * 32.0, 6.0)));
			Limb.Pole = MeshTransform.InverseTransformVectorNoScale(Facing.TransformVector(FVector(-0.4, Out * 0.9, -0.4))).GetSafeNormal();
		}
	}
	if (!Pose.bActive) { return; }

	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	const FPlayerLadderSettings& Rhythm = UEnemyTraversalComponent::GetRhythm();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const bool bHand = Index < 2;
		const bool bRight = (Index & 1) == 1;
		const TCHAR* Side = bRight ? TEXT("r") : TEXT("l");
		FEnemyClimbPose::FLimb& Limb = ClimbPose.Limbs[Index];
		Limb.Bones[0] = *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("upperarm") : TEXT("thigh"), Side);
		Limb.Bones[1] = *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("lowerarm") : TEXT("calf"), Side);
		Limb.Bones[2] = *FString::Printf(TEXT("%s_%s"), bHand ? TEXT("hand") : TEXT("foot"), Side);

		// The foot of the other side moves with a hand.
		const FLadderHandState Hold = Pose.Climb.GetHand(bHand ? bRight : !bRight, bHand ? Pose.Geometry.GetHandOffset(Rhythm) : 0, Rhythm);
		const double Out = bRight ? 1.0 : -1.0;
		// From the rung to the wrist or the ankle.
		const auto GetPlace = [&](int32 Rung) { return bHand ? Pose.Geometry.GetGrip(Rung, bRight) + FVector(-12.0, 0.0, -4.0) : FVector(-14.0, Out * 12.0, Pose.Geometry.GetRungHeight(Rung) + 14.0); };
		FVector Place = FMath::Lerp(GetPlace(Hold.FromRung), GetPlace(Hold.ToRung), Hold.Alpha);
		Place.X -= FMath::Sin(UE_PI * Hold.Alpha) * (bHand ? 12.0 : 9.0);
		Limb.Target = Mesh.InverseTransformPosition(Pose.Ladder.TransformPosition(Place));
		// Elbows down and outward, knees to the ladder and outward.
		const FVector Pole = bHand ? FVector(-0.4, Out * 0.8, -0.8) : FVector(0.8, Out * 0.7, 0.3);
		Limb.Pole = Mesh.InverseTransformVectorNoScale(Pose.Ladder.TransformVectorNoScale(Pole)).GetSafeNormal();
		Limb.Weight = Pose.Weight * (bHand && bRight ? 1.f - Traversal->GetAttackAlpha() : 1.f);
	}
}

void UEnemyAnimInstance::UpdateReachPose(float DeltaSeconds)
{
	constexpr float BlendTime = 0.25f;
	constexpr float LowestPress = 45.f;
	bool bPresses = false;
	FVector Places[2];
	bool bHolds[2] = { false, false };
	const UEnemyStateMachineComponent* State = EnemyCharacter->GetStateMachineComponent();
	if (State && !EnemyCharacter->IsDead()) { State->GetCabinetHands(Places[0], Places[1], bHolds[0], bHolds[1]); }
	if (!bHolds[0] && !bHolds[1] && State && !EnemyCharacter->IsDead())
	{
		FVector Button;
		bool bRight = false;
		if (State->GetPressHand(Button, bRight))
		{
			Places[bRight] = Button;
			bHolds[bRight] = true;
			bPresses = true;
		}
	}
	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	// Down to a button that is too low for the arm, until it is long enough.
	float Missing = 0.f;
	if (bPresses)
	{
		const TCHAR* Side = bHolds[1] ? TEXT("r") : TEXT("l");
		const FVector Shoulder = GetSkelMeshComponent()->GetSocketLocation(*FString::Printf(TEXT("upperarm_%s"), Side));
		const FVector Elbow = GetSkelMeshComponent()->GetSocketLocation(*FString::Printf(TEXT("lowerarm_%s"), Side));
		const FVector Wrist = GetSkelMeshComponent()->GetSocketLocation(*FString::Printf(TEXT("hand_%s"), Side));
		const FVector Place = Places[bHolds[1]];
		if (Place.Z < Shoulder.Z) { Missing = FVector::Dist(Place, Shoulder) - 12.f - FVector::Dist(Shoulder, Elbow) - FVector::Dist(Elbow, Wrist); }
	}
	if (!bPresses) { PressSquat = FMath::Max(0.f, PressSquat - LowestPress * DeltaSeconds / BlendTime); }
	else if (Missing > 0.f) { PressSquat = FMath::Min(LowestPress, PressSquat + FMath::Min(Missing, LowestPress * DeltaSeconds / BlendTime)); }
	ReachPose.Weight = 0.f;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FEnemyClimbPose::FLimb& Limb = ReachPose.Limbs[Index];
		Limb.Weight = FMath::Clamp(Limb.Weight + (bHolds[Index] ? DeltaSeconds : -DeltaSeconds) / BlendTime, 0.f, 1.f);
		if (Limb.Weight > 0.f) { ReachPose.Weight = 1.f; }
		if (!bHolds[Index]) { continue; }
		const TCHAR* Side = Index ? TEXT("r") : TEXT("l");
		Limb.Bones[0] = *FString::Printf(TEXT("upperarm_%s"), Side);
		Limb.Bones[1] = *FString::Printf(TEXT("lowerarm_%s"), Side);
		Limb.Bones[2] = *FString::Printf(TEXT("hand_%s"), Side);
		// The bone is the wrist: the palm is a hand's length farther.
		const FVector Shoulder = GetSkelMeshComponent()->GetSocketLocation(Limb.Bones[0]);
		Limb.Target = Mesh.InverseTransformPosition(Places[Index] - (Places[Index] - Shoulder).GetSafeNormal() * 12.0);
		// Elbows down and outward. The left side of the mesh is +X.
		Limb.Pole = FVector(Index ? -0.7 : 0.7, -0.3, -0.7).GetSafeNormal();
	}
}

void UEnemyAnimInstance::FindCrawlHold(const FVector& Home, FVector& OutPlace, FVector& OutNormal) const
{
	// From the middle of the body, where there is always room, so also round an inner corner.
	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	const FVector Middle = EnemyCharacter->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCrawlHold), false, EnemyCharacter);
	FHitResult Hit;
	if (EnemyCharacter->GetWorld()->LineTraceSingleByObjectType(Hit, Middle, Middle + (Home - Middle) * 2.5, FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Hit.bStartPenetrating)
	{
		OutPlace = Hit.ImpactPoint;
		OutNormal = Hit.ImpactNormal;
		return;
	}
	OutPlace = Home;
	OutNormal = Mesh.GetUnitAxis(EAxis::Z);
}

void UEnemyAnimInstance::UpdateCrawlPose(float DeltaSeconds)
{
	const UEnemyTraversalComponent* Traversal = EnemyCharacter->GetTraversalComponent();
	const bool bLies = Traversal && Traversal->LiesInPassage();
	CrawlPose.Limp = FMath::Clamp(CrawlPose.Limp + (bLies ? DeltaSeconds : -DeltaSeconds) / 0.4f, 0.f, 1.f);
	const float Wanted = Traversal && (Traversal->IsOnSurface() || bLies) ? Traversal->GetSurfacePose().Crawl : 0.f;
	const bool bStarts = CrawlPose.Weight <= 0.f;
	const bool bNarrow = bLies || (Traversal && Traversal->IsMoving() && Traversal->GetPassage());
	CrawlPose.Narrow = bStarts ? (bNarrow ? 1.f : 0.f) : FMath::FInterpConstantTo(CrawlPose.Narrow, bNarrow ? 1.f : 0.f, DeltaSeconds, 4.f);
	CrawlPose.Weight = Wanted > 0.f || (Traversal && (Traversal->IsOnSurface() || bLies)) ? Wanted : FMath::Max(0.f, CrawlPose.Weight - DeltaSeconds / FEnemyCrawlPose::LeaveTime);
	if (CrawlPose.Weight <= 0.f || DeltaSeconds <= 0.f) { return; }

	// Homes in units of the mesh, the rest in centimetres.
	static const FVector Homes[4] = { FVector(27.0, 42.0, 0.0), FVector(-27.0, 42.0, 0.0), FVector(32.0, -46.0, 0.0), FVector(-32.0, -46.0, 0.0) };
	static const FVector NarrowHomes[4] = { FVector(19.0, 44.0, 0.0), FVector(-19.0, 44.0, 0.0), FVector(18.0, -68.0, 0.0), FVector(-18.0, -68.0, 0.0) };
	constexpr float StepLength = 26.f, LongestReach = 55.f, StepTime = 0.17f, LongestLead = 32.f, StepHeight = 13.f;
	constexpr float WristHeight = 8.f, AnkleHeight = 11.f;
	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	bool bNeeds[4] = { false, false, false, false };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FEnemyCrawlPose::FLimb& Limb = CrawlPose.Limbs[Index];
		const FVector Home = Mesh.TransformPosition(FMath::Lerp(Homes[Index], NarrowHomes[Index], CrawlPose.Narrow));
		if (bStarts)
		{
			Limb = FEnemyCrawlPose::FLimb();
			Limb.Home = Home;
			FindCrawlHold(Home, Limb.Planted, Limb.Normal);
		}
		Limb.HomeVelocity = FMath::Lerp(Limb.HomeVelocity, (Home - Limb.Home) / DeltaSeconds, FMath::Min(1.f, DeltaSeconds * 15.f));
		Limb.Home = Home;
		if (Limb.Step < 1.f) { Limb.Step = FMath::Min(1.f, Limb.Step + DeltaSeconds / StepTime); }
		bNeeds[Index] = Limb.Step >= 1.f && FVector::Dist(Limb.Planted, Home) > StepLength;
	}
	// One hand and the opposite foot together, while the others hold.
	int32 Pair = INDEX_NONE;
	float Farthest = 0.f;
	for (int32 First = 0; First < 2; ++First)
	{
		const int32 Foot = 3 - First, OtherHand = 1 - First, OtherFoot = 2 + First;
		if (CrawlPose.Limbs[OtherHand].Step < 1.f || CrawlPose.Limbs[OtherFoot].Step < 1.f || CrawlPose.Limbs[First].Step < 1.f || CrawlPose.Limbs[Foot].Step < 1.f || (!bNeeds[First] && !bNeeds[Foot])) { continue; }
		const float Far = FMath::Max(FVector::Dist(CrawlPose.Limbs[First].Planted, CrawlPose.Limbs[First].Home), FVector::Dist(CrawlPose.Limbs[Foot].Planted, CrawlPose.Limbs[Foot].Home));
		if (Far > Farthest)
		{
			Farthest = Far;
			Pair = First;
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FEnemyCrawlPose::FLimb& Limb = CrawlPose.Limbs[Index];
		// Round a corner a limb may be left behind: it does not wait for its turn.
		const bool bLate = Limb.Step >= 1.f && FVector::Dist(Limb.Planted, Limb.Home) > LongestReach;
		if (bLate || (Pair != INDEX_NONE && (Index == Pair || Index == 3 - Pair)))
		{
			Limb.From = Limb.Planted;
			Limb.FromNormal = Limb.Normal;
			Limb.Step = 0.f;
			// Ahead of its place, so that it is there in the middle of the time it holds.
			FindCrawlHold(Limb.Home + (Limb.HomeVelocity * StepTime * 1.5f).GetClampedToMaxSize(LongestLead + StepTime * Limb.HomeVelocity.Size()), Limb.Planted, Limb.Normal);
		}
		const float Alpha = FMath::SmoothStep(0.f, 1.f, Limb.Step);
		const FVector Normal = Limb.Step < 1.f ? FMath::Lerp(Limb.FromNormal, Limb.Normal, Alpha).GetSafeNormal() : Limb.Normal;
		FVector Place = (Limb.Step < 1.f ? FMath::Lerp(Limb.From, Limb.Planted, Alpha) : Limb.Planted) + Normal * (FMath::Sin(UE_PI * Limb.Step) * StepHeight);
		// A blow: the right hand shoots out ahead.
		if (Index == 1 && !bLies) { Place += (Mesh.GetUnitAxis(EAxis::Y) * 75.0 + Normal * 32.0) * Traversal->GetAttackAlpha(); }
		Limb.TargetNormal = Mesh.InverseTransformVectorNoScale(Normal).GetSafeNormal();
		Limb.Target = Mesh.InverseTransformPosition(Place) + Limb.TargetNormal * (Index < 2 ? WristHeight : AnkleHeight);
	}
	CrawlPose.Sway = FMath::FInterpTo(CrawlPose.Sway, FMath::Clamp(static_cast<float>(CrawlPose.Limbs[1].Target.Y - CrawlPose.Limbs[0].Target.Y) * 0.35f, -10.f, 10.f), DeltaSeconds, 12.f);
}

void UEnemyAnimInstance::UpdateAttackPose(float DeltaSeconds)
{
	/** A moment of a motion. Hand and elbow as in FEnemyAttackPose::FArm: first the striking arm, then the other one. */
	struct FKey { FVector Hand; FVector Elbow; FVector OtherHand; FVector OtherElbow; float Twist; float Lean; float Squat; };
	// Drawn back, at the target, swung through. The chest turns towards the striking arm first. Mirrored for the left arm.
	static const FVector Low(0.7, -0.3, -0.7), High(0.9, -0.3, 0.3), Back(0.5, -0.8, 0.1);
	static const FKey Rake[3] = {
		{ FVector(0.55, -0.35, 0.65), High, FVector(0.1, 0.6, -0.1), Low, 38.f, -6.f, 4.f },
		{ FVector(0.0, 1.0, 0.1), High, FVector(0.5, 0.1, -0.55), Back, -8.f, 16.f, 7.f },
		{ FVector(-0.65, 0.5, -0.45), FVector(0.8, 0.2, 0.4), FVector(0.6, -0.3, -0.55), Back, -38.f, 22.f, 8.f } };
	static const FKey Smash[3] = {
		{ FVector(0.15, -0.15, 0.9), FVector(0.9, 0.5, 0.2), FVector(0.15, -0.15, 0.9), FVector(0.9, 0.5, 0.2), 0.f, -14.f, 0.f },
		{ FVector(-0.1, 1.0, 0.1), FVector(0.9, 0.0, 0.3), FVector(-0.1, 1.0, 0.1), FVector(0.9, 0.0, 0.3), 0.f, 20.f, 8.f },
		{ FVector(-0.05, 0.6, -0.7), Low, FVector(-0.05, 0.6, -0.7), Low, 0.f, 34.f, 14.f } };
	static const FKey Stab[3] = {
		{ FVector(0.3, -0.35, -0.1), FVector(0.4, -1.0, 0.0), FVector(0.0, 0.65, 0.05), Low, 45.f, 0.f, 5.f },
		{ FVector(-0.1, 1.0, 0.0), Low, FVector(0.4, -0.1, -0.5), Back, -30.f, 16.f, 9.f },
		{ FVector(-0.15, 0.95, -0.15), Low, FVector(0.45, -0.25, -0.5), Back, -36.f, 20.f, 10.f } };
	static const FKey Pincer[3] = {
		{ FVector(0.9, -0.15, 0.25), FVector(0.6, -0.9, 0.2), FVector(0.9, -0.15, 0.25), FVector(0.6, -0.9, 0.2), 0.f, -8.f, 4.f },
		{ FVector(0.05, 1.0, 0.0), High, FVector(0.05, 1.0, 0.0), High, 0.f, 16.f, 8.f },
		{ FVector(-0.4, 0.7, -0.15), FVector(1.0, 0.1, 0.0), FVector(-0.4, 0.7, -0.15), FVector(1.0, 0.1, 0.0), 0.f, 24.f, 10.f } };
	/** The hands rush at the target during the last part of the windup. */
	constexpr float Release = 0.62f;

	const UEnemyStateMachineComponent* State = EnemyCharacter->GetStateMachineComponent();
	const FEnemyAttackAction* Action = State ? &State->GetAttackAction() : nullptr;
	if (!Action || !Action->bActive || EnemyCharacter->IsDead())
	{
		// Lets the arms go from where they are.
		const float Left = FMath::Max(0.f, AttackPose.Weight - DeltaSeconds / FEnemyAttackPose::CancelTime);
		AttackPose.Squat *= AttackPose.Weight > 0.f ? Left / AttackPose.Weight : 0.f;
		for (FVector& Foot : AttackPose.Feet) { Foot *= AttackPose.Weight > 0.f ? Left / AttackPose.Weight : 0.f; }
		AttackPose.Weight = Left;
		return;
	}

	const float Age = Action->Age;
	const FKey* Keys = Action->Motion == EEnemyAttackMotion::Smash ? Smash : Action->Motion == EEnemyAttackMotion::Stab ? Stab : Action->Motion == EEnemyAttackMotion::Pincer ? Pincer : Rake;
	int32 First = 0;
	float Alpha = 0.f;
	if (Age >= Action->Windup)
	{
		First = 1;
		Alpha = Action->Follow > 0.f ? FMath::Clamp((Age - Action->Windup) / Action->Follow, 0.f, 1.f) : 1.f;
		Alpha = 1.f - FMath::Square(1.f - Alpha);
	}
	else { Alpha = FMath::Pow(FMath::Max(0.f, Age / Action->Windup - Release) / (1.f - Release), 1.6f); }
	const FKey& From = Keys[First];
	const FKey& To = Keys[First + 1];
	// Arms swing round the shoulder instead of through it. Only a stab goes straight.
	const auto Blend = [&](const FVector& A, const FVector& B)
	{
		const FVector Straight = FMath::Lerp(A, B, Alpha);
		return Action->Motion == EEnemyAttackMotion::Stab ? Straight : Straight.GetSafeNormal() * FMath::Lerp(A.Size(), B.Size(), static_cast<double>(Alpha));
	};

	const float DrawBack = Action->Windup > 0.f ? FMath::SmoothStep(0.f, Action->Windup * 0.6f, Age) : FMath::Clamp(Age / 0.06f, 0.f, 1.f);
	AttackPose.Weight = Age <= Action->Windup + Action->Follow ? FMath::Max(DrawBack, Age > Action->Windup ? AttackPose.Weight : 0.f) : 1.f - FMath::SmoothStep(0.f, Action->Return, Age - Action->Windup - Action->Follow);
	const int32 Main = Action->Motion == EEnemyAttackMotion::RakeLeft ? 0 : 1;
	AttackPose.Arms[Main] = { Blend(From.Hand, To.Hand), Blend(From.Elbow, To.Elbow), First == 0 ? Alpha : 1.f - Alpha };
	AttackPose.Arms[1 - Main] = { Blend(From.OtherHand, To.OtherHand), Blend(From.OtherElbow, To.OtherElbow), Keys == Smash || Keys == Pincer ? AttackPose.Arms[Main].Reach : 0.f };
	AttackPose.Twist = FMath::Lerp(From.Twist, To.Twist, Alpha) * (Main == 1 ? 1.f : -1.f);
	AttackPose.Lean = FMath::Lerp(From.Lean, To.Lean, Alpha);
	AttackPose.Squat = FMath::Lerp(From.Squat, To.Squat, Alpha) * AttackPose.Weight;

	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	AttackPose.Aim = Mesh.InverseTransformPosition(Action->AimPoint);
	// Bends down to a player who crouches or lies.
	const float Drop = static_cast<float>(Mesh.InverseTransformPosition(GetSkelMeshComponent()->GetSocketLocation(TEXT("spine_03"))).Z - AttackPose.Aim.Z);
	const float Low01 = FMath::Clamp((Drop - 25.f) / 50.f, 0.f, 1.f) * (First == 0 ? Alpha : 1.f);
	AttackPose.Lean += 30.f * Low01;
	AttackPose.Squat += 18.f * Low01 * AttackPose.Weight;

	// The step: the left foot, which the clip has in front, is lifted and set down farther ahead. The right one pushes and stays behind.
	// Both come back under the body after the blow.
	const bool bSteps = Action->bLunge && Action->LungeLength > 1.f;
	const float Step = bSteps ? FMath::Min(1.f, Action->GetLungeAlpha() / 0.85f) : 0.f;
	const float Recover = First == 0 ? 0.f : FMath::SmoothStep(0.f, FMath::Max(Action->Follow + Action->Return * 0.5f, 0.01f), Age - Action->Windup);
	const double Ahead = FMath::SmoothStep(0.f, 1.f, Step) * (1.f - Recover);
	AttackPose.Feet[0] = FVector(0.0, 16.0 * Ahead, bSteps ? 14.0 * FMath::Sin(UE_PI * Step) : 0.0);
	AttackPose.Feet[1] = FVector(0.0, -14.0 * Ahead, 3.0 * Ahead);
	AttackPose.Squat += 6.f * Ahead;
}

void UEnemyAnimInstance::UpdateHeadLook(float DeltaSeconds)
{
	const UEnemyStateMachineComponent* State = EnemyCharacter->GetStateMachineComponent();
	const ACharacterPlayer* Player = State ? Cast<ACharacterPlayer>(State->GetTrackedTarget()) : nullptr;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	// Only what it sees: the head must not give away a player it just hears or remembers.
	bool bLooks = bLookAtPlayer && IsValid(Player) && !Player->IsDead() && !EnemyCharacter->IsDead() && State->IsTargetCurrentlyVisible() && !State->IsFlashBlind() && !State->IsGasBlind();
	if (bLooks)
	{
		// From between the eyes, which are a little above the bone of the head.
		const FTransform Head = Mesh->GetSocketTransform(TEXT("head"));
		const FVector Face = Player->GetCameraComponent() ? Player->GetCameraComponent()->GetComponentLocation() : Player->GetPawnViewLocation();
		const FVector Direction = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Face - Head.TransformPosition(FVector(7.0, 0.0, 0.0))).GetSafeNormal();
		const float Away = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Direction.Y, -1.0, 1.0)));
		bLooks = Away <= LookFacingAngle + (HeadLook.bLooks ? 15.f : 0.f);
		if (bLooks)
		{
			const float Yaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Direction.X, Direction.Y)), -LookMaxYaw, LookMaxYaw);
			const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Direction.Z, -1.0, 1.0))), -LookMaxPitch, LookMaxPitch);
			const bool bStarts = HeadLook.Weight <= 0.f;
			HeadLook.Yaw = bStarts ? Yaw : FMath::FInterpTo(HeadLook.Yaw, Yaw, DeltaSeconds, LookFollowSpeed);
			HeadLook.Pitch = bStarts ? Pitch : FMath::FInterpTo(HeadLook.Pitch, Pitch, DeltaSeconds, LookFollowSpeed);
		}
	}
	HeadLook.bLooks = bLooks;
	HeadLook.Weight = FMath::Clamp(HeadLook.Weight + (bLooks ? DeltaSeconds : -DeltaSeconds) / FMath::Max(LookBlendTime, 0.01f), 0.f, 1.f);
}

void UEnemyAnimInstance::UpdateJumpPose(float DeltaSeconds, bool bInAir)
{
	if (bInAir && JumpWeight <= 0.f)
	{
		UAnimSequence* Clip = EnemyCharacter->GetStateMachineComponent() ? EnemyCharacter->GetStateMachineComponent()->GetTraversalSettings().JumpAnimation.LoadSynchronous() : nullptr;
		JumpAnimation = Clip && CurrentSkeleton && CurrentSkeleton->IsCompatibleForEditor(Clip->GetSkeleton()) ? Clip : nullptr;
		JumpAge = 0.f;
	}
	JumpAge += DeltaSeconds;
	JumpWeight = JumpAnimation ? FMath::Clamp(JumpWeight + (bInAir ? DeltaSeconds : -DeltaSeconds) / FEnemyClimbPose::BlendTime, 0.f, 1.f) : 0.f;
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
