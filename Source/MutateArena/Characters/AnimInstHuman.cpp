#include "AnimInstHuman.h"

#include "HumanCharacter.h"
#include "Components/CombatComponent.h"
#include "Components/MAMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet/KismetMathLibrary.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Equipments/Weapon.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "ReferenceSkeleton.h"

// 使用具名命名空间，避免 Unity Build 与 AnimInstMutant.cpp 合并编译时同名常量重定义
namespace AnimInstHumanConstants
{
	// 站/蹲四象限脊椎俯仰分担比例（余角交由颈/头与绕肩双臂补满 ±90°）
	constexpr float StandUpSpineRatio    = 35.f / 90.f;
	constexpr float StandDownSpineRatio  = 55.f / 90.f;
	constexpr float CrouchUpSpineRatio   = 40.f / 90.f;
	constexpr float CrouchDownSpineRatio = 35.f / 90.f;

	constexpr float PoseInterpSpeed        = 25.f;
	constexpr float RemotePitchInterpSpeed = 45.f;

	// MetaHuman 5 节脊椎与 3 节颈头俯仰递进权重（全部非零，总和各为 1.0）
	constexpr float Spine01Weight = 0.10f;
	constexpr float Spine02Weight = 0.15f;
	constexpr float Spine03Weight = 0.20f;
	constexpr float Spine04Weight = 0.25f;
	constexpr float Spine05Weight = 0.30f;

	constexpr float Neck01Weight = 0.30f;
	constexpr float Neck02Weight = 0.30f;
	constexpr float HeadWeight   = 0.40f;

	// 持枪大角度俯仰时的角色水平空间避让偏移 (+X=水平向前, +Y=左右, +Z=竖直向上)
	const FVector WeaponUpClearance(10.f, 0.f, 6.f);
	const FVector WeaponDownClearance(12.f, 0.f, 0.f);
}

void UAnimInstHuman::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// 缓存当前武器的 3P 机瞄举枪偏移与歪头贴腮角度供工作线程安全读取
	if (CombatComp)
	{
		if (AWeapon* CurWeapon = CombatComp->GetCurWeapon(); CurWeapon && CurWeapon->FragWeapon)
		{
			// 3P 机瞄偏移：叠加在腰射右手基准骨骼 (VB spine_05_hand_r) 上的举枪增量偏移。
			// 标准坐标系下：向后抵肩(-X)、向左靠拢胸口中心(-Y)、向上抬起迎合右脸颊贴腮(+Z)，按 ADSScale 缩放。
			const FVector Base3PRaiseOffset(-2.f, -6.f, 6.f);
			CachedADSOffsetLoc = Base3PRaiseOffset * GetADSOffsetScale();
			CachedADSOffsetQuat = FQuat::Identity;
			CachedADSPivotOffset = FVector::ZeroVector;
			CachedADSHeadTiltRot = CurWeapon->FragWeapon->ADSHeadTiltRotation3P;
		}
		else
		{
			CachedADSHeadTiltRot = FRotator::ZeroRotator;
		}
	}

	USkeletalMeshComponent* SkelMesh = GetSkelMeshComponent();
	if (!SkelMesh)
	{
		return;
	}

	// 仅首次从静态参考骨架计算 upperarm_r 在 spine_05 局部空间下的偏移，彻底规避 CR_Human PBIK 反馈环路
	if (!bHasCachedShoulderLocal)
	{
		if (const USkeletalMesh* SkelMeshAsset = SkelMesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& RefSkel = SkelMeshAsset->GetRefSkeleton();
			const int32 UpperArmIdx = RefSkel.FindBoneIndex(Bones::RightUpperArm);
			const int32 Spine05Idx = RefSkel.FindBoneIndex(Bones::Spine05);
			if (UpperArmIdx != INDEX_NONE && Spine05Idx != INDEX_NONE)
			{
				FTransform RelTM = FTransform::Identity;
				int32 CurIdx = UpperArmIdx;
				while (CurIdx != INDEX_NONE && CurIdx != Spine05Idx)
				{
					RelTM = RelTM * RefSkel.GetRefBonePose()[CurIdx];
					CurIdx = RefSkel.GetParentIndex(CurIdx);
				}
				if (CurIdx == Spine05Idx)
				{
					UpperArmInSpine05Local = RelTM.GetLocation();
					bHasCachedShoulderLocal = true;
				}
			}
		}
	}

	// 读取上一帧动画求值后的 VB spine_05_hand_r 与 spine_05 组件空间变换，并用上一帧实际生效的 SpinePitch 剥离脊椎俯仰，
	// 还原为平视 SpineStd 空间下的纯净手部朝向与肩手力臂（消除快甩鼠标时上一帧与当前帧俯仰差带来的 1 帧滞后）
	int32 HandBoneIdx = SkelMesh->GetBoneIndex(Bones::VBRightHand);
	if (HandBoneIdx == INDEX_NONE)
	{
		HandBoneIdx = SkelMesh->GetBoneIndex(Bones::RightHand);
	}
	const int32 Spine05BoneIdx = SkelMesh->GetBoneIndex(Bones::Spine05);
	if (HandBoneIdx != INDEX_NONE && Spine05BoneIdx != INDEX_NONE)
	{
		const FTransform HandCompTM = SkelMesh->GetBoneTransform(HandBoneIdx, FTransform::Identity);
		const FTransform Spine05CompTM = SkelMesh->GetBoneTransform(Spine05BoneIdx, FTransform::Identity);

		const FQuat PrevSpineStdToComp = FRotator(0.f, 90.f, 0.f).Quaternion() * FRotator(SpinePitch, 0.f, 0.f).Quaternion();
		const FQuat InvPrevSpineStd = PrevSpineStdToComp.Inverse();

		CachedHandRotInSpineStd = (InvPrevSpineStd * HandCompTM.GetRotation()).GetNormalized();
		const FVector ShoulderCompLoc = Spine05CompTM.TransformPosition(UpperArmInSpine05Local);
		CachedShoulderToHandInSpineStd = InvPrevSpineStd.RotateVector(HandCompTM.GetLocation() - ShoulderCompLoc);
	}
}

void UAnimInstHuman::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	using namespace AnimInstHumanConstants;

	if (HumanChar)
	{
		// 先更新 AimYaw、AimPitch 与分段脊椎俯仰，确保后续 Super 调用 BuildWeaponPivotOffsetTransform 时使用本帧最新角度
		const FRotator AimRotation = HumanChar->GetBaseAimRotation();
		const FRotator MovementRotation = UKismetMathLibrary::MakeRotFromX(HumanChar->GetVelocity());
		const FRotator DiffRotation = UKismetMathLibrary::NormalizedDeltaRotator(MovementRotation, AimRotation);
		AimYaw = DiffRotation.Yaw;

		const float RawAimPitch = HumanChar->AimPitch;
		if (HumanChar->IsLocallyControlled() || HumanChar->bIsCurrentViewTarget)
		{
			AimPitch = RawAimPitch;
		}
		else
		{
			// 远端模拟代理的 RemoteViewPitch 经网络 uint8 压缩，做轻量平滑消除阶梯感
			AimPitch = FMath::FInterpTo(AimPitch, RawAimPitch, DeltaSeconds, RemotePitchInterpSpeed);
		}

		const bool bCurrentlyOnLadder = MovementComp && MovementComp->MovementMode == MOVE_Custom && MovementComp->CustomMovementMode == CMOVE_Ladder;
		CrouchPitchAlpha = FMath::FInterpTo(CrouchPitchAlpha, HumanChar->bIsCrouched ? 1.f : 0.f, DeltaSeconds, PoseInterpSpeed);
		LadderSuppressAlpha = FMath::FInterpTo(LadderSuppressAlpha, bCurrentlyOnLadder ? 1.f : 0.f, DeltaSeconds, PoseInterpSpeed);

		const float BodyAimPitch = AimPitch * (1.f - LadderSuppressAlpha);
		const float StandSpinePitch = BodyAimPitch * (BodyAimPitch >= 0.f ? StandUpSpineRatio : StandDownSpineRatio);
		const float CrouchSpinePitch = BodyAimPitch * (BodyAimPitch >= 0.f ? CrouchUpSpineRatio : CrouchDownSpineRatio);
		SpinePitch = FMath::Lerp(StandSpinePitch, CrouchSpinePitch, CrouchPitchAlpha);
		RemainArmPitch = BodyAimPitch - SpinePitch;

		// MetaHuman BodyMesh 组件空间 +Y=前, +X=左，向上抬头俯仰对应绕组件 X 轴负向旋转 (Roll = -Pitch)
		Spine01Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine01Weight);
		Spine02Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine02Weight);
		Spine03Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine03Weight);
		Spine04Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine04Weight);
		Spine05Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine05Weight);
	}

	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	// 颈/头直接补齐视线余角，并叠加 3P 瞄准歪头贴腮旋转（播放换弹/切枪蒙太奇时歪头自动回正）
	const float RemainNeckPitch = AimPitch - SpinePitch;
	const FQuat Neck01PitchQuat = FRotator(0.f, 0.f, -RemainNeckPitch * Neck01Weight).Quaternion();
	const FQuat Neck02PitchQuat = FRotator(0.f, 0.f, -RemainNeckPitch * Neck02Weight).Quaternion();
	HeadRotation = FRotator(0.f, 0.f, -RemainNeckPitch * HeadWeight);

	const FRotator CurrentStdTilt = FMath::Lerp(FRotator::ZeroRotator, CachedADSHeadTiltRot, SmoothAimAlpha);
	// 歪头绕视线正前方滚动，按完整 AimPitch 对齐当前头部视线轴
	const FQuat AimStdToComp = FRotator(0.f, 90.f, 0.f).Quaternion() * FRotator(AimPitch, 0.f, 0.f).Quaternion();
	const FQuat CompSpaceTiltQuat = AimStdToComp * CurrentStdTilt.Quaternion() * AimStdToComp.Inverse();

	// 先施加颈部俯仰再绕视线轴侧倾歪头（使用四元数合成避免大俯仰角下欧拉角万向锁畸变）
	Neck01Rotation = (FQuat::Slerp(FQuat::Identity, CompSpaceTiltQuat, 0.4f) * Neck01PitchQuat).GetNormalized().Rotator();
	Neck02Rotation = (FQuat::Slerp(FQuat::Identity, CompSpaceTiltQuat, 0.6f) * Neck02PitchQuat).GetNormalized().Rotator();
}

FTransform UAnimInstHuman::BuildWeaponPivotOffsetTransform(const FVector& StdLocation, const FQuat& StdRotation) const
{
	using namespace AnimInstHumanConstants;

	// 1. 主/副武器在换弹/拉栓蒙太奇期间随 SwaySuppressAlpha 平滑回正；近战与投掷物全程 100% 启用，保证挥刀/投掷动作补满 ±90°
	const float ArmPitch = bHasWeapon
		? (RemainArmPitch * SwaySuppressAlpha)
		: (EquipmentName != EEquipmentName::None ? RemainArmPitch : 0.f);
	FVector FinalSpineStdLoc = StdLocation;
	FQuat FinalSpineStdRot = StdRotation;

	if (!FMath::IsNearlyZero(ArmPitch, 1e-3f))
	{
		const FQuat ArmPitchQuat = FRotator(ArmPitch, 0.f, 0.f).Quaternion();
		FinalSpineStdLoc = ArmPitchQuat.RotateVector(CachedShoulderToHandInSpineStd + StdLocation) - CachedShoulderToHandInSpineStd;
		FinalSpineStdRot = (ArmPitchQuat * StdRotation).GetNormalized();

		// 在角色水平基准空间 (+X=水平向前远离身体, +Y=左右保持0对齐瞄准线, +Z=竖直向上) 计算避让位移再转入 SpineStd：
		// 抬头向前向上推举让开下巴并对齐仰视视线；低头纯水平向前推开远离胸腹且不下压枪口
		if (bHasWeapon)
		{
			const float PitchRatio = FMath::Clamp((AimPitch / 90.f) * (1.f - LadderSuppressAlpha), -1.f, 1.f) * SwaySuppressAlpha;
			const FVector CharSpaceClearance = (PitchRatio >= 0.f)
				? (WeaponUpClearance * PitchRatio)
				: (WeaponDownClearance * -PitchRatio);
			FinalSpineStdLoc += FRotator(-SpinePitch, 0.f, 0.f).Quaternion().RotateVector(CharSpaceClearance);
		}
	}

	// 2. 第三人称关卡序列动画中 hand_r 随不同枪械握持姿势旋转，而 CR_Human 中 Multiply(A, B) 会将 A 放在 B (VB spine_05_hand_r) 的局部空间下计算。
	//    乘以 CachedHandRotInSpineStd.Inverse() 抵消平视手部基准旋转，使标准坐标系的偏移与旋转严格对齐当前脊椎俯仰后的方向！
	const FQuat SpineStdToBone = CachedHandRotInSpineStd.Inverse();
	const FVector BoneSpaceLoc = SpineStdToBone.RotateVector(FinalSpineStdLoc);
	const FQuat BoneSpaceRot = (SpineStdToBone * FinalSpineStdRot * SpineStdToBone.Inverse()).GetNormalized();

	return FTransform(BoneSpaceRot, BoneSpaceLoc, FVector::OneVector);
}

USkeletalMeshComponent* UAnimInstHuman::GetTargetWeaponMesh(const AWeapon* Weapon) const
{
	return Weapon ? Weapon->EquipmentMesh : nullptr;
}
