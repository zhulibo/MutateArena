#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AnimInstHuman_Layer.generated.h"

class AHumanCharacter;
class UCombatComponent;
class UMAMovementComponent;

UCLASS(Abstract)
class MUTATEARENA_API UAnimInstHuman_Layer : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

protected:
	UPROPERTY()
	TObjectPtr<AHumanCharacter> HumanChar;
	UPROPERTY()
	TObjectPtr<UCombatComponent> CombatComp;
	UPROPERTY()
	TObjectPtr<UMAMovementComponent> MovementComp;

	// 驱动 EquipmentLocomotion 中站姿/蹲姿持枪 Idle 切换
	UPROPERTY(BlueprintReadOnly)
	bool bIsCrouched = false;

	// 主动画 Layered blend per bone 必须勾选 Mesh Space Rotation Blend，不然平视持枪俯仰会有误差，因为 pelvis 采集自 Human_Idle， spine_01 以上骨骼采集自对应枪械的 idle
};
