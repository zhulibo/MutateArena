#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AnimInstMutant.generated.h"

class AMutantCharacter;
class UPlayerSubsystem;
class UMAMovementComponent;
class APlayerController;

UCLASS(Abstract)
class MUTATEARENA_API UAnimInstMutant : public UAnimInstance
{
	GENERATED_BODY()

public:
	UAnimInstMutant();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

protected:
	UPROPERTY()
	TObjectPtr<AMutantCharacter> MutantChar;
	UPROPERTY()
	TObjectPtr<UMAMovementComponent> MovementComp;
	UPROPERTY()
	TObjectPtr<UPlayerSubsystem> PlayerSubsystem;
	UPROPERTY()
	TObjectPtr<APlayerController> PlayerController;
	
	UPROPERTY(BlueprintReadOnly)
	bool bIsOnLadder;
	UPROPERTY(BlueprintReadOnly)
	float Speed;
	UPROPERTY(BlueprintReadOnly)
	float WalkPlayRate = 1.f;
	UPROPERTY(BlueprintReadOnly)
	bool bIsInAir;
	UPROPERTY(BlueprintReadOnly)
	bool bIsAccelerating;
	UPROPERTY(BlueprintReadOnly)
	bool bIsCrouched;
	UPROPERTY(BlueprintReadOnly)
	float AimYaw = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float AimPitch = 0.f;

	// 组件空间附加旋转（在突变体 ABP 中以 Add to Existing 叠加到对应骨骼）
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine01Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine02Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator Spine03Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator NeckRotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator HeadRotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category = "Pitch")
	FRotator ArmRotation = FRotator::ZeroRotator;

private:
	float CrouchPitchAlpha = 0.f;
	float LadderSuppressAlpha = 0.f;
	
};