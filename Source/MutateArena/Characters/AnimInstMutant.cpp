#include "AnimInstMutant.h"

#include "Components/MAMovementComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/System/PlayerSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetMathLibrary.h"

// 使用具名命名空间，避免 Unity Build 与 AnimInstHuman.cpp 合并编译时同名常量重定义
namespace AnimInstMutantConstants
{
	// 站/蹲四象限脊椎俯仰分担比例（余角交由颈/头与双肩大臂补满 ±90°）
	constexpr float StandUpSpineRatio    = 35.f / 90.f;
	constexpr float StandDownSpineRatio  = 55.f / 90.f;
	constexpr float CrouchUpSpineRatio   = 40.f / 90.f;
	constexpr float CrouchDownSpineRatio = 35.f / 90.f;

	constexpr float PoseInterpSpeed        = 25.f;
	constexpr float RemotePitchInterpSpeed = 45.f;

	// 突变体 3 节脊椎与 2 节颈头俯仰递进权重（全部非零，总和各为 1.0）
	constexpr float Spine01Weight = 0.20f;
	constexpr float Spine02Weight = 0.35f;
	constexpr float Spine03Weight = 0.45f;

	constexpr float NeckWeight = 0.40f;
	constexpr float HeadWeight = 0.60f;
}

UAnimInstMutant::UAnimInstMutant()
{
}

void UAnimInstMutant::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	MutantChar = Cast<AMutantCharacter>(TryGetPawnOwner());
	if (MutantChar)
	{
		MovementComp = MutantChar->MovementComp;
	}
	if (UWorld* World = GetWorld())
	{
		PlayerSubsystem = ULocalPlayer::GetSubsystem<UPlayerSubsystem>(World->GetFirstLocalPlayerFromController());
		PlayerController = World->GetFirstPlayerController();
	}
}

void UAnimInstMutant::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (MutantChar == nullptr) MutantChar = Cast<AMutantCharacter>(TryGetPawnOwner());
	if (MovementComp == nullptr) MovementComp = MutantChar ? MutantChar->MovementComp : nullptr;
	if (PlayerSubsystem == nullptr)
	{
		if (UWorld* World = GetWorld())
		{
			PlayerSubsystem = ULocalPlayer::GetSubsystem<UPlayerSubsystem>(World->GetFirstLocalPlayerFromController());
		}
	}
	if (PlayerController == nullptr)
	{
		if (UWorld* World = GetWorld())
		{
			PlayerController = World->GetFirstPlayerController();
		}
	}
}

void UAnimInstMutant::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	using namespace AnimInstMutantConstants;

	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	if (!MutantChar || !MovementComp) return;

	bIsOnLadder = MovementComp->MovementMode == MOVE_Custom && MovementComp->CustomMovementMode == CMOVE_Ladder;

	FVector Velocity = MutantChar->GetVelocity();
	Speed = bIsOnLadder ? FMath::Abs(Velocity.Z) : Velocity.Size2D();

	WalkPlayRate = MutantChar->GetMaxWalkSpeed() / MutantChar->Level1MaxWalkSpeed;
	// UE_LOG(LogTemp, Warning, TEXT("DefaultWalkSpeed %f GetMaxWalkSpeed %f WalkPlayRate: %f"), MutantCharacter->DefaultWalkSpeed, MutantCharacter->GetMaxWalkSpeed(), WalkPlayRate);

	bIsInAir = MovementComp->IsFalling() && !bIsOnLadder;
	bIsAccelerating = MovementComp->GetCurrentAcceleration().Size() > 0.f;
	bIsCrouched = MutantChar->bIsCrouched;

	// 计算瞄准方向与移动方向的偏移量，用于控制脚步朝向
	FRotator AimRotation = MutantChar->GetBaseAimRotation();
	FRotator MovementRotation = UKismetMathLibrary::MakeRotFromX(MutantChar->GetVelocity());
	FRotator DiffRotation = UKismetMathLibrary::NormalizedDeltaRotator(MovementRotation, AimRotation);
	AimYaw = DiffRotation.Yaw;

	/**
	 * 瞬时切换角色，需要保持被销毁角色的AimPitch，但新角色生成后头几帧AimPitch为0，角色躯体闪动。
	 * 因为Character中的Controller未就绪，无法获取 APawn::GetViewRotation > AController::GetControlRotation。
	 */
	float RawAimPitch = MutantChar->AimPitch;

	// HACK 本地死亡时，直接获取GetFirstPlayerController中的GetControlRotation().Pitch
	if (RawAimPitch == 0.f)
	{
		// UE_LOG(LogTemp, Warning, TEXT("AimPitch == 0.f"));
		if (PlayerSubsystem && PlayerSubsystem->IsDead) // IsDead状态只持续很短时间，尽可能避免将本地AimPitch应用给非本地角色，同时也可避免影响到重生（3s）的本地角色
		{
			if (PlayerController)
			{
				RawAimPitch = MutantChar->MappingAimPitch(PlayerController->GetControlRotation().Pitch);
			}
		}
	}
	// TODO 非本地角色躯体闪动暂未处理

	if (MutantChar->IsLocallyControlled() || MutantChar->bIsCurrentViewTarget)
	{
		AimPitch = RawAimPitch;
	}
	else
	{
		AimPitch = FMath::FInterpTo(AimPitch, RawAimPitch, DeltaSeconds, RemotePitchInterpSpeed);
	}

	CrouchPitchAlpha = FMath::FInterpTo(CrouchPitchAlpha, bIsCrouched ? 1.f : 0.f, DeltaSeconds, PoseInterpSpeed);
	LadderSuppressAlpha = FMath::FInterpTo(LadderSuppressAlpha, bIsOnLadder ? 1.f : 0.f, DeltaSeconds, PoseInterpSpeed);

	const float BodyAimPitch = AimPitch * (1.f - LadderSuppressAlpha);
	const float StandSpinePitch = BodyAimPitch * (BodyAimPitch >= 0.f ? StandUpSpineRatio : StandDownSpineRatio);
	const float CrouchSpinePitch = BodyAimPitch * (BodyAimPitch >= 0.f ? CrouchUpSpineRatio : CrouchDownSpineRatio);
	const float SpinePitch = FMath::Lerp(StandSpinePitch, CrouchSpinePitch, CrouchPitchAlpha);
	const float RemainArmPitch = BodyAimPitch - SpinePitch;
	const float RemainNeckPitch = AimPitch - SpinePitch;

	// 根据俯仰计算组件空间分段旋转（+Y=前, +X=左，向上抬头对应绕 X 轴负向旋转 Roll = -Pitch）
	Spine01Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine01Weight);
	Spine02Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine02Weight);
	Spine03Rotation = FRotator(0.f, 0.f, -SpinePitch * Spine03Weight);
	NeckRotation = FRotator(0.f, 0.f, -RemainNeckPitch * NeckWeight);
	HeadRotation = FRotator(0.f, 0.f, -RemainNeckPitch * HeadWeight);
	// 挥爪蒙太奇期间保持开启，确保站/蹲俯仰挥爪手爪轨迹始终对齐视线方向
	ArmRotation = FRotator(0.f, 0.f, -RemainArmPitch);
}
