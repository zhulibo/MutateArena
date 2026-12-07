#pragma once

#include "CoreMinimal.h"
#include "AnimInstHumanBase.h"
#include "AnimInstHuman.generated.h"

/**
 * 第三人称人类全身动画实例 (BodyMesh / MetaHuman)
 * 继承自 UAnimInstHumanBase：
 * - 第三人称各枪械在 hand_r 上建有独立插槽，关卡序列制作动画时旋转了 hand_r 与插槽来适配双手握枪。
 * - 俯仰瞄准完全在 C++ 中解算：将 AimPitch 拆分为 spine_01~05（站/蹲分段防穿大腿）与 neck_01/02 + head，
 *   并在持枪时将未转足的余角以右肩关节 upperarm_r 为轴合入 Ctrl_WeaponPivot，实现站/蹲全姿态垂直 ±90°。
 * - 重写 BuildWeaponPivotOffsetTransform，结合虚拟骨骼 VB spine_05_hand_r 当前帧的动画朝向与实际 SpinePitch，
 *   将 UFragWeapon 中按 UE 标准语义坐标系 (X=前后, Y=左右, Z=上下) 配置的参数动态转换到 Ctrl_WeaponPivot 局部空间。
 */
UCLASS(Abstract)
class MUTATEARENA_API UAnimInstHuman : public UAnimInstHumanBase
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

protected:
	virtual FTransform BuildWeaponPivotOffsetTransform(const FVector& StdLocation, const FQuat& StdRotation) const override;
	virtual USkeletalMeshComponent* GetTargetWeaponMesh(const AWeapon* Weapon) const override;

	// 第三人称机瞄举枪位移与动态弧线按 50% 缩放，自然表现举枪贴腮，避免动作幅度过大或枪托穿插胸口
	virtual float GetADSOffsetScale() const override { return 0.5f; }
	// 第三人称从远距离观察，呼吸晃动与开火后坐力幅度适当放大以便其他玩家清晰感知
	virtual float GetProceduralMotionScale() const override { return 1.3f; }

protected:
	UPROPERTY(BlueprintReadOnly)
	float AimYaw = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float AimPitch = 0.f;

	// 组件空间附加旋转（在 ABP_Human 中以 Add to Existing 叠加到对应骨骼）
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine01Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine02Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine03Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine04Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine05Rotation = FRotator::ZeroRotator;
	// 合并了颈部俯仰与 3P 开镜歪头贴腮旋转
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Neck01Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Neck02Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator HeadRotation = FRotator::ZeroRotator;

private:
	// 参考姿势下右肩关节 upperarm_r 在 spine_05 局部空间的静态坐标（不受 CR_Human PBIK 影响）
	bool bHasCachedShoulderLocal = false;
	FVector UpperArmInSpine05Local = FVector::ZeroVector;

	// 主线程剥离上一帧 SpinePitch 后缓存的纯平视 SpineStd 空间手部朝向与肩手力臂向量
	FQuat CachedHandRotInSpineStd = FQuat::Identity;
	FVector CachedShoulderToHandInSpineStd = FVector::ZeroVector;
	// 主线程缓存的当前武器 3P 歪头贴腮旋转
	FRotator CachedADSHeadTiltRot = FRotator::ZeroRotator;

	// 动画工作线程平滑状态与本帧俯仰拆分角度
	float CrouchPitchAlpha = 0.f;
	float LadderSuppressAlpha = 0.f;
	float SpinePitch = 0.f;
	float RemainArmPitch = 0.f;
};
